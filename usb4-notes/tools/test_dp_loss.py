# SPDX-License-Identifier: GPL-2.0-only
"""For Humans. Offline checks for the direct-attach lab observer."""
import runpy
import socket
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

TunnelLoss = runpy.run_path(str(Path(__file__).with_name('dp_loss.py')))['TunnelLoss']
DOMAIN = '/devices/host/domain3'
PARTNER = '/devices/port4/port4-partner'
PAIR = '0:6 <-> 2:11 (DP)'


def event(action='change', path=DOMAIN, pair=PAIR, kind='deactivated'):
    return '\0'.join((f'{action}@{path}', f'ACTION={action}', f'DEVPATH={path}',
                      'SUBSYSTEM=thunderbolt', 'DEVTYPE=thunderbolt_domain',
                      f'TUNNEL_EVENT={kind}', f'TUNNEL_DETAILS={pair}', '')).encode()


class TestLoss(unittest.TestCase):
    def setUp(self):
        self.watch = TunnelLoss(DOMAIN, '0:6', '2:11', PARTNER)

    def test_one_event_is_insufficient(self):
        for first, second in [('change', 'remove'), ('remove', 'change')]:
            w = TunnelLoss(DOMAIN, '0:6', '2:11', PARTNER)
            w.feed(event(first), (0, 1))
            w.feed(event(first), (0, 1))
            self.assertFalse(w.ready())
            w.feed(event(second), (0, 1))
            self.assertTrue(w.ready())

    def test_unrelated(self):
        w = self.watch
        w.feed(event('remove'), (0, 1))
        for data in [event(path=DOMAIN + '0'), event(pair='0:6 <-> 2:12 (DP)'),
                     event(pair='0:5 <-> 2:11 (DP)'), event(pair='(DP)'),
                     event(pair='0:6 <-> 2:11 (USB3)'), event(kind='changed'),
                     event() + b'SYNTH_UUID=0\\0', event()[1:]]:
            w.feed(data, (0, 1))
        w.feed(event(), (42, 1))
        w.feed(event(), (0, 2))
        self.assertFalse(w.ready())

    def test_replacement(self):
        w = self.watch
        w.feed(event(), (0, 1))
        w.feed(event('remove'), (0, 1))
        for data in [event('add', PARTNER), event('add'), event('add', DOMAIN + '/3-0'),
                     event(kind='activated'),
                     event(pair='0:6 <-> 1:7 (DP)', kind='activated')]:
            with self.assertRaises(RuntimeError):
                w.feed(data, (0, 1))

    def test_wait(self):
        sock = Mock()
        sock.recvmsg.side_effect = [(event(), [], 0, (0, 1)), BlockingIOError(),
                                    (event('remove'), [], 0, (0, 1)), BlockingIOError()]
        with patch('select.select', return_value=([sock], [], [])):
            self.watch.wait(sock)
        self.assertTrue(self.watch.ready())

    def test_timeout(self):
        sock = Mock()
        sock.recvmsg.side_effect = [(event(), [], 0, (0, 1)), BlockingIOError()]
        with patch('select.select', side_effect=[([sock], [], []), ([], [], [])]):
            with self.assertRaises(TimeoutError):
                self.watch.wait(sock)
        self.assertFalse(self.watch.ready())

    def test_queue(self):
        sock = Mock()
        sock.recvmsg.side_effect = [(event(), [], 0, (0, 1)),
                                    (event('remove'), [], 0, (0, 1)),
                                    BlockingIOError()]
        self.watch.drain(sock)
        self.assertTrue(self.watch.ready())
        sock.recvmsg.side_effect = [(b'', [], socket.MSG_TRUNC, (0, 1))]
        with self.assertRaises(RuntimeError):
            self.watch.drain(sock)
        sock.recvmsg.side_effect = OSError('overflow')
        with self.assertRaises(OSError):
            self.watch.drain(sock)


if __name__ == '__main__':
    unittest.main()
