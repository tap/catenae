#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/exchange4): the library's own tests of the mailbox and
# the scripts that read its header, over a copy of the checkout's last commit with mailbox.patch
# applied; the tests again under the thread sanitizer.
#
#   mailbox_tests.sh CATENAE_BUILD OUT      a build tree that has GoogleTest's sources; the copy
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
gtest=$(cd "$1/_deps/googletest-src/googletest" && pwd)
config=$(cd "$1/generated/include" && pwd)
rm -rf "$2"
mkdir -p "$2/tree"
git -C "$root" archive HEAD | tar -x -C "$2/tree"
patch -s -p1 -d "$2/tree" < "$here/mailbox.patch" || exit 1
cd "$2/tree" || exit 1
for script in check_slots check_layout check_guards check_umbrella check_detail \
    check_suppressions; do
    python3 scripts/$script.py > ../$script.txt 2>&1 && echo "$script.py: passes" ||
        echo "$script.py: FAIL"
done
clang-format --dry-run -Werror include/catenae/mailbox.h include/catenae/detail/triple_buffer.h &&
    echo "clang-format: nothing to change"
for sanitizer in none thread; do
    flags="-O1 -g"
    [ $sanitizer = none ] || flags="$flags -fsanitize=$sanitizer"
    # shellcheck disable=SC2086
    g++-13 -std=c++17 -fno-exceptions -fno-rtti $flags -Iinclude -I"$config" -Itests/support \
        -Itests/fixtures -isystem "$gtest/include" -I"$gtest" tests/test_mailbox.cpp \
        tests/support/catenae_test/check_trap.cpp "$gtest/src/gtest-all.cc" \
        "$gtest/src/gtest_main.cc" -lpthread -o ../mailbox_tests &&
        echo "test_mailbox.cpp, sanitizer $sanitizer: $(../mailbox_tests 2>&1 |
            grep -E 'PASSED|FAILED|data race' | tr '\n' ' ')"
done
