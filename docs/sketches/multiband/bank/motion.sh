#!/bin/sh
# Copyright 2026 Timothy Place
#
# A band of the ramping bank that moves under a tone, on the stage, and beside the model.
#
#   bank/motion.sh       run from docs/sketches/multiband, after model/run.sh q9_bank_motion
#
# It builds the part as ./build.sh does (TESTS=0), runs bank/motion.cpp, some half a minute, into
# bank/out/motion.txt, and adds how far the 84 rows of its section A are from the same rows of
# model/out/q9_bank_motion.txt, a column at a time.
set -eu

here=$(cd "$(dirname "$0")/.." && pwd)
log=$(mktemp)
trap 'rm -f "$log"' EXIT
TESTS=0 "$here/build.sh" bank >"$log" 2>&1 || {
    cat "$log" >&2
    exit 1
}
out=$here/bank/out/motion.txt
"$("$here/build.sh" -t)/bank/sketch_bank_motion" >"$out"
awk '
    /^A[.]/ { inside = 1 }
    /^B[.]/ { inside = 0 }
    inside && /^(1 kHz|8 kHz|100 Hz|Q )/ && NF >= 13 {
        n = NF
        if (FNR == NR) { model[++m] = $0; next }
        ++s
        split(model[s], a, " ")
        for (i = 0; i < 8; ++i) {
            if (a[n - 8 + i + 1] == "") missing = 1
            d = a[n - 8 + i + 1] - $(n - 8 + i + 1)
            if (d < 0) d = -d
            if (d > most[i]) most[i] = d
        }
    }
    END {
        printf "\nSection A beside model/out/q9_bank_motion.txt: %d rows here and %d there; the most they differ by is ", s, m
        printf "%.2f dB in the jump, %.2f in the peak, %.2f over the louder rest and %d frames in the settling.\n",
               most[2], most[3], most[5], most[7]
        exit missing || s != m || s != 84
    }' "$here/model/out/q9_bank_motion.txt" "$out" >"$log"
cat "$log" >>"$out"
tail -2 "$out"
