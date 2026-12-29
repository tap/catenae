#!/bin/sh
# Copyright 2026 Timothy Place
#
# Writes what README.md and reading.md quote into out/, a file a command:
#
#   ./measure.sh BIN [NAME...]     BIN a scratch directory; NAME a file of out/ without .txt, or all
#
# All of it takes about an hour on four cores, `rest-lr16`, `step-lr16`, `rest-lr12` and `step-lr12` most of
# it. `cost` needs the Arm toolchain, qemu-system-arm and PLUGIN (cost.sh); peaks.py needs numpy.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin=${1:?a scratch directory}
shift
[ $# -gt 0 ] || set -- agree words exact reciprocal rest-lr4 rest-lr8 step-lr4 step-lr8 caps-lr4 caps-lr8 ramp-lr4 \
    ramp-lr8 turn-lr4 turn-lr8 play-lr4 play-lr8 error ramped flat quiet settle tails cost rest-lr12 rest-lr16 \
    step-lr12 step-lr16 ramp-lr12 error-lr12 error-lr16 tails-lr12 tails-lr16 mutants cost-ipa
export OPENBLAS_NUM_THREADS=1
mkdir -p "$here/out"
[ -x "$bin/floor" ] || "$here/build.sh" "$bin"
cd "$here"
for name in "$@"; do
    order=${name##*-lr}
    case $name in
    agree) set -- ./agree.sh "$bin" ;;
    words | exact | reciprocal) set -- python3 model.py "$name" ;;
    rest-*) set -- "$bin/rest" "$order" 60 ;;
    step-* | caps-* | ramp-* | turn-* | play-*) set -- python3 peaks.py "${name%%-*}" "$order" ;;
    error-* | tails-*) set -- "$bin/floor" "${name%%-*}" "$order" ;;
    ramped) set -- "$bin/floor" ramp ;;
    error | flat | quiet | settle | tails) set -- "$bin/floor" "$name" ;;
    cost) set -- ./cost.sh "$bin/cost" host m4f m4-softfp m33 m55 ;;
    cost-ipa) set -- env CXXFLAGS="-fno-ipa-cp -fno-ipa-sra" \
        ROWS="sketch_icount_lr4_2_steps_q4_27 sketch_icount_lr4_2_rest_q4_27" ./cost.sh "$bin/ipa2" host ;;
    mutants) set -- python3 mutants.py "$bin/kernel.lines" ;;
    *) exit 2 ;;
    esac
    "$@" >"$bin/$name.txt"
    mv "$bin/$name.txt" "$here/out/$name.txt"
done
