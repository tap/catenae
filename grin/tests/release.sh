#!/bin/sh
# Copyright 2026 Timothy Place
# Linux release evidence. Missing toolchains and reference material are errors.
set -eu
reference=${1:?absolute OscTap reference checkout}
configured=${2:?absolute Catenae generated include directory}
cd "$(dirname "$0")/../.."
test "$(git -C "$reference" rev-parse HEAD)" = 7645f752f707060adcf535af9da6034395dfda24
test -z "$(git -C "$reference" status --porcelain --untracked-files=no)"
test -f "$configured/catenae/config.h"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
export PYTHONDONTWRITEBYTECODE=1
sh grin/tests/run.sh
sh grin/tests/battery.sh
sh grin/tests/codec.sh "$reference"
sh grin/tests/components.sh
sh grin/tests/breakout.sh
sh grin/audits/probes/run.sh
python3 grin/tests/python_osc.py
sh grin/fuzz/run.sh smoke
CXX="${FUZZ_CXX:-clang++}" sh grin/fuzz/run.sh campaign
sh grin/integration/run.sh "$configured"
sh grin/integration/rt/run.sh "$configured"
sh grin/bench/sweep.sh > "$d/sweep.csv"
cut -d, -f1-4,6 "$d/sweep.csv" > "$d/actual"
cut -d, -f1-4,6 grin/bench/sweep.csv > "$d/expected"
diff -u "$d/expected" "$d/actual"
sh grin/embedded/verify.sh
python3 grin/embedded/measure.py > "$d/elf.csv"
diff -u grin/embedded/results.csv "$d/elf.csv"
python3 grin/embedded/measure.py --wasm > "$d/wasm.csv"
diff -u grin/embedded/wasm.csv "$d/wasm.csv"
python3 grin/embedded/measure.py --transfers > "$d/transfers.csv"
diff -u grin/embedded/transfers.csv "$d/transfers.csv"
python3 grin/embedded/measure.py --transfers --wasm > "$d/transfers_wasm.csv"
diff -u grin/embedded/transfers_wasm.csv "$d/transfers_wasm.csv"
NO_PROXY=127.0.0.1,::1 python3 -m unittest -v grin.hosted.test_hosted
python3 grin/examples/loopback.py --export "$d/mixer.json"
cmp "$d/mixer.json" grin/examples/mixer.json
python3 grin/bindings/check.py --require-all
cmake -S grin/devices/pico -B "$d/pico"
cmake --build "$d/pico"
ctest --test-dir "$d/pico" --output-on-failure
python3 grin/devices/check.py --jvm
sh grin/devices/controller/apk.sh "$d/trace.apk"
cmake -S grin/devices/pico -B "$d/board" -DGRIN_PICO_FIRMWARE=ON
cmake --build "$d/board" --target grin_pico
echo "Linux software checks passed. Hardware qualification is separate."
