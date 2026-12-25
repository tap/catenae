#!/bin/sh
# Copyright 2026 Timothy Place
#
# The bank's record: it runs "./build.sh bank" at each check level with each compiler on the host,
# or on a board, and writes what was answered under bank/out/.
#
#   bank/prove.sh [-B DIR] [KEY...]     KEY is host (the default), m4-softfp, m4f, m33 or m55
#
# DIR is build.sh's (SKETCH_BUILD); the trees are the ones build.sh names, built where they are
# not yet and brought up to date where they are, or, with FRESH=1, removed first and built whole.
#
# host: for g++ and clang++-18, at boundary and at audit, the part's tests, its programs and its
#   compile-fail cases, with the tests' printed numbers recorded (bank/out/tests-<tree>.txt); the
#   part built once more with each compiler under catenae's own warning sets as errors; the tests under
#   g++'s address and undefined-behaviour sanitizers at audit (bank/out/sanitized.txt); then,
#   from the g++ boundary tree, the programs' own output (bank/out/sizes-host.txt,
#   bank/out/shapes-host.txt, and on x86-64, from both boundary trees, bank/out/contracted-host.txt)
#   and each refusal's words (bank/out/refusals-host.txt). What CTest answered is bank/out/proof-host.txt.
# a board: the part built at boundary; the link-stage gate over the float probe and the
#   compile-fail cases by CTest; the sizes and the shapes run once under the emulator
#   (bank/out/sizes-KEY.txt, bank/out/shapes-KEY.txt). The test image is run under the emulator
#   too, and recorded, where BOARD_TESTS=1: it is slow there. What was answered is
#   bank/out/proof-KEY.txt.
set -eu

here=$(cd "$(dirname "$0")/.." && pwd)
build=${SKETCH_BUILD:-${TMPDIR:-/tmp}/catenae-sketch-multiband}
if [ "${1:-}" = -B ]; then
    build=$2
    shift 2
fi
[ $# -gt 0 ] || set -- host
mkdir -p "$build" "$here/bank/out"
log=$build/bank-proof.log

# One run of build.sh: a title, then its settings as NAME=value words. What CTest summed up goes to
# $out. FRESH=1 removes the tree first, so the count of warnings is a whole build's.
one() {
    title=$1
    shift
    if [ "${FRESH:-0}" != 0 ]; then
        stale=$(env "$@" "$here/build.sh" -B "$build" -t)
        case $stale in
        "$build"/?*) rm -rf "$stale" ;;
        esac
    fi
    if env "$@" "$here/build.sh" -B "$build" bank >"$log" 2>&1; then
        verdict=passed
    else
        verdict="FAILED (build.sh returned an error)"
    fi
    {
        echo "$title: $verdict"
        grep -E "tests (passed|failed)" "$log" | sed 's/^/    /' || true
        grep -E "^ *[0-9]+/[0-9]+ Test +#[0-9]+: (bank\.(link_gate|float_probe|sizes|shapes|contracted)|compile_fail\.bank_|sketch_bank_tests_emulated)" "$log" |
            sed -E 's/ +[0-9.]+ sec$//; s/^ *[0-9]+\/[0-9]+ Test +#[0-9]+: /    /' | sort -u || true
        echo "    warnings in the build: $(grep -c "warning:" "$log" || true)"
    } >>"$out"
    echo "$title: $verdict" >&2
    [ "$verdict" = passed ]
}

status=0
for key in "$@"; do
    out=$here/bank/out/proof-$key.txt
    : >"$out"
    if [ "$key" = host ]; then
        for compiler in g++ clang++-18; do
            echo "$compiler: $($compiler --version | head -1)" >>"$out"
            for level in boundary audit; do
                one "host, $compiler, $level" KEY=host CXX=$compiler LEVEL=$level RECORD=1 STRICT=0 TESTS=1 || status=1
            done
        done
        # catenae's own warning sets as errors (STRICT=1), each compiler, built and not run again.
        for compiler in g++ clang++-18; do
            one "host, $compiler, boundary, catenae's warning sets as errors, built" KEY=host CXX=$compiler LEVEL=boundary \
                STRICT=1 TESTS=0 RECORD=0 || status=1
        done
        # The tests under two sanitizers: a design that views a table outlives it in no test.
        flags="-g1 -fsanitize=address,undefined -fno-sanitize-recover=all"
        image=$(env KEY=host CXX=g++ LEVEL=audit STRICT=0 "$here/build.sh" -B "$build/sanitized" -t)/bank/sketch_bank_tests
        if env KEY=host CXX=g++ LEVEL=audit STRICT=0 TESTS=0 CXXFLAGS="$flags" LDFLAGS="$flags" \
            "$here/build.sh" -B "$build/sanitized" bank >"$log" 2>&1 &&
            [ "$(nm "$image" | grep -c "__asan_init\|__ubsan_handle_type_mismatch")" != 0 ]; then
            ASAN_OPTIONS=detect_stack_use_after_return=1 "$image" >"$log" 2>&1 || status=1
            {
                echo "g++, the audit level, $flags"
                grep -E "^\[==|^\[  PASSED|^\[  FAILED|ERROR: |runtime error" "$log" | sed 's/ ([0-9]* ms total)//'
            } >"$here/bank/out/sanitized.txt"
        else
            echo "the sanitized image was not built" >"$here/bank/out/sanitized.txt"
            status=1
        fi
        tail -1 "$here/bank/out/sanitized.txt" >&2
        tree=$(env KEY=host CXX=g++ LEVEL=boundary STRICT=0 "$here/build.sh" -B "$build" -t)
        "$tree/bank/sketch_bank_sizes" >"$here/bank/out/sizes-host.txt" || status=1
        "$tree/bank/sketch_bank_shapes" >"$here/bank/out/shapes-host.txt" || status=1
        # A band against svf where the compiler may fuse a multiply and an add, each compiler's:
        # x86-64's alone.
        if [ -x "$tree/bank/sketch_bank_contracted" ]; then
            : >"$here/bank/out/contracted-host.txt"
            for compiler in g++ clang++-18; do
                other=$(env KEY=host CXX=$compiler LEVEL=boundary STRICT=0 "$here/build.sh" -B "$build" -t)
                echo "$compiler -O3 -ffp-contract=fast -mfma:" >>"$here/bank/out/contracted-host.txt"
                "$other/bank/sketch_bank_contracted" >>"$here/bank/out/contracted-host.txt" || status=1
            done
        fi
        # Each refusal's words: the case built once more, and the first line its compiler refused it with.
        : >"$here/bank/out/refusals-host.txt"
        for case in "$here"/bank/refusals/*.cpp; do
            name=$(basename "$case" .cpp)
            words=$(cmake --build "$tree" --target "sketch_bank_cf_$name" 2>&1 |
                grep -E "error: " | grep -E "sketch: |catenae: |check_failed" | head -1 | sed -E 's/^.*error: (static assertion failed: )?//' || true)
            echo "$name: ${words:-BUILT, and must not}" >>"$here/bank/out/refusals-host.txt"
            [ -n "$words" ] || status=1
        done
    else
        echo "arm-none-eabi-g++: $(arm-none-eabi-g++ --version | head -1)" >>"$out"
        tests=0
        [ "${BOARD_TESTS:-0}" = 0 ] || tests=1
        if [ "$tests" = 1 ]; then
            one "$key, boundary" KEY=$key LEVEL=boundary RECORD=1 STRICT=0 TESTS=1 || status=1
        else
            one "$key, boundary, built" KEY=$key LEVEL=boundary TESTS=0 RECORD=0 STRICT=0 || status=1
            echo "    the test image was built and not run (BOARD_TESTS=1 runs it)" >>"$out"
        fi
        tree=$(env KEY=$key LEVEL=boundary STRICT=0 "$here/build.sh" -B "$build" -t)
        if [ "$tests" = 0 ]; then
            ctest --test-dir "$tree" -R '^bank\.link_gate\.|^compile_fail\.bank_' >"$log" 2>&1 || status=1
            {
                grep -E "tests (passed|failed)" "$log" | sed 's/^/    /' || true
                grep -E "^ *[0-9]+/[0-9]+ Test +#[0-9]+: " "$log" |
                    sed -E 's/ +[0-9.]+ sec$//; s/^ *[0-9]+\/[0-9]+ Test +#[0-9]+: /    /' | sort -u || true
            } >>"$out"
        fi
        # The emulator's command, as CTest runs the test image: everything before the image.
        launcher=$(grep -F 'add_test([=[sketch_bank_tests_emulated]=]' "$tree/bank/CTestTestfile.cmake" |
            sed -E 's/^add_test\(\[=\[sketch_bank_tests_emulated\]=\] //; s/ "[^"]*sketch_bank_tests"\)$//; s/"//g')
        for program in sizes shapes; do
            # shellcheck disable=SC2086
            timeout 600 $launcher "$tree/bank/sketch_bank_$program" 2>&1 | tr -d '\r' | grep -E "^\[ bank \]" \
                >"$here/bank/out/$program-$key.txt" || status=1
        done
        # shellcheck disable=SC2086
        if timeout 600 $launcher "$tree/bank/sketch_bank_float_probe" >/dev/null 2>&1; then
            echo "    the float probe, run under the emulator, returned 0" >>"$out"
        else
            echo "    the float probe, run under the emulator, FAILED" >>"$out"
            status=1
        fi
    fi
done
exit $status
