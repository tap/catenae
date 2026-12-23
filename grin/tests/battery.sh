#!/bin/sh
# Copyright 2026 Timothy Place
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx=${CXX:-g++}
flags="-Iinclude -fno-exceptions -fno-rtti -Werror $(sed 's/#.*//' ../tools/warnings/gcc.txt)"
library=$(sed 's/#.*//' ../tools/warnings/gcc-library.txt)
suite() {
    opts="$flags $*"
    for src in src/*.cpp; do
        "$cxx" $opts $library -c "$src" -o "$d/$(basename "$src" .cpp).o"
    done
    for test in foundation osc interface events framing control schema session stress space remote transaction adapt lookup; do
        "$cxx" $opts "tests/$test.cpp" "$d"/*.o -o "$d/run"
        "$d/run"
    done
    echo "Passed $*"
}
for std in 17 20 23; do
    for level in 0 1; do
        suite -std=c++$std -O2 -DGRIN_AUDIT=$level
    done
done
library=
suite -std=c++17 -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all

if "$cxx" $flags -std=c++17 -DGRIN_NEGATIVE -c tests/schema.cpp -o "$d/bad.o" 2>"$d/log"; then exit 1; fi
grep -q 'GRIN signature mismatch' "$d/log"
if "$cxx" $flags -std=c++17 -DGRIN_RAW_FLOAT -c tests/schema.cpp -o "$d/bad.o" 2>"$d/log"; then exit 1; fi
grep -q 'raw_word' "$d/log"
if "$cxx" $flags -std=c++17 -DGRIN_POINTER_PATH -c tests/schema.cpp -o "$d/bad.o" 2>"$d/log"; then exit 1; fi
grep -q 'GRIN method path requires an array' "$d/log"
for case_name in TOO_DEEP TOO_WIDE; do
    if "$cxx" $flags -std=c++17 -DGRIN_$case_name -c tests/schema.cpp -o "$d/bad.o" 2>"$d/log"; then exit 1; fi
    grep -Eq 'GRIN invalid (signature depth|repetition)' "$d/log"
done
if "$cxx" $flags -std=c++17 -DGRIN_NEGATIVE -c tests/space.cpp -o "$d/bad.o" 2>"$d/log"; then exit 1; fi
grep -q 'GRIN invalid space' "$d/log"
for case_name in READ_ONLY BAD_SLOT DYNAMIC_TAG WRONG_TYPE; do
    case "$case_name" in
        READ_ONLY) diagnostic="needs a writable leaf" ;;
        BAD_SLOT) diagnostic="slot out of bounds" ;;
        DYNAMIC_TAG) diagnostic="needs native fields" ;;
        WRONG_TYPE) diagnostic="signature mismatch" ;;
    esac
    if "$cxx" $flags -std=c++17 -DGRIN_$case_name -c tests/space.cpp -o "$d/bad.o" 2>"$d/log"; then exit 1; fi
    grep -q "GRIN writer $diagnostic" "$d/log"
done
if "$cxx" $flags -std=c++17 -DGRIN_EMPTY_SET -c tests/remote.cpp -o "$d/bad.o" 2>"$d/log"; then exit 1; fi
grep -q 'grin::set' "$d/log"
