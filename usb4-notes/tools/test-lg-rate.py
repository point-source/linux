"""Offline checks of rate selection and rollback."""
import runpy, unittest
from pathlib import Path
from unittest.mock import patch
main=runpy.run_path(str(Path(__file__).with_name('lg-rate.py')))['main']
env=main.__globals__
class Rate(unittest.TestCase):
    def simulate(self,fail=None):
        self.events=[]
        events=self.events
        class Link:
            def inspect(self): return 0x20001
            def off(self): events.append('off')
            def program(self,r):
                events.append(('program',r))
                if r==3 and fail=='cap': raise RuntimeError('cap')
            def start(self,r,h):
                events.append(('start',r,h))
                if r==3 and fail=='rate': raise RuntimeError('rate')
        with patch.dict(env,hwcheck=lambda:None,Link=Link,log=lambda *a:None,
                read=lambda p:1,write=lambda p,v:None),patch.dict(env['g'],ready=lambda t:True):
            main('hbr3')
    def test_clean(self):
        self.simulate()
        self.assertEqual(self.events,['off',('program',3),('start',3,30)])
    def test_wrong_rate(self):
        for fail in ('cap','rate'):
            with self.assertRaisesRegex(RuntimeError,fail):
                self.simulate(fail)
            self.assertEqual(self.events[-3:],['off',('program',2),('start',2,30)])
    def test_guards(self):
        link=env['Link'].__new__(env['Link'])
        with self.assertRaisesRegex(RuntimeError,'address'):
            link.mm(0x1000)
        with patch.dict(env,state=lambda:('connected','enabled')):
            with self.assertRaisesRegex(RuntimeError,'invalid write'):
                link.mm(0x38b003208,0x10001)
        with patch.dict(env,state=lambda:('disconnected','disabled')):
            link.live=lambda:{14:env['CAP'][2]}
            with self.assertRaisesRegex(RuntimeError,'rate changed'):
                link.mm(0x38b003208,0x10001,env['CAP'][3])
if __name__=='__main__':unittest.main()
