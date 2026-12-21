"""Lay out full frames and unscaled inspection crops from the raw demo."""
import sys
from pathlib import Path
from PIL import Image

out = Path(sys.argv[1])
def load(name, i):
    with Image.open(out/name/f"{i:06d}.png") as f:
        return f.convert("RGB")

sheet = Image.new("RGB", (3*640, 4*360))
for row, name in enumerate(("forward", "reverse")):
    for i, frame in enumerate((0, 59, 91, 155, 241, 300)):
        sheet.paste(load(name, frame).resize((640, 360), Image.Resampling.LANCZOS),
                    ((i%3)*640, (row*2+i//3)*360))
sheet.save(out/"switches.png")
crop = Image.new("RGB", (2*720, 2*420))
for i, frame in enumerate((155, 204, 241, 300)):
    crop.paste(load("forward", frame).crop((1010,100,1730,520)),
               ((i%2)*720,(i//2)*420))
crop.save(out/"detail.png")
