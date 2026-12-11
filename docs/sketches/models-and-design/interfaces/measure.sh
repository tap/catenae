#!/bin/sh
# Copyright 2026 Timothy Place
#
# The numbers the amendment to the plan's section 5 quotes, from the drafted model (models/ here,
# laid over the repository's models/) and the library's headers. Throwaway evidence: nothing
# builds on it.
#
#     eval "$(scripts/fetch_sysml_tools.sh DIR | tail -2 | sed 's/^/export /')"
#     docs/sketches/models-and-design/interfaces/measure.sh > docs/sketches/models-and-design/interfaces/measured.txt
#
# 1. The draft, laid over models/, validated by OpenSysML with -strict and exported with the
#    standard library's names (-library-references).
# 2. The compile check generate.py writes for biquad, handoff and mailbox, compiled by GCC and
#    Clang over conforms.cpp's instances.
# 3. Each seeded mismatch, a change to the draft, which must still validate and must fail the
#    compile check (or the part-level count) with the diagnostic it names; a seed whose expectation
#    is `miss: <why>` records what the check cannot see, and fails if it is caught.
# 4. The part-level edges, the draft's declared against the includes, and the whole library's.
# 5. The views views.py draws into views/, where CATENAE_PLANTUML names PlantUML's jar.
# 6. The other direction: what the three classes document that the model does not name, from
#    Doxygen's XML (surface.py), where doxygen is on PATH.
set -eu
: "${CATENAE_OPENSYSML:?set CATENAE_OPENSYSML to the pinned OpenSysML (scripts/fetch_sysml_tools.sh)}"
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
PARTS="RecursiveFilters::Biquad ThreadsAndClocks::Handoff ThreadsAndClocks::Mailbox"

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

generate() {
    python3 "$here/generate.py" "$work/m.json" "$work/lib.json" $PARTS > "$work/interfaces.h" 2> "$work/by_name.txt"
}

compile() {
    "$1" -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Werror -fsyntax-only \
        -I"$work" -I"$root/include" -I"$work/gen" "${2:-$here/conforms.cpp}"
}

# The best of five runs of a command, in seconds.
best_of_five() {
    best=
    for _ in 1 2 3 4 5; do
        start=$(date +%s.%N)
        "$@" > /dev/null 2>&1 || true
        end=$(date +%s.%N)
        t=$(echo "$end - $start" | bc)
        if [ -z "$best" ] || [ "$(echo "$t < $best" | bc)" -eq 1 ]; then best=$t; fi
    done
    printf '%.2f' "$best"
}

# catenae/config.h as the build writes it at the boundary level, every FFT the library's own.
mkdir -p "$work/gen/catenae"
sed -e 's/@CATENAE_CONFIG_WRITER@/measure.sh/' -e 's/@CATENAE_CHECKS_VALUE@/CATENAE_CHECKS_BOUNDARY/' \
    -e 's/@CATENAE_FLUSH_TO_ZERO_VALUE@/1/' -e 's/@CATENAE_FFT_[FQ][0-9]*_VALUE@/CATENAE_FFT_OWN/' \
    "$root/tools/config/config.h.in" > "$work/gen/catenae/config.h"

echo "== 1. The draft over models/"
for f in contracts.sysml families/contracts.sysml families/recursive_filters.sysml \
    families/threads_and_clocks.sysml threads.sysml; do
    echo "  $f: $(wc -l < "$root/models/$f") lines in models/, $(wc -l < "$here/models/$f") in the draft"
done
rm -rf "$work/m" && cp -r "$root/models" "$work/m" && rm -rf "$work/m/tests"
v0=$(cd "$work/m" && best_of_five "$CATENAE_OPENSYSML" -no-record-cache -strict -validate ./*.sysml families/*.sysml)
x0=$(cd "$work/m" && best_of_five "$CATENAE_OPENSYSML" -convert api-json -o "$work/m0.json" ./*.sysml families/*.sysml)
overlay
export_model
v1=$(cd "$work/m" && best_of_five "$CATENAE_OPENSYSML" -no-record-cache -strict -validate ./*.sysml families/*.sysml)
x1=$(cd "$work/m" && best_of_five "$CATENAE_OPENSYSML" -convert api-json -o "$work/m1.json" ./*.sysml families/*.sysml)
echo "  OpenSysML, best of five: validate ${v0} s, export ${x0} s ($(wc -c < "$work/m0.json") bytes) for models/;" \
    "validate ${v1} s, export ${x1} s ($(wc -c < "$work/m1.json") bytes) with the draft"
tail -1 "$work/validate.txt"
python3 "$here/generate.py" --facts "$work/m.json" "$work/lib.json" $PARTS

echo
echo "== 2. The generated check"
generate
echo "interfaces.h: $(grep -c 'static_assert(' "$work/interfaces.h") static_asserts over $(grep -c '^struct conforms<' "$work/interfaces.h") parts; checked by name alone:"
sed 's/^/  /' "$work/by_name.txt"
# The same instances' headers without the check, to price the check alone.
sed -e '/interfaces.h/d' -e 's/^static_assert(catenae_model::conforms<\(.*\)>::value, "");$/static_assert(sizeof(\1) > 0, "");/' \
    "$here/conforms.cpp" > "$work/headers_only.cpp"
sed -i '1a #include <catenae/biquad.h>\n#include <catenae/handoff.h>\n#include <catenae/mailbox.h>' "$work/headers_only.cpp"
for cxx in g++ clang++; do
    if compile "$cxx" > "$work/out.txt" 2>&1; then verdict=passes; else verdict=FAILS; fi
    compile "$cxx" "$work/headers_only.cpp" || { echo "the instances without the check do not compile"; exit 1; }
    with=$(best_of_five compile "$cxx")
    without=$(best_of_five compile "$cxx" "$work/headers_only.cpp")
    echo "$cxx ($("$cxx" --version | head -1)): conforms.cpp $verdict; -fsyntax-only, best of five:" \
        "${with} s with the check, ${without} s for the same instances without it"
    [ "$verdict" = passes ] || head -5 "$work/out.txt"
done

# edit FILE START OLD NEW: in the overlay's FILE, OLD replaced by NEW at its first occurrence
# after START, which must exist.
edit() {
    python3 - "$work/m/$1" "$2" "$3" "$4" <<'PY'
import pathlib, sys
path, start, old, new = sys.argv[1:]
text = pathlib.Path(path).read_text()
at = text.find(start)
hit = text.find(old.encode().decode("unicode_escape"), at) if at >= 0 else -1
if hit < 0:
    sys.exit(f"seed: {start!r} then {old!r} not found in {path}")
old = old.encode().decode("unicode_escape")
pathlib.Path(path).write_text(text[:hit] + new.encode().decode("unicode_escape") + text[hit + len(old):])
PY
}

seeded=0
missed=0
# seed NAME EXPECT FILE START OLD NEW: the compile check must fail on both compilers, each with a
# first error that EXPECT (an extended regex) matches.
seed() {
    name=$1 expect=$2
    shift 2
    overlay
    edit "$@"
    if ! export_model; then
        echo "  $name: MISSED (the seeded draft does not validate: $(tail -1 "$work/validate.txt"))"
        missed=$((missed + 1))
        return
    fi
    generate
    for cxx in g++ clang++; do
        seeded=$((seeded + 1))
        if compile "$cxx" > "$work/out.txt" 2>&1; then
            case $expect in
                miss:*) echo "  $name, $cxx: a recorded miss, it compiles (${expect#miss: })" ;;
                *) echo "  $name, $cxx: MISSED (compiles)"; missed=$((missed + 1)) ;;
            esac
            continue
        fi
        case $expect in
            miss:*) echo "  $name, $cxx: a recorded miss is CAUGHT now: $(grep -m1 error "$work/out.txt")"
                missed=$((missed + 1)); continue ;;
        esac
        first=$(grep -m1 -E 'error' "$work/out.txt" | sed "s|$work/||; s|$root/||")
        count=$(grep -c -E ': error' "$work/out.txt" || true)
        if echo "$first" | grep -q -E "$expect"; then
            echo "  $name, $cxx: caught, $count errors, the first: $first"
        else
            echo "  $name, $cxx: MISSED (first error not /$expect/: $first)"
            missed=$((missed + 1))
        fi
    done
}

echo
echo "== 3. Seeded mismatches, each a change to the draft"
seed run-without-workspace 'run\(state&, input_port::input_view, output_port::output_view\) const does not compile' \
    contracts.sysml 'action def Run {' '        inout ws : Workspace;\n' ''
seed format-after-channels 'type/value mismatch|template argument for (non-type )?template (type )?parameter must be' \
    families/recursive_filters.sysml 'part def Biquad ' \
    '        attribute S : Format;\n        attribute Ch : Natural;\n' \
    '        attribute Ch : Natural;\n        attribute S : Format;\n'
seed handoff-without-push 'wrong number of template arguments|too few template arguments' \
    families/threads_and_clocks.sysml 'part def Handoff ' '        attribute Push : Natural;\n' ''
seed pull-without-real 'pull does not return void' \
    contracts.sysml 'action def Pull {' '        out real : Natural;\n' ''
seed junction-latency-without-state 'latency\(\) const does not compile' \
    contracts.sysml 'part def Junction {' 'action latency : JunctionLatencyOf;' 'action latency : LatencyOf;'
seed set-design-const 'set_design\(const design_type&\) const does not compile' \
    contracts.sysml 'action def SetDesign {' '        @CatenaeMetadata::Mutating;\n' ''
seed take-value-in 'miss: mailbox::take is a member template, which an unevaluated call accepts with any argument' \
    contracts.sysml 'action def Take {' 'out value : Value;' 'in value : Value;'

# pseed NAME EXPECT FILE START OLD NEW: the part-level count must report EXPECT.
pseed() {
    name=$1 expect=$2
    shift 2
    overlay
    edit "$@"
    seeded=$((seeded + 1))
    if ! export_model; then
        echo "  $name: MISSED (the seeded draft does not validate)"
        missed=$((missed + 1))
        return
    fi
    python3 "$here/part_edges.py" "$work/m.json" "$root" > "$work/edges.txt" 2>&1 || true
    line=$(grep -m1 -E "$expect" "$work/edges.txt" || true)
    if [ -n "$line" ]; then
        echo "  $name: caught:$(echo "$line" | sed 's/^ *//; s/^/ /')"
    else
        echo "  $name: MISSED (no line /$expect/)"
        missed=$((missed + 1))
    fi
}
pseed ramped-biquad-undeclared 'missing: RecursiveFilters::RampedBiquad includes RecursiveFilters::Biquad' \
    families/recursive_filters.sysml 'dependency from RampedBiquad to Biquad' 'dependency from RampedBiquad to Biquad;\n' ''
pseed svf-performs-what-it-does-not-call 'FAIL: RecursiveFilters::Svf.run performs RecursiveFilters::SvfKernel.svf_damped' \
    families/recursive_filters.sysml 'part def Svf ' 'perform kernel.svf_derived;' 'perform kernel.svf_damped;'
echo "seeded runs: $seeded, missed: $missed (a recorded miss is not counted)"

echo
echo "== 4. Part-level edges"
overlay
export_model
python3 "$here/part_edges.py" "$work/m.json" "$root" || true

echo
echo "== 5. The views"
if [ -n "${CATENAE_PLANTUML:-}" ]; then
    python3 "$here/views.py" "$work/m.json" "$work/lib.json" "$here/views" | sed "s|$here/||"
else
    echo "  not drawn: set CATENAE_PLANTUML to PlantUML's jar (scripts/fetch_sysml_tools.sh)"
fi

echo
echo "== 6. The other direction: the documented public surface the model does not name"
if command -v doxygen > /dev/null; then
    # docs/Doxyfile's settings over the three headers, with its XML; a warning is not this step's.
    (cd "$root" && {
        cat docs/Doxyfile
        echo "GENERATE_XML=YES"
        echo "GENERATE_HTML=NO"
        echo "OUTPUT_DIRECTORY=$work/dox"
        echo "INPUT=include/catenae/biquad.h include/catenae/handoff.h include/catenae/mailbox.h"
        echo "WARN_AS_ERROR=NO"
        echo "GENERATE_TAGFILE="
    } | doxygen - > "$work/doxygen.txt" 2>&1) || true
    echo "  $(doxygen --version | sed 's/^/Doxygen /')"
    python3 "$here/surface.py" "$work/m.json" "$work/lib.json" "$work/dox/xml" $PARTS | sed 's/^/  /'
else
    echo "  not run: no doxygen on PATH"
fi
[ "$missed" -eq 0 ]
