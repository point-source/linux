# SPDX-License-Identifier: GPL-2.0-only
"""For Humans. Match a single USB4 DP tunnel removal in kernel uevents.

Subscribe before validating the live route. A match is a reason to
revalidate ownership and physical detach, never permission to write.
Closing the socket discards the observation. Do not replay across sleep.
"""
import select
import socket
import time


def subscribe():
    # NETLINK_KOBJECT_UEVENT, kernel multicast group
    sock = socket.socket(socket.AF_NETLINK, socket.SOCK_DGRAM, 15)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1024 * 1024)
    sock.bind((0, 1))
    sock.setblocking(False)
    return sock


class TunnelLoss:
    def __init__(self, domain, source, sink, partner):
        self.domain = domain
        self.partner = partner
        self.prefix = source + ' <-> '
        self.details = self.prefix + sink + ' (DP)'
        self.lost = False
        self.removed = False

    def feed(self, data, sender):
        if sender != (0, 1):
            return
        fields = data.decode('ascii', 'surrogateescape').split('\0')
        env = dict(field.split('=', 1) for field in fields[1:] if '=' in field)
        if 'SYNTH_UUID' in env:
            return
        action = env.get('ACTION')
        path = env.get('DEVPATH')
        if not path or fields[0] != f'{action}@{path}':
            return
        if action == 'add' and path == self.partner:
            raise RuntimeError('new cable attachment')
        if env.get('SUBSYSTEM') != 'thunderbolt':
            return
        if action == 'add' and (path == self.domain or
                                path.startswith(self.domain + '/')):
            raise RuntimeError('new device in domain')
        if path != self.domain or env.get('DEVTYPE') != 'thunderbolt_domain':
            return
        if action == 'remove':
            self.removed = True
            return
        details = env.get('TUNNEL_DETAILS', '')
        if action != 'change' or not details.startswith(self.prefix):
            return
        event = env.get('TUNNEL_EVENT')
        if event == 'activated' and details.endswith(' (DP)'):
            raise RuntimeError('DP input reused')
        if event == 'deactivated' and details == self.details:
            self.lost = True

    def drain(self, sock):
        while True:
            try:
                data, _, flags, sender = sock.recvmsg(16384)
            except BlockingIOError:
                return
            if flags & socket.MSG_TRUNC:
                raise RuntimeError('truncated kernel event')
            self.feed(data, sender)

    def ready(self):
        return self.lost and self.removed

    def wait(self, sock, timeout=5.0):
        # Idle until the first matching event, then bound the pairing
        # window so a later unplug cannot complete a stale observation.
        deadline = None
        while not self.ready():
            delay = None
            if deadline is not None:
                delay = max(0, deadline - time.monotonic())
            if not select.select([sock], [], [], delay)[0]:
                raise TimeoutError('incomplete tunnel or domain loss')
            self.drain(sock)
            if deadline is None and (self.lost or self.removed):
                deadline = time.monotonic() + timeout
            if deadline is not None and time.monotonic() >= deadline:
                raise TimeoutError('expired loss observation')
