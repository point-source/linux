"""Offline checks. File I/O is confined to a temporary directory."""
import runpy
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch
from types import SimpleNamespace

here = Path(__file__).resolve().parent


class TestLink(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = Path(self.tmp.name)
        self.g = g = runpy.run_path(str(here / 'lg-link.py'))['watch'].__globals__
        self.order = []
        self.common = 0
        self.cnt = 0
        self.rate = 3
        self.connected = False
        self.token = '4-1.20.30'
        for key in ('base', 'conn', 'card', 'drm', 'nhi', 'debug', 'run'):
            g[key] = root / key
            g[key].mkdir()
        for key in ('owner', 'ready', 'saved', 'dcp', 'xb'):
            g[key] = root / key

        def registers(path):
            if 'port5' in str(path):
                return {9: 0xc0090400, 14: 0xd40a034 | self.rate << 8, 16: self.common}
            return {0x39: 0xc009044f}

        def write(p, value):
            assert p.is_relative_to(root)
            self.order.append(value)
            if p == g['xb']:
                value = g['route'] if value == 'dpin0 0' else g['free']
            if value == 'hpd':
                # debugfs consumes a reset command, it never reads back as data.
                override = g['base'] / 'edid_override'
                if override.read_bytes() == b'reset':
                    override.write_bytes(b'')
                    (g['conn'] / 'edid').write_bytes(b'')
                self.connected = True
                self.common = 0xab402034 | self.rate << 8
            if value == 'nohpd':
                self.connected = False
            if value == 'detect':
                (g['conn'] / 'edid').write_bytes((g['base'] / 'edid_override').read_bytes())
            p.write_text(str(value))

        def count():
            self.cnt = (self.cnt + (1500000 if self.connected else 12)) & 0xffffffff
            return self.cnt

        g.update(identify=lambda: self.token, description=lambda: b'LG', registers=registers,
                 write=write, state=lambda: g['active' if self.connected else 'idle'],
                 time=SimpleNamespace(clock_gettime_ns=lambda k: 10000000000, CLOCK_BOOTTIME=7,
                                      sleep=lambda n: None, monotonic_ns=lambda: 10, time=lambda: 10))
        g['xb'].write_text(g['free'])
        (g['base'] / 'edid_override').write_bytes(b'')
        (g['conn'] / 'edid').write_bytes(b'')
        for name, value in dict(max_refresh='30', dptx_bypass_phy='N', compact_trace='N',
                                dptx_hpd_support='-1', dptx_max_link_rate_raw='0').items():
            (g['drm'] / name).write_text(value)
        self.link = g['Link'](self.token)
        self.link.count = count

    def test_hotplug_and_release(self):
        self.link.connect()
        self.link.expose()
        g = self.g
        self.assertTrue(g['ready'].exists())
        self.assertLess(self.order.index('arm'), self.order.index('clock'))
        self.assertLess(self.order.index('clock'), self.order.index('hpd'))
        self.assertLess(self.order.index('hpd'), self.order.index(72))
        self.assertEqual((g['drm'] / 'dptx_hpd_support').read_text(), '-1')
        self.token = None
        g['cleanup']()
        self.assertFalse(g['ready'].exists())
        self.assertEqual(g['xb'].read_text(), g['free'])
        self.assertEqual((g['base'] / 'edid_override').read_bytes(), b'reset')
        self.assertEqual((g['drm'] / 'dptx_bypass_phy').read_text(), 'N')

    def test_preserved_resume(self):
        self.link.connect()
        self.link.expose()
        self.order.clear()
        self.g['resume'](self.link)
        self.assertEqual(self.order, [self.token + ' 10'])

    def test_removal_between_steps(self):
        self.g['time'].sleep = lambda n: setattr(self, 'token', None) if n == 3 else None
        with self.assertRaises(RuntimeError):
            self.link.connect()
        self.assertNotIn('clock', self.order)
        self.assertNotIn('hpd', self.order)
        self.assertEqual((self.g['drm'] / 'dptx_max_link_rate_raw').read_text(), '0')

    def test_foreign_edid(self):
        p = self.g['base'] / 'edid_override'
        p.write_bytes(b'foreign')
        with self.assertRaises(RuntimeError):
            self.link.connect()
        self.assertFalse(self.order)
        self.g['saved'].write_bytes(b'LG')
        self.g['reset_override']()
        self.assertEqual(p.read_bytes(), b'foreign')

    def test_hbr2(self):
        self.rate = 2
        self.link.connect()
        self.link.expose()
        self.assertNotIn(72, self.order)
        self.assertFalse(self.g['ready'].exists())

    def test_busy_display(self):
        self.connected = True
        with self.assertRaises(RuntimeError):
            self.link.connect()
        self.assertFalse(self.order)

    def test_rate_changed(self):
        self.link.connect()
        self.rate = 2
        with self.assertRaises(RuntimeError):
            self.link.expose()
        self.assertNotIn(72, self.order)

    def test_stalled_video(self):
        self.link.connect()
        self.link.count = lambda: 1
        with self.assertRaises(RuntimeError):
            self.link.expose()
        self.assertNotIn(72, self.order)

    def test_recover_once(self):
        real = self.link.count
        self.link.count = lambda: real() if 'rearm' in self.order else 1
        logs = ['IOAVVideoInterface terminated', ' in=' + '0' * 40]
        with patch('subprocess.check_output', side_effect=logs):
            self.link.connect()
        self.assertEqual(self.order.count('hpd'), 2)
        self.assertEqual(self.order.count('clock'), 1)

    def test_reject_fifo_fault(self):
        self.link.count = lambda: 0
        with patch('subprocess.check_output', return_value='FIFO error IOAVVideoInterface terminated'):
            with self.assertRaises(RuntimeError):
                self.link.connect()
        self.assertEqual(self.order.count('hpd'), 1)

    def test_requested_cycle(self):
        self.link.connect()
        self.link.expose()
        token = self.g['read'](self.g['ready'])
        self.order.clear()
        with patch('subprocess.check_output', return_value=' in=' + '0' * 40) as journal:
            self.g['cycle'](self.link, token + ' 9999999999')
        self.assertIn('--since', journal.call_args.args[0])
        self.assertEqual([v for v in self.order if v in ('nohpd', 'hpd', 'clock', 'arm', 'rearm')],
                         ['nohpd', 'rearm', 'hpd'])
        self.assertEqual(self.g['read'](self.g['owner']), self.token)
        self.assertTrue(self.g['ready'].exists())

    def test_reject_stale_request(self):
        self.link.connect()
        self.link.expose()
        token = self.g['read'](self.g['ready'])
        self.order.clear()
        for request in (token + ' 1', 'stale 9999999999', token + ' 10000000001'):
            with self.assertRaises(RuntimeError):
                self.g['cycle'](self.link, request)
        self.assertFalse(self.order)
        self.assertTrue(self.g['ready'].exists())

    def test_foreign_override_blocks_cycle(self):
        self.link.connect()
        self.link.expose()
        (self.g['base'] / 'edid_override').write_bytes(b'other')
        with self.assertRaises(RuntimeError):
            self.link.retry(requested=True)
        self.assertNotIn('nohpd', self.order)

    def test_no_router(self):
        with self.assertRaises(RuntimeError):
            self.g['Link'](None)

    def test_rollover(self):
        self.connected = True
        self.cnt = 0xffffffff - 1700000
        self.assertEqual(self.link.traffic(), 1500000)


class TestDesktop(unittest.TestCase):
    def setUp(self):
        self.configure = runpy.run_path(str(here / 'lg-session.py'))['configure']
        self.proxy = Mock()
        internal = ('eDP-1', 'unknown', 'unknown', '')
        external = ('HDMI-1', 'GSM', 'LG ULTRAWIDE', '')
        self.detail = {'color-mode': 0, 'supported-color-modes': [0, 1]}
        self.monitors = [
            (internal, [('3024x1890@120', 3024, 1890, 120, 2., [2.], {'is-current': True})],
             {'color-mode': 0}),
            (external, [('slow', 5120, 2160, 30, 1., [1.25], {'is-current': True}),
                        ('fast', 5120, 2160, 71.998, 1., [1.25], {})], self.detail)]
        screens = [(0, 0, 2., 0, True, [internal], {}), (1512, 0, 1.25, 0, False, [external], {})]
        self.proxy.GetCurrentState.return_value = (1, self.monitors, screens, {'layout-mode': 1})
        self.ready = self.configure.__globals__['ready'] = Mock()
        self.ready.read_text.return_value = 'yes'

    def test_apply(self):
        self.configure(self.proxy, 'yes')
        self.assertEqual([c.args[1].unpack()[1] for c in self.proxy.call_sync.call_args_list], [0, 1])

    def test_stale(self):
        self.ready.read_text.side_effect = ['yes', 'old']
        with self.assertRaises(ValueError):
            self.configure(self.proxy, 'yes')
        self.assertEqual(self.proxy.call_sync.call_count, 1)

    def test_missing_hdr(self):
        self.detail['supported-color-modes'] = [0]
        with self.assertRaises(ValueError):
            self.configure(self.proxy, 'yes')
        self.proxy.call_sync.assert_not_called()


if __name__ == '__main__':
    unittest.main()
