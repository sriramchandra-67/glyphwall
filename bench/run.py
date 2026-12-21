#!/usr/bin/env python3
"""Synchronous offscreen frame costs, excluding source open, PNG and presentation."""
import argparse
import csv
import json
import math
from pathlib import Path
import platform
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("binary", type=Path)
parser.add_argument("fixtures", type=Path)
parser.add_argument("out", type=Path)
args = parser.parse_args()
summary = dict(system=platform.platform(), size="1920x1080", fps=60,
               note="glFinish per sample. Budget misses are not presented frame drops.",
               presentation_ms=None, dropped_frames=None, runs={})


def stats(rows):
    totals = sorted(float(r["decode_ms"])+float(r["render_ms"]) for r in rows)
    n = len(totals)
    return dict(samples=n, frame_p50_ms=totals[math.ceil(n*.50)-1],
                frame_p95_ms=totals[math.ceil(n*.95)-1],
                over_budget=sum(t > 1000/60 for t in totals))


for name, target, effect in [("fall", "scarlet.png", "fall"),
                              ("wipe", "scarlet.png", "wipe"),
                              ("video", "motion.mp4", "fall")]:
    dest = args.out/name
    subprocess.run([args.binary.resolve(), "capture", "--bench", "--dir", dest,
                    "--from", args.fixtures/"landscape.png", "--to", args.fixtures/target,
                    "--seed", "42", "--transition", effect, "--size", summary["size"],
                    "--fps", "60", "--seconds", "5.7"], check=True, stdout=subprocess.DEVNULL)
    data = json.loads((dest/"metrics.json").read_text())
    with (dest/"frames.csv").open() as f:
        rows = list(csv.DictReader(f))
    if len(rows) != 343 or data["png"]:
        raise RuntimeError("Expected 343 benchmark samples without PNG encoding")
    data["combined"] = stats(rows)
    data["phases"] = {p: stats([r for r in rows if r["phase"] == p])
                      for p in sorted(set(r["phase"] for r in rows))}
    summary["runs"][name] = data
    print(name, data["gpu"], data["combined"])
(args.out/"report.json").write_text(json.dumps(summary, indent=2)+"\n")
