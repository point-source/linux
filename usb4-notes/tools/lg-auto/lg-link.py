"""Opt-in j614c lab link owner. Run from a root-owned directory with python -I."""
from pathlib import Path
import contextlib
import errno
import fcntl
import hashlib
import os
import re
import runpy
import signal
import subprocess
import sys
import time
import uuid

caps = runpy.run_path(str(Path(__file__).with_name('lg-caps.py')))
require = caps['require']
soc = Path('/sys/devices/platform/soc')
nhi = soc / '389ac0000.cio/389f00000.nhi'
bridge = (soc / '389ac0000.cio/1c60000000.pcie/pci0002:00/0002:00:00.0'
          / '0002:01:00.0/0002:02:01.0')
tb = Path('/sys/bus/thunderbolt/devices')
debug = Path('/sys/kernel/debug')
drm = Path('/sys/module/appledrm/parameters')
cm = Path('/sys/module/thunderbolt/parameters')
dcp = soc / '3a2e00000.dcp/dptx_tunnel_test'
xb = soc / '38b24c000.mux/debug_route'
profile = Path('/var/lib/lg-tunnel/first-hdr')
run = Path('/run/lg-tunnel')
owner, ready, saved = [run / key for key in ('owner', 'ready', 'override')]
route = 'dpphy -1 dpin0 0 dpin1 -1 held 0x2'
free = 'dpphy -1 dpin0 -1 dpin1 -1 held 0x0'
idle = ('disconnected', 'disabled')
active = ('connected', 'enabled')


def read(p):
    return p.read_text().strip()


def write(p, value):
    data = str(value) + '\n'
    require(p.write_text(data) == len(data), 'short write ' + p.name)


def publish(p, value):
    tmp = run / (p.name + '.new')
    write(tmp, value)
    tmp.replace(p)


def paths():
    global card, conn, base
    found = [p for p in Path('/sys/class/drm').glob('card*-HDMI-A-1')
             if p.resolve().is_relative_to(soc / 'soc:display-subsystem/drm')]
    require(len(found) == 1, 'need one Apple HDMI-A-1')
    conn = found[0]
    card = conn.parent / conn.name.split('-')[0]
    base = debug / 'dri' / card.name[4:] / 'HDMI-A-1'
    require((base / 'edid_override').exists() and dcp.exists() and xb.exists(),
            'waiting for display controls')


def state():
    return read(conn / 'status'), read(conn / 'enabled')


def identify():
    for domain in tb.glob('domain*'):
        if domain.resolve().parent != nhi:
            continue
        root = tb / (domain.name[6:] + '-1')
        if (int(read(root / 'vendor'), 0), int(read(root / 'device'), 0)) != (0x1e, 0x1119):
            return None
        return root.name + '.' + str(root.stat().st_ino) + '.' + str(nhi.stat().st_ino)
    return None


def registers(path):
    data = {}
    for line in path.read_text().splitlines():
        row = line.split()
        if len(row) >= 5 and row[0].startswith('0x') and row[4].startswith('0x'):
            data[int(row[0], 16)] = int(row[4], 16)
    return data


def description():
    attrs, timings = [caps['decode']((base / key).read_bytes())
                      for key in ('DisplayAttributes', 'TimingElements')]
    return caps['build'](attrs, timings)


def reset_override():
    if saved.exists():
        p = base / 'edid_override'
        if p.read_bytes() == saved.read_bytes():
            require(p.write_bytes(b'reset') == 5, 'override reset failed')
        saved.unlink()


def wait_idle():
    for _ in range(100):
        if state() == idle:
            return
        time.sleep(.1)
    raise RuntimeError('DCP still busy, preserving bypass and route')


def cleanup():
    ready.unlink(missing_ok=True)
    reset_override()
    if read(xb) == route:
        write(dcp, 'nohpd')
        time.sleep(.5)
        wait_idle()
        require(read(xb) == route, 'route changed during disconnect')
        write(xb, 'dpin0 off')
    require(read(xb) == free, 'foreign route')
    write(drm / 'max_refresh', 30)
    write(drm / 'dptx_bypass_phy', 'N')
    owner.unlink()
    print('Released LG route')


@contextlib.contextmanager
def setup(rate):
    settings = {'compact_trace': 'Y', 'dptx_hpd_support': 1,
                'dptx_max_link_rate_raw': 130 if rate == 3 else 20}
    with contextlib.ExitStack() as rollback:
        for name, value in settings.items():
            p = drm / name
            rollback.callback(write, p, read(p))
            write(p, value)
        yield


def retryable(events):
    # A physical replug can report the old stream's FIFO interrupt
    # before the first modeset with both clocks at zero. Reject all
    # in-stream faults, repeats and incomplete setup histories.
    if re.search('timed out|failed', events):
        return False
    if re.findall(r'setHPD\([^)]*\) -> [^\s]+', events) != ['setHPD(1) -> 0']:
        return False
    first = events.find('mode_set_gated')
    if first <= events.index('setHPD(1)') or events.count('mode_set_gated') != 1:
        return False
    if events.count('IOAVVideoInterface terminated') != 1 or events.find('IOAVVideoInterface terminated') < first:
        return False
    faults = [line for line in events.splitlines() if 'FIFO error' in line]
    return not faults or (len(faults) == 1 and
                          events.index('setHPD(1)') < events.index('FIFO error') < first and
                          'FIFO error interrupt COMMON_INT_STA_3=0x00000010 ' in faults[0] and
                          re.search(r'\(PCLK=0 LCLK=0\)?\s*$', faults[0]) is not None)


class Link:
    def __init__(self, ident):
        require(ident, "no front-left LG router")
        self.ident = ident
        name = ident.split('.')[0]
        self.src = debug / 'thunderbolt' / (name.split('-')[0] + '-0/port5/regs')
        self.dst = debug / 'thunderbolt' / name
        self.rate = None

    def check(self):
        require(identify() == self.ident, 'LG removed or replaced')
        out = registers(self.dst / 'port13/regs')
        data = registers(self.src)
        require(data.get(9) == 0xc0090400 and out.get(0x39) == 0xc009044f,
                'wrong or inactive tunnel')
        rate = {0x0d40a234: 2, 0x0d40a334: 3}.get(data.get(14))
        require(rate and self.rate in (None, rate), 'unknown or changed rate')
        self.rate = rate
        return data[16]

    def count(self):
        for line in (self.dst / 'port1/counters').read_text().splitlines():
            row = line.split()
            if len(row) == 4 and row[0] == '0x0006' and row[2] == '0x02':
                return int(row[3], 16)
        raise RuntimeError('no video counter')

    def traffic(self, seconds=.3):
        start = self.count()
        time.sleep(seconds)
        return (self.count() - start) & 0xffffffff

    def stream(self):
        common = self.check()
        return (common & 0x80007f00 == 0x80002000 | (self.rate << 8)
                and state() == active and self.traffic() > 600000
                and self.check() == common and state() == active)

    def step(self, command):
        for _ in range(30):
            self.check()
            require(state() == idle, 'refusing to prepare busy output')
            try:
                write(nhi / 'lg_prepare', command)
                return
            except OSError as exc:
                if exc.errno != errno.EBUSY:
                    raise RuntimeError(f'lg_prepare {command}: {exc}') from exc
                time.sleep(.1)
        raise RuntimeError('domain busy')

    def isolated(self):
        return (state() == idle and not ready.exists() and not saved.exists()
                and read(drm / 'max_refresh') == '30'
                and not (base / 'edid_override').read_bytes()
                and dock_instance(self.ident) is None
                and read(tb / self.ident.split('.')[0] / 'usb4_port3/link') == 'none')

    def wait_for_clock(self):
        # The kernel checks that ARM latched and polls PLL lock, release
        # and power acknowledgments in CLOCK. Never replay a failed CLOCK.
        if (self.rate == 3 and os.environ.get('LG_START_SYNC') == '1'
                and os.environ.get('LG_FAST_ARM') == '1'
                and self.check() == 0x0d402334 and self.isolated()):
            for _ in range(2):
                time.sleep(.1)
                require(self.check() == 0x0d402334 and self.isolated()
                        and read(xb) == free and read(owner) == self.ident,
                        'LG changed while input armed')
            print('LG input armed, untrained link stable for 200 ms')
        else:
            time.sleep(3)

    def before_hpd(self):
        # A fresh, untrained direct link is the only candidate. Use the
        # existing requestDisplay settling interval to observe the counter.
        if (self.rate != 3 or os.environ.get('LG_START_SYNC') != '1'
                or self.check() != 0x0d402334 or not self.isolated()):
            time.sleep(.3)
            return
        packets = self.traffic()
        print('Pre-HPD 300 ms packet count', packets)
        if packets or self.check() != 0x0d402334 or not self.isolated():
            return
        self.pulse(0x0d402334, self.isolated)
        self.stage_hdr()

    def profile_tag(self, data):
        router = tb / self.ident.split('.')[0]
        require(read(router / 'authorized') == '1' and read(router / 'device_name') == '40WP95C',
                'not an authorized LG')
        uid = uuid.UUID(read(router / 'unique_id'))
        require(uid.int not in (0, 2**128 - 1), 'missing LG identity')
        require(len(data) == 256 and data[:16] == bytes.fromhex('00ffffffffffff001e6d819e00000000')
                and data[128:140] == bytes.fromhex('02030f00e3058000e6060501')
                and not sum(data[:128]) % 256 and not sum(data[128:]) % 256, 'invalid LG profile')
        return hashlib.sha256(uid.bytes + data).digest()

    def remember(self, data):
        # The administrator creates the private state directory on opt-in.
        if os.environ.get('LG_FIRST_HDR') != '1' or not profile.parent.is_dir():
            return
        try:
            record = self.profile_tag(data) + data
            if (self.check() != 0xab402334 or dock_instance(self.ident) is not None
                    or state() != active or not ready.exists()):
                return
            if profile.exists() and profile.read_bytes() == record:
                return
            tmp = profile.with_suffix('.new')
            tmp.write_bytes(record)
            tmp.replace(profile)
            print('Saved validated LG capabilities for reconnect')
        except (OSError, ValueError, RuntimeError, KeyError):
            print('LG profile not saved')

    def stage_hdr(self):
        # First HPD only. A miss leaves the conservative setup unchanged.
        if os.environ.get('LG_FIRST_HDR') != '1':
            return
        try:
            record = profile.read_bytes()
            data = record[32:]
            if record[:32] != self.profile_tag(data):
                print('LG profile does not match this router')
                return
        except (OSError, ValueError, RuntimeError):
            print('No usable LG profile, starting at 30 Hz')
            return
        require(self.check() == 0x0d402334 and self.rate == 3 and self.isolated()
                and read(owner) == self.ident and read(xb) == route
                and read(drm / 'dptx_bypass_phy') == 'Y', 'route changed before early EDID')
        override = base / 'edid_override'
        saved.write_bytes(data)
        try:
            require(override.write_bytes(data) == len(data) and override.read_bytes() == data,
                    'initial EDID not accepted')
            write(drm / 'max_refresh', 72)
            require(self.check() == 0x0d402334 and state() == idle
                    and dock_instance(self.ident) is None, 'link changed before initial HPD')
        except (RuntimeError, OSError, KeyError, ValueError):
            write(drm / 'max_refresh', 30)
            reset_override()
            raise
        print('Exposing verified LG 72 Hz and PQ before initial HPD')

    def resync(self):
        require(self.check() == 0xab402334 and self.traffic() < 60000,
                'not an idle HBR3 stream')
        self.pulse(0xab402334)

    def pulse(self, common, isolated=None):
        # Only the owned LG route may change time synchronization.
        # Pin both port files before checking the router one last time.
        # No PLL, rate, TS packet interval or direction changes.
        root = self.src.parent.parent
        down, up = root / 'port1/regs', self.dst / 'port1/regs'
        require(read(owner) == self.ident and read(xb) == route and
                read(drm / 'dptx_bypass_phy') == 'Y' and not ready.exists(),
                'not an owned first stream')
        require(self.check() == common, 'LG changed before TMU checks')
        require(registers(root / 'regs')[30] >> 16 == 0 and
                registers(self.dst / 'regs')[30] >> 16 == 16,
                'unexpected TMU packet intervals')
        adapters = ((down, 9, 0x313, 0), (up, 10, 0x390, 0x100000))
        for port, offset, cap, value in adapters:
            data = registers(port)
            require(data[offset] == cap and not data[offset + 3] & (1 << 29)
                    and data[offset + 6] == value, 'unexpected TMU configuration')

        with contextlib.ExitStack() as files:
            fds = []
            for port, offset, cap, value in adapters:
                fd = os.open(port, os.O_WRONLY | os.O_CLOEXEC)
                files.callback(os.close, fd)
                fds.append((fd, port, offset + 6, value))

            def set_dts(entry, disabled):
                fd, port, offset, value = entry
                target = value | (2 if disabled else 0)
                data = f'{offset:#x} {target:#x}\n'.encode()
                require(os.write(fd, data) == len(data), 'short TMU write')
                require(registers(port)[offset] == target, 'TMU readback failed')

            require(self.check() == common and read(owner) == self.ident and
                    read(xb) == route and not ready.exists(), 'LG changed before TMU restart')
            if isolated is not None:
                require(isolated(), 'LG no longer isolated before HPD')
                print('Restarting time synchronization before initial LG HPD')
            else:
                print('Restarting time synchronization on the stalled LG link')
            touched = []
            try:
                for entry in fds:
                    touched.append(entry)
                    set_dts(entry, True)
            finally:
                # Restore even on a partial write or failed readback. Retain
                # original file descriptors across a possible unplug.
                with contextlib.ExitStack() as restore:
                    for entry in reversed(touched):
                        restore.callback(set_dts, entry, False)
        require(self.check() == common and (isolated is None or isolated()),
                'LG changed during TMU restart')

    def wake_profile(self):
        # Only a direct, rebuilt tunnel with the same validated HDR override.
        if (os.environ.get('LG_FAST_WAKE') != '1' or os.environ.get('LG_FIRST_HDR') != '1'
                or self.rate != 3 or state() != idle or self.check() != 0x0d402334
                or dock_instance(self.ident) is not None):
            return False
        try:
            data = saved.read_bytes()
            return (read(tb / self.ident.split('.')[0] / 'usb4_port3/link') == 'none'
                    and profile.read_bytes() == self.profile_tag(data) + data
                    and (base / 'edid_override').read_bytes() == data
                    and read(drm / 'max_refresh') == '72' and read(owner) == self.ident)
        except (OSError, ValueError, RuntimeError):
            return False

    def retry(self, *, requested=False, orphaned=False, fast=False):
        require(read(xb) == route and read(drm / 'dptx_bypass_phy') == 'Y',
                'route no longer owned')
        self.check()
        if requested:
            require(self.stream() and self.rate == 3, 'need active HBR3')
            require(saved.exists() and (base / 'edid_override').read_bytes() ==
                    saved.read_bytes() == description(), 'unrecognized override')
            ready.unlink()
        elif orphaned:
            # On wake DCP can ignore its hotplug callback while video continues.
            # Only disrupt the same owned, previously ready 72 Hz LG session.
            require(read(owner) == self.ident and read(ready).startswith(self.ident + ' ')
                    and read(drm / 'max_refresh') == '72', 'stale wake session')
            require(saved.stat().st_size and saved.read_bytes() ==
                    (base / 'edid_override').read_bytes(), 'unrecognized wake override')
            common = self.check()
            require(self.rate == 3 and state() == idle, 'no idle HBR3 output')
            if common == 0x0d402334:
                # The same LG router can lose DP OUT in sleep. A new DP tunnel
                # has no DPRX_DONE yet, and needs the host to start training.
                require(dock_instance(self.ident) is None, 'unexpected rebuilt tunnel')
                packets = self.traffic(1)
                if fast and packets and self.stream():
                    return
                require(not packets and dock_instance(self.ident) is None,
                        'unexpected rebuilt tunnel')
                reason = 'LG waiting for training'
            else:
                require(common == 0xab402334 and self.traffic() > 2800000,
                        'no orphaned HBR3 stream')
                reason = 'DRM disconnected with live LG video'
            require(self.check() == common and state() == idle, 'wake link changed')
            if fast:
                require(self.wake_profile(), 'wake profile changed')
            print(reason + ' after wake, cycling HPD once')
            ready.unlink()
        else:
            require(self.traffic() < 60000, 'video recovered')
        self.check()
        since = str(time.time())
        write(dcp, 'nohpd')
        time.sleep(.5)
        wait_idle()
        for _ in range(16 if orphaned else 1):
            if self.traffic(.15) < 250:
                break
            time.sleep(.15)
        else:
            raise RuntimeError('link did not stop')
        last = subprocess.check_output(['/usr/bin/journalctl', '-kb', '-o', 'cat',
            '--no-pager', '--since', '@' + since, '-g', '3a2e00000.dcp:.*call ep=2c intf=1 group=0 command=9 ',
            '-n', '1'], text=True, timeout=5)
        require(re.search(' in=[0-9a-f]{32}00000000', last), 'no zero link-rate ack')
        if not fast:
            write(drm / 'max_refresh', 30)
            reset_override()
        self.step('rearm')
        if fast:
            require(orphaned and self.wake_profile() and read(xb) == route
                    and read(drm / 'dptx_bypass_phy') == 'Y', 'wake profile changed')
            print('Keeping verified 72 Hz and PQ for rebuilt LG tunnel')
        self.start(False)

    def start(self, allow_retry):
        self.check()
        since = str(time.time())
        write(dcp, 'hpd')
        good = 0
        for poll in range(1, 23):
            time.sleep(.5)
            good = good + 1 if self.stream() else 0
            if good == 4:
                print('Stable HBR' + str(self.rate))
                return
            # On the direct LG, the first 30 Hz stream can terminate
            # about a second into scanout. Check once before the normal
            # deadline. Leave slow starts and all subsequent HPDs alone.
            if (poll == 10 and allow_retry and not good and self.rate == 3
                    and os.environ.get('LG_EARLY_RETRY') == '1'
                    and self.early_candidate(since)):
                print('Detected early termination of the first LG stream')
                return self.recover_first(since)
        if allow_retry and self.traffic() < 60000:
            return self.recover_first(since)
        raise RuntimeError('no stable video')

    def early_candidate(self, since):
        if dock_instance(self.ident) is not None or self.check() != 0xab402334:
            print('Early retry skipped: topology or link state')
            return False
        try:
            if not self.first_ended(since):
                print('Early retry skipped: no isolated stream termination')
                return False
        except (OSError, subprocess.SubprocessError):
            print('Early retry skipped: no journal evidence')
            return False
        # Use the same counter and 300 ms threshold as resync(). A
        # terminated first stream can still count about 30k packets.
        samples = []
        for _ in range(3):
            samples.append(self.traffic())
            if samples[-1] >= 60000:
                print('Early retry skipped: traffic in 300 ms samples', samples)
                return False
        if dock_instance(self.ident) is not None or self.check() != 0xab402334:
            print('Early retry skipped: topology or link changed')
            return False
        print('Early retry traffic in 300 ms samples', samples)
        return True

    def first_ended(self, since):
        events = subprocess.check_output(['/usr/bin/journalctl', '-kb', '-o', 'cat',
            '--no-pager', '--since', '@' + since, '-g', '3a2e00000.dcp:.*'
            '(IOAVVideoInterface terminated|mode_set_gated|FIFO error|timed out|'
            'prepareLink.*failed|dptx_tunnel_test: setHPD)'], text=True, timeout=5)
        return retryable(events)

    def recover_first(self, since):
        require(self.first_ended(since), 'no isolated first-stream teardown')
        if self.rate == 3:
            self.resync()
            if self.stream():
                print('Video resumed after time synchronization')
                return
        print('Initial stream terminated, cycling HPD once')
        self.retry()

    def connect(self):
        require(state() == idle and read(xb) == free, 'display or route in use')
        require(read(drm / 'dptx_bypass_phy') == 'N' and read(drm / 'max_refresh') == '30',
                'unexpected lab parameters')
        require(not (base / 'edid_override').read_bytes(), 'existing override')
        require(not self.check() & 0x80000000, 'already negotiated')
        publish(owner, self.ident)
        write(drm / 'dptx_bypass_phy', 'Y')
        with setup(self.rate):
            time.sleep(.15)
            self.step('arm')
            self.wait_for_clock()
            self.step('clock')
            self.check()
            require(read(xb) == free and state() == idle, 'route taken')
            write(xb, 'dpin0 0')
            require(read(xb) == route, 'route failed')
            self.check()
            write(dcp, '2101 170a2101 8011')
            self.before_hpd()
            self.start(True)

    def expose(self):
        if self.rate != 3:
            print('Leaving HBR2 at conservative refresh')
            return
        require(self.stream() and read(xb) == route, 'no active HBR3')
        data = description()
        override = base / 'edid_override'
        old = override.read_bytes()
        require(not old or (saved.exists() and old == saved.read_bytes() == data),
                'refusing to replace foreign EDID')
        require(not (conn / 'edid').read_bytes() or old == data, 'existing EDID')
        if read(drm / 'max_refresh') != '72' or not old or not (conn / 'edid').read_bytes():
            require(self.stream(), 'lost stream before refresh')
            write(drm / 'max_refresh', 72)
            if not old:
                saved.write_bytes(data)
                require(override.write_bytes(data) == len(data), 'EDID write failed')
            write(conn / 'status', 'detect')
            require((conn / 'edid').read_bytes() == data, 'EDID mismatch')
            require(self.stream(), 'lost video before hotplug notification')
            write(card / 'uevent', 'change ' + str(uuid.uuid4()) + ' LGHDR=1')
            time.sleep(1)
        require(self.stream() and (conn / 'edid').read_bytes() == data, 'lost HDR link')
        publish(ready, self.ident + ' ' + str(time.monotonic_ns()))
        print('LG ready for GNOME')
        self.remember(data)


def verify():
    require(os.geteuid() == 0 and os.uname().release == '7.3.0-tbpcie+' and
            b'apple,j614c' in Path('/proc/device-tree/compatible').read_bytes().split(b'\0'),
            'wrong system')
    paths()
    for p, value in ((cm / 'apple_lg', 'Y'), (cm / 'apple_hbr3_budget', 'Y'),
                     (cm / 'apple_dp_quirks', '24576'), (cm / 'dp_no_reduce', 'N'),
                     (cm / 'bw_alloc_mode', 'N'), (cm / 'dprx_timeout', '-1'),
                     (drm / 'hdr10_test', 'Y'), (drm / 'av_video_open', 'Y'),
                     (drm / 'enable_dpavctrl', 'Y'), (drm / 'hdmi_audio', 'N')):
        require(read(p) == value, 'unexpected ' + p.name)


def resume(link, *, waking=False):
    # DP OUT can disappear about one second after resume and come back
    # several seconds later without a router change. Keep the ready token
    # until we can classify the new tunnel or the bounded wait expires.
    owned_wake = waking and ready.exists() and saved.exists()
    if owned_wake:
        time.sleep(4)
    fast = False
    for attempt in range(8):
        try:
            streaming = link.stream()
            # After adapter settling, no further blind wait on an untrained
            # direct link. retry() still requires a full second of zero video.
            if owned_wake and not streaming and link.wake_profile():
                fast = True
                break
        except (RuntimeError, OSError, KeyError, ValueError):
            if not owned_wake or attempt == 7 or identify() != link.ident:
                raise
            time.sleep(.5)
            continue
        if streaming:
            link.expose()
            return
        time.sleep(.5)
    if fast or (waking and state() == idle and ready.exists() and saved.exists()):
        with setup(link.rate):
            link.retry(orphaned=True, fast=fast)
        link.expose()
        return
    first = not ready.exists() and not saved.exists()
    ready.unlink(missing_ok=True)
    require(state() == active and link.traffic() < 60000, 'no safe HPD retry')
    with setup(link.rate):
        if first:
            link.recover_first(str(owner.stat().st_mtime))
        else:
            link.retry()
    link.expose()


def request_cycle():
    verify()
    ident = identify()
    require(ident and owner.exists() and read(owner) == ident and ready.exists(),
            'no ready LG on the front-left tunnel')
    token = read(ready)
    require(token.split()[0] == ident, 'stale session')
    link = Link(ident)
    require(link.stream() and link.rate == 3, 'need a streaming LG')
    # Never replay a request on a future router or after a delayed wake.
    stamp = time.clock_gettime_ns(time.CLOCK_BOOTTIME)
    publish(run / 'cycle', f'{token} {stamp}')
    print('Requested one display-only HPD cycle')


def cycle(link, request):
    token, _, stamp = request.rpartition(' ')
    age = time.clock_gettime_ns(time.CLOCK_BOOTTIME) - int(stamp)
    require(0 <= age < 5_000_000_000 and ready.exists() and token == read(ready)
            and token.startswith(link.ident + ' ') and read(owner) == link.ident,
            'expired or stale reattach request')
    link.check()
    require(link.rate == 3, 'HBR3 required')
    print('Cycling LG HPD on existing tunnel')
    with setup(link.rate):
        link.retry(requested=True)
    link.expose()


def take_wake(marker):
    # Leave a newly created marker for the next pass if stat finds none.
    try:
        stamp = marker.stat().st_mtime
    except FileNotFoundError:
        return False
    marker.unlink()
    return 0 <= time.time() - stamp < 15


def dock_instance(ident):
    if not ident:
        return None
    domain = ident.split('-')[0]
    dock = tb / (domain + '-301')
    try:
        return dock, dock.stat().st_ino
    except FileNotFoundError:
        return None


def wake_bridge():
    # The LG's downstream PCIe hotplug port on this j614c. Never rescan,
    # remove devices, or change power policy on an occupied bus.
    control = bridge / 'power/control'
    if (not (bridge / 'pci_bus/0002:04').is_dir() or
            next(bridge.glob('0002:04:*'), None) or
            [read(bridge / k) for k in ('vendor', 'device', 'class')] !=
            ['0x8086', '0x0b26', '0x060400'] or read(control) != 'auto' or
            read(bridge / 'power_state') != 'D3hot' or
            read(bridge / 'power/runtime_status') != 'suspended'):
        return
    print('Waking empty LG PCIe bridge for OWC hotplug')
    # Pin the original sysfs node and defer service stop until policy is back.
    mask = signal.pthread_sigmask(signal.SIG_BLOCK, {signal.SIGTERM})
    try:
        with control.open('r+b', buffering=0) as f:
            try:
                require(f.write(b'on\n') == 3, 'short bridge wake write')
                for _ in range(30):
                    if (bridge / '0002:04:00.0').exists():
                        break
                    time.sleep(.1)
            finally:
                f.seek(0)
                require(f.write(b'auto\n') == 5, 'short bridge restore write')
    finally:
        signal.pthread_sigmask(signal.SIG_SETMASK, mask)


def dock_arrived(link, instance):
    dock, _ = instance
    token = read(ready)

    def same_session():
        return (identify() == link.ident and dock_instance(link.ident) == instance
                and read(owner) == link.ident and token.startswith(link.ident + ' ')
                and read(ready) == token and not (run / 'wake').exists()
                and read(dock / 'authorized') == '1'
                and read(xb) == route and read(drm / 'dptx_bypass_phy') == 'Y')

    # Allow normal PCIe hotplug to run first.
    time.sleep(4)
    if not same_session() or (read(dock / 'vendor'), read(dock / 'device')) != ('0x5a', '0xde16'):
        return
    if link.check() != 0xab402334 or link.rate != 3:
        return
    wake_bridge()
    # A new downstream router can leave DRM active but halt video completely.
    # Do not cycle a slow stream, a changed layout, or an unowned override.
    for _ in range(3):
        if not same_session() or state() != active or link.traffic(1) != 0:
            return
    if not same_session() or state() != active or link.check() != 0xab402334:
        return
    require(read(drm / 'max_refresh') == '72' and saved.read_bytes() ==
            (base / 'edid_override').read_bytes() == description(), 'changed LG settings')
    print('No video after OWC hotplug, cycling LG HPD once')
    ready.unlink()
    with setup(link.rate):
        link.retry()
    link.expose()


def watch():
    last_dock = None
    attempted = None
    previous = None
    seen = 0
    wake = run / 'wake'
    print('Waiting for front-left LG')
    while True:
        time.sleep(.5)
        try:
            ident = identify()
        except (OSError, ValueError):
            # A disappearing router may lose its attributes before its directory.
            if nhi.exists() and next(nhi.glob('domain*/[0-9]*-0/[0-9]*-1'), None):
                continue
            ident = None
        seen = seen + 1 if previous == ident else 1
        previous = ident
        if seen < 2:
            continue
        if owner.exists() and read(owner) != ident:
            print('LG removed or replaced')
            cleanup()
            attempted = None
        dock = dock_instance(ident)
        arrived = dock is not None and dock != last_dock
        last_dock = dock
        waking = take_wake(wake)
        pending = run / 'cycle'
        if pending.exists():
            request = read(pending)
            pending.unlink()
            if ident and attempted == ident and not waking:
                try:
                    cycle(Link(ident), request)
                except (OSError, RuntimeError, ValueError, KeyError, subprocess.SubprocessError) as exc:
                    print('Display cycle stopped', exc)
                continue
            print('Ignoring reattach during a topology change or resume')
        if not ident:
            attempted = None
            continue
        if attempted == ident and not waking:
            if arrived and ready.exists():
                try:
                    dock_arrived(Link(ident), dock)
                except (OSError, RuntimeError, ValueError, KeyError, subprocess.SubprocessError) as exc:
                    print('Stopped dock recovery', exc)
            continue
        link = Link(ident)
        # On a retained wake, resume() waits out a DP adapter transition.
        try:
            if not (waking and owner.exists() and ready.exists() and saved.exists()):
                link.check()
        except (OSError, RuntimeError, KeyError, ValueError) as exc:
            if seen == 30 or waking:
                print('Waiting for tunnel', exc)
            if waking:
                attempted = None
                ready.unlink(missing_ok=True)
            continue
        attempted = ident
        try:
            if owner.exists():
                print('Checking owned link')
                resume(link, waking=waking)
            else:
                print('Preparing new link')
                link.connect()
                link.expose()
        except (OSError, RuntimeError, ValueError, KeyError, subprocess.SubprocessError) as exc:
            ready.unlink(missing_ok=True)
            print('Stopped this attempt', exc)


if __name__ == '__main__':
    if sys.argv[1:] == ['reattach']:
        try:
            request_cycle()
        except (RuntimeError, OSError) as exc:
            sys.exit(str(exc))
    elif sys.argv[1:] == ['check']:
        paths()
        ident = identify()
        if not ident:
            sys.exit('No front-left LG router')
        link = Link(ident)
        require(link.stream() and link.rate == 3 and read(xb) == route, 'inactive HBR3')
        require(description() == (conn / 'edid').read_bytes(), 'EDID mismatch')
        print('Live HBR3, enabled LG and matching PQ capabilities')
    elif len(sys.argv) == 1:
        verify()
        with (run / 'lock').open('a') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            watch()
    else:
        sys.exit('usage: lg-link.py [check|reattach]')
