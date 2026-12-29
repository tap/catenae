#!/bin/sh
# Copyright 2026 Timothy Place
#
# Writes what README.md and reading.md quote into out/, a file a command:
#
#   ./measure.sh BIN [NAME...]     BIN a scratch directory; NAME a file of out/ without .txt, or all
#
# All of it takes some hours, the climbs most of them: `step`, `caps`, `ramp`, `turn`, `play` and `held` work again
# the moves that the `climb-*` of out/ found. `cost` needs the Arm toolchain, qemu-system-arm and PLUGIN (cost.sh);
# peaks.py needs numpy.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin=${1:?a scratch directory}
shift
[ $# -gt 0 ] || set -- agree words exact reciprocal rest-lr4 rest-lr8 climb-step-lr4 climb-step-lr8 climb-caps-lr4 \
    climb-caps-lr8 climb-ramp-lr4 climb-ramp-lr8 climb-turn-lr4 climb-turn-lr8 climb-turn-caps-lr4 \
    climb-turn-caps-lr8 climb-turn-ramp-lr4 climb-turn-ramp-lr8 step-lr4 step-lr8 held held-turn first-lr4 \
    first-lr8 caps-lr4 caps-lr8 ramp-lr4 ramp-lr8 turn-lr4 turn-lr8 play-lr4 play-lr8 error ramped \
    flat quiet settle tails cost cost-ipa mutants rest-lr12 rest-lr16 climb-step-lr12 climb-step-lr16 \
    step-lr12 step-lr16 ramp-lr12 error-lr12 error-lr16 tails-lr12 tails-lr16
counts="2 3 4 5 6 7 8 9 10 11 12 13 14 15 16"
export OPENBLAS_NUM_THREADS=1
mkdir -p "$here/out"
[ -x "$bin/floor" ] || "$here/build.sh" "$bin"
cd "$here"
for name in "$@"; do
    order=${name##*-lr}
    case $name in
    agree) set -- ./agree.sh "$bin" ;;
    words | exact | reciprocal) set -- python3 model.py "$name" ;;
    rest-lr[48]) set -- "$bin/rest" "$order" 1000 ;;
    rest-*) set -- "$bin/rest" "$order" 60 ;;
    climb-step-lr[48]) set -- "$bin/climb" "$order" 0 0.49 1000 64000 $counts ;;
    climb-step-*) set -- "$bin/climb" "$order" 0 0.49 500 32000 $counts ;;
    climb-caps-*) set -- "$bin/climb" "$order" 0 0.4167 500 32000 $counts ;;
    climb-ramp-*) set -- sh -c "'$bin/climb' $order 64 0.49 100 3200 $counts
        '$bin/climb' $order 480 0.49 50 1600 $counts" ;;
    climb-turn-lr4) set -- sh -c "for e in 1 3 16 32 64 128; do '$bin/climb' 4 0/\$e 0.49 100 800 2 3 4 5 6 7 8 9
        '$bin/climb' 4 0/\$e 0.49 20 40 10 11 12 13 14 15 16; done" ;;
    climb-turn-lr8) set -- sh -c "for e in 1 3 16 32 64 128; do '$bin/climb' 8 0/\$e 0.49 100 800 2 3 4 5 6
        '$bin/climb' 8 0/\$e 0.49 20 40 7
        if [ \$e -ge 64 ]; then steps='20 40'; else steps='0 0'; fi
        '$bin/climb' 8 0/\$e 0.49 \$steps 8 9 10 11 12 13 14 15 16; done" ;;
    climb-turn-caps-*) set -- sh -c "for e in 1 16 64; do '$bin/climb' $order 0/\$e 0.4167 0 0 $counts; done" ;;
    climb-turn-ramp-*)
        case $order in 4) short=$counts list= ;; *) short="2 3 4 5 6 7" list="8 9 10 11 12 13 14 15 16" ;; esac
        set -- sh -c "for r in 64/64 480/64; do '$bin/climb' $order \$r 0.49 20 40 $short
            [ -z '$list' ] || '$bin/climb' $order \$r 0.49 0 0 $list; done
            '$bin/climb' $order 480/480 0.49 0 0 $counts" ;;
    held) set -- sh -c "for o in 4 8; do echo LR\$o; sed -n '/bands state/{N;p;}' out/climb-step-lr\$o.txt; done |
        '$bin/held' 1 4000" ;;
    held-turn) set -- sh -c "for o in 4 8; do echo LR\$o; sed -n '/bands state/{N;p;}' out/climb-turn-lr\$o.txt; done |
        '$bin/held' 1 400" ;;
    step-* | first-* | caps-* | ramp-* | turn-* | play-*) set -- python3 peaks.py "${name%%-*}" "$order" ;;
    error-* | tails-*) set -- "$bin/floor" "${name%%-*}" "$order" ;;
    ramped) set -- "$bin/floor" ramp ;;
    error | flat | quiet | settle | tails) set -- "$bin/floor" "$name" ;;
    cost) set -- ./cost.sh "$bin/cost" host m4f m4-softfp m33 m55 ;;
    cost-ipa) set -- env CXXFLAGS="-fno-ipa-cp -fno-ipa-sra" \
        ROWS="$(printf 'sketch_icount_lr4_2_%s_q4_27 ' steps rest mono_steps mono_rest)" ./cost.sh "$bin/ipa2" host ;;
    mutants) set -- python3 mutants.py "$bin/kernel.lines" ;;
    *) exit 2 ;;
    esac
    "$@" >"$bin/$name.txt"
    mv "$bin/$name.txt" "$here/out/$name.txt"
done
