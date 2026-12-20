"""Test Linux HiFi-BI timing on the front-left LG link, preserving DTS and other fields.
Use only as a temporary lab test. CM software still believes this link is HiFi-UNI.
"""
import fcntl, runpy, sys, time
from pathlib import Path
probe=Path(__file__).resolve().with_name('lg-probe.py')
lib=runpy.run_path(str(probe))
check,regs,write=[lib[k] for k in ('check','regs','write')]
def change(bi,expected=None):
    n,lg,src,dst=lib['ready'](1)
    identity=lg.stat().st_ino
    check(expected is None or (n,identity)==expected, 'unexpected LG instance')
    root=src.parent.parent
    remote=dst.parent.parent
    down=root/'port1/regs'
    up=remote/'port1/regs'
    # TMU_ADP_CS_6.DTS, TMU_ADP_CS_3.UDM, TMU_RTR_CS_3.TS_PACKET_INTERVAL
    dts=[(down,15,2),(up,16,2)]
    config=[(root/'regs',30,0xffff0000),(up,13,1<<29),(down,12,1<<29),(remote/'regs',30,0xffff0000)]
    def guard():
        check(lib['host']()==n and lg.stat().st_ino==identity, 'LG changed')
    def setval(entry,value):
        guard()
        path,addr,mask=entry
        old=regs(path)[addr]
        new=(old&~mask)|(value&mask)
        guard()
        write(path,f'{addr:#x} {new:#x}')
        print(time.strftime('%T'),path,hex(addr),hex(old),'->',hex(new),flush=True)
        check((regs(path)[addr]&mask)==(new&mask),'readback mismatch')
    guard()
    check(regs(src)[9]&0xc0000000==0xc0000000 and regs(dst)[0x39]&0xc0000000==0xc0000000,'DP tunnel off')
    for path,off in [(root/'regs',27),(remote/'regs',27),(down,9),(up,10)]:
        check(regs(path)[off]&0xff00==0x300,'TMU missing')
    check(all(regs(p)[a]&m==0 for p,a,m in dts),'DTS already disabled')
    uni_vals=[16<<16,1<<29,1<<29,0]
    bi_vals=[0,0,0,16<<16]
    before,after=(uni_vals,bi_vals) if bi else (bi_vals,uni_vals)
    current=[regs(p)[a]&m for p,a,m in config]
    if current==after:
        print('Requested timing mode already configured',flush=True)
        return
    check(current==before,'unexpected initial timing mode')
    try:
        for e in dts:
            setval(e,2)
        for i in (range(4) if bi else reversed(range(4))):
            setval(config[i],after[i])
    except BaseException:
        for e,v in zip(config,before):
            setval(e,v)
        raise
    finally:
        try:
            setval(dts[0],0)
        finally:
            setval(dts[1],0)
if __name__=='__main__':
    check(sys.argv[1:] in (['bi'],['restore']),'usage: lg-bidir.py bi|restore')
    with probe.open('rb') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        change(sys.argv[1]=='bi')
