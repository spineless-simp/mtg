"""Summarize measured intervals and delayed GL timer queries, in milliseconds."""
import csv
import sys
from math import ceil
from statistics import mean
from pathlib import Path
with Path(sys.argv[1] if len(sys.argv)>1 else "evidence/UX1/frames.csv").open() as source:
    rows = list(csv.DictReader(source))
assert len(rows) == 1200
for key in ["interval_ms", "cpu_submit_ms", "gpu_ms"]:
    samples = sorted(float(row[key]) for row in rows)
    print(key, "mean, median, p95, p99, worst", *(round(x, 3) for x in
          [mean(samples), *(samples[ceil(len(rows)*p)-1] for p in [.5,.95,.99,1])]))
    if key == "interval_ms":
        print("FPS mean %.1f, slowest 1%% %.1f, intervals > 8.33 ms %d" %
              (1000/mean(samples), 1000/mean(samples[-12:]),sum(x>8.33 for x in samples)))
