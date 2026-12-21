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
        for key in ('base', 'conn', 'card', 'drm', 'nhi', 'debug', 'run', 'tb'):
            g[key] = root / key
            g[key].mkdir()
        for key in ('owner', 'ready', 'saved', 'dcp', 'xb', 'profile'):
            g[key] = root / key

        def registers(path):
            if path in self.tmu:
                return self.tmu[path]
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
                if override.read_bytes() and override.read_bytes() != b'reset':
                    (g['conn'] / 'edid').write_bytes(override.read_bytes())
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
        host = self.link.src.parent.parent
        self.down, self.up = host / 'port1/regs', self.link.dst / 'port1/regs'
        self.tmu = {host / 'regs': {30: 0}, self.link.dst / 'regs': {30: 16 << 16},
                    self.down: {9: 0x313, 12: 0, 15: 0},
                    self.up: {10: 0x390, 13: 0, 16: 0x100000}}
        for path in (self.down, self.up):
            path.parent.mkdir(parents=True)
            path.touch()
        self.writes = []

    def write_tmu(self, fd, data):
        import os
        path = Path(os.readlink(f'/proc/self/fd/{fd}'))
        offset, value = (int(v, 0) for v in data.split())
        self.tmu[path][offset] = value
        self.writes.append((offset, value))
        return len(data)

    @patch.dict('os.environ', LG_START_SYNC='1', LG_FAST_ARM='1')
    def test_short_arm(self):
        self.prepare_sync()
        self.g['time'].sleep = Mock()
        with patch('os.write', self.write_tmu):
            self.link.connect()
        waits = [args[0][0] for args in self.g['time'].sleep.call_args_list]
        self.assertEqual(waits[:4], [.15, .1, .1, .3])
        self.assertNotIn(3, waits)
        self.assertEqual(self.order.count('clock'), 1)

    @patch.dict('os.environ', LG_START_SYNC='1', LG_FAST_ARM='1')
    def test_short_arm_refuses_change(self):
        self.prepare_sync()
        self.g['dock_instance'] = Mock(side_effect=[None, None, self.token])
        with self.assertRaisesRegex(RuntimeError, 'while input armed'):
            self.link.connect()
        self.assertNotIn('clock', self.order)
        self.assertNotIn('hpd', self.order)

    @patch.dict('os.environ', LG_START_SYNC='1', LG_FAST_ARM='1')
    def test_long_arm_with_dock(self):
        self.prepare_sync()
        self.port.write_text('usb4')
        self.g['time'].sleep = Mock()
        with patch('os.write', self.write_tmu):
            self.link.connect()
        self.g['time'].sleep.assert_any_call(3)
        self.assertFalse(self.writes)

    def prepare_first_hdr(self):
        self.prepare_sync()
        root = self.port.parent.parent
        (root / 'authorized').write_text('1')
        (root / 'device_name').write_text('40WP95C')
        (root / 'unique_id').write_text('12' * 16)
        data = bytearray(256)
        data[:16] = bytes.fromhex('00ffffffffffff001e6d819e00000000')
        data[128:140] = bytes.fromhex('02030f00e3058000e6060501')
        data[127] = -sum(data[:128]) % 256
        data[-1] = -sum(data[128:]) % 256
        data = bytes(data)
        self.g['description'] = lambda: data
        self.g['profile'].write_bytes(self.link.profile_tag(data) + data)
        self.enterContext(patch.dict('os.environ', LG_FIRST_HDR='1', LG_START_SYNC='1'))
        self.enterContext(patch('os.write', self.write_tmu))

    def test_first_hdr(self):
        self.prepare_first_hdr()
        self.link.connect()
        self.assertLess(self.order.index(72), self.order.index('hpd'))
        self.assertEqual(self.g['saved'].read_bytes(), self.g['description']())
        self.link.expose()
        self.assertTrue(self.g['ready'].exists())
        self.assertNotIn('detect', self.order)
        self.assertEqual(self.order.count('hpd'), 1)

    def test_first_hdr_fresh_link(self):
        self.prepare_first_hdr()
        self.g['profile'].unlink()
        self.link.connect()
        self.assertNotIn(72, self.order)
        self.link.expose()
        self.assertEqual(self.g['profile'].read_bytes()[32:], self.g['description']())

    def test_first_hdr_other_router(self):
        self.prepare_first_hdr()
        (self.port.parent.parent / 'unique_id').write_text('21' * 16)
        self.link.connect()
        self.assertNotIn(72, self.order)

    def test_first_hdr_bad_cache(self):
        self.prepare_first_hdr()
        self.g['profile'].write_bytes(b'bad')
        self.link.connect()
        self.assertNotIn(72, self.order)

    def test_first_hdr_dock(self):
        self.prepare_first_hdr()
        self.port.write_text('usb4')
        self.link.connect()
        self.assertNotIn(72, self.order)

    def test_first_hdr_mismatch(self):
        self.prepare_first_hdr()
        self.link.connect()
        self.g['description'] = lambda: b'other'
        with self.assertRaises(RuntimeError):
            self.link.expose()
        self.assertFalse(self.g['ready'].exists())

    def test_first_hdr_hbr2(self):
        self.prepare_first_hdr()
        self.rate = 2
        self.common = 0x0d402234
        self.link.connect()
        self.assertNotIn(72, self.order)
        self.assertFalse(self.g['saved'].exists())

    @patch.dict('os.environ', LG_EARLY_RETRY='1')
    def test_first_hdr_retry_starts_at_30(self):
        self.prepare_first_hdr()
        count = self.link.count
        self.link.count = lambda: count() if 'rearm' in self.order else 0
        history = 'setHPD(1) -> 0\nmode_set_gated\nIOAVVideoInterface terminated'
        logs = [history, history, ' in=' + '0' * 40]
        with patch('subprocess.check_output', side_effect=logs):
            self.link.connect()
        self.assertEqual(self.order.count('hpd'), 2)
        self.assertLess(self.order.index(72), self.order.index('hpd'))
        self.assertLess(self.order.index('nohpd'), self.order.index(30))
        self.assertLess(self.order.index(30), self.order.index('rearm'))
        self.assertFalse(self.g['saved'].exists())
        self.link.expose()
        self.assertTrue(self.g['ready'].exists())

    def test_first_hdr_cleanup(self):
        self.prepare_first_hdr()
        self.link.connect()
        self.link.expose()
        self.token = None
        self.g['cleanup']()
        self.assertEqual(self.g['read'](self.g['drm'] / 'max_refresh'), '30')
        self.assertFalse(self.g['saved'].exists())
        self.assertTrue(self.g['profile'].exists())

    def prepare_sync(self):
        self.common = 0x0d402334
        count = self.link.count
        self.link.count = lambda: count() if self.connected else 0
        self.port = self.g['tb'] / '4-1/usb4_port3/link'
        self.port.parent.mkdir(parents=True, exist_ok=True)
        self.port.write_text('none')

    @patch.dict('os.environ', LG_START_SYNC='1')
    def test_sync_before_hpd(self):
        self.prepare_sync()
        def checked_write(fd, data):
            self.assertNotIn('hpd', self.order)
            self.assertIn('2101 170a2101 8011', self.order)
            return self.write_tmu(fd, data)
        with patch('os.write', checked_write):
            self.link.connect()
        self.assertEqual(self.writes, [(15, 2), (16, 0x100002), (15, 0), (16, 0x100000)])
        self.assertEqual(self.order.count('hpd'), 1)

    @patch.dict('os.environ', LG_START_SYNC='0')
    def test_sync_default_off(self):
        self.prepare_sync()
        with patch('os.write', self.write_tmu):
            self.link.connect()
        self.assertFalse(self.writes)

    @patch.dict('os.environ', LG_START_SYNC='1')
    def test_sync_dock(self):
        self.prepare_sync()
        self.port.write_text('usb4')
        with patch('os.write', self.write_tmu):
            self.link.connect()
        self.assertFalse(self.writes)

    @patch.dict('os.environ', LG_START_SYNC='1')
    def test_sync_traffic(self):
        count = self.link.count
        self.prepare_sync()
        self.link.count = count
        with patch('os.write', self.write_tmu):
            self.link.connect()
        self.assertFalse(self.writes)

    @patch.dict('os.environ', LG_START_SYNC='1')
    @patch.dict('os.environ', LG_FAST_ARM='0')
    def test_sync_dock_arrives(self):
        self.prepare_sync()
        self.g['dock_instance'] = Mock(side_effect=[None, None, self.token])
        with patch('os.write', self.write_tmu), self.assertRaisesRegex(RuntimeError, 'isolated'):
            self.link.connect()
        self.assertFalse(self.writes)
        self.assertNotIn('hpd', self.order)

    @patch.dict('os.environ', LG_START_SYNC='1', LG_EARLY_RETRY='1')
    def test_sync_fallback(self):
        self.prepare_sync()
        count = self.link.count
        self.link.count = lambda: count() if 'rearm' in self.order else 0
        history = 'setHPD(1) -> 0\nmode_set_gated\nIOAVVideoInterface terminated'
        logs = [history, history, ' in=' + '0' * 40]
        with patch('subprocess.check_output', side_effect=logs), patch('os.write', self.write_tmu):
            self.link.connect()
        self.assertEqual(self.order.count('hpd'), 2)
        self.assertEqual(self.order.count('nohpd'), 1)
        self.assertEqual(self.order.count('arm'), 1)
        self.assertEqual(self.order.count('rearm'), 1)
        self.assertEqual(len(self.writes), 8)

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

    def setup_dock(self):
        self.link.connect()
        self.link.expose()
        self.order.clear()
        g = self.g
        g['tb'] = g['run'] / 'tb'
        dock = g['tb'] / '4-301'
        dock.mkdir(parents=True)
        for k, v in dict(vendor='0x5a', device='0xde16', authorized='1').items():
            (dock / k).write_text(v)
        self.dock = g['dock_instance'](self.token)
        bridge = g['bridge'] = g['run'] / 'bridge'
        (bridge / 'pci_bus/0002:04').mkdir(parents=True)
        (bridge / 'power').mkdir()
        self.control = bridge / 'power/control'
        self.control.write_text('auto\n')
        for k, v in dict(vendor='0x8086', device='0x0b26', power_state='D3hot').items():
            (bridge / k).write_text(v)
        (bridge / 'class').write_text('0x060400')
        (bridge / 'power/runtime_status').write_text('suspended')
        self.link.traffic = lambda seconds=.3: 3600000 if 'hpd' in self.order else 0

    def test_watch_once_per_dock(self):
        self.setup_dock()
        g = self.g
        g['resume'] = Mock()
        g['dock_arrived'] = Mock()
        g['dock_instance'] = Mock(side_effect=[self.dock, self.dock, None,
                                                self.dock, self.dock, self.dock, StopIteration])
        with self.assertRaises(StopIteration):
            g['watch']()
        g['resume'].assert_called_once()
        g['dock_arrived'].assert_called_once()

    def test_dock_stall(self):
        self.setup_dock()
        g = self.g
        def enumerate_dock(n):
            if n == .1:
                self.assertTrue(self.control.read_bytes().startswith(b'on\n'))
                (g['bridge'] / '0002:04:00.0').mkdir()
        g['time'].sleep = enumerate_dock
        with patch('subprocess.check_output', return_value=' in=' + '0' * 40):
            g['dock_arrived'](self.link, self.dock)
        self.assertTrue((g['bridge'] / '0002:04:00.0').exists())
        self.assertEqual(self.control.read_text(), 'auto\n')
        self.assertEqual([v for v in self.order if v in ('nohpd', 'hpd', 'clock', 'arm', 'rearm')],
                         ['nohpd', 'rearm', 'hpd'])
        self.assertTrue(g['ready'].exists())
        self.assertFalse(self.writes)

    def test_dock_bridge_restore_on_error(self):
        self.setup_dock()
        self.g['time'].sleep = Mock(side_effect=OSError('enumeration failed'))
        with self.assertRaises(OSError):
            self.g['wake_bridge']()
        self.assertEqual(self.control.read_text(), 'auto\n')

    def test_dock_occupied_bridge_and_live_video(self):
        self.setup_dock()
        (self.g['bridge'] / '0002:04:00.0').mkdir()
        self.link.traffic = Mock(side_effect=[0, 0, 1])
        self.g['time'].sleep = Mock()
        self.g['dock_arrived'](self.link, self.dock)
        self.g['time'].sleep.assert_called_once_with(4)
        self.assertEqual(self.link.traffic.call_count, 3)
        self.assertFalse(self.order)

    def test_dock_replaced(self):
        self.setup_dock()
        self.dock[0].rename(self.g['tb'] / 'removed')
        self.dock[0].mkdir()
        self.g['dock_arrived'](self.link, self.dock)
        self.assertFalse(self.order)

    def test_dock_wrong_device_or_wake(self):
        self.setup_dock()
        dock = self.dock[0]
        self.g['wake_bridge'] = Mock()
        for k, bad in [('device', '0x1'), ('authorized', '0'), ('vendor', '0x2')]:
            original = (dock / k).read_text()
            (dock / k).write_text(bad)
            self.g['dock_arrived'](self.link, self.dock)
            (dock / k).write_text(original)
        (self.g['run'] / 'wake').touch()
        self.g['dock_arrived'](self.link, self.dock)
        self.g['wake_bridge'].assert_not_called()
        self.assertFalse(self.order)

    def test_dock_stall_foreign_override(self):
        self.setup_dock()
        (self.g['base'] / 'edid_override').write_bytes(b'other')
        with self.assertRaises(RuntimeError):
            self.g['dock_arrived'](self.link, self.dock)
        self.assertTrue(self.g['ready'].exists())
        self.assertNotIn('nohpd', self.order)

    def test_wake_marker(self):
        import os
        take = self.g['take_wake']
        marker = self.g['run'] / 'wake'
        self.g['time'].time = lambda: 100
        for stamp, ok in [(99, True), (85, False), (101, False)]:
            marker.touch()
            os.utime(marker, (stamp, stamp))
            self.assertEqual(take(marker), ok)
            self.assertFalse(take(marker))

    def test_healthy_wake(self):
        self.link.connect()
        self.link.expose()
        self.order.clear()
        self.g['resume'](self.link, waking=True)
        self.assertEqual(self.order, [self.token + ' 10'])

    def orphan(self):
        self.link.connect()
        self.link.expose()
        self.order.clear()
        g = self.g
        g['state'] = lambda: g['active' if 'hpd' in self.order else 'idle']
        self.link.traffic = lambda seconds=.3: 3600000 if self.connected else 12

    def rebuilt(self):
        self.orphan()
        self.connected = False
        self.common = 0x0d402334
        self.link.rate = None
        self.link.traffic = lambda seconds=.3: 3600000 if self.connected else 0

    def prepare_fast_wake(self):
        self.prepare_first_hdr()
        self.rebuilt()
        self.enterContext(patch.dict('os.environ', LG_FAST_WAKE='1'))
        self.enterContext(patch('subprocess.check_output', return_value=' in=' + '0' * 40))
        self.g['time'].sleep = Mock()
        self.link.traffic = Mock(wraps=self.link.traffic)
        self.writes.clear()

    def test_fast_rebuilt_hdr(self):
        self.prepare_fast_wake()
        self.g['resume'](self.link, waking=True)
        self.assertEqual(self.order.count('nohpd'), 1)
        self.assertEqual(self.order.count('hpd'), 1)
        self.assertNotIn(30, self.order)
        self.assertNotIn('detect', self.order)
        self.assertFalse(self.writes)
        self.assertTrue(self.g['ready'].exists())
        self.assertEqual(self.link.traffic.call_args_list[0].args, (1,))
        waits = [call.args[0] for call in self.g['time'].sleep.call_args_list]
        self.assertEqual(waits[:2], [4, .5])
        self.assertEqual(waits.count(.5), 5)  # HPD low and four stability samples

    def test_fast_rebuilt_bad_profile(self):
        self.prepare_fast_wake()
        self.g['profile'].write_bytes(b'bad')
        self.g['resume'](self.link, waking=True)
        self.assertIn(30, self.order)
        self.assertIn('detect', self.order)
        self.assertEqual(sum(c.args == (.5,) for c in self.g['time'].sleep.call_args_list), 13)

    def test_fast_rebuilt_changed_override(self):
        self.prepare_fast_wake()
        (self.g['base'] / 'edid_override').write_bytes(b'foreign')
        with self.assertRaisesRegex(RuntimeError, 'unrecognized wake override'):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('nohpd', self.order)

    def test_fast_rebuilt_port_busy(self):
        self.prepare_fast_wake()
        self.port.write_text('usb4')
        self.g['resume'](self.link, waking=True)
        self.assertIn(30, self.order)

    def test_fast_rebuilt_disable(self):
        self.prepare_fast_wake()
        with patch.dict('os.environ', LG_FAST_WAKE='0'):
            self.g['resume'](self.link, waking=True)
        self.assertIn(30, self.order)

    def test_fast_rebuilt_profile_changed_during_drain(self):
        self.prepare_fast_wake()
        def traffic(seconds=.3):
            if seconds == .15:
                self.g['profile'].write_bytes(b'changed')
            return 0
        self.link.traffic = traffic
        with self.assertRaisesRegex(RuntimeError, 'wake profile changed'):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('hpd', self.order)

    def test_fast_rebuilt_recovers_during_sample(self):
        self.prepare_fast_wake()
        self.g['state'] = lambda: self.g['active' if self.connected else 'idle']
        def traffic(seconds=.3):
            self.connected = True
            self.common = 0xab402334
            return 3600000
        self.link.traffic = traffic
        self.g['resume'](self.link, waking=True)
        self.assertNotIn('nohpd', self.order)
        self.assertNotIn('hpd', self.order)
        self.assertTrue(self.g['ready'].exists())

    def test_fast_rebuilt_no_ack(self):
        self.prepare_fast_wake()
        with patch('subprocess.check_output', return_value=''), self.assertRaisesRegex(
                RuntimeError, 'no zero link-rate ack'):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('rearm', self.order)
        self.assertNotIn('hpd', self.order)

    def test_fast_rebuilt_unexpected_video(self):
        self.prepare_fast_wake()
        self.link.traffic.return_value = 1
        with self.assertRaisesRegex(RuntimeError, 'unexpected rebuilt tunnel'):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('nohpd', self.order)

    def test_rebuilt_wake(self):
        self.rebuilt()
        real = self.link.stream
        attempts = []
        def transient():
            attempts.append(1)
            if len(attempts) < 3:
                raise RuntimeError('wrong or inactive tunnel')
            return real()
        self.link.stream = transient
        with patch('subprocess.check_output', return_value=' in=' + '0' * 40):
            self.g['resume'](self.link, waking=True)
        self.assertEqual([v for v in self.order if v in ('nohpd', 'hpd', 'clock', 'arm', 'rearm')],
                         ['nohpd', 'rearm', 'hpd'])
        self.assertTrue(self.g['ready'].exists())
        self.assertFalse(self.writes)

    def test_watch_wake_with_no_initial_adapter(self):
        self.rebuilt()
        g = self.g
        g['Link'] = lambda ident: self.link
        g['take_wake'] = Mock(side_effect=[True, False, StopIteration])
        check = self.link.check
        def first_read():
            self.link.check = check
            raise RuntimeError('wrong or inactive tunnel')
        self.link.check = first_read
        with patch('subprocess.check_output', return_value=' in=' + '0' * 40), self.assertRaises(StopIteration):
            g['watch']()
        self.assertEqual(self.order.count('nohpd'), 1)
        self.assertEqual(self.order.count('rearm'), 1)
        self.assertTrue(g['ready'].exists())

    def test_rebuilt_with_dock(self):
        self.rebuilt()
        (self.g['tb'] / '4-301').mkdir()
        with self.assertRaises(RuntimeError):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('nohpd', self.order)

    def test_rebuilt_without_marker(self):
        self.rebuilt()
        with self.assertRaises(RuntimeError):
            self.g['resume'](self.link)
        self.assertNotIn('nohpd', self.order)

    def test_rebuilt_traffic(self):
        self.rebuilt()
        self.link.traffic = lambda seconds=.3: 1
        with self.assertRaises(RuntimeError):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('nohpd', self.order)

    def test_rebuilt_tunnel_timeout(self):
        self.rebuilt()
        self.link.stream = Mock(side_effect=RuntimeError('wrong or inactive tunnel'))
        with self.assertRaises(RuntimeError):
            self.g['resume'](self.link, waking=True)
        self.assertEqual(self.link.stream.call_count, 8)
        self.assertFalse(self.order)

    def test_rebuilt_router_changed(self):
        self.rebuilt()
        self.token = '4-1.21.30'
        with self.assertRaises(RuntimeError):
            self.g['resume'](self.link, waking=True)
        self.assertFalse(self.order)

    def test_orphan_on_wake(self):
        self.orphan()
        with patch('subprocess.check_output', return_value=' in=' + '0' * 40):
            self.g['resume'](self.link, waking=True)
        self.assertEqual([v for v in self.order if v in ('nohpd', 'hpd', 'clock', 'arm', 'rearm')],
                         ['nohpd', 'rearm', 'hpd'])
        self.assertTrue(self.g['ready'].exists())
        self.assertFalse(self.writes)

    def test_orphan_on_service_restart(self):
        self.orphan()
        with self.assertRaises(RuntimeError):
            self.g['resume'](self.link)
        self.assertNotIn('nohpd', self.order)

    def test_orphan_reject_foreign(self):
        self.orphan()
        (self.g['base'] / 'edid_override').write_bytes(b'foreign')
        with self.assertRaises(RuntimeError):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('nohpd', self.order)

    def test_wake_without_video(self):
        self.orphan()
        self.connected = False
        with self.assertRaises(RuntimeError):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('nohpd', self.order)

    def test_orphan_reject_stale_token(self):
        self.orphan()
        self.g['ready'].write_text('other 10')
        with self.assertRaises(RuntimeError):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('nohpd', self.order)

    def test_orphan_needs_drain(self):
        self.orphan()
        self.link.traffic = lambda seconds=.3: 3600000
        with self.assertRaisesRegex(RuntimeError, 'link did not stop'):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('rearm', self.order)

    def test_orphan_missing_ack(self):
        self.orphan()
        with patch('subprocess.check_output', return_value=''), self.assertRaises(RuntimeError):
            self.g['resume'](self.link, waking=True)
        self.assertNotIn('rearm', self.order)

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

    @patch.dict('os.environ', LG_EARLY_RETRY='1')
    def test_early_retry_once(self):
        real = self.link.count
        self.link.count = lambda: real() if 'rearm' in self.order else 1
        history = 'setHPD(1) -> 0\nmode_set_gated\nIOAVVideoInterface terminated'
        logs = [history, history, ' in=' + '0' * 40]
        with patch('subprocess.check_output', side_effect=logs), patch('os.write', self.write_tmu), \
                patch.object(self.link, 'stream', wraps=self.link.stream) as stream:
            self.link.connect()
        self.assertEqual(stream.call_count, 10 + 1 + 4)
        self.assertEqual(self.order.count('hpd'), 2)
        self.assertEqual(self.order.count('nohpd'), 1)
        self.assertEqual(self.order.count('rearm'), 1)
        self.assertEqual(len(self.writes), 4)

    @patch.dict('os.environ', LG_EARLY_RETRY='1')
    def test_early_retry_history_changed(self):
        self.link.count = lambda: 1
        history = 'setHPD(1) -> 0\nmode_set_gated\nIOAVVideoInterface terminated'
        with patch('subprocess.check_output', side_effect=[history, history + '\nFIFO error']), \
                patch('os.write', self.write_tmu), self.assertRaisesRegex(RuntimeError, 'isolated'):
            self.link.connect()
        self.assertFalse(self.writes)
        self.assertNotIn('nohpd', self.order)

    def slow_start(self, *, enabled=True, initial=True, traffic=(0, 0, 0), ended=True):
        self.link.stream = Mock(side_effect=[False] * 10 + [True] * 4)
        self.link.traffic = Mock(side_effect=traffic)
        self.link.first_ended = Mock(return_value=ended)
        self.link.recover_first = Mock()
        with patch.dict('os.environ', LG_EARLY_RETRY='1' if enabled else '0'):
            self.link.start(initial)
        self.link.recover_first.assert_not_called()
        self.assertEqual(self.link.stream.call_count, 14)
        self.assertNotIn('nohpd', self.order)

    def test_early_retry_disabled(self):
        self.slow_start(enabled=False, traffic=())

    def test_early_retry_no_second_attempt(self):
        self.slow_start(initial=False, traffic=())

    def test_early_retry_no_hbr2(self):
        self.rate = 2
        self.slow_start(traffic=())

    def test_early_retry_dock_attached(self):
        (self.g['tb'] / '4-301').mkdir()
        self.slow_start(traffic=())

    def test_early_retry_dock_arrives(self):
        self.g['dock_instance'] = Mock(side_effect=[None, self.token])
        self.slow_start()

    def test_early_retry_incomplete_history(self):
        self.slow_start(ended=False, traffic=())

    def test_early_retry_no_journal(self):
        from subprocess import CalledProcessError
        self.link.connect()
        with patch('subprocess.check_output', side_effect=CalledProcessError(1, 'journalctl')):
            self.assertFalse(self.link.early_candidate('10'))

    def test_early_retry_stall_limit(self):
        self.slow_start(traffic=(60000,))

    def test_early_retry_traffic_returned(self):
        self.slow_start(traffic=(29891, 0, 3655116))
        self.link.first_ended.assert_called_once()

    def test_early_retry_residual_packets(self):
        self.link.connect()
        self.link.traffic = Mock(side_effect=[29891, 30000, 59999])
        self.link.first_ended = Mock(return_value=True)
        self.assertTrue(self.link.early_candidate('10'))
        self.assertEqual(self.link.traffic.call_count, 3)

    def test_early_retry_lost_training(self):
        self.link.connect()
        self.link.check = Mock(side_effect=[0xab402334, 0x0d402334])
        self.link.traffic = Mock(return_value=0)
        self.link.first_ended = Mock(return_value=True)
        self.assertFalse(self.link.early_candidate('10'))

    @patch.dict('os.environ', LG_EARLY_RETRY='0')
    def test_recover_once(self):
        real = self.link.count
        self.link.count = lambda: real() if 'rearm' in self.order else 1
        logs = ['setHPD(1) -> 0\nmode_set_gated\nIOAVVideoInterface terminated', ' in=' + '0' * 40]
        with patch('subprocess.check_output', side_effect=logs), patch('os.write', self.write_tmu):
            self.link.connect()
        self.assertEqual(self.writes, [(15, 2), (16, 0x100002), (15, 0), (16, 0x100000)])
        self.assertEqual(self.order.count('hpd'), 2)
        self.assertEqual(self.order.count('clock'), 1)

    def test_tmu_restore_on_partial_failure(self):
        self.link.connect()
        self.link.count = lambda: 0

        def fail(fd, data):
            n = self.write_tmu(fd, data)
            if len(self.writes) == 2:
                raise OSError('simulated failed write')
            return n
        with patch('os.write', fail), self.assertRaises(OSError):
            self.link.resync()
        self.assertEqual(self.tmu[self.down][15], 0)
        self.assertEqual(self.tmu[self.up][16], 0x100000)

    def test_skip_live_or_foreign_tmu(self):
        self.link.connect()
        with patch('os.write', self.write_tmu):
            with self.assertRaises(RuntimeError):
                self.link.resync()
            self.link.count = lambda: 0
            self.tmu[self.up][16] |= 2
            with self.assertRaises(RuntimeError):
                self.link.resync()
        self.assertFalse(self.writes)

    def test_pre_mode_fifo_only(self):
        ok = self.g['retryable']
        on = 'setHPD(1) -> 0\n'
        fifo = 'FIFO error interrupt COMMON_INT_STA_3=0x00000010 M_VID_MON=0x8634 (PCLK=0 LCLK=0\n'
        mode = 'mode_set_gated\n'
        end = 'IOAVVideoInterface terminated\n'
        self.assertTrue(ok(on + fifo + mode + end))
        for event in (on + mode + fifo + end, on + fifo * 2 + mode + end,
                      on + fifo.replace('LCLK=0', 'LCLK=1') + mode + end,
                      on + mode + end + 'timed out', on + mode + end + on,
                      on + end, on + end + mode, mode + end):
            self.assertFalse(ok(event))

    def test_resume_interrupted_first_setup(self):
        self.link.connect()
        real = self.link.count
        self.link.count = lambda: real() if 'rearm' in self.order else 1
        events = ('setHPD(1) -> 0\nFIFO error interrupt COMMON_INT_STA_3=0x00000010 '
                  'M_VID_MON=0x00008634 (PCLK=0 LCLK=0\nmode_set_gated\n'
                  'IOAVVideoInterface terminated')
        with patch('subprocess.check_output', side_effect=[events, ' in=' + '0' * 40]), \
                patch('os.write', self.write_tmu):
            self.g['resume'](self.link)
        self.assertTrue(self.g['ready'].exists())
        self.assertEqual(len(self.writes), 4)
        self.assertEqual(self.order.count('hpd'), 2)

    def test_no_repeat_after_failed_retry(self):
        self.link.connect()
        self.link.count = lambda: 0
        events = ('setHPD(1) -> 0\nmode_set_gated\nIOAVVideoInterface terminated\n'
                  'setHPD(0) -> 0\nsetHPD(1) -> 0')
        with patch('subprocess.check_output', return_value=events), \
                patch('os.write', self.write_tmu), self.assertRaises(RuntimeError):
            self.g['resume'](self.link)
        self.assertEqual(self.order.count('hpd'), 1)
        self.assertFalse(self.writes)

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

    def select_fast_mode(self, color):
        slow, fast = self.monitors[1][1]
        slow[6].clear()
        fast[6]['is-current'] = True
        self.detail['color-mode'] = color

    def test_login_inherits_hdr(self):
        self.select_fast_mode(1)
        self.assertTrue(self.configure(self.proxy, 'yes'))
        self.proxy.call_sync.assert_not_called()

    def test_login_inherits_same_timing_in_sdr(self):
        self.select_fast_mode(0)
        self.assertFalse(self.configure(self.proxy, 'yes'))
        requests = [call.args[1].unpack() for call in self.proxy.call_sync.call_args_list]
        self.assertEqual([args[1] for args in requests], [0, 1])
        for _, _, screens, _ in requests:
            self.assertEqual(screens[1][-1], [('HDMI-1', 'fast', {'color-mode': 1})])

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
