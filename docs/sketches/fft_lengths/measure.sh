#!/bin/sh
# Builds the sketch and prints what docs/design/fft_lengths.md quotes. One argument runs one
# section. The design as proposed and audited: trig, lengths, accuracy, speed, compile (mixed.cpp,
# tables.cpp), with POCKETFFT=DIR naming a checkout of PocketFFT's C++ branch (pocketfft_hdronly.h)
# for speed to time it too. The design as revised after the audit: modules, constants, cycles,
# sizes, inplace, floor, inplace_speed (inplace.cpp), counts (under valgrind's callgrind), stack
# (stack_inplace.cpp) and form (tables_form.cpp, under GCC and clang++-18 or CLANG=).
#
# Copyright 2026 Timothy Place
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
out=${TMPDIR:-/tmp}/catenae-fft-lengths
mkdir -p "$out/catenae"
# The library's configuration as a default build writes it: boundary, flush-to-zero on, the
# own engines for every format.
sed -e 's/@CATENAE_CONFIG_WRITER@/the sketch/' -e 's/@CATENAE_CHECKS_VALUE@/CATENAE_CHECKS_BOUNDARY/' \
    -e 's/@CATENAE_FLUSH_TO_ZERO_VALUE@/1/' -e 's/@CATENAE_FFT_F[0-9]*_VALUE@/CATENAE_FFT_OWN/' \
    -e 's/@CATENAE_FFT_Q[0-9]*_VALUE@/CATENAE_FFT_OWN/' \
    "$root/tools/config/config.h.in" > "$out/catenae/config.h"
cxx=${CXX:-g++}
flags="-std=gnu++17 -O3 -ffp-contract=off -fno-exceptions -fno-rtti -Wall -Wextra -I$out -I$root/include -I$root/src -I$here"
section=${1:-}
if [ -z "$section" ] || [ "$section" = trig ]; then
    "$cxx" $flags "$here/trig.cpp" -lquadmath -o "$out/trig"
    "$out/trig" trig
fi
if [ -z "$section" ] || [ "$section" = compile ]; then
    # The core's constant tables at their own limits (cmake/catenae_flags.cmake), against the new
    # lengths' in tables.cpp; seconds of wall time, so a loaded host prints more.
    limits="-fconstexpr-ops-limit=4294967295 -fconstexpr-loop-limit=1000000"
    case "$("$cxx" --version | head -1)" in *clang*) limits="-fconstexpr-steps=2000000000" ;; esac
    for file in "$root/src/fft.cpp" "$here/tables.cpp"; do
        start=$(date +%s.%N)
        "$cxx" $flags $limits -c "$file" -o "$out/table.o"
        stop=$(date +%s.%N)
        echo "compile: $(basename "$file") $(echo "$stop - $start" | bc) s, $(size "$out/table.o" | tail -1 | awk '{print $1 + $2}') bytes of text and data"
    done
    start=$(date +%s.%N)
    "$cxx" $flags $limits -DSKETCH_TO_16384 -c "$here/tables.cpp" -o "$out/table.o"
    stop=$(date +%s.%N)
    echo "compile: tables.cpp to 16384 only $(echo "$stop - $start" | bc) s, $(size "$out/table.o" | tail -1 | awk '{print $1 + $2}') bytes of text and data"
fi
if [ -z "$section" ] || [ "$section" = lengths ] || [ "$section" = accuracy ] || [ "$section" = speed ]; then
    pf=""
    if [ -n "${POCKETFFT:-}" ]; then
        pf="-DSKETCH_POCKETFFT -DPOCKETFFT_NO_EXCEPTIONS -DPOCKETFFT_NO_MULTITHREADING -isystem $POCKETFFT"
    fi
    "$cxx" $flags $pf "$here/mixed.cpp" -lquadmath -o "$out/mixed"
    "$out/mixed" $section
fi
case "${section:-all}" in all|modules|constants|cycles|sizes|inplace|floor|inplace_speed|counts)
    "$cxx" $flags -fopenmp "$here/inplace.cpp" -lquadmath -o "$out/inplace" ;;
esac
for s in modules constants cycles sizes inplace floor inplace_speed; do
    if [ -z "$section" ] || [ "$section" = "$s" ]; then
        "$out/inplace" "$s"
    fi
done
if [ -z "$section" ] || [ "$section" = counts ]; then
    # Instructions per forward under callgrind (the ratchet's host measure): reps 101 less reps 1.
    ir() { valgrind --tool=callgrind --callgrind-out-file=/dev/null "$out/inplace" count "$@" 2>&1 | sed -n 's/.*Collected : //p'; }
    per() { a=$(ir "$1" "$2" "$3" 1); b=$(ir "$1" "$2" "$3" 101); echo $(( (b - a) / 100 )); }
    for t in float double; do
        for n in 120 240 480 960 1920 3840 7680; do
            p=1; while [ $p -lt "$n" ]; do p=$((p * 2)); done
            i=$(per inplace $t $n); s=$(per scratch $t $n); o=$(per inplace $t $p)
            awk -v t=$t -v n=$n -v p=$p -v i="$i" -v s="$s" -v o="$o" 'BEGIN {
                r = (o / (p * log(p) / log(2)));
                printf "counts %s: N = %5d: in place %7d, scratch %7d, %5d: %7d; per N log2 N to %d: in place %.2f, scratch %.2f\n",
                    t, n, i, s, p, o, p, (i / (n * log(n) / log(2))) / r, (s / (n * log(n) / log(2))) / r }'
        done
    done
fi
if [ -z "$section" ] || [ "$section" = stack ]; then
    # Each frame of the revised engine, -fstack-usage, the GCC legs' bound as an error's warning.
    for c in "$cxx" "${CLANG:-clang++-18}"; do
        for o in O3 O2 Os; do
            w=""; case "$("$c" --version | head -1)" in *clang*) ;; *) w="-Wstack-usage=512" ;; esac
            "$c" -std=gnu++17 -$o -ffp-contract=off -fno-exceptions -fno-rtti -fstack-usage $w -I$out -I$root/include \
                -I$root/src -I$here -c "$here/stack_inplace.cpp" -o "$out/stack.o" 2> "$out/stack.log"
            echo "stack: $(basename "$c") -$o: $(grep -c 'stack usage is' "$out/stack.log") frames over 512 bytes;" \
                "the largest of the engine's own: $(grep -i inplace_engine "$out/stack.su" | grep -v forward_scratch | awk -F'\t' '{print $2}' | sort -n | tail -1) B;" \
                "of any: $(awk -F'\t' '{print $2}' "$out/stack.su" | sort -n | tail -1) B"
        done
    done
fi
if [ -z "$section" ] || [ "$section" = form ]; then
    # The new tables to 16384, in the fixed-point tables' form and in today's, timed and compared.
    sums() { for sec in $(readelf -SW "$1" | grep -o '\.rodata\.[^ ]*' | sort -u); do
        objcopy -O binary --only-section="$sec" "$1" /dev/stdout | md5sum | sed "s|-|$sec|"; done | sort; }
    for c in "$cxx" "${CLANG:-clang++-18}"; do
        limits="-fconstexpr-ops-limit=4294967295 -fconstexpr-loop-limit=1000000"
        case "$("$c" --version | head -1)" in *clang*) limits="-fconstexpr-steps=2000000000" ;; esac
        for form in fixed library; do
            d=""; [ $form = library ] && d=-DSKETCH_LIBRARY_FORM
            start=$(date +%s.%N)
            "$c" -std=gnu++17 -O3 -ffp-contract=off -fno-exceptions -fno-rtti -fdata-sections $limits $d -I$out \
                -I$root/include -I$root/src -I$here -c "$here/tables_form.cpp" -o "$out/form_$form.o"
            stop=$(date +%s.%N)
            sums "$out/form_$form.o" > "$out/form_$form.sums"
            echo "form: $(basename "$c"), the $form tables' form: $(echo "$stop - $start" | bc) s," \
                 "$(size "$out/form_$form.o" | tail -1 | awk '{print $1 + $2}') bytes of text and data, $(wc -l < "$out/form_$form.sums") sections"
        done
        echo "form: $(basename "$c"): the two forms' sections the same in name and bytes: $(cmp -s "$out/form_fixed.sums" "$out/form_library.sums" && echo yes || echo no)"
    done
    awk 'BEGIN { s = 0; c = 0; for (f = 3; f <= 15; f += 2) { if (f != 3 && f != 5 && f != 15) continue;
        for (n = 8 * f; n <= 16384; n *= 2) { s += n / 8; c++ } }
        printf "form: %d lengths, %d first-octant angles evaluated once for both formats (%d when each format evaluates its own)\n", c, s, 2 * s }'
fi
