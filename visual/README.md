# Visual checks

The test images and clips are original procedural illustrations. The checks below describe what to look for in the rendered output.

Run `python visual/fixtures.py DIRECTORY` from the project root with Pillow and
FFmpeg (libx264 and libvpx-vp9). Use `--stills-only` to skip encoding.

- **Fall.** Track the sun (549,426) and lamp (1444,241) on the 1920×1080
  landscape. Their warm strokes should move down with the surrounding blue
  landscape at different speeds. Check that the red fish appears through gaps.
  Reverse the switch and look for descending red fins against blue.
- **Detail.** Follow the gold eye at (1456,332) from coarse hold to full detail.
  Check that slits between fins, individual scales and bubbles resolve without
  a camera shift. Repeat in monochrome. Spaces should leave a neutral field.
- **Wipe.** Check both directions at quarter speed. The edges should break up
  into short rows while the two underlying subjects remain stationary.
- **Type.** At 1:1, check O and B openings, isolated dots and darkness between
  letters. Inspect both 24×48 and 6×12 cells for bleeding from adjacent glyphs.
  Watch for transient symbols that persist after the switch.
- **Motion.** The planet orbits over woven waves in a three-second cycle.
  Check through six seconds and beyond for ghosts, stutters at the seam,
  missing fine diagonals and shimmer on the stationary sky. MP4 and MKV carry
  H.264, WebM carries VP9. Each has 90 frames, 960×540 at 30 fps, BT.709 matrix.

The atlas measures the actual raster at each requested size. At 6×12, measured
coverage fractions for dot, colon, x, o, X, O, @ and B are approximately
0.040, 0.081, 0.209, 0.235, 0.273, 0.312, 0.346 and 0.356. The mask uses
area-weighted bins, including pixels split across bin boundaries. Two black
texels around each cell isolate linear filtering.
