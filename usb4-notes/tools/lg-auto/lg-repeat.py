"""Run a bounded series of display-only reconnects in the logged-in GNOME session."""
from pathlib import Path
import os
import re
import runpy
import subprocess
import sys
import time

tools = Path('/usr/local/libexec/lg-tunnel')
ready = Path('/run/lg-tunnel/ready')
tb = Path('/sys/bus/thunderbolt/devices')
session = runpy.run_path(str(tools / 'lg-session.py'))
Gio, api = session['Gio'], session['api']
clock = time.monotonic
sample_code = """
from pathlib import Path
import runpy,time
g=runpy.run_path('/usr/local/libexec/lg-tunnel/lg-link.py')['verify'].__globals__
g['verify']()
link=g['Link'](g['read'](g['owner']))
assert link.stream() and link.check()==0xab402334 and link.rate==3
assert g['read'](g['xb'])==g['route'] and g['description']()==(g['conn']/'edid').read_bytes()
t=time.monotonic()
packets=link.traffic(.75)
print(round(packets/(time.monotonic()-t)))
"""


def require(test, why):
    if not test:
        raise RuntimeError(why)


def root(*args):
    return subprocess.check_output(['/usr/bin/sudo', '-n', *map(str, args)],
                                   text=True, timeout=10).strip()


def topology():
    devices = [*tb.glob('*'), *Path('/sys/class/net').glob('*/device')]
    return {p.resolve(): p.stat().st_ino for p in devices if p.exists()}


def check_events(since):
    events = root('/usr/bin/journalctl', '-kb', '-o', 'cat', '--no-pager',
                  '--since', '@' + str(since), '-g',
                  r'3a2e00000.dcp:.*(setHPD|set_mode: timingID:|select_mode\(\) color mode|'
                  r'IOAVVideoInterface terminated|FIFO error|timed out|prepareLink.*failed|mode_set_gated)')
    require(re.findall(r'setHPD\((\d)\) -> (\d+)', events) == [('0', '0'), ('1', '0')],
            'expected exactly one complete HPD cycle')
    require(not re.search('FIFO error|timed out|prepareLink.*failed', events), 'display fault')
    after = events.split('setHPD(1) -> 0')[-1]
    require('IOAVVideoInterface terminated' not in after, 'stream terminated after reconnect')
    modes = re.findall('set_mode: timingID: (\\d+) colorID: (\\d+)', after)
    require(modes and modes[-1] == ('60', '78') and
            'depth:10 format:0 colorimetry:9 eotf:2 range:0' in after and
            '5120x2160@71 Hz DSC=NO' in after, 'missing DCP HDR confirmation')


def main():
    require(os.geteuid() != 0, 'run as the desktop user')
    require(sys.argv[1:] == ['run'], 'use run to request six brief LG interruptions')
    proxy = Gio.DBusProxy.new_for_bus_sync(Gio.BusType.SESSION, 0, None, api,
                                           '/org/gnome/Mutter/DisplayConfig', api, None)
    baseline = topology()
    token = ready.read_text()
    ident = token.split()[0]

    def check():
        require(topology() == baseline, 'device topology changed')
        require(Path('/sys/class/power_supply/macsmc-ac/online').read_text().strip() == '1',
                'external power disconnected')

    def hdr():
        return session['layout'](*proxy.GetCurrentState()[1:])[0]

    def sample():
        check()
        require(ready.read_text() == token and hdr(), 'desktop or connection changed')
        pps = int(root('/usr/bin/python3', '-I', '-c', sample_code))
        require(10_000_000 < pps < 14_000_000, 'unexpected video packet rate')
        return pps

    print('Baseline packets/s', sample(), flush=True)
    for index, hold in enumerate((15, 20, 25, 35, 45, 60), 1):
        print(time.strftime('%T'), 'cycle', index, 'begin', flush=True)
        check()
        require(ready.read_text() == token and hdr(), 'not ready to cycle')
        start, since = clock(), time.time()
        root('/usr/bin/python3', '-I', tools / 'lg-link.py', 'reattach')
        while clock() - start < 50:
            time.sleep(.5)
            check()
            try:
                new = ready.read_text()
            except FileNotFoundError:
                continue
            require(new.split()[0] == ident, 'router replaced')
            if new != token:
                try:
                    if not hdr():
                        continue
                except (KeyError, ValueError):
                    continue
                token = new
                break
        else:
            raise RuntimeError('no new verified LG generation')
        elapsed = clock() - start
        print(time.strftime('%T'), 'restored after', round(elapsed, 2), 's', flush=True)
        rates = []
        deadline = clock() + hold
        while True:
            rates.append(sample())
            if clock() >= deadline:
                break
            time.sleep(min(3, deadline - clock()))
        check_events(since)
        print(time.strftime('%T'), 'cycle', index, 'PASS, sustained HDR', hold,
              'seconds, packets/s', min(rates), max(rates), flush=True)


if __name__ == '__main__':
    main()
