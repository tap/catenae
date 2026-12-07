#!/bin/sh
# The lead's checks for the audit of docs/design/fft_lengths.md (docs/audits/2026-12-07-fft-lengths-design.md),
# each the evidence behind a finding the record quotes as "lead". One argument runs one section:
# surface, make, cycles, counts, kaiser, seeds, trig21, image.
#
# Copyright 2026 Timothy Place
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
out=${TMPDIR:-/tmp}/catenae-fft-lengths-audit
mkdir -p "$out/cfg/catenae"
sed -e 's/@CATENAE_CONFIG_WRITER@/the audit/' -e 's/@CATENAE_CHECKS_VALUE@/CATENAE_CHECKS_BOUNDARY/' \
    -e 's/@CATENAE_FLUSH_TO_ZERO_VALUE@/1/' -e 's/@CATENAE_FFT_F[0-9]*_VALUE@/CATENAE_FFT_OWN/' \
    -e 's/@CATENAE_FFT_Q[0-9]*_VALUE@/CATENAE_FFT_OWN/' \
    "$root/tools/config/config.h.in" > "$out/cfg/catenae/config.h"
cxx=${CXX:-g++}
base="-std=gnu++17 -ffp-contract=off -fno-exceptions -fno-rtti"
limits="-fconstexpr-ops-limit=4294967295 -fconstexpr-loop-limit=1000000"
section=${1:-}
run() { [ -z "$section" ] || [ "$section" = "$1" ]; }

if run surface; then
    # Findings 1 and 2: section 6's rows applied as written, window.cpp unchanged.
    python3 "$here/audit_patch.py" "$root" "$out/patched"
    inc="-I$out/patched -I$out/cfg -I$root/src"
    "$cxx" $base -O2 $limits $inc -c "$root/src/window.cpp" -o "$out/window.o"
    "$cxx" $base -O2 $inc -c "$root/src/handler/trap.cpp" -o "$out/trap.o"
    "$cxx" $base -O2 $inc "$here/audit_surface.cpp" "$out/window.o" "$out/trap.o" -o "$out/surface"
    "$out/surface"
    if "$cxx" $base -O2 $inc -DAUDIT_Q31_PLAN "$here/audit_surface.cpp" "$out/trap.o" -o "$out/q31" 2> "$out/q31.log"; then
        echo "surface: fft_fixed_plan<q31, 960> compiles and links"
    else
        echo "surface: fft_fixed_plan<q31, 960> compiles; the link fails: $(grep -o 'undefined reference to [^ ]*fft_tables[^ ]*' "$out/q31.log" | head -1)"
    fi
    "$cxx" $base -O2 $inc -DAUDIT_SCRATCH -c "$here/audit_surface.cpp" -o "$out/scratch.o"
    echo "surface: the STFT's call at 960 with a scratch references: $(nm -C "$out/scratch.o" | grep ' U ' | grep -o 'fft_plan<float>::run_[a-z]*([^)]*)\|fft_tables<float, 960ul>::values' | sort -u | tr '\n' ';')"
fi
if run make; then
    # Finding 2: what make()'s run-time fill links, today and with section 4's fill dispatched.
    inc="-I$out/cfg -I$root/include -I$root/src -I$here"
    for v in today dispatch; do
        d=""; [ "$v" = dispatch ] && d=-DAUDIT_DISPATCH
        "$cxx" $base -Os -ffunction-sections -fdata-sections -Wl,--gc-sections $d $inc "$here/audit_make.cpp" -o "$out/make_$v"
        echo "make: $v, x86-64 -Os: $(size "$out/make_$v" | tail -1 | awk '{print $1}') bytes of text"
    done
fi
if run cycles || run counts; then
    python3 "$here/audit_checks.py" "$root" "$section"
fi
if run kaiser; then
    "$cxx" -std=gnu++17 -O2 "$here/audit_kaiser.cpp" -lquadmath -o "$out/kaiser"
    "$out/kaiser"
fi
if run seeds; then
    # Finding 9: the sketch's accuracy rows with three seeds at every length.
    sed 's/const unsigned seeds = n <= 4096u ? 3u : 1u;/const unsigned seeds = 3u;/' "$here/mixed.cpp" > "$out/mixed3.cpp"
    "$cxx" $base -O3 -I$out/cfg -I$root/include -I$root/src -I$here "$out/mixed3.cpp" -lquadmath -o "$out/mixed3"
    "$out/mixed3" accuracy | grep -E '^ +(7680|8192) '
fi
if run trig21; then
    # Finding 10: the trigonometry's sweep carried to 2^21, where square-root Hann's 2N grid reaches.
    sed 's/accuracy(f, 20);/accuracy(f, 21);/' "$here/trig.cpp" > "$out/trig21.cpp"
    "$cxx" $base -O3 -I$out/cfg -I$root/include -I$root/src -I$here "$out/trig21.cpp" -lquadmath -o "$out/trig21"
    "$out/trig21" trig | grep '^accuracy'
fi
if run image; then
    # Finding 6: the image the new tests would join, and what its comments record of the M55's code.
    for t in test_fft.cpp test_window.cpp test_stft.cpp; do
        echo "image: $t is listed at tests/CMakeLists.txt:$(grep -n "^ *$t\$" "$root/tests/CMakeLists.txt" | cut -d: -f1)," \
             "among the sources of $(grep -n 'catenae_add_gtest_executable(catenae_tests$' "$root/tests/CMakeLists.txt" | head -1)"
    done
    grep -n "M55's 2 MB" "$root/tests/CMakeLists.txt" | sed 's/^/image: tests\/CMakeLists.txt:/'
    grep -n "max_constant = " "$root/tests/test_fft.cpp" | sed 's/^/image: tests\/test_fft.cpp:/'
fi
