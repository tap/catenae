#!/bin/sh
# Copyright 2026 Timothy Place
# GNU ELF tools. Link-only probe entry, never executed as a bare program.
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
prefix=${CROSS_COMPILE:-}
cxx=${CXX:-${prefix}g++}
flags="-Iinclude -std=c++17 -Os -fno-exceptions -fno-rtti -ffreestanding -fno-pie -fno-stack-protector -ffunction-sections -fdata-sections -fstack-usage ${TARGET_FLAGS:-}"
machine=$("$cxx" -dumpmachine)
version=$("$cxx" -dumpfullversion)
echo "$machine"
echo "$version"
enforce=no
if [ "$machine" = x86_64-linux-gnu ] && [ "$version" = 14.2.0 ] && [ -z "${TARGET_FLAGS:-}" ]; then
    enforce=yes
fi
printf "%s\n" "$flags" | sed 's/ *$//'
"$cxx" $flags -c src/foundation.cpp -o "$d/core.o"
# A header-only helper in the discarded sections must not hide a dependency.
"${prefix}nm" -u "$d/core.o" >"$d/undefined"
if [ -s "$d/undefined" ]; then
    cat "$d/undefined"
    exit 1
fi
for workload in word write4 read4; do
    source=bench/transfer.cpp
    mode=
    case "$workload" in
        word) source=bench/word.cpp ;;
        read4) mode=-DGRIN_READ ;;
    esac
for kind in manual cursor batch; do
    if [ "$kind" = batch ] && [ "$workload" = word ]; then continue; fi
    define=
    if [ "$kind" = manual ]; then define=-DGRIN_MANUAL; fi
    if [ "$kind" = batch ]; then define=-DGRIN_BATCH; fi
    "$cxx" $flags $define $mode -c "$source" -o "$d/$kind.o"
    "$cxx" $flags -nostdlib -static -Wl,--gc-sections,--build-id=none,-e,probe \
        "$d/$kind.o" "$d/core.o" -o "$d/$kind.elf"
    "${prefix}nm" "$d/$kind.elf" >"$d/symbols"
    grep -q ' T probe$' "$d/symbols"
    if grep -Eq ' U |GLOBAL__sub_I|__cxa_|_Zn[aw]|_Zd[al]|_ZTI|_ZTV' "$d/symbols"; then
        cat "$d/symbols"
        exit 1
    fi
    echo "$workload $kind"
    "${prefix}objdump" -d "$d/$kind.elf" >"$d/disassembly"
    awk '/^[[:space:]]*[0-9a-f]+:[[:space:]]+[0-9a-f]+[[:space:]]/ {n++} END {print "static disassembly rows",n+0}' "$d/disassembly"
    "${prefix}size" -A "$d/$kind.elf" >"$d/sections"
    awk '/^\.(text|rodata|data|bss|eh_frame|ARM.exidx|ARM.extab)/ {print $1,$2}
        /^\.(init_array|ctors)/ {exit 1}' "$d/sections"
    if [ "$enforce" = yes ] && [ "$kind" = cursor ]; then
        ceiling=192
        if [ "$workload" = word ]; then ceiling=128; fi
        # GNU size's Berkeley data and bss totals include writable sections.
        "${prefix}size" "$d/$kind.elf" >"$d/totals"
        awk 'NR==2 {ok=($2==0 && $3==0)} END {exit !ok}' "$d/totals"
        awk -v limit="$ceiling" '$1 ~ /^\.text/ {n+=$2}
            END {print "host code budget", n, "/", limit; exit !(n>0 && n<=limit)}' "$d/sections"
        "${prefix}nm" -u "$d/$kind.elf" >"$d/unresolved"
        test ! -s "$d/unresolved"
    fi
    if [ -f "$d/$kind.su" ]; then cat "$d/$kind.su"; fi
    for report in "$d"/*.ltrans*.su; do
        if [ -f "$report" ]; then cat "$report"; rm "$report"; fi
    done
done
done
if [ -f "$d/core.su" ]; then cat "$d/core.su"; fi
