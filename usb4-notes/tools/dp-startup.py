#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""For Humans — summarize display startup from single-controller kernel logs.

Pass one monotonic log per boot, in chronological order within each file.
Keep the full time range and include the DCP callbacks, modesets, hotplug
and interface termination messages. Only aggregate counts are printed.
A session surviving five seconds says nothing about its visible picture.
"""

import argparse
import re
from collections import Counter
from pathlib import Path

STAMP = re.compile(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\]")
COMMAND = re.compile(r"AFK-COMPACT (call|reply) ep=2c .*?group=(\d+) command=(\d+) "
                     r".*?(?:in|out)=([a-fA-F0-9]+)")
MESSAGES = {
    "display HPD asserted": "attach",
    "display HPD removed": "remove",
    "setHPD(0)": "off",
    "PM: suspend entry": "suspend",
    "IOAVVideoInterface terminated": "terminated",
    "prepareLink() failed": "failed",
    "select_mode(color:": "select",
    "flip_done timed out": "timeout",
    "commit wait timed out": "timeout",
    "(DP): deactivating": "lost",
    "(DP): activating": "new",
    "setmode failed": "invalid",
    "cb_hotplug() connected:0": "invalid",
    "mode_set_gated(": "mode",
    "hdcp-auth-sess on interface": "session",
}
BOUNDARIES = {"attach", "remove", "off", "suspend", "terminated", "failed"}


def events(lines):
    previous = 0
    for line in lines:
        stamp = STAMP.match(line)
        if not stamp:
            continue
        now = float(stamp[1])
        if now < previous:
            raise ValueError("Timestamps decreased. Use one ordered file per boot.")
        previous = now
        command = COMMAND.search(line)
        if command:
            direction, group, number, data = command.groups()
            if (direction, group, number) == ("call", "0", "9"):
                if len(data) >= 40 and int(data[32:40], 16):
                    yield now, "rate"
            elif (direction, group, number) == ("reply", "1", "4"):
                yield now, "drive"
            continue
        for marker, kind in MESSAGES.items():
            if marker in line:
                if kind == "mode" and "link: 1" not in line:
                    kind = "invalid"
                yield now, kind
                break
    yield previous, "eof"


def mode_ready(lines):
    """Require a completed mode for this attachment before testing pixels.

    Input must be scoped to one display controller and its tunnel. A mode
    is only a prerequisite for the independent traffic and camera checks.
    """
    attached = selected = ready = False
    for _, kind in events(lines):
        if kind in BOUNDARIES or kind in {"lost", "new", "timeout", "invalid"}:
            attached = kind == "attach"
            selected = ready = False
        elif kind == "select":
            selected = attached
            ready = False
        elif kind == "mode" and selected:
            ready = True
    return ready


def summarize(lines):
    """Classify the first selected mode after each firmware HPD assertion."""
    last_rate = None
    attempt = None
    for now, kind in events(lines):
        if kind == "rate":
            last_rate = now
        if attempt is not None:
            if kind == "select":
                if selected is not None and mode is None:
                    attempt = None
                else:
                    selected = now
            elif kind == "drive" and selected is not None and mode is None:
                queries.append(now)
            elif kind == "rate" and mode is None:
                rates.append(now)
            elif kind == "mode" and mode is None:
                if selected is None or now - attempt >= 2:
                    attempt = None
                else:
                    mode = now
                    duration = mode - selected
            elif kind == "session" and mode is not None and now - mode < .5:
                sessions.append(now)
            elif kind in BOUNDARIES or kind in {"new", "lost", "invalid", "eof"}:
                if mode is not None:
                    outcome = "unknown"
                    if now - mode >= 5:
                        outcome = "survived"
                    elif (kind == "terminated" and len(sessions) >= 2
                          and .95 <= now - sessions[1] <= 1.05):
                        outcome = "early"
                    trace = "partial"
                    if trained and len(queries) == 1:
                        trace = "repeat" if any(t > queries[0] for t in rates) else "no-repeat-seen"
                    yield trace, outcome, duration
                attempt = None
        if kind == "attach":
            attempt = now
            trained = last_rate is not None and 0 < now - last_rate <= .4
            selected = mode = None
            sessions, queries, rates = [], [], []
        if kind in BOUNDARIES or kind in {"new", "lost", "invalid"}:
            last_rate = None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    parser.add_argument("--require-mode", action="store_true",
                        help="require a current modeset in a single, route-scoped log")
    args = parser.parse_args()
    if args.require_mode:
        if len(args.logs) != 1:
            parser.error("--require-mode takes exactly one log")
        with args.logs[0].open() as source:
            if not mode_ready(source):
                raise SystemExit("No current completed modeset")
        print("Mode recorded. Verify live traffic and visible output separately.")
        return
    counts = Counter()
    for path in args.logs:
        with path.open() as source:
            for trace, outcome, duration in summarize(source):
                counts[trace, outcome, "long" if duration > .25 else "short"] += 1
    print("coverage outcome mode_selection_time count")
    for key, count in sorted(counts.items()):
        print(*key, count)


if __name__ == "__main__":
    main()
