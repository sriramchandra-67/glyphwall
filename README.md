# Glyphfall

**ASCII live wallpaper for Linux.** The old wallpaper falls away in colored letters. The next image appears in large glyphs, then sharpens into detail. Use a photo or a silent, looping video.

| Coarse stage | Settled detail |
| :---: | :---: |
| ![Large colored ASCII characters forming a red fish during the Fall transition](docs/assets/fall-coarse.png) | ![Smaller, denser ASCII characters in the settled red fish wallpaper](docs/assets/fall-settled.png) |

*Two frames rendered by Glyphfall from the bundled samples at 1.45 s and 2.80 s.*

Glyphfall is a native C++ command-line app. It renders with OpenGL and decodes video with FFmpeg. A settled still stops redrawing; videos follow the source timing up to the selected FPS cap.

## What works today

| | Status |
| --- | --- |
| **Wayland** | Needs `zwlr_layer_shell_v1`. Tested on Arch with Niri and in isolated KWin sessions. Existing wallpaper layers may cover it. Other desktop setups are not confirmed. |
| **X11** | Experimental. Tested in isolated Xwayland, not on a full Xorg desktop. |
| **GNOME Wayland / Windows** | No live wallpaper support in this version. |
| **Install** | Build from source. Requires desktop OpenGL 4.3. No GUI, installer, or background service is installed for you. |

## Build from source on Arch

The package commands are for machines missing dependencies. They require administrative privileges. A working EGL driver with desktop OpenGL 4.3 is required. The XML protocols are bundled with their notices.

```sh
sudo pacman -S --needed base-devel cmake ninja pkgconf wayland libglvnd libepoxy freetype2 ffmpeg libpng nlohmann-json libx11 libxext libxfixes libxrandr
# For the demo, fixture generation and Python checks
sudo pacman -S --needed python python-pillow
cmake --preset release
cmake --build --preset release
ctest --preset release
./build/glyphfall --help
```

The presets require CMake 3.21 or newer. A conventional build also works with `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release` and `cmake --build build -j6`. Rebuild after a major FFmpeg or other library upgrade. Build-tree binaries resolve assets from the source tree. Set `GLYPHFALL_ROOT` to the project directory to override this path.

## Try your first switch

In a terminal inside your graphical session, run this from the repository root:

```sh
./build/glyphfall daemon
```

In a **second terminal** in the same directory, set the first image, then run the second command to see the falling-letter transition:

```sh
./build/glyphfall set examples/media/landscape.png --transition none
./build/glyphfall set examples/media/scarlet.png --transition fall
```

To try a looping video with a different transition:

```sh
./build/glyphfall set examples/media/motion.mp4 --transition wipe --direction right-to-left
```

When you're done, run `./build/glyphfall stop` or press Ctrl+C in the daemon terminal.

## Controls and configuration

```sh
g=./build/glyphfall
"$g" set "$HOME/Pictures/dusk.jpg" --duration-ms 2800 --start-cols 80 --cols 320
"$g" set "$HOME/Videos/ocean.mp4" --fit contain --mono --fps 30
"$g" set "$HOME/Pictures/mist.webp" --output eDP-1 --transition none
"$g" playlist "$HOME/Wallpapers"
"$g" next
"$g" prev
"$g" pause
"$g" resume
"$g" toggle
```

- Use `status --json` to find actual output names. Omit `--output` for all outputs. Each all-output switch shares one source clock and seed. A returned monitor picks up the last all-output source at steady detail.
- Repeat the same path and settings for a no-op, or add `--replay`. A failed preparation leaves the current picture visible. A subsequent command can supersede one awaiting its first frame.
- A playlist starts with the first supported file in sorted filename order. It scans one directory level. The directory and current entry persist in `$XDG_STATE_HOME/glyphfall/playlist.json`, defaulting to `~/.local/state/glyphfall/playlist.json`. Use next or prev to step through the list, including after restarting.
- Inputs are local PNG, JPEG and static WebP or supported video streams in MP4, MKV and WebM. FFmpeg decodes in software with a bounded four-frame queue. The decoder handles orthogonal orientation, pixel aspect, YUV matrix and range. It rejects non-orthogonal display matrices and frames above 33,554,432 pixels. Playback loops the source as supplied. A cut between the last and first source pictures will remain visible.
- Copy [examples/config.json](examples/config.json) to `$XDG_CONFIG_HOME/glyphfall/config.json` or `~/.config/glyphfall/config.json` if desired. Precedence is client flags, daemon flags, saved JSON, defaults. Restart the daemon after editing. Capture uses its own explicit flags and built-in defaults.

| Setting | Behavior |
|---|---|
| `--transition fall` | Old glyphs and their colors travel down in uneven groups. The new image holds at coarse detail from 1.25 to 1.55 seconds, refines until 2.70 seconds and settles at 2.80 seconds. |
| `--transition wipe` | Staggered rows move across the screen. Set `--direction left-to-right` or `right-to-left`. |
| `--duration-ms` | 0–60000. Zero or `--transition none` jumps to final detail. Other durations scale the storyboard. |
| `--start-cols`, `--cols` | 8–1024 columns across the full picture. Start defaults to 80 and is capped at the target. Final defaults to rounded pixel width divided by six, clamped to 80–640. At 1920×1080 the five levels are 80, 120, 160, 240 and 320. |
| `--fit cover`, `--fit contain` | Center crop or letterbox, preserving the same composition at every level. |
| `--mono`, `--color`, `--spaces` | Use neutral ink, use source colors, or inspect the empty background. |
| `--fps`, `--seed` | Default cap 60, range 1–240. Steady playback follows source cadence up to the cap. Default seed 42, range 0–2147483647. |

<details>
<summary>Offscreen captures, troubleshooting, and development</summary>

## Offscreen captures and development

```sh
./demo
./build/glyphfall capture --from demo-out/fixtures/landscape.png \
  --to demo-out/fixtures/scarlet.png --dir build/inspection --size 1920x1080 --seed 42 \
  --times 0,0.20,0.55,0.85,1.25,1.45,1.90,2.25,2.70,2.80,3.50
media/tests/run.sh demo-out/fixtures
python tests/integration/check.py build/glyphfall demo-out/fixtures build/qa
python bench/run.py build/glyphfall demo-out/fixtures build/bench
```

The demo builds if needed, creates original fixtures and writes both directions as raw PNG sequences, a 60 fps movie, a full-frame sheet and 1:1 crops to `demo-out/` (about 460 MiB). Use a fresh destination, e.g. `./demo /tmp/my-glyphfall-demo`, to keep previous captures. Without `--times`, capture uses inclusive virtual time from zero through `--seconds` at the selected frame rate. Use `--old-time` to choose the outgoing video frame. Set `GLYPHFALL_REFINE_BLEND=1` for the alternate refinement comparison.

For isolated desktop testing with KWin, D-Bus and Xwayland available, run `tests/isolated.sh wayland build/glyphfall demo-out/fixtures` and the equivalent with `x11`. See [platform notes](platform/README.md) for direct smoke tests. For timing, start the daemon with `GLYPHFALL_TRACE=/tmp/glyphfall.csv` and after stopping it run `python bench/native.py /tmp/glyphfall.csv`.

## Integration and troubleshooting

- Use the same user and private `XDG_RUNTIME_DIR` (0700) in both terminals. A missing socket usually means the daemon has exited. Its terminal prints startup and driver errors.
- A native Wayland compositor must advertise `zwlr_layer_shell_v1`. Check `wayland-info | grep zwlr_layer_shell_v1` if wayland-utils is installed. An Xwayland session inside an incompatible compositor cannot supply a native Wayland background. For X11 use an Xorg session with SHAPE 1.1 and preferably RandR 1.3 or newer. Desktop icon managers can cover lowered windows.
- For automatic startup, add the absolute executable path followed by `daemon` to the session's startup commands. Bind `next`, `prev` and `toggle` through your window manager. [Optional Hyprland Lua example](examples/hyprland.lua) follows the [bind documentation](https://wiki.hypr.land/0.57.0/configuring/core/binds/) and [startup API](https://wiki.hypr.land/configuring/core/autostart/). Use absolute paths there if the binary is outside PATH.
- See the [control protocol](control/README.md), [rendering notes](docs/architecture.md), [visual checklist](visual/README.md), [benchmarks](docs/benchmarks.md), and [third-party notices](THIRD_PARTY_NOTICES.md).

</details>
