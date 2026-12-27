#!/bin/sh
# Copyright 2026 Timothy Place
#
# The words a mailbox and a view say of a table design, with the second way in them: a table that owns
# its words crosses whole (bank/mailbox_words.patch, over a copy of the library).
#
#   bank/mailbox_words.sh      run from docs/sketches/multiband
#
# It copies the library, applies the patch, runs catenae's own checks of the copy, and compiles the two
# sources that post a design that views, the library's and this sketch's, each of which must be refused in the
# message the patch writes. It writes bank/out/mailbox_words.txt. CXX and the second compiler are g++ and
# clang++-18.
set -eu

here=$(cd "$(dirname "$0")/.." && pwd)
root=${CATENAE_ROOT:-$(cd "$here/../../.." && pwd)}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
TESTS=0 "$here/build.sh" bank >"$work/build.log" 2>&1 || {
    cat "$work/build.log" >&2
    exit 1
}
config=$("$here/build.sh" -t)/catenae/generated/include
mkdir "$work/copy"
(cd "$root" && git ls-files -z -c -- . ':!docs/sketches' | xargs -0 cp --parents -t "$work/copy")
(cd "$work/copy" && patch -p1 --quiet <"$here/bank/mailbox_words.patch")
said='post the table.s own words, for the taker to copy into the storage its design views, or replace the table through an acknowledgement'
{
    echo "catenae's checks of the copy:"
    for check in guards layout umbrella requirements budgets; do
        (cd "$work/copy" && python3 -B "scripts/check_$check.py" >"$work/$check.txt" 2>&1) && answer=pass || answer=FAIL
        echo "  check_$check.py: $answer"
        test "$answer" = pass || cat "$work/$check.txt"
    done
    for cxx in g++ clang++-18; do
        for source in "$work/copy/tests/compile_fail/mailbox_holds_view.cpp" "$here/bank/refusals/bank_mailbox_of_a_view.cpp"; do
            answer="compiled: FAIL"
            "$cxx" -std=c++17 -fsyntax-only -fno-exceptions -fno-rtti -I"$config" -I"$work/copy/include" -I"$here/include" \
                -I"$work/copy/tests/fixtures" "$source" >"$work/said.txt" 2>&1 ||
                { tr -s '\n ' '  ' <"$work/said.txt" | grep -q "$said" && answer="refused in the new words" ||
                    answer="refused in other words: FAIL"; }
            echo "$cxx, $(basename "$source"): $answer"
        done
    done
} | tee "$here/bank/out/mailbox_words.txt"
! grep -q FAIL "$here/bank/out/mailbox_words.txt"
