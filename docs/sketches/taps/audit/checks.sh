#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/taps/audit): builds and runs the lead's checks behind
# docs/audits/2026-12-18-taps-design.md.
#   checks.sh PATCHED [OUT [CATTOOLS]]
# PATCHED is a checkout of catenae at 130985f with docs/sketches/taps/as_audited/line.patch applied and its
# library built in PATCHED/build (cmake -S . -B build -DCMAKE_BUILD_TYPE=Release; the targets
# catenae and catenae_trap_handler). OUT is where the binaries go (default: a temporary directory).
# CATTOOLS is a clone of CatTools that holds 70105a4; with it the last section reads that commit.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
patched=$1
out=${2:-$(mktemp -d)}
flags="-std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti -I$patched/include -I$patched/build/generated/include -I$here/../as_audited"
libs="$patched/build/libcatenae.a $patched/src/handler/trap.cpp"
g++ $flags "$here/lead.cpp" $libs -o "$out/lead"
"$out/lead"
clang++ $flags -g -fsanitize=address,undefined "$here/lead.cpp" $libs -o "$out/lead_san"
"$out/lead_san" outside 2>&1 | grep -E "^outside|^  bound|ERROR: AddressSanitizer|^(READ|WRITE) of size|no report" || true
"$out/lead_san" overflow 2>&1 | grep -E "^overflow|runtime error|^  feedback_delay" | sed "s|$patched/||" || true
"$out/lead" overflow
cattools=${3:-}
if [ -n "$cattools" ]; then
    echo "cattools"
    for f in scrub stammer diffuseur plate_reverb airport; do
        src=$(git -C "$cattools" show "70105a4:include/cattools/$f.h")
        printf '  %s.h at 70105a4: lines that name backing_value %s, lines that name Hermite %s, a loop held in its state %s\n' \
            "$f" "$(printf '%s\n' "$src" | grep -c 'backing_value')" "$(printf '%s\n' "$src" | grep -ci 'hermite')" \
            "$(printf '%s\n' "$src" | grep -c 'std::array<S, capacity>')"
    done
    git -C "$cattools" show 70105a4:include/cattools/stammer.h | grep -i -B1 'hermite' | sed 's|^/// |  stammer.h: |'
fi
