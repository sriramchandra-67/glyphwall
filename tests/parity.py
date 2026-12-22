#!/usr/bin/env python3
"""Capture with the actual CLI, then compare decoded output and source times exactly."""
import argparse
import csv
import hashlib
import json
import os
import platform
import struct
import subprocess
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageOps


ROOT = Path(__file__).resolve().parents[1]
PAIRS = {
    "photo-photo": ("landscape.png", "scarlet.png"),
    "photo-video": ("scarlet.png", "motion.mp4"),
    "video-photo": ("motion.mp4", "landscape.png"),
    # Use the same encoded loop at two different playheads, with no re-encode.
    "video-video": ("motion.mp4", "motion.mp4"),
}
MODES = {
    "fall": ("1920x1200", "fall", "left-to-right", "cover", "320", "--color"),
    "wipe-ltr": ("1280x720", "wipe", "left-to-right", "contain", "auto", "--mono"),
    "wipe-rtl": ("1920x1200", "wipe", "right-to-left", "contain", "160", "--color"),
    "none": ("1280x720", "none", "left-to-right", "cover", "80", "--mono"),
}
# Duration 5 s. Include both sides of the 3 s loop, including one after settling.
TIMES = "0,0.9,2.5,2.99,3,3.75,4.9,5,5.99,6,6.25"
SAMPLES = (0, 1, 2, 5, 7, 10)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def save(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def grid_data(path):
    data = path.read_bytes()
    offset = 0
    grids = {}
    for name in ("old", "a", "b"):
        cols, rows = struct.unpack_from("<ii", data, offset)
        offset += 8
        end = offset + 16 * cols * rows
        if cols < 0 or rows < 0 or end > len(data):
            raise ValueError(f"Invalid {name} dimensions in {path}")
        glyphs = bytes(int(glyph) for (glyph,) in struct.iter_unpack("<12xf", data[offset:end]))
        grids[name] = {"cols": cols, "rows": rows, "glyphs_sha256": digest(glyphs)}
        offset = end
    if offset != len(data):
        raise ValueError(f"Unexpected grid bytes in {path}")
    grids["rgba_sha256"] = digest(data)
    return grids


def sheets(out, mode, cases):
    sheet = Image.new("RGB", (288 * len(SAMPLES), 208 * len(PAIRS)))
    labels = ImageDraw.Draw(sheet)
    for row, pair in enumerate(PAIRS):
        case = out / f"{mode}-{pair}"
        for column, index in enumerate(SAMPLES):
            frame = cases[case.name]["frames"][index]
            with Image.open(case / f"{index:06d}.png") as image:
                tile = ImageOps.contain(image, (288, 180))
                x, y = column * 288, row * 208
                sheet.paste(tile, (x, y))
                labels.text((x + 4, y + 182), f"{pair}  {frame['seconds']}s  {frame['phase']}")
    sheet.save(out / f"{mode}-sheet.png")


def crops(out):
    # Landscape lighthouse, falling landscape, and incoming fish eye. The
    # 1920x1080 input is centered and scaled to cover a 1920x1200 canvas.
    sheet = Image.new("RGB", (384 * 3, 264 * 2))
    labels = ImageDraw.Draw(sheet)
    for pos, index in enumerate(SAMPLES):
        x, y = pos % 3 * 384, pos // 3 * 264
        with Image.open(out / "fall-photo-photo" / f"{index:06d}.png") as image:
            sheet.paste(image.crop((1300, 185, 1684, 425)), (x, y))
        labels.text((x + 4, y + 241), f"{TIMES.split(',')[index]}s  1:1")
    sheet.save(out / "detail.png")


def capture(args):
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    root = args.root.resolve()
    media = root / "examples/media"
    exe = args.exe.resolve(strict=True)
    files = {name for pair in PAIRS.values() for name in pair}
    inputs = {name: digest((media / name).read_bytes()) for name in sorted(files)}
    inputs["mono.ttf"] = digest((root / "fonts/mono.ttf").read_bytes())
    result = {"inputs": inputs, "system": platform.platform(), "grids": not args.legacy,
              "executable_sha256": digest(exe.read_bytes()), "cases": {}}
    env = dict(os.environ, GLYPHFALL_ROOT=str(root), GLYPHFALL_DUMP_GRIDS="1")
    env.pop("GLYPHFALL_REFINE_BLEND", None)
    failures = []
    for mode, (size, transition, direction, fit, cols, color) in MODES.items():
        flags = ["--size", size, "--transition", transition, "--duration-ms", "5000",
                 "--direction", direction, "--fit", fit, "--cols", cols, "--start-cols", "80",
                 "--old-cols", "200", "--old-time", "1.4", "--seed", "42", "--fps", "60",
                 color, "--times", TIMES]
        for pair, (old, new) in PAIRS.items():
            case = f"{mode}-{pair}"
            print(case, flush=True)
            path = out / case
            command = [exe, "capture", "--from", media / old, "--to", media / new,
                       "--dir", path, *flags]
            subprocess.run(command, cwd=out, env=env, check=True, timeout=180,
                           stdout=subprocess.DEVNULL)
            metrics = read(path / "metrics.json")
            result["driver"] = {k: metrics[k] for k in ("backend", "gpu", "gl")}
            frames = []
            with (path / "frames.csv").open(newline="") as stream:
                for index, row in enumerate(csv.DictReader(stream)):
                    with Image.open(path / f"{index:06d}.png") as image:
                        if image.size != tuple(map(int, size.split("x"))):
                            raise ValueError(f"{case} unexpected frame dimensions")
                        rgb = image.convert("RGB").tobytes()
                    (path / f"{index:06d}.rgb").write_bytes(rgb)
                    frame = {key: row[key] for key in ("index", "seconds", "phase", "a", "b", "mix", "pts")}
                    frame["sha256"] = digest(rgb)
                    if not args.legacy:
                        frame["grids"] = grid_data(path / f"{index:06d}.grid")
                    frames.append(frame)
            if [float(f["seconds"]) for f in frames] != list(map(float, TIMES.split(","))):
                raise ValueError(f"{case} incomplete capture")
            if new.endswith(".mp4"):
                for index in (3, 8):
                    if not float(frames[index]["pts"]) > float(frames[index + 1]["pts"]):
                        failures.append(f"{case} did not loop at {frames[index + 1]['seconds']}s")
            elif len({frame["sha256"] for frame in frames[7:]}) != 1:
                failures.append(f"{case} settled photo changed")
            if any(f["phase"] != "steady" for f in frames[7:]):
                failures.append(f"{case} unexpected transition after settling")
            result["cases"][case] = {"files": [old, new], "flags": flags, "frames": frames}
    result["failures"] = failures
    save(out / "manifest.json", result)
    for mode in MODES:
        sheets(out, mode, result["cases"])
    crops(out)
    if failures:
        raise SystemExit("\n".join(failures))
    print(len(result["cases"]), "cases captured on", result["driver"])


def difference(reference, actual, size):
    if reference == actual:
        return 0, 0, None
    delta = ImageChops.difference(Image.frombytes("RGB", size, reference),
                                  Image.frombytes("RGB", size, actual))
    r, g, b = delta.split()
    largest = ImageChops.lighter(r, ImageChops.lighter(g, b))
    changed = sum(largest.histogram()[1:])
    y = largest.getbbox()[1]
    x = largest.crop((0, y, size[0], y + 1)).getbbox()[0]
    return changed, largest.getextrema()[1], [x, y]


def compare(args):
    reference, actual = (read(folder / "manifest.json") for folder in (args.reference, args.actual))
    if reference["inputs"] != actual["inputs"] or reference["cases"].keys() != actual["cases"].keys():
        raise SystemExit("Incompatible fixtures, font or case matrix")
    rows = []
    first = None
    grids = reference["grids"] and actual["grids"]
    for name, old in reference["cases"].items():
        new = actual["cases"][name]
        if old["flags"] != new["flags"] or old["files"] != new["files"]:
            raise SystemExit(f"Different capture parameters for {name}")
        flags = old["flags"]
        size = tuple(map(int, flags[flags.index("--size") + 1].split("x")))
        for i, (a, b) in enumerate(zip(old["frames"], new["frames"], strict=True)):
            filename = f"{i:06d}.rgb"
            before = (args.reference / name / filename).read_bytes()
            after = (args.actual / name / filename).read_bytes()
            if digest(before) != a["sha256"] or digest(after) != b["sha256"]:
                raise SystemExit(f"Corrupt RGB at {name}/{filename}")
            if grids:
                for folder, item in ((args.reference, a), (args.actual, b)):
                    if grid_data(folder / name / f"{i:06d}.grid") != item["grids"]:
                        raise SystemExit(f"Corrupt grid at {name}/{i}")
            else:
                a.pop("grids", None)
                b.pop("grids", None)
            count, maximum, pixel = difference(before, after, size)
            changed = {key: [a[key], b[key]] for key in a if a[key] != b[key]}
            row = {"case": name, "index": i, "seconds": a["seconds"], "pts": [a["pts"], b["pts"]],
                   "different_pixels": count, "max_channel_error": maximum,
                   "first_pixel": pixel, "changes": changed}
            if changed and first is None:
                first = row
            rows.append(row)
    failures = reference["failures"] + actual["failures"]
    report = {"reference_driver": reference["driver"], "actual_driver": actual["driver"],
              "grids_compared": grids, "failures": failures, "first_divergence": first, "frames": rows}
    save(args.actual / "comparison.json", report)
    if first or failures:
        raise SystemExit(f"Divergence: {first}, failed checks: {failures}")
    print(len(rows), "identical decoded RGB frames, timestamps and timeline metadata.",
          "Grid data identical." if grids else "Grid data unavailable in legacy captures.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True)
    record = commands.add_parser("capture")
    record.add_argument("exe", type=Path)
    record.add_argument("out", type=Path)
    record.add_argument("--root", type=Path, default=ROOT)
    record.add_argument("--legacy", action="store_true", help="Use only for the pre-port CLI without grids")
    record.set_defaults(run=capture)
    check = commands.add_parser("compare")
    check.add_argument("reference", type=Path)
    check.add_argument("actual", type=Path)
    check.set_defaults(run=compare)
    options = parser.parse_args()
    options.run(options)
