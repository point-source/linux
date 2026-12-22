#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""For Humans — estimate host minus peer time using saved TMU read intervals.

One observation per line, whitespace delimited. A host time label is
followed by three groups of four integers, in host, peer, host order.
Each group contains transmit time, receive time, local time counter
and duration of the full configuration read, all in ns. The first two
are monotonic timestamps widened for trace rounding. The fourth number
is provenance only. No access to a device or to tracing is needed.
"""

import argparse
from itertools import combinations
from pathlib import Path
from statistics import median


def observation(values):
    a, b, h0, _, u, v, peer, _, c, d, h1, _ = values
    if not (a < b < u < v < c < d and h1 > h0):
        raise ValueError("Expected non-overlapping host, peer, host reads")

    def offset(x, y, z):
        # Interpolate host time at the peer read, then subtract peer time.
        return ((h0 - peer) + (h1 - h0) * (y - x) / (z - x)) / 1000

    low = offset(b, u, d)
    mid = offset(a + b, u + v, c + d)
    high = offset(a, v, c)
    return (u + v) / 2e9, low, mid, high


def estimates(samples):
    if len(samples) < 2:
        raise ValueError("Need at least two observations")

    lower, upper = -float("inf"), float("inf")
    slopes = []
    for left, right in combinations(samples, 2):
        t, lo, mid, hi = left
        t2, lo2, mid2, hi2 = right
        elapsed = t2 - t
        if elapsed <= 0:
            raise ValueError("Expected chronological observations")
        # Microseconds per second are parts per million.
        lower = max(lower, (lo2 - hi) / elapsed)
        upper = min(upper, (hi2 - lo) / elapsed)
        slopes.append((mid2 - mid) / elapsed)

    return lower, median(slopes), upper


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("paths", nargs="+", type=Path)
    samples = []
    for path in parser.parse_args().paths:
        with path.open() as source:
            for line in source:
                if line.strip() and not line.lstrip().startswith("#"):
                    samples.append(observation(map(int, line.split()[1:])))

    lower, slope, upper = estimates(samples)
    first, last = samples[0], samples[-1]
    print(f"{len(samples)} observations over {last[0] - first[0]:.3f} s")
    print(f"Host minus peer change {last[2] - first[2]:.3f} us")
    print(f"Change bounds {last[1] - first[3]:.3f} to {last[3] - first[1]:.3f} us")
    print(f"Median pairwise slope {slope:.4f} ppm")
    if lower <= upper:
        print(f"Compatible linear slopes {lower:.4f} to {upper:.4f} ppm")
    else:
        print("No single linear slope fits all read intervals")


if __name__ == "__main__":
    main()
