#!/usr/bin/python3 -I
"""Read-only check of LG video traffic. Does not access raw MMIO."""
import runpy
import time
from pathlib import Path

lib=runpy.run_path(str(Path(__file__).with_name('lg-probe.py')))
n,lg,src,dst=lib['ready'](1)
ino=lg.stat().st_ino
counter=dst.parent.parent/'port1/counters'
def sample():
    if lg.stat().st_ino!=ino or lib['host']()!=n:
        raise SystemExit('LG disconnected')
    data=lib['regs'](src)
    if data[9]&0xc0000000!=0xc0000000:
        raise SystemExit('DP IN no longer active')
    hits={int(a,16):int(d,16) for a,b,c,d in
          (row.split() for row in counter.read_text().splitlines() if row.startswith('0x'))}
    return time.monotonic(),hits[6],hits[3],data[16],lib['regs'](dst)[0x3c]
t,v,a,_,_=sample()
for i in range(120):
    time.sleep(1)
    now,video,aux,common,out=sample()
    print(time.strftime('%T'), round(((video-v)&0xffffffff)/(now-t)), 'video/s',
          (aux-a)&0xffffffff,'AUX',hex(common),hex(out),flush=True)
    t,v,a=now,video,aux
