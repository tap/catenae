#!/bin/sh
# Copyright 2026 Timothy Place
#
# Builds model/kernel_check.cpp over the library's own headers, with multiply and add never fused
# and with them fused, by each compiler it finds, runs each build and saves what they print in
# model/out/kernel_check.txt. From docs/sketches/multiband:
#
#     model/kernel_check.sh
#
# CXX_LIST names the compilers (by default g++ and clang++-18, those of them on PATH); FUSED the
# flags of the fused builds (by default -ffp-contract=fast, with -mfma on x86-64, whose baseline
# has no fused multiply-add). The build tree is outside the repository, under SKETCH_BUILD (by
# default ${TMPDIR:-/tmp}/catenae-sketch-multiband), as build.sh's are.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
build=${SKETCH_BUILD:-${TMPDIR:-/tmp}/catenae-sketch-multiband}/model
compilers=${CXX_LIST:-g++ clang++-18}
case $(uname -m) in
    x86_64) fused_default="-ffp-contract=fast -mfma" ;;
    *) fused_default="-ffp-contract=fast" ;;
esac
fused=${FUSED:-$fused_default}

# The library's configuration header, as its build writes it: the boundary level, the host's
# flush-to-zero on, each sample type's own FFT.
mkdir -p "$build/config/catenae" "$here/out"
sed -e 's/@CATENAE_CONFIG_WRITER@/model\/kernel_check.sh/' \
    -e 's/@CATENAE_CHECKS_VALUE@/CATENAE_CHECKS_BOUNDARY/' \
    -e 's/@CATENAE_FLUSH_TO_ZERO_VALUE@/1/' \
    -e 's/@CATENAE_FFT_[A-Z0-9]*_VALUE@/CATENAE_FFT_OWN/' \
    "$root/tools/config/config.h.in" > "$build/config/catenae/config.h"

out="$here/out/kernel_check.txt"
{
    echo "The model's float32 figures on the library's kernels (catenae/detail/svf_kernel.h, biquad_kernel.h),"
    echo "by compiler, with multiply and add never fused (-ffp-contract=off) and fused ($fused)."
    echo "$(uname -m); the figures are this host's and these compilers'."
    echo
} > "$out"

for cxx in $compilers; do
    if ! command -v "$cxx" > /dev/null 2>&1; then
        echo "kernel_check.sh: no $cxx on PATH, left out" >&2
        continue
    fi
    for mode in off fused; do
        if [ "$mode" = off ]; then
            flags="-ffp-contract=off"
        else
            flags=$fused
        fi
        exe="$build/kernel_check_${cxx}_$mode"
        echo "$cxx $flags" >&2
        # shellcheck disable=SC2086
        "$cxx" -std=c++17 -O2 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Werror $flags \
            -I "$build/config" -I "$root/include" "$here/kernel_check.cpp" -o "$exe"
        {
            echo "== $("$cxx" --version | head -n 1), -O2 $flags"
            echo
            "$exe"
        } >> "$out"
    done
done
