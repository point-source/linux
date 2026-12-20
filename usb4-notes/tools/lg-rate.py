"""Lab-only rate test on the already routed front-left j614c LG tunnel.
Do not unplug or suspend. Run the HBR2 path for rollback.
"""
import contextlib
import fcntl
import hashlib
import os
from pathlib import Path
import re
import runpy
import subprocess
import sys
import time

probe = Path(__file__).resolve().with_name('lg-probe.py')
g = runpy.run_path(str(probe))
read,write,regs,check,log = [g[k] for k in ('read','write','regs','check','log')]
DCP, XB, DRM = [g[k] for k in ('DCP','XB','DRM')]
conn = Path('/sys/class/drm/card2-HDMI-A-1')
DIV = {2:0x20001,3:0x10001}
CAP = {2:0x0d40a234,3:0x0d40a334}

def state():
    return read(conn/'status'),read(conn/'enabled')

def hwcheck():
    check(os.geteuid()==0 and os.uname().release=='7.3.0-tbpcie+' and
          b'apple,j614c' in Path('/proc/device-tree/compatible').read_bytes().split(b'\0'),'wrong platform')
    check(hashlib.sha256(g['MM'].read_bytes()).hexdigest() ==
          'c89fe581594901798714ecb7c8de94d21bef0c6f32224a2abaaf6fc5a9ac5784','helper changed')
    check(read(DRM/'max_refresh') in ('30','72') and read(g['CM']/'apple_dp_quirks')=='24576',
          'unknown display limits or tunnel')
    check(read(g['CM']/'bw_alloc_mode')=='N','allocation mode on')

class Link:
    def __init__(self):
        self.n,self.lg,self.src,self.dst=g['ready'](2)
        self.identity=self.lg.stat().st_ino
        self.powers=g['power_paths']()
        self.live()
    def live(self):
        check(g['host']()==self.n and self.lg.stat().st_ino==self.identity,'different LG')
        check(read(XB)=='dpphy -1 dpin0 0 dpin1 -1 held 0x2' and read(DRM/'dptx_bypass_phy')=='Y','route changed')
        o=regs(self.dst)
        check(o[0x39]==0xc009044f and o[0x3d]&0x7f00==0x2300,'DP OUT inactive or different')
        check(all(read(p)=='active' for p in self.powers),'domain off')
        i=regs(self.src)
        check(i[9]==0xc0090400 and i[13]&0x7f00==0x2300 and i[14] in CAP.values(),'DP IN inactive or different')
        return i
    def mm(self,addr,value=None,cap=None):
        allowed={g['PHY']+0x3208:tuple(DIV.values()),g['IN']+4:(1,2),g['IN']:(5,7)}
        check(addr in allowed or addr in [g['IN']+8,g['PHY']+0x7034,g['PHY']+0x3000],'bad address')
        cmd=[str(g['MM']),hex(addr)]
        if value is not None:
            check(value in allowed[addr] and state()==('disconnected','disabled'),'invalid write')
            cmd.append(hex(value))
        i=self.live()
        if cap is not None:
            check(i[14]==cap,'rate changed')
        return int(subprocess.check_output(cmd,text=True).split()[-1],16)
    def inspect(self):
        i=self.live()
        check(self.mm(g['IN']+8)==3,'DP IN setup missing')
        check(self.mm(g['PHY']+0x3000)==0x10010000 and self.mm(g['PHY']+0x7034)&8,'PLL not ready')
        div=self.mm(g['PHY']+0x3208)
        check(div in DIV.values(),'unknown divider')
        log('DRM',*state(),'remote',hex(i[14]),'common',hex(i[16]),'divider',hex(div))
        return div
    def off(self):
        self.live()
        write(DCP,'nohpd')
        log('HPD off')
        time.sleep(.5)
        for _ in range(100):
            if state()==('disconnected','disabled'):
                break
            time.sleep(.1)
        check(state()==('disconnected','disabled'),'DRM busy')
        a=g['video_count'](self.dst)
        time.sleep(.15)
        # ~480 packets/s remain at link rate zero, versus >5 million/s with scanout.
        delta=(g['video_count'](self.dst)-a)&0xffffffff
        log('idle packet delta',delta)
        check(delta<250,'video still active')
        last=subprocess.check_output(['/usr/bin/journalctl','-kb','-o','cat','--no-pager',
            '-g','3a2e00000.dcp:.*call ep=2c intf=1 group=0 command=9 ','-n','1'],text=True)
        check(re.search(' in=[0-9a-f]{32}00000000',last),'DCP link rate not zero')
        self.inspect()
    def program(self,rate):
        check(state()==('disconnected','disabled'),'link busy')
        i=self.live()
        if i[14]!=CAP[rate]:
            # Change just DP_COMMON_CAP_RATE_MASK in DP_REMOTE_CAP.
            write(self.src,f'0xe {CAP[rate]:#x}')
            time.sleep(.1)
            i=self.live()
            log('new remote',hex(i[14]),'common',hex(i[16]))
            check(i[14]==CAP[rate],'remote cap did not stick')
        if self.inspect()!=DIV[rate]:
            v=self.mm(g['PHY']+0x3208,DIV[rate],CAP[rate])
            check(v==DIV[rate],'divider write failed')
            time.sleep(.04)
            check(self.inspect()==DIV[rate],'divider did not stick')
        b=self.mm(g['IN']+4)
        if b&1:
            a=self.mm(g['IN'])
            check(b in (1,3) and a in (5,7),'unexpected DP IN event')
            self.mm(g['IN']+4,1)
            self.mm(g['IN'],a)
            log('acked DP IN',hex(b),hex(a))
        if self.mm(g['IN']+4)&2:
            self.mm(g['IN']+4,2)
        check(self.live()[14]==CAP[rate],'cap lost')
    def start(self,rate,hz):
        check(hz==30,'start with low refresh')
        write(DRM/'max_refresh',hz)
        write(DRM/'dptx_max_link_rate_raw',130 if rate==3 else 20)
        check(self.live()[14]==CAP[rate] and self.inspect()==DIV[rate],'cap or PLL changed')
        log('HPD on',rate,hz)
        since=str(time.time())
        write(DCP,'hpd')
        last=None
        prev=g['video_count'](self.dst)
        good=0
        for _ in range(12):
            time.sleep(.5)
            i=self.live()
            v=g['video_count'](self.dst)
            delta=(v-prev)&0xffffffff
            prev=v
            event=state()+(hex(i[16]),)
            if last!=event or delta:
                log(*event,'packets',delta)
                last=event
            check(i[14]==CAP[rate],'CM reset remote cap')
            j=subprocess.run(['/usr/bin/journalctl','-kb','--since','@'+since,'-o','cat',
                '--no-pager','-g','3a2e00000.dcp:.*(command=9 |FIFO error interrupt|IOAVVideoInterface terminated|prepareLink.* failed)'],
                text=True,capture_output=True)
            check(j.returncode in (0,1) and not j.stderr,'journal unavailable')
            j=j.stdout
            rates=[int.from_bytes(bytes.fromhex(v),'little') for v in
                   re.findall('call ep=2c intf=1 group=0 command=9 .* in=[0-9a-f]{32}([0-9a-f]{8})',j)]
            check('FIFO error' not in j and 'terminated' not in j and ' failed' not in j,'display error')
            check(all(v in (0,rate*10) for v in rates),f'unexpected rates {rates}')
            good=good+1 if delta>100000 and event[1]=='enabled' else 0
        log('command 9',rates)
        check(good>=3 and rates and rates[-1]==rate*10 and i[16]&0x80007f00==0x80002000|(rate<<8),
              'no sustained stream or wrong rate')

def main(action):
    hwcheck()
    link=Link()
    link.inspect()
    if action=='status':
        return
    rate,hz={'hbr3':(3,30),'hbr2':(2,30)}[action]
    with contextlib.ExitStack() as scope:
        for k in ('compact_trace','dptx_hpd_support','dptx_max_link_rate_raw'):
            scope.callback(write,DRM/k,read(DRM/k))
        write(DRM/'compact_trace',1)
        write(DRM/'dptx_hpd_support',1)
        link.off()
        try:
            link.program(rate)
            link.start(rate,hz)
        except BaseException:
            if rate==3:
                log('Returning to HBR2')
                write(DRM/'max_refresh',30)
                g['ready'](6)
                link.off()
                link.program(2)
                link.start(2,30)
            raise

if __name__=='__main__':
    with probe.open('rb') as f:
        fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
        check(sys.argv[1:] in (['status'],['hbr2'],['hbr3']),'use status, hbr2 or hbr3')
        main(*sys.argv[1:])
