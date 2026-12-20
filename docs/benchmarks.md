# Prototype benchmarks and verification

Tested on x86-64 Arch Linux, GCC 16.2.1, CMake 4.5.2, FFmpeg 9.1, EGL 1.5 and OpenGL 4.3 on the NVIDIA GeForce RTX 5070 Laptop GPU, driver 620.85.02. KWin 6.8.4 ran with virtual outputs in an isolated runtime. Niri 26.04 ran nested for a desktop screenshot and input checks. X11 tests used rootful Xwayland 26.1.0. No wallpaper daemon on the physical desktop was changed.

## What passed

- Built from an empty build directory and again from a fresh copy with the documented presets. CTest passed the timeline and help tests. The clean-build capture matched the 60 fps demo byte for byte at all 11 specified timestamps.
- The two 1080p falls used original illustrations. In the landscape, 44 tracked columns of the sun descended by 293–558 px at 0.55 seconds. The incoming subject appeared behind them. In reverse, the red strands kept the outgoing hue. During detail refinement the measured sun center shifted less than four pixels. At both endpoints the stills matched direct rendering, with no subsequent changes.
- All 106 shared samples at 30 and 60 fps matched. Both wipes, cover and 16:10 contain, monochrome, all-space inspection, zero duration and a cold start passed. The 80-column hold was stable. The local refinement had fewer doubled strokes than the comparison blend. The interrupted frame matched its frozen snapshot. Mesa llvmpipe also passed the endpoint and interruption checks in isolation.
- PNG, JPEG, static WebP, H.264 in MP4/MKV and VP9 in WebM decoded. Tests covered alpha, orientation, non-square pixels, variable timestamps, YUV range and matrix, audio exclusion, damaged files, cancellation, recovery and two loop boundaries. ASan and UBSan passed on the decoder tests. Settled video matched direct playback with the same grid history. Image-to-video, video-to-image and video-to-video passed.
- KWin traces verified background layer, all anchors, exclusive zone −1, keyboard mode none, an empty pointer region, configure before attachment, and frame callbacks. A separate test with Niri showed a regular GTK window above the wallpaper. The window retained focus and received a key. A background witness below Glyphfall received a virtual pointer click. X11 readback confirmed window stacking, the expected colors, empty input shape and unchanged focus.
- Two virtual outputs displayed the same selection. Rotating 1280×800 to 800×1280, fractional scaling to 125%, disabling a second output and enabling it again worked. The reconnected output went directly to steady state. The X11 display resized from 1920×1080 to 1280×800 during video.
- Each backend passed 48 sequential replacements in four batches, invalid input, a 26-request burst, an unchanged repeat, pause/resume, playlist navigation, paths containing spaces and clean shutdown. The last valid selection won. In the final packaged test the daemon held 32 file descriptors at all four checkpoints. Resident memory on Wayland was 402644, 408736, 408760, 408760 KiB. On X11 it was 402920, 409012, 409036, 409036 KiB. A settled still scheduled no further draws.

## Frame timing

At 1920×1080 the daemon trace recorded the following p50 / p95 values in milliseconds. Intervals are differences between submission timestamps. Swap times measure the host call to present. Physical panel scanout was unavailable.

| Backend and phase | Interval | CPU submit | EGL swap |
|---|---:|---:|---:|
| Wayland fall | 16.69 / 17.27 | 0.18 / 0.57 | 0.10 / 0.21 |
| X11 fall | 16.53 / 17.46 | 0.14 / 0.35 | 0.09 / 0.16 |
| Wayland wipe to video | 16.66 / 17.31 | 0.26 / 0.76 | 0.09 / 0.16 |
| X11 wipe to video | 16.68 / 17.43 | 0.35 / 0.77 | 0.09 / 0.16 |
| Wayland steady video | 33.33 / 34.16 | 0.63 / 1.30 | 0.12 / 0.19 |
| X11 steady video including resize | 33.32 / 34.04 | 0.61 / 1.26 | 0.11 / 0.22 |

Both native tests recorded zero whole scheduling intervals lost. Through 6.6 seconds the 30 fps fixture advanced by at most one source frame per submitted frame on each backend, including both loops. The compositor may independently discard submissions.

The second offscreen run used 211 samples per effect with glFinish, no encoding and no frame cap sleeps. CPU percentages are relative to one core. Opening the source and preparing the first textures happen before measurement.

| 1080p test | Decode + draw p50 / p95 ms | Decode p95 ms | Draw p95 ms | CPU | Peak RSS KiB | Over 16.67 ms |
|---|---:|---:|---:|---:|---:|---:|
| Still fall | 0.039 / 0.066 | <0.001 | 0.066 | 99% | 280000 | 0 |
| Still wipe | 0.039 / 0.050 | <0.001 | 0.050 | 99% | 279824 | 0 |
| Fall to H.264 | 0.866 / 9.572 | 8.663 | 2.172 | 174% | 274204 | 1 |

The synchronous capture test exceeded 16.67 ms once on each run at the three-second rewind. The repeat measured 21.96 ms decoding and 0.78 ms drawing the first frame of the next loop. Increasing decoder threads to three, four and six did not eliminate this cost. The daemon uses a four-frame asynchronous queue and showed no skip there. On the Wayland trace the two loop intervals were 34.00 and 33.05 ms.

## Boundaries of the checks

Visual checks used the written storyboard, render captures, crops, and per-frame comparisons. The desktop visibility and input checks used a nested session. Generated captures and raw logs are not part of the repository. Physical monitor unplug, a standalone Xorg desktop, Hyprland runtime, long-duration endurance and other GPU/driver combinations remain unverified. The optional Lua file passed luac syntax checking.
