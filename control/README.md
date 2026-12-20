# Local control protocol v1

Connect to `$XDG_RUNTIME_DIR/glyphfall.sock` with AF_UNIX and SOCK_SEQPACKET. The socket is 0600 inside the user's private runtime directory. Send one UTF-8 JSON packet, read one reply, then close. Each direction is limited to 65,536 bytes. A client can use the CLI argument grammar without running a shell.

```json
{"version":1,"args":["set","/home/example/Pictures/blue lake.png","--transition","fall","--cols","320"]}
```

Use absolute paths over IPC. The CLI resolves relative paths before sending. Acceptable operations are set, playlist, next, prev, pause, resume, toggle, status and stop. Capture and daemon are process-local. Success replies contain `ok` or a status object. A selection reply includes a monotonically increasing request ID. Success means the first frame was prepared and committed for display. The next compositor callback can occur later. Superseded and failed requests return an `error` string. The CLI exits 0 for success, 2 for invalid syntax and 1 for operational errors.

Status lists the backend, GPU, pause flag, pending path, latest request ID, playlist directory, last error and per-output records. Each record includes the source, applied ID, output size, phase, effective width, PTS, measured frame rate, total frame submissions, missed scheduling intervals and recent swap time in milliseconds. A settled still reports zero fps. PTS wraps at media loop boundaries. A single pending selection is shared across clients.
