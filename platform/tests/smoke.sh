#!/usr/bin/env bash
# Run against an already active test compositor or private X display.
set -eu
cd "$(dirname "$0")/../.."
case "${1:-}" in
    wayland|x11) ;;
    *) echo 'Usage: platform/tests/smoke.sh wayland|x11' >&2; exit 2;;
esac
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
for xml in platform/protocols/*.xml; do
    name=$(basename "$xml" .xml)
    wayland-scanner client-header "$xml" "$build/$name-client-protocol.h"
    wayland-scanner private-code "$xml" "$build/$name-protocol.c"
    cc -c "$build/$name-protocol.c" -o "$build/$name.o"
done
c++ -Wall -Wextra -std=c++20 -Iinclude -I"$build" platform/desktop.cpp platform/x11.cpp platform/wayland.cpp platform/tests/native.cpp \
    "$build"/*.o $(pkg-config --cflags --libs x11 xext xrandr wayland-client wayland-egl epoxy egl) \
    -o "$build/native"
if [[ $1 == wayland ]]; then
    WAYLAND_DEBUG=client "$build/native" wayland 2>"$build/trace" || { tail -40 "$build/trace"; exit 1; }
    for req in 'get_layer_surface(.*0, "glyphfall")' 'set_anchor(15)' 'set_exclusive_zone(-1)' \
        'set_keyboard_interactivity(0)' 'set_input_region(wl_region' 'ack_configure(' 'frame(new id'; do
        grep -m1 "$req" "$build/trace"
    done
    awk '/ack_configure\(/ {ack=1} /\.attach\(wl_buffer/ {if(!ack) exit 1; seen=1} END {if(!seen) exit 1}' "$build/trace"
    if grep -Eq 'wl_region[#@][0-9]+\.add\(' "$build/trace"; then
        echo 'Input region unexpectedly populated' >&2
        exit 1
    fi
else
    c++ -std=c++20 platform/tests/check_x11.cpp -lX11 -lXext -o "$build/observer"
    "$build/observer" &
    observer=$!
    sleep 0.2
    "$build/native" x11
    wait "$observer"
fi
