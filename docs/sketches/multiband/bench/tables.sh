#!/bin/sh
# Copyright 2026 Timothy Place
#
# bank_tables.h as the sketch's designer writes it on this host, compared with the committed one:
#
#   ./tables.sh COPY           COPY as apply.sh made it; returns 1 where the two differ
#   ./tables.sh COPY --write   writes the committed one again
set -eu
here=$(cd "$(dirname "$0")" && pwd)
copy=$(cd "$1" && pwd)
[ -d "$copy/build-host" ] || cmake -S "$copy" -B "$copy/build-host" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
    -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON >"$copy/configure-host.log"
cmake --build "$copy/build-host" -j "${JOBS:-4}" --target sketchtables >"$copy/tables.log" || {
    tail -40 "$copy/tables.log" >&2
    exit 1
}
"$copy/build-host/bench/sketch/sketchtables" >"$copy/bank_tables.h"
if [ "${2:-}" = --write ]; then
    cp "$copy/bank_tables.h" "$here/bank_tables.h"
    cp "$copy/bank_tables.h" "$copy/bench/sketch/bank_tables.h"
    echo "bank_tables.h written"
else
    diff "$here/bank_tables.h" "$copy/bank_tables.h" >&2 && echo "bank_tables.h is what the designer writes here"
fi
