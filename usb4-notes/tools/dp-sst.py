#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""For Humans — compare saved 8b/10b SST main-path counts with two predictions.

Use one stable, uncompressed, progressive stream with no panel replay, a
dedicated packet counter and a constant link rate. No device access. Input
is one "begin_seconds end_seconds received_packets" row per read, in time
order, from one uninterrupted counter generation. Prefer the full 64-bit
counter. Low words are usable only on windows independently known to have
no reset or wrap. Use the read bounds on a single monotonic clock.
"""

import argparse
import math
from pathlib import Path


def idle_rates(lane_mbps):
    """Nominal model, no spread, extra SDPs, power transitions or lost packets."""
    if lane_mbps not in (1620, 2700, 5400, 8100):
        raise ValueError("Expected an 8b/10b DP lane rate in Mb/s")
    # DP 2.0 §5.1.2, USB4 2.0 §§10.5.1.3 and 10.6.1.1.
    # Each lane carries the same blank start. One packet represents all lanes.
    blank = lane_mbps * 1e6 / 10 / 8192
    clock = 1e9 / (1 << 21)
    return blank, clock


def active_floor(width, height, refresh, bpp):
    """Long-term necessary packet rate, counting only uncompressed active pixels."""
    if not all(math.isfinite(v) and v > 0 for v in (width, height, refresh, bpp)):
        raise ValueError("Expected positive finite dimensions, refresh and bits/pixel")
    # USB4 2.0 §5.1.2. Even granting all 256 payload bytes to pixel data.
    return width * height * refresh * bpp / (8 * 256)


def read_counts(lines):
    rows = []
    for line in lines:
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        start, stop, value = line.split()
        begin, end, count = float(start), float(stop), int(value)
        if not (0 <= begin <= end < math.inf and 0 <= count < 2**64 - 1):
            raise ValueError("Invalid read interval or invalid/saturated count")
        if rows and (begin <= rows[-1][1] or count < rows[-1][2]):
            raise ValueError("Overlapping reads, reset or wrap. Split the capture.")
        rows.append((begin, end, count))
    if len(rows) < 2:
        raise ValueError("Need two or more disjoint reads")
    return rows


def compare(rows, predicted):
    """Endpoint timing uncertainty only. A residual is a count, not lost packets."""
    a, b, first = rows[0]
    c, d, last = rows[-1]
    short, long = c - b, d - a
    elapsed = (short + long) / 2
    n = last - first
    return (elapsed, n / long, n / elapsed, n / short,
            predicted * short - n, predicted * long - n)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("file", type=Path)
    p.add_argument("--lane-mbps", type=int, required=True)
    p.add_argument("--video", type=float, nargs=4, metavar=("WIDTH", "HEIGHT", "HZ", "BPP"))
    args = p.parse_args()
    try:
        blank, clock = idle_rates(args.lane_mbps)
        with args.file.open() as src:
            rows = read_counts(src)
        expected = blank + clock
        sec, low, mid, high, dmin, dmax = compare(rows, expected)
        if args.video:
            floor = active_floor(*args.video)
            print(f"Long-term active pixel floor {floor:.3f} packets/s")
        print(f"Nominal idle model {blank:.3f} + {clock:.3f} = {expected:.3f} packets/s")
        print(f"{len(rows)} reads over {sec:.6f} s")
        print(f"Observed {mid:.3f} packets/s (endpoint bounds {low:.3f} to {high:.3f})")
        print(f"Expected minus observed counts {dmin:.1f} to {dmax:.1f}")
    except (OSError, ValueError) as error:
        p.error(str(error))


if __name__ == "__main__":
    main()
