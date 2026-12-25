#!/bin/sh
# Copyright 2026 Timothy Place
#
# Counts a part's workloads with catenae's own instrument, scripts/icount.py (bench/README.md):
# executed instructions, exact and the same on every run, under callgrind on the host and under
# QEMU's counting plugin on a board.
#
#   ./count.sh [-B DIR] PART [KEY...]   KEY is host (the default), m4-softfp, m4f, m33 or m55
#
# For each key it builds the part's workloads (build.sh, at the boundary level and in Release, as
# the ratchet's are built on every key) and counts every sketch_icount_* the part has, gating
# nothing. What it prints it also writes to PART/out/icount-KEY.txt, and the counts and checksums
# to PART/out/icount-KEY.json. There is no Hexagon toolchain here, so no Hexagon key.
#
#   PLUGIN         the counting plugin, for a board: tools/qemu_insn_plugin/insn_count.c built as
#                  .github/workflows/bench.yml builds it
#   SKETCH_BUILD, CXX, CATENAE_ROOT, GTEST_SOURCE, JOBS    as build.sh reads them
set -eu

here=$(cd "$(dirname "$0")" && pwd)
build=${SKETCH_BUILD:-${TMPDIR:-/tmp}/catenae-sketch-multiband}
if [ "${1:-}" = -B ]; then
    build=$2
    shift 2
fi
[ $# -gt 0 ] || {
    echo "usage: ./count.sh [-B DIR] PART [KEY...]" >&2
    exit 2
}
part=$1
shift
[ $# -gt 0 ] || set -- host
root=${CATENAE_ROOT:-$(cd "$here/../../.." && pwd)}

for key in "$@"; do
    plugin=
    if [ "$key" != host ]; then
        [ -n "${PLUGIN:-}" ] || {
            echo "count.sh: PLUGIN names the counting plugin for $key (see the comment above)" >&2
            exit 2
        }
        plugin="--plugin $PLUGIN"
    fi
    KEY=$key TYPE=Release LEVEL=boundary TESTS=0 "$here/build.sh" -B "$build" "$part"
    tree=$(KEY=$key TYPE=Release LEVEL=boundary "$here/build.sh" -B "$build" -t)
    mkdir -p "$here/$part/out"
    # shellcheck disable=SC2086
    python3 "$root/scripts/icount.py" --key "$key" --build-dir "$tree/icount/$part" --prefix sketch_icount_ \
        --report-only --record "$here/$part/out/icount-$key.json" $plugin | tee "$here/$part/out/icount-$key.txt"
done
