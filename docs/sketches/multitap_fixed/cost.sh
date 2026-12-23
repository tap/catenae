#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# What the held step costs catenae::feedback_delay gliding, in instructions, by callgrind.
#
#   docs/sketches/multitap_fixed/cost.sh BIN
#
# BIN holds build.sh's seven cost programs and its ten ratchet rows, all built with the ratchet's
# flags, -O3 -DNDEBUG. Two parts:
#
#   1  The ratchet's own two rows that glide in fixed point (bench/icount/feedback_delay_main.cpp,
#      feedback_delay_glide_q31 and _q15: stereo, Hermite, 64,000 frames, the designer and the reset
#      inside the count), counted as scripts/icount.py --target host counts them: inside
#      catenae_host_counted alone, in its environment (glibc's CPU dispatch pinned). The tree's
#      headers, the held step of held_step.patch, and the patch's variants clamped, speed and both.
#      The ratchet's tolerance is 3 % either way. bench/baselines.json's host figures are the CI
#      runner's GCC 13 and glibc; this host's count of the tree's headers is printed beside them.
#   2  cost.cpp's two workloads, 128,000 gliding frames each of one channel, by format and read: long
#      (a glide of 48,000 frames, sigma 11) and short (a glide of 7 frames, sigma -2, a design taken
#      up every 8 frames), counted inside mtf_counted alone: the same builds, and the patch's two
#      parts each alone. Every build prints one checksum, or the row says so.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
bin="${1:?usage: cost.sh BIN}"

tunables="$(cd "$root" && python3 -B -c 'import sys; sys.path.insert(0, "scripts"); import icount; print(icount.HOST_ENV["GLIBC_TUNABLES"])')"
baseline() {
    python3 -B -c 'import json, sys; print(json.load(open(sys.argv[1]))["host"][sys.argv[2]])' "$root/bench/baselines.json" "$1"
}
host_count() {
    env -i LD_BIND_NOW=1 GLIBC_TUNABLES="$tunables" "$(command -v valgrind)" --tool=callgrind \
        --toggle-collect=catenae_host_counted --callgrind-out-file=/dev/null "$@" 2>&1 | awk '/Collected/ {print $4}'
}
echo "1. The ratchet's rows (64,000 frames; callgrind's Ir inside catenae_host_counted, icount.py's environment):"
printf '%-26s %-8s %11s %9s %10s  %s\n' row build instructions 'of head' 'a frame' checksum
for pair in 9:feedback_delay_glide_q31 13:feedback_delay_glide_q15; do
    kind="${pair%%:*}"
    name="${pair#*:}"
    head=""
    for b in head held clamped speed both; do
        n="$(host_count "$bin/row_${b}_$kind")"
        sum="$("$bin/row_${b}_$kind" | sed 's/.*checksum=\([0-9a-f]*\).*/\1/')"
        if [ -z "$head" ]; then
            head="$n"
        fi
        awk -v name="$name" -v b="$b" -v n="$n" -v h="$head" -v sum="$sum" 'BEGIN {
            printf "%-26s %-8s %11d %+8.2f%% %+10.2f  %s%s\n", name, b, n, 100 * (n - h) / h, (n - h) / 64000, sum,
                   (100 * (n - h) / h > 3 || 100 * (n - h) / h < -3) ? "  past 3 %" : "" }'
    done
    echo "  bench/baselines.json, host, $name: $(baseline "$name")"
done
echo

builds=(head held move error clamped speed both)
count() {
    valgrind --tool=callgrind --toggle-collect=mtf_counted --callgrind-out-file=/dev/null "$@" 2>&1 \
        | awk '/Collected/ {print $4}'
}
part=2
for workload in long short; do
    echo "$part. cost.cpp, $workload: instructions inside the 128,000 gliding frames (callgrind's Ir):"
    printf '%-6s %-9s %11s %11s %11s %11s %11s %11s %11s  %s\n' format read head held 'move alone' 'error alone' clamped speed both checksum
    rows=()
    for format in q15 q31 q4_27; do
        for read in truncated linear hermite; do
            sums=""
            counts=()
            for b in "${builds[@]}"; do
                sum="$("$bin/cost_$b" "$format" "$read" "$workload" | sed 's/.*checksum \([0-9a-f]*\).*/\1/')"
                case "$sums" in "") sums="$sum" ;; "$sum") ;; *) sums="DIFFERENT" ;; esac
                counts+=("$(count "$bin/cost_$b" "$format" "$read" "$workload")")
            done
            printf '%-6s %-9s %11s %11s %11s %11s %11s %11s %11s  %s\n' "$format" "$read" "${counts[@]}" "$sums"
            rows+=("$format $read ${counts[*]}")
        done
    done
    echo
    echo "   A frame, and what each build adds to the tree's (instructions a frame, and per cent):"
    printf '%-6s %-9s %8s %15s %15s %15s %15s %15s %15s\n' format read head held 'move alone' 'error alone' clamped speed both
    for row in "${rows[@]}"; do
        echo "$row" | awk '{
            printf "%-6s %-9s %8.2f", $1, $2, $3 / 128000
            for (i = 4; i <= 9; ++i) printf " %+7.2f %+6.2f%%", ($i - $3) / 128000, 100 * ($i - $3) / $3
            printf "\n" }'
    done
    echo
    part=$((part + 1))
done
