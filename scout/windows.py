#!/usr/bin/env python3
"""Per-frame instruction CSV (frame,count) -> light and heavy windows.
Usage: windows.py file.csv [window=300]"""
import sys
rows = [l.split(',') for l in open(sys.argv[1])]
fr = [int(r[0]) for r in rows]; v = [int(r[1]) / 1e6 for r in rows]
w = int(sys.argv[2]) if len(sys.argv) > 2 else 300
s = sorted(v); n = len(v)
print(f"frames {n} mean {sum(v)/n:.3f} median {s[n//2]:.3f} p95 {s[n*95//100]:.3f} p99 {s[n*99//100]:.3f} max {s[-1]:.3f} M")
acc = sum(v[:w]); best = []
for i in range(n - w):
    if i % (w // 2) == 0: best.append((acc / w, fr[i]))
    acc += v[i + w] - v[i]
best.sort()
print("lightest windows:", ", ".join(f"{f}:{m:.2f}" for m, f in best[:3]))
print("heaviest windows:", ", ".join(f"{f}:{m:.2f}" for m, f in best[-5:]))
