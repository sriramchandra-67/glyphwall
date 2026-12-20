#!/usr/bin/env bash
# Run the desktop integration suite in private virtual KWin or rootful Xwayland.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ $# -ne 3 || ! $1 =~ ^(x11|wayland)$ ]]; then
  echo 'Usage: tests/isolated.sh wayland|x11 BINARY FIXTURE_DIRECTORY' >&2
  exit 2
fi
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export HOME=$work XDG_RUNTIME_DIR=$work/run XDG_CONFIG_HOME=$work/config XDG_CACHE_HOME=$work/cache
export XDG_STATE_HOME=$work/state XDG_DATA_HOME=$work/data
mkdir -m700 "$XDG_RUNTIME_DIR"
unset WAYLAND_SOCKET WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS XAUTHORITY
dbus-run-session -- bash -eu -c '
  kwin_wayland --virtual --no-lockscreen --no-global-shortcuts --no-kactivities \
    --width 1280 --height 800 --socket glyph-test >"$HOME/kwin.log" 2>&1 &
  kwin=$!
  cleanup() {
      kill "$kwin" ${xpid:-} 2>/dev/null || true
      wait || true
  }
  trap cleanup EXIT
  export WAYLAND_DISPLAY=glyph-test
  for _ in {1..150}; do
    [[ -S $XDG_RUNTIME_DIR/$WAYLAND_DISPLAY ]] && break
    sleep .04
  done
  [[ -S $XDG_RUNTIME_DIR/$WAYLAND_DISPLAY ]] || { cat "$HOME/kwin.log"; exit 1; }
  if [[ $1 = x11 ]]; then
    Xwayland -displayfd 3 -geometry 1024x768 -nolisten tcp -noreset \
      3>"$HOME/display" >"$HOME/xwayland.log" 2>&1 &
    xpid=$!
    for _ in {1..150}; do
      [[ -s $HOME/display ]] && break
      sleep .04
    done
    [[ -s $HOME/display ]] || { cat "$HOME/xwayland.log"; exit 1; }
    export DISPLAY=:$(cat "$HOME/display")
  fi
  python tests/desktop.py "$2" "$3" "$1"
  platform/tests/smoke.sh "$1"
' glyph-test "$@"
