#!/bin/sh
# Copyright 2026 Timothy Place
#
# Counts one key in a copy that apply.sh made, with the copy's own bench and scripts/icount.py:
#
#   ./run.sh COPY KEY [baseline|rows|small|code|probes ...]     KEY: host, m4-softfp, m4f, m33 or m55
#
#   baseline   the library's own rows, against the copy's bench/baselines.json: out/baseline-KEY.json
#   rows       the sketch's rows: out/counts-KEY.json; on the host sketchcheck runs first
#   small      at MinSizeRel, where every other count is Release: the crossover in a chain, stereo and mono,
#              the multibands, the bank and the meter, and the crossover and the bank with nothing asked
#              to be inlined: out/small-KEY.json
#   code       MinSizeRel: the code images' sections and symbols, the link-stage gate on each, and the
#              bytes of every type on the target: out/code-KEY.json, out/sizeof-KEY.txt (the host has
#              the last alone)
#   probes     MinSizeRel, a board: the size and stack probes by the copy's scripts/ceilings.py, which here
#              records its figures and gates none: out/probes-KEY.json
#
# All five by default, a board's. PLUGIN names the counting plugin for a board (tools/qemu_insn_plugin/insn_count.c,
# built as .github/workflows/bench.yml builds it); JOBS is the build's jobs, 4 by default. Keys do not
# share a directory, so they can run at once.
set -eu

[ $# -ge 2 ] || {
    echo "usage: ./run.sh COPY KEY [baseline|rows|small|code|probes ...]" >&2
    exit 2
}
here=$(cd "$(dirname "$0")" && pwd)
copy=$(cd "$1" && pwd)
key=$2
shift 2
if [ $# -eq 0 ]; then
    set -- baseline rows small code
    [ "$key" = host ] || set -- "$@" probes
fi
jobs=${JOBS:-4}
plugin=
case $key in
host) toolchain= ;;
m4-softfp) toolchain="-DCMAKE_TOOLCHAIN_FILE=$copy/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=OFF" ;;
m4f) toolchain="-DCMAKE_TOOLCHAIN_FILE=$copy/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON" ;;
m33) toolchain="-DCMAKE_TOOLCHAIN_FILE=$copy/cmake/arm-cortex-m33-mps2.cmake" ;;
m55) toolchain="-DCMAKE_TOOLCHAIN_FILE=$copy/cmake/arm-cortex-m55-mps3.cmake" ;;
*)
    echo "run.sh: no key $key" >&2
    exit 2
    ;;
esac
if [ "$key" != host ]; then
    [ -n "${PLUGIN:-}" ] || {
        echo "run.sh: PLUGIN names the counting plugin for $key" >&2
        exit 2
    }
    plugin="--plugin $PLUGIN"
fi
mkdir -p "$here/out"

# build TREE TYPE TARGET...
build() {
    tree=$1
    type=$2
    shift 2
    # shellcheck disable=SC2086
    [ -e "$tree/CMakeCache.txt" ] || cmake -S "$copy" -B "$tree" -DCMAKE_BUILD_TYPE="$type" $toolchain \
        -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON >"$tree.configure.log" 2>&1
    cmake --build "$tree" -j "$jobs" --target "$@" >"$tree.build.log" 2>&1 || {
        grep -E -m 20 'error|Error' "$tree.build.log" >&2 || tail -40 "$tree.build.log" >&2
        echo "run.sh: $tree did not build ($tree.build.log)" >&2
        exit 1
    }
}

library="recursive ramped_biquad_rest svf_1 svf_2 svf_4 multitap_truncated_f32 multitap_linear_f32
    multitap_hermite_f32 multitap_glide_truncated_f32 multitap_glide_linear_f32 multitap_glide_hermite_f32
    multitap_retime_f32"

for what in "$@"; do
    case $what in
    baseline)
        targets=
        for row in $library; do targets="$targets catenae_icount_$row"; done
        # shellcheck disable=SC2086
        build "$copy/build-$key" Release $targets
        rm -f "$here/out/baseline-$key.json"
        # shellcheck disable=SC2086
        python3 -B "$copy/scripts/icount.py" --key "$key" --build-dir "$copy/build-$key" --report-only \
            --record "$here/out/baseline-$key.json" $plugin
        ;;
    rows)
        if [ "$key" = host ]; then
            build "$copy/build-$key" Release sketchcheck
            "$copy/build-$key/bench/sketch/sketchcheck" | tee "$here/out/check-host.txt"
        fi
        build "$copy/build-$key" Release sketch_rows
        rm -f "$here/out/counts-$key.json"
        # shellcheck disable=SC2086
        python3 -B "$copy/scripts/icount.py" --key "$key" --build-dir "$copy/build-$key" --prefix catenae_sketch_ \
            --report-only --record "$here/out/counts-$key.json" $plugin
        ;;
    small)
        build "$copy/build-size-$key" MinSizeRel sketch_small
        rm -f "$here/out/small-$key.json"
        # shellcheck disable=SC2086
        python3 -B "$copy/scripts/icount.py" --key "$key" --build-dir "$copy/build-size-$key" --prefix catenae_sketch_ \
            --report-only --record "$here/out/small-$key.json" $plugin
        ;;
    code)
        build "$copy/build-size-$key" MinSizeRel sketch_images
        python3 -B "$here/code.py" "$copy" "$key"
        ;;
    probes)
        [ "$key" != host ] || {
            echo "run.sh: scripts/ceilings.py measures boards" >&2
            exit 2
        }
        build "$copy/build-size-$key" MinSizeRel sketch_probes
        # --update to a file of the copy's, since a figure with no ceiling is a failure and none is set here.
        rm -f "$here/out/probes-$key.json" "$copy/ceilings-$key.json"
        python3 -B "$copy/scripts/ceilings.py" measure --root "$copy/bench/sketch" --key "$key" \
            --build-dir "$copy/build-size-$key" --ceilings "$copy/ceilings-$key.json" --update \
            --record "$here/out/probes-$key.json"
        ;;
    *)
        echo "run.sh: $what is baseline, rows, small, code or probes" >&2
        exit 2
        ;;
    esac
done
