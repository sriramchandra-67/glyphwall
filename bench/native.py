#!/usr/bin/env python3
"""Summarize daemon trace timings, splitting transition and steady video."""
import csv
import math
import sys
from collections import defaultdict

def percentiles(values):
    data = sorted(values)
    return " / ".join(f"{data[math.ceil(p*len(data))-1]:.3f}" for p in (.50, .95))

for name in sys.argv[1:]:
    groups = defaultdict(list)
    with open(name) as source:
        for r in csv.DictReader(source):
            if float(r["interval_ms"]) > 0:
                groups[r["output"], r["id"], "steady" if r["phase"]=="steady" else "transition"].append(r)
    for key, group in groups.items():
        print(*key, "intervals", len(group), "missed deadlines", sum(int(r["missed"]) for r in group))
        for column in ("interval_ms","submit_ms","swap_ms"):
            print(" ", column, percentiles(float(r[column]) for r in group))
