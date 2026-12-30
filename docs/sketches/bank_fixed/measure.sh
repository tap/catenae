#!/bin/sh
# Copyright 2026 Timothy Place
#
# Writes what README.md and reading.md quote into out/, a file a command:
#
#   ./measure.sh BIN [NAME...]     BIN a scratch directory; NAME a file of out/ without .txt, or all
#
# `moves-once`, `moves-turns` and `moves-rule` take most of it. `cost` needs the Arm toolchain, qemu-system-arm and
# PLUGIN (cost.sh).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "${1:?a scratch directory}"
bin=$(cd "$1" && pwd)
shift
[ $# -gt 0 ] || set -- agree mutants rest corners moves-once moves-turns moves-rule moves-direct forward words error \
    quiet square settle bound step meter tones loud direct cost
mkdir -p "$here/out"
[ -x "$bin/floor" ] || "$here/build.sh" "$bin"
cd "$here"

agree() {
    python3 model.py scenarios >"$bin/scenarios"
    python3 model.py run >"$bin/model.lines"
    "$bin/kernel" run <"$bin/scenarios" >"$bin/kernel.lines"
    cmp "$bin/model.lines" "$bin/kernel.lines"
    printf '%s scenarios in q15, q31 and Q4.27: the model and the kernel print the same digests\n' \
        "$(wc -l <"$bin/kernel.lines")"
    "$bin/kernel" check
}

for name in "$@"; do
    echo "$name"
    case $name in
    agree) agree ;;
    mutants) python3 mutants.py "$bin/kernel.lines" ;;
    rest | corners | forward) "$bin/peaks" "$name" ;;
    moves-*) ./moves.sh "$bin/peaks" "${name#moves-}" ;;
    cost) ./cost.sh "$bin/cost" host m4-softfp m4f m33 m55 ;;
    *) "$bin/floor" "$name" ;;
    esac >"out/$name.txt"
    # No blank at a line's end, and no blank line at the file's.
    sed -i -e 's/ *$//' -e ':a' -e '/^\n*$/{$d;N;ba' -e '}' "out/$name.txt"
done
