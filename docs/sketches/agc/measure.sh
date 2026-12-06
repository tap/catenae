#!/bin/sh
# Builds the model and prints what docs/designs/agc.md quotes. One argument runs one section:
# pause, gate, speech, window, bias, onset, start, cough, rise, times, materials, unread, settle, stall.
#
# Copyright 2026 Timothy Place
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=${TMPDIR:-/tmp}/catenae-agc-model
"${CXX:-g++}" -std=c++17 -O2 -ffp-contract=off -Wall -Wextra "$here/model.cpp" -o "$out"
"$out" "$@"
