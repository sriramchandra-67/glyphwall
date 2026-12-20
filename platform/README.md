# Native surfaces

`auto` uses Wayland if WAYLAND_DISPLAY or WAYLAND_SOCKET is set, then X11
otherwise. A Wayland connection without zwlr_layer_shell_v1 fails explicitly.
An Xwayland window cannot act as a native layer-shell background.

Wayland discovery asks for a configure without attaching a buffer. Only outputs
chosen by the daemon receive buffers. The viewporter protocol maps each
upright, physical-resolution buffer to the configured logical area. Older
compositors without viewporter use integer buffer scale. Rotation and reflection
are left to the compositor. The vendored viewport XML is the stable protocol
copy distributed with Qt Wayland. Its notice is inside the file.

X11 uses a lowered override-redirect desktop window per active RandR output.
It requires SHAPE 1.1 for an empty input region. An existing desktop manager
with its own opaque desktop window can obscure the wallpaper. No other window
or root pixmap is changed.

## Native smoke tests

Use a private test session with the same compiler and libraries as Glyphfall.
These tests briefly display a blue background on the selected display.
Run from the source root.

```sh
platform/tests/smoke.sh wayland
platform/tests/smoke.sh x11
```

The first test checks layer and input requests, configure before attach and
frame callbacks. The second expects an isolated 24-bit X server at least
401×301, without an active window manager. It samples root pixels, checks an
ordinary window above the wallpaper, verifies the empty input shape and tests
for focus changes. Neither test injects input. To check real interaction in
an opt-in session, focus a terminal, type while the wallpaper changes, then
click the panel and the exposed desktop. Verify normal panel and desktop
actions. Reconfigure and remove an output and check that the remaining
wallpaper stays visible. Stop the daemon and verify the surfaces disappear.
