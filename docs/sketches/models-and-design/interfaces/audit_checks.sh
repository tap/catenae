#!/bin/sh
# Copyright 2026 Timothy Place
#
# The lead's checks of the major findings of the audit of the amendment (docs/audits/
# 2026-12-11-interfaces-amendment.md), each run against the draft and the code at the audited
# commit. Throwaway evidence: nothing builds on it.
#
#     eval "$(scripts/fetch_sysml_tools.sh DIR | tail -2 | sed 's/^/export /')"
#     docs/sketches/models-and-design/interfaces/audit_checks.sh
#
# Each check prints `holds` when what the finding says is so, and the line of output that shows
# it; the script fails if any finding does not hold.
set -eu
: "${CATENAE_OPENSYSML:?set CATENAE_OPENSYSML to the pinned OpenSysML (scripts/fetch_sysml_tools.sh)}"
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
plan=$root/docs/sketches/models-and-design/plan.md
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failed=0

overlay() {
    rm -rf "$work/m"
    cp -r "$root/models" "$work/m"
    rm -rf "$work/m/tests"
    cp -r "$here/models/." "$work/m/"
}

export_model() {
    (cd "$work/m" &&
        "$CATENAE_OPENSYSML" -strict -validate ./*.sysml families/*.sysml > "$work/validate.txt" 2>&1 &&
        "$CATENAE_OPENSYSML" -convert api-json -library-references "$work/lib.json" -o "$work/m.json" \
            ./*.sysml families/*.sysml > /dev/null 2>&1)
}

# edit FILE OLD NEW: OLD's first occurrence in the overlay's FILE replaced by NEW (escapes read).
edit() {
    python3 - "$work/m/$1" "$2" "$3" <<'PY'
import pathlib, sys
path, old, new = sys.argv[1:]
old, new = (s.encode().decode("unicode_escape") for s in (old, new))
text = pathlib.Path(path).read_text()
if old not in text:
    sys.exit(f"audit_checks: {old!r} not found in {path}")
pathlib.Path(path).write_text(text.replace(old, new, 1))
PY
}

# compiles CXX FILE: whether FILE compiles, -fsyntax-only, as measure.sh compiles, over the
# headers in $inc (the repository's, or a changed copy of them).
inc=$root/include
compiles() {
    "$1" -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Werror -fsyntax-only \
        -I"$work" -I"$inc" -I"$root/tests/fixtures" -I"$work/gen" "$2" > "$work/out.txt" 2>&1
}

# code_edit OLD NEW: a copy of include/ in $work/inc, with OLD's one occurrence in biquad.h
# replaced by NEW; $inc names it.
code_edit() {
    rm -rf "$work/inc" && cp -r "$root/include" "$work/inc"
    python3 - "$work/inc/catenae/biquad.h" "$1" "$2" <<'PY'
import pathlib, sys
path, old, new = sys.argv[1:]
old, new = (s.encode().decode("unicode_escape") for s in (old, new))
text = pathlib.Path(path).read_text()
if text.count(old) != 1:
    sys.exit(f"audit_checks: {old!r} is not in biquad.h once")
pathlib.Path(path).write_text(text.replace(old, new))
PY
    inc=$work/inc
}

# verdict ID TEXT CONDITION...: prints holds or DOES NOT HOLD for the finding.
verdict() {
    id=$1 text=$2
    shift 2
    if "$@"; then
        echo "$id: holds: $text"
    else
        echo "$id: DOES NOT HOLD: $text"
        failed=$((failed + 1))
    fi
}

both_compile() {
    compiles g++ "$1" && compiles clang++ "$1"
}

neither_compiles() {
    ! compiles g++ "$1" && ! compiles clang++ "$1"
}

mkdir -p "$work/gen/catenae"
sed -e 's/@CATENAE_CONFIG_WRITER@/audit_checks.sh/' -e 's/@CATENAE_CHECKS_VALUE@/CATENAE_CHECKS_BOUNDARY/' \
    -e 's/@CATENAE_FLUSH_TO_ZERO_VALUE@/1/' -e 's/@CATENAE_FFT_[FQ][0-9]*_VALUE@/CATENAE_FFT_OWN/' \
    "$root/tools/config/config.h.in" > "$work/gen/catenae/config.h"
THREE="RecursiveFilters::Biquad ThreadsAndClocks::Handoff ThreadsAndClocks::Mailbox"

echo "== The draft as committed"
overlay
export_model
python3 "$here/generate.py" "$work/m.json" "$work/lib.json" $THREE > "$work/interfaces.h" 2> /dev/null
verdict baseline "the draft validates and conforms.cpp compiles on both compilers" both_compile "$here/conforms.cpp"
cp "$work/m.json" "$work/base.json"
cp "$work/lib.json" "$work/base_lib.json"

echo
echo "== The check of the code (check 11)"

# A1: a parameter the model says is written, where the code only reads it, passes.
overlay
edit contracts.sysml '@CatenaeMetadata::Mutating;\n        in design : Design;' \
    '@CatenaeMetadata::Mutating;\n        inout design : Design;'
export_model
python3 "$here/generate.py" "$work/m.json" "$work/lib.json" $THREE > "$work/interfaces.h" 2> /dev/null
verdict A1 "SetDesign's design made inout validates and compiles on both (biquad::set_design takes const design_type&)" \
    both_compile "$here/conforms.cpp"

# A5: a parameter added on a component's redefinition is not read.
overlay
edit families/recursive_filters.sysml 'action :>> run {\n            perform kernel.biquad_cascade_block;' \
    'action :>> run {\n            in gain : ScalarValues::Natural;\n            perform kernel.biquad_cascade_block;'
export_model
python3 "$here/generate.py" "$work/m.json" "$work/lib.json" $THREE > "$work/interfaces.h" 2> /dev/null
verdict A5 "a sixth parameter on Biquad's run redefinition validates and compiles on both" \
    both_compile "$here/conforms.cpp"

# D2: an operation checked "by its name alone" is not checked: handoff has no make.
overlay
edit families/threads_and_clocks.sysml 'part def Handoff :> CatenaeContracts::Junction {' \
    'part def Handoff :> CatenaeContracts::Junction, CatenaeContracts::MadeByDesigner {'
export_model
python3 "$here/generate.py" "$work/m.json" "$work/lib.json" $THREE > "$work/interfaces.h" 2> "$work/by_name.txt"
verdict D2 "Handoff given MadeByDesigner (handoff.h has no make) compiles on both; the header holds: $(grep -c 'make' "$work/interfaces.h") lines naming make, all comments: $(grep 'make' "$work/interfaces.h" | grep -vc '^ *//' || true) not" \
    both_compile "$here/conforms.cpp"

# D5: with the primary template the plan describes, an instance the specialization misses passes.
overlay
edit families/recursive_filters.sysml '        attribute Overflow : BiquadOverflow;\n' ''
export_model
python3 "$here/generate.py" "$work/m.json" "$work/lib.json" RecursiveFilters::Biquad > "$work/interfaces.h" 2> /dev/null
sed 's/^struct conforms;$/struct conforms { static constexpr bool value = true; };/' "$work/interfaces.h" > "$work/primary.h"
cat > "$work/overflow.cpp" <<'CPP'
#include "primary.h"
static_assert(catenae_model::conforms<catenae::biquad<catenae::q31, 2, 1, catenae::biquad_overflow::saturates>>::value, "");
CPP
verdict D5 "Biquad without Overflow, under a primary template that states nothing, passes biquad<q31, 2, 1, saturates> on both" \
    both_compile "$work/overflow.cpp"

# D4: a function part cannot be spelled.
overlay
export_model
python3 "$here/generate.py" "$work/m.json" "$work/lib.json" ThreadsAndClocks::Feeding ThreadsAndClocks::FedBy \
    > "$work/interfaces.h" 2> /dev/null || true
printf '#include "interfaces.h"\n' > "$work/fn.cpp"
verdict D4 "the check generated for Feeding and FedBy ($(grep -m2 -o 'conforms<catenae::[a-z_]*<[^>]*>>' "$work/interfaces.h" | tr '\n' ' ')) compiles on neither" \
    neither_compiles "$work/fn.cpp"
grep -m1 error "$work/out.txt" | sed "s|$work/||; s|^|    |"

# D10, A7: the other drafted classes, compiled.
python3 "$here/generate.py" "$work/m.json" "$work/lib.json" RecursiveFilters::RampedBiquad RecursiveFilters::Svf \
    > "$work/interfaces.h" 2> /dev/null
cat > "$work/rest.cpp" <<'CPP'
#include "interfaces.h"
static_assert(catenae_model::conforms<catenae::ramped_biquad<float, 2>>::value, "");
static_assert(catenae_model::conforms<catenae::svf<float, 2>>::value, "");
CPP
verdict D10 "the check for RampedBiquad and Svf, both drafted RestsAtZero, compiles on neither" neither_compiles "$work/rest.cpp"
grep -E 'error' "$work/out.txt" | grep -o 'RecursiveFilters::[A-Za-z]*: [^"]*' | sort -u | sed 's/^/    /'
grep -n 'void reset(state& st) const noexcept' "$root/include/catenae/ramped_biquad.h" "$root/include/catenae/svf.h" \
    | sed "s|$root/||; s/^/    /"

# C4: the stage contract's run, as generate.py spells it, on a stage with a control (D61).
cat > "$work/controlled.cpp" <<'CPP'
#include <type_traits>
#include <utility>
#include "catenae_fixtures/controlled.h"
#include "catenae/stage_traits.h"
template <typename, template <typename> class Op, typename P> struct detect : std::false_type {};
template <template <typename> class Op, typename P> struct detect<std::void_t<Op<P>>, Op, P> : std::true_type {};
template <typename P> using run_call = decltype(std::declval<const P&>().run(
    std::declval<typename P::state&>(), std::declval<typename P::workspace&>(),
    std::declval<typename P::input_port::input_view>(), std::declval<typename P::output_port::output_view>()));
static_assert(catenae::stage_traits<catenae_fixtures::swept<2>>::has_controls, "");
static_assert(!detect<void, run_call, catenae_fixtures::swept<2>>::value, "run : Run fails on a stage with a control");
static_assert(detect<void, run_call, catenae_fixtures::fixed_delay<2>>::value, "and holds on one without");
CPP
verdict C4 "the contract's run : Run does not compile on the battery's controlled fixture and does on one without, on both" \
    both_compile "$work/controlled.cpp"
grep -o 'svf<S, Ch, Sections, svf_control::frequency>[^,]*, `svf_control::none` the default' "$root/PLAN.md" | sed 's/^/    PLAN.md (D61): /'

# A4, C10: the generated call form does not tell a static member from one that is not.
cat > "$work/static.cpp" <<'CPP'
#include <utility>
struct with_static { static int make(int) noexcept { return 0; } };
struct with_member { int make(int) const noexcept { return 0; } };
template <typename P> using make_call = decltype(std::declval<const P&>().make(std::declval<int>()));
static_assert(sizeof(make_call<with_static>) > 0 && sizeof(make_call<with_member>) > 0, "");
CPP
verdict A4 "the form std::declval<const P&>().make(...) compiles for a static make and for a member one, on both" \
    both_compile "$work/static.cpp"
grep -n 'static .*make(' "$root/include/catenae/biquad.h" | head -1 | sed "s/^/    biquad.h:/"
grep -n 'message make of Make from control to stage\|message run of Run from audio to stage' "$here/models/threads.sysml" \
    | sed 's/^/    threads.sysml:/'

# A6: the template parameter kinds: a 32-bit unsigned divisor is spelled std::size_t.
cat > "$work/kinds.cpp" <<'CPP'
#include <cstddef>
#include <cstdint>
template <typename T> struct conforms { static constexpr bool value = false; };
template <typename S, std::uint32_t Divisor> struct stage {};
template <typename S, std::size_t Divisor> struct conforms<stage<S, Divisor>> { static constexpr bool value = true; };
static_assert(conforms<stage<float, 2>>::value, "the generated size_t specialization matches a uint32_t parameter");
CPP
if compiles clang++ "$work/kinds.cpp"; then clang=matches; else clang="does not match"; fi
verdict A6 "a std::size_t specialization of a std::uint32_t parameter does not match under g++ (clang++: it $clang)" \
    sh -c "! $(command -v g++) -std=c++17 -fsyntax-only '$work/kinds.cpp' > /dev/null 2>&1"
grep -n 'std::uint32_t Divisor' "$root/include/catenae/iir_halfband.h" | head -1 | sed 's/^/    iir_halfband.h:/'
grep -n 'int Bits' "$root/include/catenae/dither.h" | head -1 | sed 's/^/    dither.h:/'

# B2: two parameters of one kind swapped in the model pass.
overlay
edit families/threads_and_clocks.sysml '        attribute Capacity : Natural;\n        attribute Target : Natural;\n' \
    '        attribute Target : Natural;\n        attribute Capacity : Natural;\n'
export_model
python3 "$here/generate.py" "$work/m.json" "$work/lib.json" $THREE > "$work/interfaces.h" 2> /dev/null
verdict B2 "Handoff's Capacity and Target swapped ($(grep -o 'conforms<catenae::handoff<[^>]*>>' "$work/interfaces.h")) compiles on both" \
    both_compile "$here/conforms.cpp"

# B4: the code may take by value, or take one more defaulted argument, and still pass.
overlay
export_model
python3 "$here/generate.py" "$work/m.json" "$work/lib.json" $THREE > "$work/interfaces.h" 2> /dev/null
code_edit 'constexpr void set_design(const design_type& design) noexcept {' \
    'constexpr void set_design(design_type design, [[maybe_unused]] int extra = 0) noexcept {'
verdict B4 "biquad's set_design taking its design by value and an extra defaulted int compiles on both" \
    both_compile "$here/conforms.cpp"

# B6: a member the stage contract requires and the draft's Stage leaves out is the traits' alone.
code_edit '    /// The design'"'"'s residue bound.\n    float flush_residue() const noexcept {\n        return m_design.flush_residue();\n    }\n' ''
printf '#include "catenae/biquad.h"\n#include "catenae/stage_traits.h"\nstatic_assert(catenae::stage_traits<catenae::biquad<float, 2>>::input_group == 1, "");\n' \
    > "$work/traits.cpp"
verdict B6 "biquad without flush_residue: the generated check compiles on both, and stage_traits refuses it on both" \
    sh -c "inc='$inc'; $(command -v g++) -std=c++17 -fsyntax-only -I'$work' -I'$inc' -I'$work/gen' '$here/conforms.cpp' &&
           $(command -v clang++) -std=c++17 -fsyntax-only -I'$work' -I'$inc' -I'$work/gen' '$here/conforms.cpp' &&
           ! $(command -v g++) -std=c++17 -fsyntax-only -I'$inc' -I'$work/gen' '$work/traits.cpp' 2> '$work/traits.txt' &&
           ! $(command -v clang++) -std=c++17 -fsyntax-only -I'$inc' -I'$work/gen' '$work/traits.cpp' 2> /dev/null"
grep -m1 -o 'a stage declares[^"]*' "$work/traits.txt" | sed 's/^/    stage_traits: /'
inc=$root/include
n_traits=$(python3 "$here/generate.py" "$work/m.json" "$work/lib.json" $THREE 2> /dev/null | grep -c 'static_assert(' || true)
echo "    the generated check for the three parts: $n_traits static_asserts"

echo
echo "== The calls and the messages (checks 12 and 9)"

# D3: a delegation whose callee has the caller's name passes, whatever the body.
rm -rf "$work/mut" && mkdir -p "$work/mut"
cp -r "$root/include" "$root/src" "$root/tools" "$work/mut/"
python3 - "$work/mut/include/catenae/biquad.h" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
t = p.read_text()
for old, new in (("return m_design.latency();", "return stage_latency{};"),
                 ("return m_design.tail_frames();", "return 0;"),
                 ("return m_design.practical_tail_frames();", "return 0;")):
    if old not in t:
        sys.exit(f"audit_checks: {old!r} not in biquad.h")
    t = t.replace(old, new)
p.write_text(t)
PY
python3 "$here/part_edges.py" "$work/base.json" "$work/mut" > "$work/edges.txt" 2>&1 || true
verdict D3 "with biquad.h's latency and tails no longer calling the design, the count still holds each perform" \
    sh -c "grep -q 'ok: RecursiveFilters::Biquad.latency performs RecursiveFilters::BiquadDesign.latency' '$work/edges.txt' &&
           grep -q 'ok: RecursiveFilters::Biquad.tail_frames performs' '$work/edges.txt'"
grep -E 'Biquad\.(latency|tail_frames|practical_tail_frames) performs' "$work/edges.txt" | sed 's/^ */    /'

# A2: a message typed by the wrong action def, to a part that has no such operation, passes.
overlay
edit threads.sysml 'message take of Take from audio to box' 'message take of Push from audio to box'
if export_model; then valid=validates; else valid="does not validate"; fi
python3 "$here/generate.py" "$work/m.json" "$work/lib.json" $THREE > "$work/interfaces.h" 2> /dev/null
python3 "$here/part_edges.py" "$work/m.json" "$root" > "$work/edges.txt" 2>&1 && edges=passes || edges=fails
verdict A2 "a message take of Push to the mailbox (which has no push) $valid, compiles, and the count $edges" \
    sh -c "[ '$valid' = validates ] && [ '$edges' = passes ] && g++ -std=c++17 -fsyntax-only -I'$work' -I'$root/include' -I'$work/gen' '$here/conforms.cpp'"

# A3: the interaction states no order between its messages.
order=$(sed -n '/RedesignAcrossThreads/,/^    }/p' "$here/models/threads.sysml" | grep -cE '\bthen\b|\bfirst\b|succession' || true)
verdict A3 "RedesignAcrossThreads has $order successions among its six messages" [ "$order" -eq 0 ]

echo
echo "== The other direction (check 13)"

# D1: docs/Doxyfile removes the stage contract's members by name, so check 13 cannot see them.
dox() {
    (cd "$root" && {
        cat docs/Doxyfile
        echo "GENERATE_XML=YES"
        echo "GENERATE_HTML=NO"
        echo "OUTPUT_DIRECTORY=$work/$1"
        echo "INPUT=include/catenae/biquad.h include/catenae/handoff.h include/catenae/mailbox.h"
        echo "WARN_AS_ERROR=NO"
        echo "GENERATE_TAGFILE="
        [ -z "$2" ] || echo "$2"
    } | doxygen - > /dev/null 2>&1) || true
    python3 "$here/surface.py" "$work/base.json" "$work/base_lib.json" "$work/$1/xml" $THREE
}
if command -v doxygen > /dev/null; then
    dox dox1 "" > "$work/s1.txt"
    dox dox2 "EXCLUDE_SYMBOLS=detail detail::* *::detail *::detail::*" > "$work/s2.txt"
    verdict D1 "with docs/Doxyfile's EXCLUDE_SYMBOLS check 13 reports no member of biquad's; with only its detail patterns, flush_residue" \
        sh -c "grep -q 'Biquad.*0 the model' '$work/s1.txt' && grep -q 'Biquad.*flush_residue' '$work/s2.txt'"
    sed 's/^/    as configured: /' "$work/s1.txt"
    sed 's/^/    detail only:   /' "$work/s2.txt"
    grep -n 'tail_frames() const noexcept' "$root/include/catenae/biquad.h" | head -1 | sed 's/^/    biquad.h:/'
else
    echo "D1: not run: no doxygen on PATH"
fi

echo
echo "== The plan against the repository's rules"

# C1: numbers in the draft, none in models/; PLAN.md 11.2 rule 1.
n_draft=$(grep -rnE 'Q[0-9]+\.[0-9]+|[0-9]+-bit|[0-9]+ to [0-9]+' "$here/models" | wc -l)
n_models=$(grep -rnE 'Q[0-9]+\.[0-9]+|[0-9]+-bit|[0-9]+ to [0-9]+' "$root/models" --include='*.sysml' | wc -l)
verdict C1 "$n_draft lines of the draft carry a Q format, a width or a range, and $n_models of models/" \
    sh -c "[ $n_draft -gt 0 ] && [ $n_models -eq 0 ]"
grep -n 'identifiers and structure, never a requirement' "$root/PLAN.md" | sed 's/^/    PLAN.md:/'

# C3: check 3 within a family, decided 2026-12-10 as free (M14), is reversed and M14 is not named.
verdict C3 "findings.md records M14 decided free within a family; the plan names M14 $(grep -c M14 "$plan") times" \
    sh -c "grep -q 'Check 3 within a package.*(M14): free within a family' '$root/docs/sketches/models-and-design/findings.md' &&
           ! grep -q M14 '$plan' && grep -q 'within a family the$' '$plan'"

# C5: SWE.2 BP1 names the external interfaces; 5.7 does not mention the C ABI or the handler.
s57=$(sed -n '/^### 5.7 /,/^## 6/p' "$plan" | grep -ciE 'external|capi|C ABI|check_failed|handler|hook' || true)
verdict C5 "5.7 mentions external interfaces, the C ABI or the handler $s57 times" [ "$s57" -eq 0 ]

echo
if [ "$failed" -eq 0 ]; then echo "every finding checked holds"; else echo "$failed findings do not hold"; fi
[ "$failed" -eq 0 ]
