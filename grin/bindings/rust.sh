#!/bin/sh
# Copyright 2026 Timothy Place
# The native CTest leg uses the checked-in module. check.py separately regenerates it.
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cp generated/mixer.rs check.rs "$d"
"${1:-rustc}" --edition=2021 -Dwarnings "$d/check.rs" -o "$d/check"
"$d/check"
