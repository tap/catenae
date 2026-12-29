#!/bin/sh
# Copyright 2026 Timothy Place
#
# The seam's proof that the sketch's build stands: from nothing, in trees of its own, it runs
# "./build.sh seam" at each check level with each compiler on the host, or on a board at each
# level, and writes what CTest answered to seam/out/proof-KEY.txt.
#
#   seam/prove.sh [-B DIR] [KEY...]     KEY is host (the default), m4-softfp, m4f, m33 or m55
#
# The trees are DIR/proof, removed first; DIR is build.sh's (SKETCH_BUILD). Each run also records
# the tests' printed numbers (seam/out/tests-<tree>.txt), and on the host it checks that the
# committed tables are the generator's.
set -eu

here=$(cd "$(dirname "$0")/.." && pwd)
build=${SKETCH_BUILD:-${TMPDIR:-/tmp}/catenae-sketch-multiband}
if [ "${1:-}" = -B ]; then
    build=$2
    shift 2
fi
[ $# -gt 0 ] || set -- host
proof=$build/proof
log=$build/proof.log
mkdir -p "$build"

# One run of build.sh, its settings in the environment; the line CTest sums up with goes to $out.
one() {
    title=$1
    start=$(date +%s)
    if "$here/build.sh" -B "$proof" seam >"$log" 2>&1; then
        verdict=built
    else
        verdict="FAILED (build.sh returned an error)"
    fi
    echo "$title: $(($(date +%s) - start)) s" >&2
    {
        echo "$title, from nothing: $verdict"
        grep -E "tests (passed|failed)" "$log" | sed 's/^/    /' || true
        grep -E "^ *[0-9]+/[0-9]+ Test +#[0-9]+: (seam\.(link_gate|float_probe)|sketch_seam)" "$log" |
            sed -E 's/ +[0-9.]+ sec$//; s/^ *[0-9]+\/[0-9]+ Test +#[0-9]+: /    /' | sort -u || true
    } >>"$out"
    [ "$verdict" = built ]
}

status=0
for key in "$@"; do
    out=$here/seam/out/proof-$key.txt
    mkdir -p "$here/seam/out"
    : >"$out"
    rm -rf "$proof"
    if [ "$key" = host ]; then
        python3 "$here/seam/make_tables.py" --check >>"$out" || status=1
        for compiler in g++ clang++-18; do
            echo "$compiler: $($compiler --version | head -1)" >>"$out"
            for level in boundary audit; do
                KEY=host CXX=$compiler LEVEL=$level RECORD=1 one "host, $compiler, $level" || status=1
            done
        done
    else
        echo "arm-none-eabi-g++: $(arm-none-eabi-g++ --version | head -1)" >>"$out"
        echo "qemu-system-arm: $(qemu-system-arm --version | head -1)" >>"$out"
        for level in boundary audit; do
            KEY=$key LEVEL=$level RECORD=1 one "$key, $level" || status=1
        done
    fi
    cat "$out"
done
exit $status
