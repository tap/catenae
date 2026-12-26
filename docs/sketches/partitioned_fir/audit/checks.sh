#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/audit): builds and runs the lead's checks of the audit
# of docs/design/partitioned_fir.md, from the checkout's root:
#
#   docs/sketches/partitioned_fir/audit/checks.sh WORK [OUT]
#
# WORK is a directory for what is built (made if it is not there); OUT is where each section's
# output goes, docs/sketches/partitioned_fir/audit/out unless it is given. The library is the
# checkout's Release build at the boundary level, build/libcatenae.a with its generated header
# (cmake -S . -B build -DCMAKE_BUILD_TYPE=Release; cmake --build build --target catenae -j2).
# Needs g++-13, clang++-18, valgrind, python3, nm, objdump and taskset. One compiler at a time;
# about three and a half minutes. Every file of OUT is the same from run to run but threads.txt,
# whose counts of designs never taken follow the two threads' timing.
set -eu

ROOT=$(pwd)
SKETCH=$ROOT/docs/sketches/partitioned_fir
AUDIT=$SKETCH/audit
WORK=${1:?checks.sh WORK [OUT]}
OUT=${2:-$AUDIT/out}
LIB=$ROOT/build/libcatenae.a
[ -f "$LIB" ] || { echo "no $LIB: build the library first" >&2; exit 2; }
mkdir -p "$WORK" "$OUT"

INC="-I$ROOT/include -I$ROOT/build/generated/include -I$SKETCH/third -I$SKETCH/second -I$SKETCH/exchange -I$AUDIT"
BASE="-std=c++17 -fno-exceptions -fno-rtti"

# The lead's kernel (it counts) and handler (it says which check), and the second sketch's own
# kernel as the sketches' workloads build it.
g++-13 $BASE -O2 -ffp-contract=off -Wall -Wextra $INC -c "$AUDIT/lead_kernel.cpp" -o "$WORK/lead_kernel.o"
g++-13 $BASE -O2 -Wall -Wextra $INC -c "$AUDIT/lead_handler.cpp" -o "$WORK/lead_handler.o"
g++-13 $BASE -O3 -DNDEBUG -ffp-contract=off $INC -c "$SKETCH/second/partitioned_fir_kernel2.cpp" -o "$WORK/kernel2.o"
g++-13 $BASE -O3 -DNDEBUG $INC -c "$ROOT/src/handler/trap.cpp" -o "$WORK/trap.o"

# lead: the sections on one thread, over the third sketch's stage and exchange and the lead's kernel.
g++-13 $BASE -O1 -ffp-contract=off -Wall -Wextra $INC "$AUDIT/lead.cpp" "$WORK/lead_kernel.o" "$WORK/lead_handler.o" "$LIB" \
    -o "$WORK/lead"
for section in align states repost v10 tail zero sizes steady; do
    "$WORK/lead" $section > "$OUT/$section.txt"
done

# fade: section 7.2's law against the second sketch's own kernel.
g++-13 $BASE -O1 -ffp-contract=off -Wall -Wextra $INC "$AUDIT/lead_fade.cpp" "$WORK/kernel2.o" "$WORK/lead_handler.o" "$LIB" \
    -o "$WORK/lead_fade"
"$WORK/lead_fade" > "$OUT/fade.txt"

# count: instructions a callback on the host, under callgrind; the third sketch's stage over the
# second sketch's kernel, built as the sketches' counted workloads are (-O3, the workload at the
# compiler's default contraction, the kernel at contraction off).
count() {
    name=$1
    shift
    g++-13 $BASE -O3 -DNDEBUG -Wall -Wextra $INC "$@" "$AUDIT/lead_count.cpp" "$WORK/kernel2.o" "$WORK/trap.o" "$LIB" \
        -o "$WORK/$name"
}
count count_1_step
count count_1_fade -DLEAD_FADE=1
count count_2_step -DLEAD_CH=2
count count_2_fade -DLEAD_CH=2 -DLEAD_FADE=1
count count_1_plain -DLEAD_SPREAD=0
count count_2_plain -DLEAD_CH=2 -DLEAD_SPREAD=0
count count_1_step_48 -DLEAD_CALL=48 -DLEAD_SPREAD=464
count count_1_step_2s -DLEAD_TAPS=96000
count count_1_plain_2s -DLEAD_TAPS=96000 -DLEAD_SPREAD=0
count count_1_step_480 -DLEAD_CALL=480 -DLEAD_SPREAD=32
count count_1_step_480_448 -DLEAD_CALL=480
count count_1_step_480_512 -DLEAD_CALL=480 -DLEAD_SPREAD=512
count count_1_plain_480 -DLEAD_CALL=480 -DLEAD_SPREAD=0
count count_1_step_480_2s -DLEAD_CALL=480 -DLEAD_SPREAD=32 -DLEAD_TAPS=96000
count count480_1_step -DLEAD_HOP=480 -DLEAD_SPREAD=416
count count480_1_fade -DLEAD_HOP=480 -DLEAD_SPREAD=416 -DLEAD_FADE=1
count count480_1_plain -DLEAD_HOP=480 -DLEAD_SPREAD=0
count count480_2_step -DLEAD_HOP=480 -DLEAD_SPREAD=416 -DLEAD_CH=2
count count480_2_fade -DLEAD_HOP=480 -DLEAD_SPREAD=416 -DLEAD_CH=2 -DLEAD_FADE=1
count count480_2_plain -DLEAD_HOP=480 -DLEAD_SPREAD=0 -DLEAD_CH=2
python3 "$AUDIT/lead_count.py" rows "$WORK" > "$OUT/count.txt"

# cases: what compiles of the spec and the view, and case 1 under the address sanitizer.
{
    for c in 1 2 3 4 5 6 7; do
        if g++-13 $BASE -O1 -Wall -Wextra $INC -DLEAD_CASE=$c -c "$AUDIT/lead_cases.cpp" -o "$WORK/case$c.o" 2> "$WORK/case$c.err"; then
            echo "case $c, g++-13 -Wall -Wextra: compiles, $(grep -c 'warning:' "$WORK/case$c.err" || true) warnings"
        else
            echo "case $c, g++-13: refused: $(grep -m1 -o 'error: .*' "$WORK/case$c.err" | cut -c1-150)"
        fi
    done
    clang++-18 $BASE -O1 -Wall -Wextra -Wdangling $INC -DLEAD_CASE=1 -c "$AUDIT/lead_cases.cpp" -o /dev/null 2> "$WORK/case1c.err" \
        && echo "case 1, clang++-18 -Wall -Wextra -Wdangling: compiles, $(grep -c 'warning:' "$WORK/case1c.err" || true) warnings"
    g++-13 $BASE -O0 -g -fsanitize=address -ffp-contract=off $INC -DLEAD_CASE=1 "$AUDIT/lead_cases.cpp" \
        "$SKETCH/second/partitioned_fir_kernel2.cpp" "$AUDIT/lead_handler.cpp" "$LIB" -o "$WORK/case1_asan"
    echo "case 1 under the address sanitizer: $("$WORK/case1_asan" 2>&1 | grep -m1 -o 'AddressSanitizer: [a-z-]*' || echo 'no report')"
} > "$OUT/cases.txt"

# rom: a constant design over a long table, both compilers at their default limits, syntax only.
rom() { # rom HOP PARTITIONS PATHS FORM COMPILER WHAT
    if $5 $BASE -fsyntax-only $INC -I"$WORK/rom" -DLEAD_ROM_HOP=$1 -DLEAD_ROM_PARTITIONS=$2 -DLEAD_ROM_PATHS=$3 \
        -DLEAD_ROM_FORM=$4 "$AUDIT/lead_rom.cpp" 2> "$WORK/rom.err"; then
        verdict="a constant"
    else
        verdict="refused: $(grep -m1 -o "evaluation hit maximum step limit\|evaluation operation count exceeds limit of [0-9]*" "$WORK/rom.err")"
    fi
    echo "$6, $(( $2 * $3 * ($1 + 1) )) bins, $5: $verdict"
}
{
    mkdir -p "$WORK/rom"
    python3 "$AUDIT/lead_rom_gen.py" 512 188 1 > "$WORK/rom/table.inc"
    for compiler in g++-13 clang++-18; do
        rom 512 188 1 0 $compiler "one path of 2 s at Hop 512, the comparisons in line"
        rom 512 188 1 1 $compiler "one path of 2 s at Hop 512, through fir_finite and fir_same"
    done
    python3 "$AUDIT/lead_rom_gen.py" 512 282 4 > "$WORK/rom/table.inc"
    for compiler in g++-13 clang++-18; do
        rom 512 282 4 0 $compiler "2 by 2 of 3 s at Hop 512, the comparisons in line"
    done
    rm -r "$WORK/rom"
} > "$OUT/rom.txt"

# plan: what a designer's object references of the transform, by how it reaches its plan.
{
    for p in 0 1; do
        g++-13 $BASE -Os $INC -DLEAD_PLAN=$p -c "$AUDIT/lead_plan.cpp" -o "$WORK/plan$p.o"
        echo "LEAD_PLAN $p references: $(nm -uC "$WORK/plan$p.o" | grep -o 'fft_plan<float>::[a-z_]*' | sort -u | tr '\n' ' ')"
    done
} > "$OUT/plan.txt"

# contract: whether a table the own-type designer writes follows its caller's contraction. The
# designer is a header template, compiled under the flags of the unit that calls it.
{
    for c in fast off; do
        g++-13 $BASE -O2 -mfma -ffp-contract=$c -Wall -Wextra $INC "$AUDIT/lead_contract.cpp" "$WORK/kernel2.o" \
            "$WORK/lead_handler.o" "$LIB" -o "$WORK/contract_$c"
        "$WORK/contract_$c" > "$WORK/contract_$c.txt"
        echo "-O2 -mfma -ffp-contract=$c: $(objdump -d --no-show-raw-insn "$WORK/contract_$c" | grep -c 'vfm\|vfnm' || true)" \
            "fused instructions in the image"
    done
    cat "$WORK/contract_fast.txt"
    if cmp -s "$WORK/contract_fast.txt" "$WORK/contract_off.txt"; then
        echo "the two builds print the same lines"
    else
        echo "the two builds differ:"
        diff "$WORK/contract_fast.txt" "$WORK/contract_off.txt" || true
    fi
} > "$OUT/contract.txt"

# threads: the third sketch's own two-thread program, built here from its sources: a first run for
# the rows' names, then three runs and one held to one core: the designs never taken, a row, in
# the program's order of rows.
g++-13 $BASE -O2 -ffp-contract=off $INC "$SKETCH/third/two_threads3.cpp" "$SKETCH/second/partitioned_fir_kernel2.cpp" \
    "$ROOT/src/handler/trap.cpp" "$LIB" -lpthread -o "$WORK/two_threads3"
{
    "$WORK/two_threads3" 10000 1000 > "$WORK/tt_0.txt"
    grep -B1 'posted 10000' "$WORK/tt_0.txt" | grep -v 'posted\|^--' | cut -c1-80 | nl -w2 -s' '
    for run in 1 2 3 one-core; do
        if [ $run = one-core ]; then
            taskset -c 0 "$WORK/two_threads3" 10000 1000 > "$WORK/tt_$run.txt"
        else
            "$WORK/two_threads3" 10000 1000 > "$WORK/tt_$run.txt"
        fi
        echo "run $run: $(grep -c '^PASS' "$WORK/tt_$run.txt") PASS, $(grep -c '^FAIL' "$WORK/tt_$run.txt" || true) FAIL;" \
            "never taken of 10000, rows 1 to 10: $(grep -o 'never taken [0-9]*' "$WORK/tt_$run.txt" | head -10 | cut -d' ' -f3 | tr '\n' ' ')"
    done
} > "$OUT/threads.txt"

# library: the lines of the checkout the conformance findings cite.
{
    echo "CAT-CHECK-002, its sentences on code 14 and code 73:"
    grep -n -A22 'CAT-CHECK-002' requirements/check.sdoc | grep 'an argument to\|what the stage does not hold\|of another length\|bound with is an audit\|backing_changed'
    echo
    echo "where a setter is said not to fail:"
    grep -rn -i 'cannot fail\|neither can fail' docs/contracts requirements/chain.sdoc requirements/biquad.sdoc \
        guide/src/audio_callback.md include/catenae/biquad.h include/catenae/fft_fir.h include/catenae/fir.h \
        include/catenae/ramped_biquad.h include/catenae/svf.h PLAN.md | grep -i 'set_design\|setter\|design\|Applying\|it cannot fail' \
        | grep -v 'reset(state&)' | cut -c1-150
    grep -n -o 'a stage is built from a design and cannot\.' PLAN.md
    echo
    echo "D21, where what can fail may fail:"
    grep -n -o 'Whatever can fail returns.*audio path\.' PLAN.md
    echo
    echo "PLAN.md's lines that list a mailbox and a queue:"
    grep -n 'mailbox' PLAN.md | grep -i 'queue' | cut -c1-110
    echo
    echo "a holder's name and a backing (D67's design, 3.6; CAT-CHAIN-026; the compile-fail case):"
    grep -n 'A name on a holder does not name the backings' -A3 docs/design/caller_storage.md
    grep -n "not a holder's" requirements/chain.sdoc
    ls tests/compile_fail/backing_names_holder.cpp
    echo
    echo "the status for storage too small:"
    grep -n 'size_mismatch' requirements/fft.sdoc src/fft_plan.h include/catenae/expected.h | cut -c1-150
    grep -n 'return CATENAE_C_WRONG_SIZE' capi/catenae_c_definitions.h
    echo
    echo "the design's lines that name a size function or a chunk:" \
        "$(grep -c 'size_for\|table_size\|table_bins' docs/design/partitioned_fir.md || true) and" \
        "$(grep -c 'chunk' docs/design/partitioned_fir.md || true)"
    echo
    echo "delay_line's fade, which section 7.2 cites as its form:"
    grep -n 'g = k (1/L)' include/catenae/delay_line.h | cut -c1-150
    echo
    echo "steady's ports and its in-place word:"
    grep -n 'is_in_place' include/catenae/steady.h | cut -c1-150
    grep -n 'whose ports are one type' requirements/multitap.sdoc | cut -c1-150
    echo
    echo "the design on one configuration and many states:"
    grep -n 'one table serves any number of states' docs/design/partitioned_fir.md
    echo
    echo "the design on the bound in every spec:"
    grep -n 'into every spec\|as every spec does\|^every spec, the empty' docs/design/partitioned_fir.md | cut -c1-150
    grep -n -B1 'into every spec, though' docs/design/partitioned_fir.md | head -1 | cut -c1-150
    echo
    echo "what from_spec() takes: CAT-STAGE-017, D64 and the stage contract's row:"
    grep -n 'takes the designer.s arguments' requirements/stage.sdoc
    grep -n -o 'every one takes a spec: [^,]*,' PLAN.md
    grep -n -o 'fft_plan<S>::from_spec(fft_spec{n}, workspace)' PLAN.md
    grep -n -o "the designer's spec and any other arguments in" docs/contracts/stage.md
    echo "the lines of requirements/ and docs/contracts/ that say 'takes a spec': $(grep -rn -i 'takes a spec' requirements docs/contracts | wc -l)"
    echo
    echo "a constexpr factory that returns a status:"
    grep -n 'static constexpr expected<delay_line_design, status> from_spec' include/catenae/delay_line.h | cut -c1-150
    grep -n 'constexpr auto made = delay_line' tests/test_delay_line.cpp | cut -c1-150
    echo
    echo "N26, and section 15's first pull request on V15:"
    grep -n -A3 '^- \*\*N26\.\*\*' docs/design/partitioned_fir.md | cut -c1-150
    grep -n 'and of V15 whether' docs/design/partitioned_fir.md | cut -c1-150
} > "$OUT/library.txt"

# No line of OUT ends in a space, so the files pass git's whitespace check.
for written in "$OUT"/*.txt; do
    sed -i 's/[ \t]*$//' "$written"
done

echo "done: $OUT"
