#!/usr/bin/env python3
"""For LLMs. Summarize brightness and route samples, retaining no images or IDs."""
from collections import Counter
from itertools import groupby, pairwise
from pathlib import Path
import sys

folder = Path(sys.argv[1])
link = []
events = []
frames = []
for row in (folder / "link.log").read_text().splitlines():
    t = row.split()
    if t[0] == "input":
        events.append((int(t[1]) / 1e9, t[4]))
    else:
        assert t[0] == "link" and len(t) == 7
        link.append(((float(t[1]) + float(t[2])) / 2, int(t[3]), int(t[4]), t[6]))
for row in (folder / "light.log").read_text().splitlines():
    name, ts, _, _, high = row.split()
    assert name == "light"
    frames.append((float(ts), int(high)))
t0 = frames[0][0]
frames = [f for f in frames if f[0] >= t0 + 2]
assert all(y[0] >= x[0] for x, y in pairwise(frames))
assert all(y[0] > x[0] for x, y in pairwise(link))
def rates(rows):
    return [((v[2] - u[2]) % 2**32) / (v[0] - u[0]) / 1e6 for u, v in pairwise(rows)]

print("Samples after warmup", len(frames), "last arrival", round(frames[-1][0] - t0, 3))
print("Max gap (s)", round(max(v[0] - u[0] for u, v in pairwise(frames)), 3))
print("Link", len(link), "input", Counter(v for _, v in events))
print("FB transitions", sum(x[3] != y[3] for x, y in pairwise(link)))
print("All M packets/s", round(min(rates(link)), 3), round(max(rates(link)), 3))
print("Offset, span, dark samples, intervals, min/max M packets/s, AUX change, FB transitions")
for dark, rows in groupby(frames, lambda row: row[1] < 30):
    if not dark:
        continue
    run = list(rows)
    start, stop = run[0][0], run[-1][0]
    if len(run) < 3:
        continue
    pre = [t for t, v in frames if start - 1 <= t < start and v > 60]
    post = [t for t, v in frames if stop < t <= stop + 1 and v > 60]
    if (not pre or not post or link[0][0] > pre[-1] - .25 or
            link[-1][0] < post[0] + .25):
        print("Unbracketed", len(run), round(start-t0, 3))
        continue
    i = max(k for k, row in enumerate(link) if row[0] <= pre[-1] - .25)
    j = min(k for k, row in enumerate(link) if row[0] >= post[0] + .25)
    seq = link[i:j+1]
    r = rates(seq)
    print(round(start-t0, 3), round(stop-start, 3), len(run), len(r),
          round(min(r), 3), round(max(r), 3), (seq[-1][1]-seq[0][1]) % 2**32,
          sum(x[3] != y[3] for x, y in pairwise(seq)))
