#!/usr/bin/python3 -I
"""One LG trial on j614c front-left. Start unplugged or use 'attached'
for a newly connected HBR2 tunnel with no DCP route or earlier DP IN setup.
No boot changes. Do not unplug during the test, even if the display goes dark.
"""
import contextlib
import fcntl
import hashlib
import os
import runpy
from pathlib import Path
import signal
import subprocess
import sys
import time

SOC = Path('/sys/devices/platform/soc')
TB = Path('/sys/bus/thunderbolt/devices')
DEBUG = Path('/sys/kernel/debug/thunderbolt')
DRM = Path('/sys/module/appledrm/parameters')
CM = Path('/sys/module/thunderbolt/parameters')
DCP = SOC/'3a2e00000.dcp/dptx_tunnel_test'
XB = SOC/'38b24c000.mux/debug_route'
LOCAL = Path(__file__).resolve().parent
MM = LOCAL/'mmio32'
PHY, IN, POWER = 0x38b000000, 0x389e50000, 0x38b200000
AEVE = 0xc0000000
LOG = None

def log(*args):
    s = time.strftime('%T') + ' ' + ' '.join(map(str, args))
    print(s, flush=True)
    if LOG:
        print(s, file=LOG, flush=True)

def check(ok, why):
    if not ok:
        raise RuntimeError(why)

def read(path):
    return path.read_text().strip()

def write(path, value):
    s = str(value) + '\n'
    check(path.write_text(s) == len(s), f'short write to {path}')

def regs(path):
    table = {}
    for line in path.read_text().splitlines():
        parts = line.split()
        if len(parts) >= 5 and parts[0].startswith('0x') and parts[4].startswith('0x'):
            table[int(parts[0],16)] = int(parts[4],16)
    return table

def host():
    for d in TB.glob('domain*'):
        if d.resolve().parent == SOC/'389ac0000.cio/389f00000.nhi':
            return d.name[6:]
    return None

def power_paths():
    paths = []
    for dev, count in [('38b000000.phy',5), ('389ac0000.cio',4)]:
        paths += [(SOC/dev/f'supplier:genpd:genpd:{i}:{dev}/supplier/power/runtime_status')
                  for i in range(count)]
    return paths

def ready(timeout):
    end = time.monotonic()+timeout
    while time.monotonic() < end:
        n = host()
        if n is not None and (TB/f'{n}-1/device').exists():
            lg = TB/f'{n}-1'
            check(int(read(lg/'vendor'),0)==0x1e and int(read(lg/'device'),0)==0x1119,
                  'unexpected router on front-left port')
            src = DEBUG/f'{n}-0/port5/regs'
            dst = DEBUG/f'{n}-1/port13/regs'
            if src.exists() and dst.exists() and (regs(src).get(9,0)&AEVE)==AEVE and (
                    regs(dst).get(0x39,0)&AEVE)==AEVE:
                log('LG',lg.name,read(lg/'device_name'),read(lg/'rx_speed'),
                    'lanes rx/tx',read(lg/'rx_lanes'),read(lg/'tx_lanes'))
                for side in ('rx','tx'):
                    check(read(lg/(side+'_lanes'))=='2' and read(lg/(side+'_speed'))=='20.0 Gb/s',
                          'unexpected link width or speed')
                return n,lg,src,dst
        time.sleep(.1)
    raise RuntimeError('no front-left LG DP tunnel within deadline')

def set_output_flag(dst,enable):
    # DP OUT ADP_DP_CS_3. Preserve control bits and avoid clearing W1C events.
    before=regs(dst)[0x3c]
    check(before&0xffff in (5,0x105),'unexpected DP OUT control bits')
    if bool(before&0x100)!=enable:
        val=(before&0x00bffeff)|(0x100 if enable else 0)
        write(dst,f'0x3c {val:#x}')
    after=regs(dst)[0x3c]
    log('DP OUT CS3',hex(before),'->',hex(after))
    check(bool(after&0x100)==enable, 'DP OUT CS3 bit 8 did not stick')

def video_count(dst):
    for line in (dst.parent.parent/'port1/counters').read_text().splitlines():
        row=line.split()
        if len(row)==4 and row[0]=='0x0006' and row[2]=='0x02':
            return int(row[3],16)
    raise RuntimeError('missing LG ingress video counter')

def retry_terminated(n, identity, rate, since):
    # The CM starts with LowRes timing and requests HiFi only after DPRX.
    # Retry one failed first stream. Never change timing on a healthy stream.
    events = subprocess.check_output([
        '/usr/bin/journalctl', '-kb', '-o', 'cat', '--no-pager', '--since', '@'+since,
        '-g', '3a2e00000.dcp:.*(IOAVVideoInterface terminated|mode_set_gated|FIFO error interrupt|flip_done timed out|prepareLink.*failed)'
    ], text=True)
    check('IOAVVideoInterface terminated' in events and
          events.rfind('IOAVVideoInterface terminated') > events.rfind('mode_set_gated') and
          not any(s in events for s in ('FIFO error', 'timed out', 'failed')),
          'no isolated video teardown, inspect logs')
    r = runpy.run_path(str(LOCAL/'lg-rate.py'))
    r['hwcheck']()
    link = r['Link']()
    check((link.n, link.identity) == (n, identity), 'router changed before retry')
    check(link.live()[14] == r['CAP'][rate] and link.inspect() == r['DIV'][rate],
          'rate changed before retry')
    prev = video_count(link.dst)
    time.sleep(.25)
    check(((video_count(link.dst)-prev) & 0xffffffff) < 50000, 'video resumed')
    log('First stream terminated. Trying bidirectional timing and one HPD cycle.')
    runpy.run_path(str(LOCAL/'lg-bidir.py'))['change'](True, (n, identity))
    link.off()
    check(link.live()[14] == r['CAP'][rate], 'rate changed during HPD cycle')
    link.program(rate)
    link.start(rate, 30)


def trial(hbr3, attached=False, cs3=False, bidir=False):
    if not attached:
        log('PLUG the LG into the FRONT-LEFT port now (within 120 seconds). Leave connected.')
    n,lg,src,dst = ready(10 if attached else 120)
    identity = lg.stat().st_ino
    powers = power_paths()
    auto = hbr3 is None
    if auto:
        advertised = regs(src)[14] & 0x7f00
        check(advertised in (0x2200, 0x2300), 'unsupported remote capability')
        hbr3 = advertised == 0x2300
        log('CM selected', 'HBR3' if hbr3 else 'HBR2')
        write(DRM/'dptx_max_link_rate_raw', 130 if hbr3 else 20)
    caps = 0x2300 if hbr3 else 0x2200
    def guard():
        check(host()==n and lg.stat().st_ino==identity, 'router changed')
        check(all(read(p)=='active' for p in powers), 'power domain inactive')
        data = regs(src)
        check((data.get(9,0)&AEVE)==AEVE,'DP IN AE|VE lost')
        check((data.get(14,0)&0x7f00)==caps,'unexpected DP remote rate or lane count')
        return data
    def mm(base,off,value=None):
        addr = base+off
        cmd = [str(MM),f'{addr:x}']
        if value is not None:
            cmd.append(f'{value:x}')
        guard()
        result = subprocess.check_output(cmd,text=True)
        v = int(result.split()[-1],16)
        if value is not None:
            log(f'{addr:x} <- {value:#x} read {v:#x}')
        return v
    def update(off,clear,setbits):
        mm(PHY,off,(mm(PHY,off)&~clear)|setbits)

    time.sleep(.12)
    log('DP IN remote cap',hex(guard()[14]))
    if attached:
        check(not (guard()[16]&0x80000000), 'DPRX already done')
        check(mm(IN,8)==0, 'DP IN already configured, need a fresh connection')
    check(mm(IN,8,3)==3,'DP IN enable failed')
    b,a = mm(IN,4),mm(IN,0)
    mm(IN,4,b)
    mm(IN,0,a)
    for _ in range(30):
        time.sleep(.1)
        guard()
    check((regs(dst).get(0x39,0)&AEVE)==AEVE, 'DP OUT disabled')
    mm(IN,12,0)
    # Run50 oscillator. Test a /3 REFBUFCLK instead of /2 for HBR2 only.
    mm(PHY,0x7000,0x280001)
    for bit in (4,8,1,2):
        update(12,0,bit)
    update(12,16,0)
    update(12,0,32)
    update(0xa00,0,2)
    update(0x3234,1,0)
    for off,val in [(0x3080,0x1e0e021c),(0x3084,0),(0x3088,0x644a00),
                    (0x3208,0x10001 if hbr3 else 0x20001)]:
        check(mm(PHY,off,val)==val, 'PLL readback mismatch')
    update(0x3218,0,1)
    update(0x3200,0,0x808)
    mm(PHY,0x3000,0x10000001)
    for _ in range(20):
        if mm(PHY,0x3000)&2:
            break
        time.sleep(.005)
    else:
        raise RuntimeError('PLL ack timeout')
    check(mm(PHY,0x7034)&8,'PLL lock bit missing')
    check(mm(PHY,0x3000,0x10010002)==0x10010000, 'PLL release failed')
    for _ in range(4):
        mm(PHY,0x7000,0x28000d)
    mm(PHY,0x7000,0x29000d)
    for _ in range(3):
        mm(POWER,20,0x90)
    check(mm(POWER,24)&1, 'DP power ack missing')
    guard()
    write(XB,'dpin0 0')
    log(read(XB))
    guard()
    if cs3:
        set_output_flag(dst,True)
        guard()
    if bidir and not auto:
        log('Setting LG bidirectional HiFi timing')
        runpy.run_path(str(LOCAL/'lg-bidir.py'))['change'](True,(n,identity))
        guard()
    write(DCP,'2101 170a2101 8011')
    # Previous runs only achieved DPRX_DONE after setHPD(1).
    time.sleep(.3)
    guard()
    since = str(time.time())
    write(DCP,'hpd')
    for _ in range(80):
        common = guard().get(16,0)
        if common&0x80000000:
            break
        time.sleep(.1)
    log('DP_COMMON_CAP',hex(common))
    check((common&0x80007f00)==(0x80000000|caps),'DPRX failed or wrong rate')
    log('DPRX_DONE. Observing for 35 seconds. Check the screen.')
    prev=video_count(dst) if cs3 else None
    sustained=0
    for sample in range(7):
        time.sleep(5)
        log('common',hex(guard()[16]),'out_cs3',hex(regs(dst)[0x3c]))
        if cs3:
            cur=video_count(dst)
            delta=(cur-prev)&0xffffffff
            log('LG video packets in last interval',delta)
            sustained=sustained+1 if delta>1000000 else 0
            prev=cur
            if auto and sample == 1 and delta < 1000000:
                retry_terminated(n, identity, 3 if hbr3 else 2, since)
                prev = video_count(dst)
    if cs3:
        check(sustained>=3, 'video traffic did not persist; inspect journal before HPD retry')
    log('Observation complete. Leaving the route connected.')

def main():
    global LOG
    check(sys.argv[1:] in ([],['hbr3'],['attached'],['start'],['lg'],['auto']), 'usage: lg-probe.py [hbr3|attached|start|lg|auto]')
    auto = sys.argv[1:]==['auto']
    bidir = auto or sys.argv[1:]==['lg']
    start = sys.argv[1:]==['start'] or bidir
    hbr3 = sys.argv[1:]==['hbr3']
    attached = sys.argv[1:]==['attached']
    check(os.uname().release=='7.3.0-tbpcie+' and b'apple,j614c' in
          Path('/proc/device-tree/compatible').read_bytes().split(b'\0'), 'wrong platform')
    check('iomem=relaxed' in read(Path('/proc/cmdline')).split(), 'missing iomem=relaxed')
    check(hashlib.sha256(MM.read_bytes()).hexdigest() ==
          'c89fe581594901798714ecb7c8de94d21bef0c6f32224a2abaaf6fc5a9ac5784','unexpected helper')
    check(os.geteuid()==0, 'run in a local terminal with sudo')
    if attached:
        check(host() is not None, 'no front-left host')
        check(read(XB)=='dpphy -1 dpin0 -1 dpin1 -1 held 0x0', 'route already selected')
        check(read(CM/'apple_dp_quirks')=='24576' and read(DRM/'dptx_bypass_phy')=='Y',
              'attached mode needs the existing test settings')
        last = subprocess.check_output(['/usr/bin/journalctl','-kb','-o','cat','--no-pager',
                '-n','1','-g',r'389f00000.nhi: 0:5.*\(DP\): (de)?activating|3a2e00000.dcp: dptx_tunnel_test:'],
                text=True)
        check(last.strip().endswith('389f00000.nhi: 0:5 <-> 1:13 (DP): activating'),
              'no fresh LG activation or DCP already used')
    else:
        check(not Path('/sys/class/typec/port1-partner').exists() and host() is None,
              'unplug front-left cable and wait for controller shutdown first')
    for path,val in [(DRM/'max_refresh','30'),(DRM/'av_video_open','Y'),(DRM/'enable_dpavctrl','Y'),
                     (DRM/'enable_hdcp','Y'),(DRM/'hdmi_audio','N'),(CM/'bw_alloc_mode','N'),
                     (CM/'dprx_timeout','-1')]:
        check(read(path)==val, f'check {path}')
    check(Path('/dev/mem').is_char_device() and DEBUG.is_dir() and DCP.exists() and XB.exists(),
          'missing debug interfaces')
    if auto:
        check(read(CM/'apple_hbr3_budget')=='Y' and read(DRM/'hdr10_test')=='Y',
              'need combined test build')
    if hbr3:
        check((CM/'dp_no_reduce').exists(), 'HBR3 needs dp18')
    os.umask(0o022)
    LOG = (LOCAL/time.strftime('lg-%Y%m%d-%H%M%S.log')).open('x')
    log('Test', 'CM rate' if auto else 'HBR3 run50' if hbr3 else 'HBR2 divider 3',os.uname().version)
    params = {CM/'apple_dp_quirks':24576, DRM/'dptx_bypass_phy':1, DRM/'compact_trace':1,
              DRM/'dptx_hpd_support':1, DRM/'dptx_max_link_rate_raw':130 if hbr3 else 20}
    if (CM/'dp_no_reduce').exists():
        params[CM/'dp_no_reduce']=int(hbr3)
    # A later link callback must not switch a live tunnel back to Type-C DP.
    # Keep this test setting only while a lab route is held on the new path.
    def restore(path,old):
        if auto and path==CM/'apple_dp_quirks' and int(read(XB).split()[-1],16)&2:
            log('Keeping counter quirks for lg-rate and lg-expose. Previous value',old)
            return
        if bidir and path==DRM/'dptx_bypass_phy' and int(read(XB).split()[-1],16)&2:
            log('Leaving dptx_bypass_phy=Y for this route. Previous value',old)
            return
        write(path,old)
    with contextlib.ExitStack() as settings:
        for path,val in params.items():
            settings.callback(restore,path,read(path))
            write(path,val)
        if int(read(XB).split()[-1],16)&2:
            check(not attached and host() is None, 'unexpected live route')
            log('With cable disconnected, clearing previous test HPD and route')
            write(DCP,'nohpd')
            time.sleep(1)
            write(XB,'dpin0 off')
        trial(None if auto else hbr3,attached,start,bidir)

if __name__=='__main__':
    signal.signal(signal.SIGTERM,signal.default_int_handler)
    try:
        with Path(__file__).open('rb') as probe:
            fcntl.flock(probe,fcntl.LOCK_EX|fcntl.LOCK_NB)
            main()
    except (OSError,RuntimeError,ValueError,subprocess.CalledProcessError,KeyboardInterrupt) as e:
        log('STOP',repr(e))
        sys.exit(1)
