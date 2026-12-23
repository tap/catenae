#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# What the held step costs feedback_delay on the ratchet's five QEMU keys: the stage's fifteen
# ratchet rows, built as the ratchet builds them (Release, the key's toolchain file) and counted by
# scripts/icount.py --report-only, in HEAD's tree and in the four trees held_tree.sh makes.
#
#   docs/sketches/multitap_fixed/keys.sh BIN PLUGIN [KEY ...]
#
# BIN is measure.sh's scratch directory after its `held` step (BIN/held_tree*/tree are the patched
# trees); PLUGIN is tools/qemu_insn_plugin's libinsncount.so, built as scripts/icount.py builds it.
# A KEY is one of m33, m4f, m4-softfp, m55 and hexagon (all five by default); hexagon wants
# HEXAGON_TOOLCHAIN_ROOT set and a qemu-hexagon built with plugins on PATH, as bench/README.md says.
# One build tree a key: the variants differ in include/catenae/detail/glide.h and
# include/catenae/feedback_delay.h alone, so each is the two headers copied over HEAD's and built
# again. Two jobs at most. The counts are written to out/keys/KEY_VARIANT.json, as icount.py records
# them, and keys.py prints their table.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
bin="${1:?usage: keys.sh BIN PLUGIN [KEY ...]}"
plugin="${2:?usage: keys.sh BIN PLUGIN [KEY ...]}"
shift 2
bin="$(cd "$bin" && pwd)"
keys=("$@")
if [ "${#keys[@]}" -eq 0 ]; then
    keys=(m33 m4f m4-softfp m55 hexagon)
fi
out="$here/out/keys"
work="$bin/keys"
mkdir -p "$out" "$work"
export PYTHONDONTWRITEBYTECODE=1

rm -rf "$work/head"
mkdir -p "$work/head"
git -C "$root" archive HEAD | tar -x -C "$work/head"

headers=(include/catenae/detail/glide.h include/catenae/feedback_delay.h)
tree_of() { # VARIANT: the tree that holds its two headers
    case "$1" in
        head) echo "$work/head" ;;
        held) echo "$bin/held_tree/tree" ;;
        *) echo "$bin/held_tree_$1/tree" ;;
    esac
}

for key in "${keys[@]}"; do
    case "$key" in
        m33) args=(-DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake) ;;
        m4f) args=(-DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON) ;;
        m4-softfp) args=(-DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=OFF) ;;
        m55) args=(-DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m55-mps3.cmake) ;;
        hexagon) args=(-DCMAKE_TOOLCHAIN_FILE=cmake/hexagon-linux-musl.cmake) ;;
        *) echo "keys.sh: no key $key" >&2; exit 2 ;;
    esac
    tree="$work/tree-$key"
    build="$work/build-$key"
    rm -rf "$tree" "$build"
    cp -r "$work/head" "$tree"
    (cd "$tree" && cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release "${args[@]}" -DCATENAE_BUILD_TESTS=OFF \
        -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON > "$work/configure-$key.log" 2>&1)
    # shellcheck disable=SC2207
    targets=($(cmake --build "$build" --target help | grep -oE "catenae_icount_(callmax_design_)?feedback_delay[a-z0-9_]*" | sort -u))
    for variant in head held clamped speed both; do
        from="$(tree_of "$variant")"
        for h in "${headers[@]}"; do
            cp "$from/$h" "$tree/$h"
        done
        cmake --build "$build" -j2 --target "${targets[@]}" > "$work/build-$key-$variant.log" 2>&1
        for prefix in catenae_icount_feedback_delay catenae_icount_callmax_design_feedback_delay; do
            python3 "$root/scripts/icount.py" --key "$key" --build-dir "$build" --plugin "$plugin" --prefix "$prefix" \
                --report-only --record "$work/$key-$variant-$prefix.json" > "$work/count-$key-$variant-$prefix.log" 2>&1
        done
        python3 - "$key" "$work/$key-$variant-catenae_icount_feedback_delay.json" \
            "$work/$key-$variant-catenae_icount_callmax_design_feedback_delay.json" "$out/${key}_$variant.json" <<'PY'
import json, sys
key, rows, callmax, to = sys.argv[1:]
merged = {}  # icount.py records a row by what follows the prefix it was given
for path, stem in ((rows, "feedback_delay"), (callmax, "callmax_design_feedback_delay")):
    for name, row in json.load(open(path))[key].items():
        merged[stem + name] = row
json.dump({key: dict(sorted(merged.items()))}, open(to, "w"), indent=1, sort_keys=True)
open(to, "a").write("\n")
PY
        echo "$key $variant: counted"
    done
done
