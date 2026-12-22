#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""For Humans — summarize saved USB4 Gen 2/3 bidirectional TMU counters.

Read one stable intra-domain link with no other reader of these read-clear
registers. Each row has side (dfp or ufp), start_ns, end_ns, TMU_ADP_CS_4,
_5 and _7. Use decimal nanoseconds on the same monotonic clock, decimal or
0x-prefixed register words. The first read primes each side. Don't subtract
successive register values. No hardware access or inference of clock lock.
"""
import argparse
from pathlib import Path

SIDES = ("dfp", "ufp")
FIELDS = ("rx_tsnos", "tx_tsnos", "rx_time", "tx_time",
          "missed_response", "missed_followup", "bad_time")
LIMITS = (65535,) * 4 + (1023,) * 3


def decode(cs4, cs5, cs7):
    """USB4 v2.0 Table 8-11. Ignore the reserved bits."""
    if any(not 0 <= w < 2**32 for w in (cs4, cs5, cs7)):
        raise ValueError("Expected 32-bit words")
    return (cs4 & 65535, cs4 >> 16, cs5 & 65535, cs5 >> 16,
            cs7 & 1023, (cs7 >> 10) & 1023, (cs7 >> 20) & 1023)


def read_windows(lines):
    groups = {side: [] for side in SIDES}
    for line in lines:
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        side, start, stop, cs4, cs5, cs7 = line.split()
        if side not in groups:
            raise ValueError("Expected dfp or ufp")
        a, b = int(start), int(stop)
        rows = groups[side]
        if not 0 <= a <= b or (rows and a <= rows[-1][1]):
            raise ValueError("Expected ordered, disjoint reads on each side")
        rows.append((a, b, decode(int(cs4, 0), int(cs5, 0), int(cs7, 0))))
    if any(len(rows) < 2 for rows in groups.values()):
        raise ValueError("Need a priming read and at least one more per side")
    if max(r[0][1] for r in groups.values()) >= min(r[-1][0] for r in groups.values()):
        raise ValueError("No guaranteed overlap between sides")
    return groups


def summarize(rows):
    # Each field can be read at a different instant within the read bounds.
    brief = rows[-1][0] - rows[0][1]
    long = rows[-1][1] - rows[0][0]
    columns = zip(*(values for _, _, values in rows[1:]))
    totals = [(sum(seq), limit in seq) for seq, limit in zip(columns, LIMITS)]
    return brief, long, totals


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("file", type=Path)
    args = p.parse_args()
    try:
        with args.file.open() as src:
            groups = read_windows(src)
    except (ValueError, OSError) as e:
        p.error(str(e))
    for side, rows in groups.items():
        brief, long, totals = summarize(rows)
        print(f"{side} {len(rows)-1} intervals, {brief} to {long} ns")
        for name, (n, saturated) in zip(FIELDS, totals):
            low = n * 10**9 / long
            bounds = f">={low:.1f}" if saturated else f"{low:.1f} to {n*10**9/brief:.1f}"
            count = f">={n}" if saturated else str(n)
            print(f"  {name} {count} ({bounds}/s)")
    print("Windows are independent. Counts do not pair individual events.")


if __name__ == "__main__":
    main()
