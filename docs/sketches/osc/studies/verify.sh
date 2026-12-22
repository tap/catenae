#!/bin/sh
# Copyright 2026 Timothy Place
# Mandatory comparator and generated Catenae headers. No silent skips.
set -eu
cd "$(dirname "$0")"
: "${1:?absolute OscTap checkout required}" "${2:?absolute Catenae include directory required}" "${3:?absolute generated include directory required}"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx=${CXX:-g++}
sh ../run.sh "$1"
python3 ../faults.py
sh ../review-wire/run.sh
sh ../review-minimal/measure.sh
"$cxx" -std=c++17 -O2 -Wall -Wextra -Wconversion -Wsign-conversion -Werror -pedantic -fno-exceptions -fno-rtti ../review-time/check.cpp -o "$d/time"
"$d/time"
"$cxx" -I"$3" -I"$2" -std=c++17 -O2 -pthread -fno-exceptions -fno-rtti ../../time-and-events/queue.cpp -o "$d/queue"
"$d/queue"
python3 ../../time-and-events/sim.py > "$d/timing.csv"
diff ../../time-and-events/timing.csv "$d/timing.csv"
python3 alternatives.py
python3 cells.py
python3 scale.py > "$d/fresh.csv"
cat "$d/fresh.csv"
