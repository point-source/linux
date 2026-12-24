# SPDX-License-Identifier: GPL-2.0-only
"""For Humans. Time one direct DP removal from filtered kernel journal JSON.

Supply one complete attachment from one host, DCP and crossbar. Use
journalctl -k -o json with the source timestamps included. The journal
receipt time and the observer's exit time are not kernel event bounds.
Include the DP source loss result when using a watched transmitter.
The regular cleanup path still requires control stop before hotplug.
"""

import json
import re
import sys

EVENTS = {
    "thunderbolt-apple-nhi": {
        "activate": r"^(.+) \(DP\): activating$",
        "unplug": r": switch unplugged$",
        "deactivate": r"^(.+) \(DP\): deactivating$",
        "stop": r"^control channel stopped$",
    },
    "apple-dcp": {
        "hotplug": r"^dcp_hotplug\(\) connected:0\b",
        "withdraw": r"^DP source loss: withdrawal returned (.*)$",
        "disable": r"^keeping IOMFB alive across external connector disconnect$",
    },
    "apple-display-crossbar": {
        "idle": r"^Switched dpin\d+ to disconnected state$",
    },
}


def measure(lines):
    """Return microseconds for consecutive stages after switch unplug."""
    boot = None
    devices = {}
    stamps = {}
    paths = {}
    for line in lines:
        row = json.loads(line)
        if row["_TRANSPORT"] != "kernel" or not row["_BOOT_ID"]:
            raise ValueError("expected kernel records with boot IDs")
        if boot is None:
            boot = row["_BOOT_ID"]
        if row["_BOOT_ID"] != boot:
            raise ValueError("mixed boots")

        source, _, message = row["MESSAGE"].partition(": ")
        driver, _, device = source.partition(" ")
        for name, pattern in EVENTS.get(driver, {}).items():
            match = re.search(pattern, message)
            if not match:
                continue
            if not device or devices.setdefault(driver, device) != device:
                raise ValueError("ambiguous device")
            if name in stamps:
                raise ValueError("duplicate event")
            stamp = row["_SOURCE_MONOTONIC_TIMESTAMP"]
            if not isinstance(stamp, str) or not stamp.isdecimal():
                raise ValueError("invalid kernel timestamp")
            stamps[name] = int(stamp)
            if name == "withdraw" and match.group(1) != "0":
                raise ValueError("source withdrawal failed")
            if name in ("activate", "deactivate"):
                paths[name] = match.group(1)

    order = ("activate", "unplug", "deactivate", "stop", "hotplug", "disable", "idle")
    watched = "withdraw" in stamps
    required = set(order) | ({"withdraw"} if watched else set())
    if set(stamps) != required or paths["activate"] != paths["deactivate"]:
        raise ValueError("incomplete or mismatched direct attachment")

    if watched:
        # The worker can run alongside path teardown. Check each sequence
        # independently and merge the intervals on the kernel clock.
        sequences = (
            ("activate", "unplug", "deactivate", "stop", "idle"),
            ("unplug", "hotplug", "disable", "idle"),
            ("unplug", "withdraw", "idle"),
        )
    else:
        sequences = (order,)
    for sequence in sequences:
        times = [stamps[name] for name in sequence]
        if times != sorted(times):
            raise ValueError("unexpected event order")
    if watched:
        order = sorted((*order, "withdraw"), key=stamps.get)
    return {b: stamps[b] - stamps[a] for a, b in zip(order[1:], order[2:])}


if __name__ == "__main__":
    try:
        intervals = measure(sys.stdin)
    except (AttributeError, KeyError, TypeError, ValueError):
        sys.exit("Expected one complete direct removal with kernel source timestamps")
    for stage, us in intervals.items():
        print(f"to {stage}: {us / 1000:.3f} ms")
    print(f"unplug to idle: {sum(intervals.values()) / 1000:.3f} ms")
