#!/bin/sh
# Copyright 2026 Timothy Place
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
mode=${1:-smoke}
case "$mode" in
    smoke) compiler=${CXX:-g++} ;;
    campaign) compiler=${CXX:-clang++} ;;
    zig) compiler=${CXX:-g++}
        : "${ZIG:?Set ZIG to the Zig executable}" "${FUZZ_RUNTIME:?Set FUZZ_RUNTIME to the test runtime}" ;;
    *) echo "Expected smoke, campaign or zig" >&2; exit 1 ;;
esac
flags="-std=c++17 -Iinclude -fno-rtti -fno-exceptions -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
sources="src/osc.cpp src/framing.cpp src/interface.cpp src/foundation.cpp"
if [ "$mode" != smoke ]; then
    "$compiler" $flags -no-pie $sources fuzz/packet.cpp fuzz/smoke.cpp -o "$d/init"
    mkdir "$d/seeds"
    (cd "$d/seeds"; "$d/init" --seeds)
fi
if [ "$mode" = zig ]; then
    mkdir "$d/lib"
    for src in $sources; do
        "$ZIG" c++ $flags -fsanitize=fuzzer-no-link -c "$src" -o "$d/lib/${src##*/}.o"
    done
fi
for target in packet traversal framing routing; do
    if [ "$mode" = smoke ]; then
        "$compiler" $flags -no-pie $sources "fuzz/$target.cpp" fuzz/smoke.cpp -o "$d/$target"
        "$d/$target"
    else
        if [ "$mode" = zig ]; then
            "$ZIG" c++ $flags -fsanitize=fuzzer-no-link -c "fuzz/$target.cpp" -o "$d/case.o"
            "$compiler" -std=c++17 -no-pie -Iinclude -Dgrin_fuzzer_main=LLVMFuzzerRunDriver \
                fuzz/driver.cpp "$d/case.o" "$d/lib/"*.o "$FUZZ_RUNTIME" -o "$d/$target"
        else
            "$compiler" $flags -Dgrin_fuzz_input=LLVMFuzzerTestOneInput -fsanitize=fuzzer \
                $sources "fuzz/$target.cpp" -o "$d/$target"
        fi
        cp -r "$d/seeds" "$d/$target-input"
        size=1024
        if [ "$target" = routing ]; then size=64; fi
        "$d/$target" -seed=1196575054 -runs=100000 -max_len=$size -timeout=5 \
            -artifact_prefix="${TMPDIR:-/tmp}/grin-$target-" "$d/$target-input"
    fi
    echo "$mode passed for $target"
done
