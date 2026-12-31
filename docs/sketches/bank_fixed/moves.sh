#!/bin/sh
# Copyright 2026 Timothy Place
#
# The moves `peaks` searches: ./moves.sh PEAKS once | turns | rule | direct
#
# Each by a band's edges, the bank's default, and by its centre. Four ranges: any Q from 0.35 to 20 to 20 kHz at
# 48 kHz (0.4167 of the rate); a list's own Q, 1/3 octave, to the same and to 20 kHz at 44.1 kHz (0.4535); and every
# centre and Q the words hold. The rules are searched to 0.4535, which is 20 kHz at either rate, and from a centre above
# 20 kHz at 48 kHz, to 0.489: a search over both together missed the second.
set -eu
peaks=$1 kind=$2
far="0.4167 0.35 20" list="0.4167 4.32 4.32" list_at_44="0.4535 4.32 4.32" all="0.489 0.0625 100"
verb=moves
case $kind in
once) set -- "0 0 $far" "480 0 $far" "4800 0 $far" "0 0 $list" "0 0 $list_at_44" "480 0 $list_at_44" "0 0 $all" \
    "4800 0 $all" ;;
turns) set -- "0 1 $far" "0 6 $far" "0 32 $far" "0 100 $far" "0 480 $far" "480 480 $far" "0 1 $list" "0 32 $list" ;;
direct) verb=direct && set -- "$far" "$list" ;;
rule) verb=rule && set -- "0.0004167 0.4535" "0.4167 0.489" ;;
*) exit 2 ;;
esac
for fit in edges centre; do
    for how in "$@"; do
        # shellcheck disable=SC2086
        "$peaks" $verb $fit $how 1 "${TRIES:-400}"
        echo
    done
done
