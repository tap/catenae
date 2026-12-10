#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# The checks of the audit of design/threads.md (docs/audits/2026-12-10-threads-design.md), whose
# record quotes their output. Each builds a program of this directory against a copy of the
# library's headers that it patches where it says so, in a temporary directory, with the host's
# g++ (C++17, -O2); config.h is taken from CATENAE_BUILD (build by default), a configured tree.
#
#     docs/sketches/threads/checks.sh SECTION...
#
# store_buffering: sb_ring.cpp over the headers as they are and over seq_cst.patch, 2,000,000
#   rounds each; the count of rounds with both outcomes.
# report_wrap: report_wrap.cpp over report_hook.patch.
# lateness: late.cpp over the headers as they are, every lateness on five rings, and with -DHW1
#   over high_water_one.patch.
#
# The three take under a minute on four cores, builds included.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
build="${CATENAE_BUILD:-$root/build}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

copy() { # copy NAME [PATCH]: the library's headers into $work/NAME, patched, once
    [[ -d "$work/$1" ]] && return 0
    mkdir -p "$work/$1"
    cp -R "$root/include" "$work/$1/include"
    if [[ $# -gt 1 ]]; then
        (cd "$work/$1" && patch -s -p1 < "$here/$2")
    fi
}

compile() { # compile NAME SOURCE OUTPUT [FLAGS...]
    local name="$1" source="$2" output="$3"
    shift 3
    g++ -std=c++17 -O2 -pthread "$@" -I"$work/$name/include" -I"$build/generated/include" \
        "$here/$source" "$root/src/handler/trap.cpp" -o "$work/$output"
}

for section in "$@"; do
    case "$section" in
    store_buffering)
        copy plain
        copy seq_cst seq_cst.patch
        compile plain sb_ring.cpp sb_plain
        compile seq_cst sb_ring.cpp sb_seq_cst
        echo "acquire and release, as shipped:"
        "$work/sb_plain" 2000000
        echo "sequentially consistent (seq_cst.patch):"
        "$work/sb_seq_cst" 2000000
        ;;
    report_wrap)
        copy hook report_hook.patch
        compile hook report_wrap.cpp report_wrap
        "$work/report_wrap"
        ;;
    lateness)
        copy plain
        copy hw1 high_water_one.patch
        compile plain late.cpp late
        compile hw1 late.cpp late_hw1 -DHW1
        "$work/late"
        "$work/late_hw1"
        ;;
    *)
        echo "checks.sh: no section $section (store_buffering, report_wrap, lateness)" >&2
        exit 2
        ;;
    esac
done
