# Rendering and playback notes

- OpenGL 4.3 calls run on the event thread with an active EGL context. Destroy GPU objects before shutting down the context. Decoder workers pass immutable frames through a bounded queue; capture can decode synchronously for reproducible frame samples.
- The renderer calibrates glyph coverage using `fonts/mono.ttf`. A grid stays valid until its backing storage is reanalyzed, retained or reset. An interrupted switch snapshots the most recent complete composite as its outgoing image.
- Grid coordinates start at the top left. Media and atlas texture row zero is the top, while the output framebuffer starts at the bottom. Snapshot sampling accounts for that difference. Cells are twice as tall as they are wide.
- Wayland uses layer shell. The X11 backend creates a desktop window. EGL render state and the transition logic are shared. CMake generates Wayland bindings from the vendored XML files.
- See `glyphfall --help` for capture flags, or follow the [offscreen examples](../README.md#offscreen-demo-and-checks). Desktop clients talk to the daemon over the [local control protocol](../control/README.md).
