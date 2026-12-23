# SPDX-License-Identifier: GPL-2.0-only
"""For Humans. Measure one DPTX startup from a filtered monotonic kernel log.

Use a complete trace from a single DCP instance and attachment. Supply the
interface number as a decimal argument. Output contains only time intervals.
"""

import re
import sys
from decimal import Decimal

MESSAGE = re.compile(
    r"^\[\s*(\d+\.\d+)\].*?AFK-COMPACT (call|reply) ep=2c "
    r"intf=(\d+) group=0 command=(\d+) (.*)"
)
STATUS = re.compile(r"\bstatus=(0x[0-9a-fA-F]+)\b")


def measure(lines, interface):
    """Return handler time and gap to the next max-rate query, in ms."""
    start = reply = end = None
    tag = None
    for line in lines:
        match = MESSAGE.search(line)
        if not match:
            if "AFK-COMPACT" in line and "ep=2c " in line and "group=0 " in line:
                raise ValueError("malformed callback record")
            continue
        stamp, op, port, command, fields = match.groups()
        if int(port) != interface:
            continue
        timestamp = Decimal(stamp)
        if command == "21":
            status = STATUS.search(fields)
            if not status:
                raise ValueError("missing hint transaction")
            if op == "call" and start is None:
                start, tag = timestamp, int(status[1], 16)
            elif (op == "reply" and start is not None and reply is None
                  and int(status[1], 16) == tag and fields.startswith("ret=0 ")):
                reply = timestamp
            else:
                raise ValueError("ambiguous or failed hint exchange")
        elif start is not None and end is None:
            if reply is None or (op, command) != ("call", "7"):
                raise ValueError("unexpected intervening callback")
            end = timestamp
    if end is None or not start <= reply <= end:
        raise ValueError("incomplete or out-of-order window")
    return (reply - start) * 1000, (end - reply) * 1000


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: dptx-window.py INTERFACE < callback-events.log")
    try:
        handler, gap = measure(sys.stdin, int(sys.argv[1]))
    except ValueError as exc:
        sys.exit(str(exc))
    print(f"hint reply {handler:.3f} ms, next max-rate call {gap:.3f} ms later")
