#!/bin/sh
# Copyright 2026 Timothy Place
#
# Runs the model: each script in turn, its table saved under model/out/. From
# docs/sketches/multiband:
#
#     model/run.sh                      # every script
#     model/run.sh q3_centres q7_limits # the ones named
#     PYTHON=/path/to/python model/run.sh
#
# The interpreter needs numpy and scipy; README.md says which versions wrote model/out/ and how
# long each script takes. Each script's seconds are printed on the standard error as it ends.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
python=${PYTHON:-python3}
export PYTHONDONTWRITEBYTECODE=1

if [ "$#" -eq 0 ]; then
    set -- q1_family q2_tree q3_centres q4_low_corners q5_bank q6_motion q7_limits q8_headroom q9_bank_motion
fi

mkdir -p "$here/out"
for name in "$@"; do
    name=${name%.py}
    if [ ! -f "$here/$name.py" ]; then
        echo "run.sh: no script model/$name.py" >&2
        exit 2
    fi
    began=$(date +%s)
    "$python" "$here/$name.py" > "$here/out/$name.txt"
    echo "$name: $(($(date +%s) - began)) s" >&2
done
