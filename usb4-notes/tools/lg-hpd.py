#!/usr/bin/python3 -I
"""Retry one failed HBR2 video connection. Keep USB4 and the programmed PLL up."""
import contextlib
import fcntl
import hashlib
import runpy
import subprocess
import sys
import time
from pathlib import Path

probe = Path(__file__).resolve().with_name('lg-probe.py')
lib = runpy.run_path(str(probe))
read,write,regs,check = [lib[key] for key in ('read','write','regs','check')]
DCP, XB, DRM = [lib[key] for key in ('DCP','XB','DRM')]

def retry(irq,recover=False,cs3=None,nfc=None,rate=20):
    n,lg,src,dst = lib['ready'](1)
    identity = lg.stat().st_ino
    def live():
        check(lib['host']()==n and lg.stat().st_ino==identity,'LG changed')
        check(read(XB)=='dpphy -1 dpin0 0 dpin1 -1 held 0x2','wrong route')
        check(read(DRM/'dptx_bypass_phy')=='Y' and read(DRM/'max_refresh')=='30','PHY not bypassed or missing mode limit')
        data = regs(src)
        check(data[9]&0xc0000000==0xc0000000 and data[14]&0x7f00==0x2200 and
              regs(dst)[0x39]&0xc0000000==0xc0000000,'tunnel inactive or wrong rate')
    live()
    check(regs(src)[16]&0x7f00==0x2200, 'existing HBR2 tunnel required')
    check(bool(regs(src)[16]&0x80000000)!=recover, 'unexpected DPRX state')
    def dpin(off,ack=0):
        check(off in (0,4,8) and (not ack or (off,ack) in [(4,2),(4,1),(0,7),(0,5)]), 'invalid dpin register')
        cmd=[str(lib['MM']),hex(lib['IN']+off)]
        if ack:
            cmd.append(str(ack))
        check(all(read(p)=='active' for p in lib['power_paths']()),'domain off')
        live()
        return int(subprocess.check_output(cmd,text=True).split()[-1],16)
    if irq:
        check(hashlib.sha256(lib['MM'].read_bytes()).hexdigest() ==
              'c89fe581594901798714ecb7c8de94d21bef0c6f32224a2abaaf6fc5a9ac5784','helper changed')
    with contextlib.ExitStack() as scope:
        for k,v in [('compact_trace',1),('dptx_hpd_support',1),('dptx_max_link_rate_raw',rate)]:
            path=DRM/k
            scope.callback(write,path,read(path))
            write(path,v)
        conn = next(Path('/sys/class/drm').glob('card*-HDMI-A-1'))
        if recover or read(conn/'status') != 'disconnected':
            write(DCP,'nohpd')
            print(time.strftime('%T'),'HPD off',flush=True)
            time.sleep(1)
        for _ in range(100):
            if read(conn/'status')=='disconnected' and read(conn/'enabled')=='disabled':
                break
            time.sleep(.1)
        live()
        print('DRM',read(conn/'status'),read(conn/'enabled'),flush=True)
        check(read(conn/'status')=='disconnected' and read(conn/'enabled')=='disabled',
              'OS still has an active HDMI connector')
        if cs3 is not None:
            live()
            lib['set_output_flag'](dst,cs3)
        if nfc is not None:
            live()
            old=regs(src)[4]
            check(old in (0x0b300000,0x0b300005) and nfc in (0,5), 'unexpected IN buffer allocation')
            val=(old&~0x3ff)|nfc
            write(src,f'0x4 {val:#x}')
            check(regs(src)[4]==val,'NFC buffer readback failed')
            print('DP IN NFC',hex(old),'->',hex(val),flush=True)
        if recover:
            check(irq and dpin(8)==3 and dpin(4) in (1,3), 'expected enabled DP IN with fresh hotplug')
            a=dpin(0)
            check(a in (5,7),'expected fresh DP IN event')
            print('DP IN event ack',hex(dpin(4,1)),hex(dpin(0,a)),flush=True)
        if irq and dpin(4)&2:
            print('Clearing stale interrupt with HPD off',hex(dpin(4,2)),flush=True)
        write(DCP,'hpd')
        print(time.strftime('%T'),'HPD on',flush=True)
        start=time.monotonic()
        prev=None
        count=0
        while time.monotonic()-start<12:
            time.sleep(.04 if irq else .12)
            live()
            now=time.monotonic()-start
            event=(read(conn/'status'),read(conn/'enabled'),hex(regs(src)[16]),hex(regs(dst)[0x3c]))
            if prev!=event:
                print(f'{now:.3f}',*event,flush=True)
                prev=event
            if irq and count<4 and dpin(4)&2:
                print(f'{now:.3f} IRQ status',hex(dpin(0)), 'ack',hex(dpin(4,2)),flush=True)
                time.sleep(.03)
                if dpin(4)&2:
                    dpin(4,2)
                live()
                write(DCP,'hpdirq')
                count+=1

if __name__=='__main__':
    with probe.open('rb') as f:
        fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
        check(sys.argv[1:] in ([],['irq'],['recover'],['cs3'],['undo-cs3'],['nfc'],['undo-nfc'],['native']),
              'usage: lg-hpd.py [irq|recover|cs3|undo-cs3|nfc|undo-nfc|native]')
        mode=sys.argv[1] if len(sys.argv)>1 else ''
        retry(mode in ('irq','recover'),mode=='recover',{'cs3':True,'undo-cs3':False}.get(mode),
              {'nfc':5,'undo-nfc':0}.get(mode),130 if mode=='native' else 20)
