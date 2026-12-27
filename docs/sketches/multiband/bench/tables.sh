#!/bin/sh
# Copyright 2026 Timothy Place
#
# bank_tables.h as the sketch's designer writes it on this host, and bus_tables.h as catedyn's does, each
# compared with the committed one:
#
#   ./tables.sh COPY           COPY as apply.sh made it; returns 1 where one differs
#   ./tables.sh COPY --write   writes the committed ones again
#
# Without catedyn (apply.sh) the first alone.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
copy=$(cd "$1" && pwd)
[ -d "$copy/build-host" ] || cmake -S "$copy" -B "$copy/build-host" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
    -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON >"$copy/configure-host.log"
programs=sketchtables:bank_tables.h
[ ! -e "$copy/bench/sketch/catedyn/include" ] || programs="$programs sketchbus:bus_tables.h"
for one in $programs; do
    program=${one%:*}
    header=${one#*:}
    cmake --build "$copy/build-host" -j "${JOBS:-4}" --target "$program" >"$copy/tables.log" || {
        tail -40 "$copy/tables.log" >&2
        exit 1
    }
    "$copy/build-host/bench/sketch/$program" >"$copy/$header"
    if [ "${2:-}" = --write ]; then
        cp "$copy/$header" "$here/$header"
        cp "$copy/$header" "$copy/bench/sketch/$header"
        echo "$header written"
    else
        diff "$here/$header" "$copy/$header" >&2
        echo "$header is what the designer writes here"
    fi
done
