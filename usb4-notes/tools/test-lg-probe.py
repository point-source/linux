"""Offline checks. No live device access."""
from pathlib import Path
import unittest
import runpy
import tempfile
from unittest.mock import Mock, patch
p=runpy.run_path(str(Path(__file__).with_name('lg-probe.py')))['trial']
g=p.__globals__
class Trial(unittest.TestCase):
    def simulate(self, hbr3=False, fail=None, attached=False, start=False, bidir=False, auto=False):
        cap=0x2300 if hbr3 else 0x2200
        self.writes={}
        self.events=[]
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            src,dst=root/'in',root/'out'
            def fake_mm(cmd,text):
                a=int(cmd[1],16)
                if len(cmd)>2:
                    self.writes[a]=int(cmd[2],16)
                val=self.writes.get(a,0)
                if a==0x389e50008 and fail=='used':
                    val=3
                if a==0x38b003000 and fail!='ack':
                    val ^= 2
                if a==0x38b007034:
                    val=0x18
                if a==0x38b200018:
                    val=1
                return f'address = {val:#x}'
            def fake_reg(path):
                if path==dst:
                    flag=0x100 if '0x3c 0x105' in self.events else 0
                    return {0x39:0xc009044f,0x3c:0x30400005|flag}
                return {9:0 if fail=='lost' and self.writes else 0xc0090400,
                    14:0 if fail=='caps' else cap,16:cap|(1<<31 if 'hpd' in self.events or fail=='done' else 0)}
            counts=iter([0]*9 if fail=='stall' else [i*25000000 for i in range(8)])
            def change(bi,expected):
                self.assertEqual(expected,('0',root.stat().st_ino))
                self.assertTrue(bi)
                self.events.append('bidir')
                if fail=='timing':
                    raise RuntimeError('timing error')
            with patch.dict(g,dict(host=lambda:'0',read=lambda _: 'off' if fail=='power' else 'active',
                 video_count=lambda _:next(counts),
                 write=lambda path,s:self.events.append(s),regs=fake_reg,log=lambda *a:None,
                 ready=lambda t:('0',root,src,dst))), patch('time.sleep'),patch('subprocess.check_output',fake_mm), \
                 patch('runpy.run_path',return_value={'change':change}):
                p(None if auto else hbr3,attached,start,bidir)
    def test_lg(self):
        self.simulate(start=True,bidir=True)
        self.assertEqual(self.events,['dpin0 0','0x3c 0x105','bidir','2101 170a2101 8011','hpd'])
        with self.assertRaisesRegex(RuntimeError,'timing error'):
            self.simulate(start=True,bidir=True,fail='timing')
        self.assertNotIn('hpd',self.events)
    def test_start(self):
        self.simulate(start=True)
        self.assertEqual(self.events,['dpin0 0','0x3c 0x105','2101 170a2101 8011','hpd'])
        with self.assertRaisesRegex(RuntimeError,'did not persist'):
            self.simulate(start=True,fail='stall')
    def test_events_preserved(self):
        for before,expected in [(0x3a690005,'0x3c 0x290105'),(0x3a290105,None)]:
            events=[]
            with patch.dict(g,dict(regs=lambda _:{0x3c:before|(256 if events else 0)},
                                  write=lambda _,s:events.append(s),log=lambda *a:None)):
                g['set_output_flag'](None,True)
            self.assertEqual(events,[] if expected is None else [expected])
    def test_attached(self):
        self.simulate(attached=True)
        self.assertEqual(self.writes[0x38b003208],0x20001)
        for fail in ('used','done','power','caps'):
            with self.assertRaises(RuntimeError):
                self.simulate(fail=fail,attached=True)
            self.assertFalse(self.writes)
            self.assertFalse(self.events)
    def test_auto(self):
        for hbr3,word,rate in [(True,0x10001,130),(False,0x20001,20)]:
            self.simulate(hbr3,start=True,bidir=True,auto=True)
            self.assertEqual(self.writes[0x38b003208],word)
            self.assertEqual(self.events,[rate,'dpin0 0','0x3c 0x105','2101 170a2101 8011','hpd'])
    def test_auto_retry(self):
        with patch.dict(g, retry_terminated=lambda n,i,r,t: self.events.append(('retry',r))):
            with self.assertRaisesRegex(RuntimeError,'did not persist'):
                self.simulate(True,start=True,bidir=True,auto=True,fail='stall')
            self.assertEqual(self.events[-2:],['hpd',('retry',3)])
            self.assertEqual(self.events.count(('retry',3)),1)

    def test_retry_requires_teardown(self):
        for lines in ['mode_set_gated', 'IOAVVideoInterface terminated\nmode_set_gated',
                      'FIFO error interrupt\nIOAVVideoInterface terminated']:
            with patch('subprocess.check_output',return_value=lines), self.assertRaisesRegex(
                    RuntimeError,'no isolated video teardown'):
                g['retry_terminated']('0',1,3,'0')

    def test_recovery_sequence(self):
        link = Mock(n='0', identity=5, dst='sink')
        link.live.return_value = {14: 0x0d40a334}
        link.inspect.return_value = 0x10001
        rate = dict(hwcheck=Mock(), Link=lambda:link, CAP={3:0x0d40a334}, DIV={3:0x10001})
        bi = Mock()
        def load(path):
            return rate if path.endswith('lg-rate.py') else dict(change=bi)
        with patch('runpy.run_path', load), patch('time.sleep'), patch.dict(
                g, video_count=Mock(side_effect=[0, 3000000, 0, 24900]), log=Mock()), patch(
                'subprocess.check_output',return_value='mode_set_gated\nIOAVVideoInterface terminated'):
            with self.assertRaisesRegex(RuntimeError, 'video resumed'):
                g['retry_terminated']('0',5,3,'0')
            bi.assert_not_called()
            link.off.assert_not_called()
            g['retry_terminated']('0',5,3,'0')
            bi.assert_called_once_with(True, ('0',5))
            link.off.assert_called_once_with()
            link.program.assert_called_once_with(3)
            link.start.assert_called_once_with(3,30)

    def test_normal(self):
        for hbr3,word in [(True,0x10001),(False,0x20001)]:
            self.simulate(hbr3)
            self.assertEqual(self.writes[0x38b003208],word)
            self.assertEqual(self.events,['dpin0 0','2101 170a2101 8011','hpd'])
    def test_abort(self):
        for reason,msg in [('power','inactive'),('caps','remote rate'),('lost','AE.VE lost'),('ack','ack timeout')]:
            with self.assertRaisesRegex(RuntimeError,msg):
                self.simulate(fail=reason)
            self.assertFalse(self.events)
            if reason in ['power','caps']:
                self.assertFalse(self.writes)
            if reason=='lost':
                self.assertEqual(len(self.writes),1)
class Timing(unittest.TestCase):
    def simulate(self,fail=False):
        change=runpy.run_path(str(Path(__file__).with_name('lg-bidir.py')))['change']
        env=change.__globals__
        with tempfile.TemporaryDirectory() as d:
            lg=Path(d)
            src=lg/'0-0/port5/regs'
            dst=lg/'0-1/port13/regs'
            down=lg/'0-0/port1/regs'
            up=lg/'0-1/port1/regs'
            root=lg/'0-0/regs'
            sink=lg/'0-1/regs'
            r={src:{9:0xc0090400},dst:{0x39:0xc009044f},
               down:{9:0x313,12:1<<29,15:0},up:{10:0x390,13:1<<29,16:0x10000c},
               root:{27:0x43200335,30:0x100002},sink:{27:0x43200336,30:0x7}}
            old={p:v.copy() for p,v in r.items()}
            def write(path,s):
                off,val=[int(x,16) for x in s.split()]
                if fail and path==sink and val==0x100007:
                    raise RuntimeError('lost write')
                r[path][off]=val
            with patch.dict(env['lib'],dict(ready=lambda t:('0',lg,src,dst),host=lambda:'0')), \
                 patch.dict(env,dict(regs=lambda p:r[p],write=write)),patch('builtins.print'):
                with self.assertRaisesRegex(RuntimeError,'unexpected LG'):
                    change(True,('0',-1))
                self.assertEqual(r,old)
                if fail:
                    with self.assertRaisesRegex(RuntimeError,'lost write'):
                        change(True)
                else:
                    change(True)
                    change(True)
                    self.assertEqual([r[root][30],r[sink][30],r[down][12],r[up][13]],[2,0x100007,0,0])
                    self.assertEqual((r[down][15],r[up][16]),(0,0x10000c))
                    change(False)
                self.assertEqual(r,old)
    def test_bidir(self):
        self.simulate()
    def test_rollback(self):
        self.simulate(True)

if __name__=='__main__':
    unittest.main()
