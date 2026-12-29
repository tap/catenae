#!/bin/sh
# Copyright 2026 Timothy Place
#
# The model is the kernel's bits: ./agree.sh BIN runs model.py's scenarios in Python's integers and through
# kernel.h over the library's own kernel, and compares every band, every sum and every state's digest; then it
# holds walk.h, which the other programs run, to kernel.h and to the library's crossover_kernel in double.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin=${1:?the directory build.sh built in}
python3 "$here/model.py" scenarios >"$bin/scenarios"
python3 "$here/model.py" run >"$bin/model.lines"
"$bin/kernel" run <"$bin/scenarios" >"$bin/kernel.lines"
if cmp "$bin/model.lines" "$bin/kernel.lines"; then
    printf '%s scenarios, orders 4, 8, 12 and 16: the model and the kernel print the same digests\n' \
        "$(wc -l <"$bin/kernel.lines")"
else
    exit 1
fi
"$bin/kernel" check
