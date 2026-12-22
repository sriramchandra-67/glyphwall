#!/usr/bin/env bash
# Run on a Linux host with all CLI and picker dependencies and desktop OpenGL 4.3.
set -euo pipefail
cd "$(dirname "$0")/.."
base=fba783efd078a790011953ab6a812868640e30b0
mkdir -- "${1:?Pass a new directory for builds and evidence}"
out=$(realpath "$1")
mkdir "$out/original"
git archive "$base" | tar -x -C "$out/original"
for revision in original current; do
    src=$PWD
    options=()
    if [[ $revision == original ]]; then
        src=$out/original
        options+=(--legacy)
    fi
    for gui in OFF ON; do
        build="$out/$revision-$gui"
        cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DBUILD_TESTING=ON -DGLYPHFALL_BUILD_GUI="$gui"
        cmake --build "$build" -j "${JOBS:-4}"
        ctest --test-dir "$build" --output-on-failure
    done
    python3 tests/parity.py capture "$out/$revision-OFF/glyphfall" "$out/$revision-frames" \
        --root "$src" "${options[@]}"
done
python3 tests/parity.py compare "$out/original-frames" "$out/current-frames"
