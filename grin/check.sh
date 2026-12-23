#!/bin/sh
# Copyright 2026 Timothy Place
# Linux x86-64 with GCC. Work only in a temporary build directory.
set -eu
grin=$(cd "${1:?absolute path to the pinned GRIN checkout}" && pwd)
cd "$(dirname "$0")/.."
if [ "$(git -C "$grin" rev-parse HEAD)" != "$(cat grin/REVISION)" ] ||
   [ -n "$(git -C "$grin" status --porcelain)" ]; then
    echo "Expected a clean checkout of GRIN at $(cat grin/REVISION)" >&2
    exit 1
fi
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
run_consumer() {
    dest=$1
    shift
    cmake -S . -B "$dest" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
        -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_CAPI=OFF "$@"
    cmake --build "$dest" --target grin_clock_test grin_playback grin_system --parallel 4
    ctest --test-dir "$dest" -R '^grin_' --output-on-failure --no-tests=error
}
run_consumer "$d/from-source" -DCATENAE_GRIN_SOURCE_DIR="$grin" -DCATENAE_CHECKS=boundary
cmake -S "$grin" -B "$d/package" -DCMAKE_BUILD_TYPE=Release -DGRIN_BUILD_TESTS=OFF \
    -DGRIN_BUILD_TUTORIAL=OFF -DGRIN_AUDIT=ON
cmake --build "$d/package" --parallel 4
cmake --install "$d/package" --prefix "$d/prefix"
run_consumer "$d/from-install" -DCATENAE_GRIN_INSTALL_DIR="$d/prefix" -DCATENAE_CHECKS=audit
sh grin/integration/rt/run.sh "$d/from-source/generated/include" "$grin"
