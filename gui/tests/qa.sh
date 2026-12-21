#!/usr/bin/env bash
# The only executable named glyphfall the test controller can start is this stub.
set -euo pipefail
sandbox=$(mktemp -d)
trap 'rm -rf -- "$sandbox"' EXIT
unset DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET DBUS_SESSION_BUS_ADDRESS XAUTHORITY
export HOME=$sandbox XDG_RUNTIME_DIR=$sandbox/run XDG_CONFIG_HOME=$sandbox/config
export XDG_STATE_HOME=$sandbox/state XDG_CACHE_HOME=$sandbox/cache XDG_DATA_HOME=$sandbox/data
export QT_QPA_PLATFORM=offscreen LIBGL_ALWAYS_SOFTWARE=1 EGL_PLATFORM=surfaceless
export GLYPHFALL_ROOT=$2
mkdir -m700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME" "$XDG_CONFIG_HOME/glyphfall"
cp "$1" "$sandbox/qa"
shift 2
cat >"$sandbox/glyphfall" <<'STUB'
#!/bin/sh
printf '%s\n' "$*" >> "$XDG_RUNTIME_DIR/starts"
STUB
chmod 700 "$sandbox/glyphfall"
cd "$sandbox"
./qa "$@"
