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
#    standard library's names (-library-references), and the facts the generator reads.
# 2. The compile check generate.py writes for the drafted parts, formatted, compiled by GCC and
#    Clang over conforms.cpp's instances; and its cost on a battery unit, where GTEST_INCLUDE
#    names GoogleTest's include directory.
# 3. The contract layer held to its pages and traits (contract_layer.py), and the messages
#    (messages.py).
# 4. Each seed (seeds.sh): a change to the draft, to a copy of the tree, or to both, run through
#    every check, check_model.py's too for a change to the tree. Each must be caught by the check
#    its expectation names, with a matching line; a seed whose expectation is `miss: <why>`
#    records what no check sees, and fails if one catches it; a `clean` one is not a defect, and
#    fails if any check finds it. The draft must pass its own checks first.
# 5. The part-level edges and the performs (check 12's prototype), and the whole library's.
# 6. The views views.py draws into views/, where CATENAE_PLANTUML names PlantUML's jar.
# 7. The other direction (check 13's prototype): what the parts' headers document that the model
#    does not name, from Doxygen's XML, where doxygen is on PATH.
set -eu
: "${CATENAE_OPENSYSML:?set CATENAE_OPENSYSML to the pinned OpenSysML (scripts/fetch_sysml_tools.sh)}"
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
PARTS="RecursiveFilters::Biquad RecursiveFilters::BiquadDesign RecursiveFilters::RampedBiquad
RecursiveFilters::Svf RecursiveFilters::SvfPlain RecursiveFilters::SvfFrequency RecursiveFilters::SvfDesign
RecursiveFilters::SvfControlledDesign RecursiveFilters::BiquadKernel RecursiveFilters::IirFixed
ThreadsAndClocks::Handoff ThreadsAndClocks::Mailbox ThreadsAndClocks::Feeding ThreadsAndClocks::FedBy
Contracts::Named Contracts::Chain Contracts::Span Contracts::Expected Contracts::Ratio Contracts::Ports
Contracts::TableView Prototype::Toggled Prototype::ToggledPlain Prototype::ToggledLevel Prototype::Swept"
# The parts whose public header Doxygen reads for step 7: each has a class of its own name.
SURFACE="RecursiveFilters::Biquad RecursiveFilters::BiquadDesign RecursiveFilters::RampedBiquad
RecursiveFilters::Svf RecursiveFilters::SvfDesign ThreadsAndClocks::Handoff ThreadsAndClocks::Mailbox
Contracts::Named Contracts::Chain"

overlay() {
    rm -rf "$work/m"
    cp -rL "$root/models" "$work/m"
    rm -rf "$work/m/tests"
    cp -r "$here/models/." "$work/m/"
}

validate_model() {
    (cd "$work/m" && "$CATENAE_OPENSYSML" -strict -validate ./*.sysml families/*.sysml > "$work/validate.txt" 2>&1)
}

export_model() {
    (cd "$work/m" &&
        "$CATENAE_OPENSYSML" -convert api-json -library-references "$work/lib.json" -o "$work/m.json" \
            ./*.sysml families/*.sysml > /dev/null 2>&1)
}

generate() {
    # shellcheck disable=SC2086
    python3 "$here/generate.py" "$work/m.json" "$work/lib.json" --format clang-format $PARTS \
        > "$work/interfaces.h" 2> "$work/listed.txt"
}

compile() {
    "$1" -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Werror -fsyntax-only \
        -I"$work" -I"${3:-$root/include}" -I"$work/gen" "${2:-$here/conforms.cpp}"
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
mkdir -p "$work/gen/catenae" "$work/trait_members"
sed -e 's/@CATENAE_CONFIG_WRITER@/measure.sh/' -e 's/@CATENAE_CHECKS_VALUE@/CATENAE_CHECKS_BOUNDARY/' \
    -e 's/@CATENAE_FLUSH_TO_ZERO_VALUE@/1/' -e 's/@CATENAE_FFT_[FQ][0-9]*_VALUE@/CATENAE_FFT_OWN/' \
    "$root/tools/config/config.h.in" > "$work/gen/catenae/config.h"

echo "== 1. The draft over models/"
for f in contracts.sysml lifecycle.sysml families/contracts.sysml families/recursive_filters.sysml \
    families/threads_and_clocks.sysml threads.sysml prototype.sysml; do
    if [ -f "$root/models/$f" ]; then was="$(wc -l < "$root/models/$f") lines in models/"; else was="new"; fi
    echo "  $f: $was, $(wc -l < "$here/models/$f") in the draft"
done
rm -rf "$work/m" && cp -rL "$root/models" "$work/m" && rm -rf "$work/m/tests"
v0=$(cd "$work/m" && best_of_five "$CATENAE_OPENSYSML" -no-record-cache -strict -validate ./*.sysml families/*.sysml)
x0=$(cd "$work/m" && best_of_five "$CATENAE_OPENSYSML" -convert api-json -o "$work/m0.json" ./*.sysml families/*.sysml)
overlay
validate_model
export_model
v1=$(cd "$work/m" && best_of_five "$CATENAE_OPENSYSML" -no-record-cache -strict -validate ./*.sysml families/*.sysml)
x1=$(cd "$work/m" && best_of_five "$CATENAE_OPENSYSML" -convert api-json -o "$work/m1.json" ./*.sysml families/*.sysml)
echo "  OpenSysML, best of five: validate ${v0} s, export ${x0} s ($(wc -c < "$work/m0.json") bytes) for models/;" \
    "validate ${v1} s, export ${x1} s ($(wc -c < "$work/m1.json") bytes) with the draft"
tail -1 "$work/validate.txt"
# shellcheck disable=SC2086
python3 "$here/generate.py" --facts "$work/m.json" "$work/lib.json" $PARTS
cp "$work/m.json" "$work/base.json"
cp "$work/lib.json" "$work/base_lib.json"

echo
echo "== 2. The generated check"
generate
echo "interfaces.h: $(wc -l < "$work/interfaces.h") lines, $(grep -c 'static_assert(' "$work/interfaces.h") static_asserts" \
    "over $(grep -c '^ *struct conforms<' "$work/interfaces.h") parts; listed, not checked:"
sed 's/^/  /' "$work/listed.txt"
cp "$work/interfaces.h" "$work/base_interfaces.h"
# The same instances' headers without the check, to price the check alone.
sed -e '/interfaces.h/d' -e 's/^static_assert(catenae_model::conforms<\(.*\)>::value, "");$/static_assert(sizeof(\1) > 0, "");/' \
    -e "s|\"\\.\\./\\.\\./\\.\\./\\.\\./|\"$root/|" -e "s|\"toggled.h\"|\"$here/toggled.h\"|" \
    "$here/conforms.cpp" > "$work/headers_only.cpp"
for cxx in g++ clang++; do
    if compile "$cxx" > "$work/out.txt" 2>&1; then verdict=passes; else verdict=FAILS; fi
    compile "$cxx" "$work/headers_only.cpp" > /dev/null 2>&1 || { echo "the instances without the check do not compile"; exit 1; }
    with=$(best_of_five compile "$cxx")
    without=$(best_of_five compile "$cxx" "$work/headers_only.cpp")
    echo "$cxx ($("$cxx" --version | head -1)): conforms.cpp $verdict; -fsyntax-only, best of five:" \
        "${with} s with the check, ${without} s for the same instances without it"
    [ "$verdict" = passes ] || head -5 "$work/out.txt"
done
for set in gcc clang; do
    cxx=g++; [ "$set" = clang ] && cxx=clang++
    flags=$(grep -v '^#' "$root/tools/warnings/$set.txt" | tr '\n' ' ')
    # shellcheck disable=SC2086
    if "$cxx" -std=c++17 -fno-exceptions -fno-rtti $flags -Werror -fsyntax-only -I"$work" -I"$root/include" \
        -I"$work/gen" "$here/conforms.cpp" > "$work/strict.txt" 2>&1; then
        echo "  the strict warning set tools/warnings/$set.txt with -Werror: clean"
    else
        echo "  the strict warning set tools/warnings/$set.txt: $(grep -c 'error' "$work/strict.txt") errors"
    fi
done
mkdir -p "$work/lay/include/catenae"
cp "$work/interfaces.h" "$work/lay/include/catenae/interfaces.h"
if python3 "$root/scripts/check_layout.py" --root "$work/lay" > "$work/layout.txt" 2>&1; then
    echo "  scripts/check_layout.py over it as include/catenae/interfaces.h: clean"
else
    echo "  scripts/check_layout.py: $(head -1 "$work/layout.txt")"
fi
if clang-format --style=file:"$root/.clang-format" --dry-run -Werror "$work/interfaces.h" > /dev/null 2>&1; then
    echo "  clang-format ($(clang-format --version | sed 's/.*version //')) --dry-run -Werror: formatted"
else
    echo "  clang-format --dry-run -Werror: NOT formatted"
fi
if command -v clang-tidy > /dev/null; then
    if clang-tidy --quiet --config-file="$root/.clang-tidy" --header-filter='interfaces\.h' "$here/conforms.cpp" -- \
        -std=c++17 -fno-exceptions -fno-rtti -I"$work" -I"$root/include" -I"$work/gen" > "$work/tidy.txt" 2>&1; then
        echo "  clang-tidy with .clang-tidy over interfaces.h: $(grep -c 'warning:' "$work/tidy.txt" || true) findings"
    else
        echo "  clang-tidy: $(grep -m1 -E 'warning:|error:' "$work/tidy.txt")"
    fi
fi

# The cost of the check in a battery unit: tests/test_biquad.cpp as the build compiles it, then
# with the generated header included and its own parts' instances asserted at its end.
if [ -n "${GTEST_INCLUDE:-}" ]; then
    unit="$root/tests/test_biquad.cpp"
    {
        cat "$unit"
        echo '#include "interfaces.h"'
        echo 'static_assert(catenae_model::conforms<catenae::biquad<float, 2>>::value, "");'
        echo 'static_assert(catenae_model::conforms<catenae::biquad<catenae::q31, 2, 1>>::value, "");'
        echo 'static_assert(catenae_model::conforms<catenae::biquad_design<float, 2>>::value, "");'
    } > "$work/unit_hook.cpp"
    battery() {
        "$1" -std=c++17 -fno-exceptions -fno-rtti -fsyntax-only -I"$work" -I"$root/include" -I"$work/gen" \
            -I"$root/tests" -I"$root/tests/support" -I"$root/tests/fixtures" -I"$root/examples" -I"$GTEST_INCLUDE" \
            -DGTEST_HAS_EXCEPTIONS=0 -DGTEST_HAS_RTTI=0 "$2"
    }
    for cxx in g++ clang++; do
        if battery "$cxx" "$work/unit_hook.cpp" > "$work/hook.txt" 2>&1; then
            plain=$(best_of_five battery "$cxx" "$unit")
            hooked=$(best_of_five battery "$cxx" "$work/unit_hook.cpp")
            echo "  $cxx, tests/test_biquad.cpp, -fsyntax-only, best of five: ${plain} s as it is," \
                "${hooked} s with interfaces.h and three instances of two of its parts asserted"
        else
            echo "  $cxx: the battery unit with the hook does not compile: $(grep -m1 error "$work/hook.txt")"
        fi
    done
else
    echo "  the battery unit's cost: not measured (set GTEST_INCLUDE to GoogleTest's include directory)"
fi

# The line O24's answer keeps: the members a trait requires asserted by their exact type too, over
# the same conforming instances. Each part and member it fails on is a form the contract page
# allows.
# shellcheck disable=SC2086
python3 "$here/generate.py" --trait-members "$work/m.json" "$work/lib.json" $PARTS \
    > "$work/trait_members/interfaces.h" 2> /dev/null || true
echo "  --trait-members: $(grep -c 'static_assert(' "$work/trait_members/interfaces.h") static_asserts;" \
    "conforms.cpp fails at these parts and members (g++):"
g++ -std=c++17 -fno-exceptions -fno-rtti -fsyntax-only -I"$work/trait_members" -I"$root/include" -I"$work/gen" \
    "$here/conforms.cpp" > "$work/trait_members.txt" 2>&1 || true
sed -n 's/.*static assertion failed: \([A-Za-z:]*\): \([a-z_]*\) is not.*/\1 \2/p' "$work/trait_members.txt" |
    sort -u | awk '{ m[$1] = m[$1] " " $2 } END { for (p in m) print "    " p ":" m[p] }' | sort

echo
echo "== 3. The contract layer and the messages"
python3 "$here/contract_layer.py" "$work/m.json" "$root" "$work/m" > "$work/base_layer.txt" 2>&1 || true
sed 's/^/  /' "$work/base_layer.txt"
python3 "$here/messages.py" "$work/m.json" "$root" > "$work/base_messages.txt" 2>&1 || true
sed 's/^/  /' "$work/base_messages.txt"
python3 "$here/part_edges.py" "$work/m.json" "$root" > "$work/base_edges.txt" 2>&1 || true
if grep -q 'FAIL' "$work/base_layer.txt" "$work/base_messages.txt" "$work/base_edges.txt"; then
    echo "the draft fails its own checks:"
    grep -h 'FAIL' "$work/base_layer.txt" "$work/base_messages.txt" "$work/base_edges.txt" | sed 's/^/  /'
    exit 1
fi
# What the checks add to a run of check_model.py on a change, beside the export's growth (section
# 1) and the battery's compile (section 2): each script's own time, best of five.
# shellcheck disable=SC2086
echo "  each check's own time, best of five: generate.py $(best_of_five python3 "$here/generate.py" "$work/m.json" \
    "$work/lib.json" --format clang-format $PARTS) s, contract_layer.py $(best_of_five python3 "$here/contract_layer.py" \
    "$work/m.json" "$root" "$work/m") s, messages.py $(best_of_five python3 "$here/messages.py" "$work/m.json" "$root") s," \
    "part_edges.py $(best_of_five python3 "$here/part_edges.py" "$work/m.json" "$root") s"

# edit FILE START OLD NEW: in FILE, OLD replaced by NEW at its first occurrence after START,
# which must exist.
edit() {
    python3 - "$1" "$2" "$3" "$4" <<'PY'
import pathlib, sys
path, start, old, new = sys.argv[1:]
u = lambda s: s.encode().decode("unicode_escape")
text = pathlib.Path(path).read_text()
at = text.find(u(start))
hit = text.find(u(old), at) if at >= 0 else -1
if hit < 0:
    sys.exit(f"seed: {start!r} then {old!r} not found in {path}")
pathlib.Path(path).write_text(text[:hit] + u(new) + text[hit + len(u(old)):])
PY
}

seeded=0
missed=0

# wanted NAME: whether a seed runs; ONLY, a regular expression, narrows a run to the seeds it names.
wanted() {
    echo "$1" | grep -q -E "${ONLY:-.}"
}

# fresh CHECK: the first failure of CHECK's run on a seed that its run on the draft did not give,
# so a failure the draft already has (section 3 prints it) is not read as the seed's.
fresh() {
    grep 'FAIL' "$work/base_$1.txt" > "$work/known.txt" || true
    grep 'FAIL' "$work/$1.txt" | grep -v -x -F -f "$work/known.txt" | head -1
}

# judge NAME EXPECT: each check's first finding, in $work/found, against EXPECT.
judge() {
    name=$1 expect=$2
    seeded=$((seeded + 1))
    case $expect in
        '?')
            echo "  $name: found:"
            sed 's/^/      /' "$work/found"
            return ;;
        clean)
            if [ -s "$work/found" ]; then
                echo "  $name: a change that is not a defect is FAILED: $(head -1 "$work/found")"
                missed=$((missed + 1))
            else
                echo "  $name: not a defect, and every check passes it"
            fi
            return ;;
        miss:*)
            if [ -s "$work/found" ]; then
                echo "  $name: a recorded miss is CAUGHT now: $(head -1 "$work/found")"
                missed=$((missed + 1))
            else
                echo "  $name: a recorded miss (${expect#miss: })"
            fi
            return ;;
    esac
    check=${expect%%:*}
    pattern=${expect#*:}
    if [ "$check" = compile ]; then
        lines=$(grep -E '^compile ' "$work/found" || true)
        if [ "$(echo "$lines" | grep -c -E "$pattern")" -eq 2 ]; then
            echo "  $name: caught by the compile check on both compilers:" \
                "$(echo "$lines" | head -1 | sed 's/^compile [^ ]* //')"
            return
        fi
    elif line=$(grep -m1 -E "^$check .*$pattern" "$work/found"); then
        echo "  $name: caught by $check: $(echo "$line" | sed "s/^$check //")"
        return
    fi
    echo "  $name: MISSED (no $check finding /$pattern/; found: $(head -1 "$work/found" || echo nothing))"
    missed=$((missed + 1))
}

# seed NAME EXPECT FILE START OLD NEW [START OLD NEW]...: a change to the draft's FILE, one edit
# or several, run through every check.
seed() {
    name=$1 expect=$2 file=$3
    wanted "$name" || return 0
    shift 3
    overlay
    : > "$work/found"
    while [ $# -ge 3 ]; do
        if ! edit "$work/m/$file" "$1" "$2" "$3"; then
            echo "  $name: SEED TEXT NOT FOUND"
            missed=$((missed + 1))
            return
        fi
        shift 3
    done
    draft_checks "$root"
    judge "$name" "$expect"
}

# draft_checks ROOT: the draft in $work/m validated, exported, generated, compiled over ROOT's
# headers, and checks 9, 12 and 14 run over ROOT; each one's first new finding into $work/found.
draft_checks() {
    if ! validate_model; then
        echo "validate $(grep -v '^✓' "$work/validate.txt" | grep -m1 -E 'rror|:[0-9]+:' | sed "s|$work/m/||")" >> "$work/found"
        return
    fi
    export_model
    if ! generate; then
        echo "generate $(grep -m1 -i -E 'refus|error|Traceback' "$work/listed.txt")" >> "$work/found"
    fi
    for cxx in g++ clang++; do
        if ! compile "$cxx" "$here/conforms.cpp" "$1/include" > "$work/out.txt" 2>&1; then
            echo "compile $cxx $(grep -m1 -E 'error' "$work/out.txt" | sed "s|$work/||; s|$root/||")" >> "$work/found"
        fi
    done
    python3 "$here/contract_layer.py" "$work/m.json" "$1" "$work/m" > "$work/layer.txt" 2>&1 || true
    fresh layer | sed 's/^FAIL /layer /' >> "$work/found" || true
    python3 "$here/messages.py" "$work/m.json" "$1" > "$work/messages.txt" 2>&1 || true
    fresh messages | sed 's/^FAIL /messages /' >> "$work/found" || true
    python3 "$here/part_edges.py" "$work/m.json" "$1" > "$work/edges.txt" 2>&1 || true
    fresh edges | sed 's/^ *FAIL: /edges /' >> "$work/found" || true
}

# A copy of the tree's tracked files, made once, which a code seed changes and restores: no link
# back to the tree, so no seed can write into it.
shadow="$work/root"
mkdir -p "$shadow"
(cd "$root" && git ls-files -z | xargs -0 cp --parents -t "$shadow")
python3 "$root/scripts/check_model.py" --root "$shadow" > "$work/base_model.txt" 2>&1 ||
    { echo "check_model.py fails on the tree:"; grep 'FAIL' "$work/base_model.txt" | head -3; exit 1; }

# rseed NAME EXPECT PATH OLD NEW: a change to the copy's PATH, which must hold OLD; the draft's
# checks, unchanged, run over it: the compile check, checks 9, 12 and 14, and check_model.py.
rseed() {
    name=$1 expect=$2 path=$3 old=$4 new=$5
    wanted "$name" || return 0
    overlay
    : > "$work/found"
    cp "$shadow/$path" "$work/restore"
    if ! edit "$shadow/$path" "" "$old" "$new"; then
        echo "  $name: SEED TEXT NOT FOUND"
        missed=$((missed + 1))
        return
    fi
    cp "$work/base_interfaces.h" "$work/interfaces.h"
    for cxx in g++ clang++; do
        if ! compile "$cxx" "$here/conforms.cpp" "$shadow/include" > "$work/out.txt" 2>&1; then
            echo "compile $cxx $(grep -m1 -E 'error' "$work/out.txt" | sed "s|$work/||; s|$root/||")" >> "$work/found"
        fi
    done
    python3 "$here/contract_layer.py" "$work/base.json" "$shadow" "$work/m" > "$work/layer.txt" 2>&1 || true
    fresh layer | sed 's/^FAIL /layer /' >> "$work/found" || true
    python3 "$here/messages.py" "$work/base.json" "$shadow" > "$work/messages.txt" 2>&1 || true
    fresh messages | sed 's/^FAIL /messages /' >> "$work/found" || true
    python3 "$here/part_edges.py" "$work/base.json" "$shadow" > "$work/edges.txt" 2>&1 || true
    fresh edges | sed 's/^ *FAIL: /edges /' >> "$work/found" || true
    python3 "$root/scripts/check_model.py" --root "$shadow" > "$work/model.txt" 2>&1 || true
    fresh model | sed 's/^FAIL /model /' >> "$work/found" || true
    cp "$work/restore" "$shadow/$path"
    judge "$name" "$expect"
}

# rmseed NAME EXPECT PATH OLD NEW FILE START MOLD MNEW: a change to the copy's PATH and one to the
# draft's FILE together, run through every check over the copy.
rmseed() {
    name=$1 expect=$2 path=$3 old=$4 new=$5 file=$6
    wanted "$name" || return 0
    shift 6
    overlay
    : > "$work/found"
    cp "$shadow/$path" "$work/restore"
    if ! edit "$shadow/$path" "" "$old" "$new" || ! edit "$work/m/$file" "$1" "$2" "$3"; then
        cp "$work/restore" "$shadow/$path"
        echo "  $name: SEED TEXT NOT FOUND"
        missed=$((missed + 1))
        return
    fi
    draft_checks "$shadow"
    cp "$work/restore" "$shadow/$path"
    judge "$name" "$expect"
}

# cseed NAME EXPECT FILE OLD NEW: rseed on include/catenae/FILE.
cseed() {
    name=$1 expect=$2 file=$3
    shift 3
    rseed "$name" "$expect" "include/catenae/$file" "$@"
}

echo
echo "== 4. Seeds, each a change run through every check"
. "$here/seeds.sh"
echo "seeded runs: $seeded, missed: $missed (a recorded miss is not counted)"

echo
echo "== 5. Part-level edges and performs"
overlay
validate_model
export_model
python3 "$here/part_edges.py" "$work/m.json" "$root" || true

echo
echo "== 6. The views"
if [ -n "${CATENAE_PLANTUML:-}" ]; then
    python3 "$here/views.py" "$work/m.json" "$work/lib.json" "$here/views" | sed "s|$here/||"
else
    echo "  not drawn: set CATENAE_PLANTUML to PlantUML's jar (scripts/fetch_sysml_tools.sh)"
fi

echo
echo "== 7. The other direction: the documented public surface the model does not name"
if command -v doxygen > /dev/null; then
    headers=""
    for p in $SURFACE; do
        headers="$headers $(python3 - "$work/m.json" "$p" "$root" <<'PY'
import json, pathlib, sys
sys.path.insert(0, sys.argv[3] + "/scripts")
from check_model import Model
m = Model(json.loads(pathlib.Path(sys.argv[1]).read_text()))
i = next(k for k, q in m.qname.items() if q == sys.argv[2])
print((m.metadata(i).get("Public", {}).get("header") or [""])[0])
PY
)"
    done
    # docs/Doxyfile's settings with EXCLUDE_SYMBOLS limited to the detail namespaces.
    (cd "$root" && {
        sed '/^EXCLUDE_SYMBOLS/,/[^\\]$/d' docs/Doxyfile
        echo "EXCLUDE_SYMBOLS=detail detail::* *::detail *::detail::*"
        echo "GENERATE_XML=YES"
        echo "GENERATE_HTML=NO"
        echo "OUTPUT_DIRECTORY=$work/dox"
        echo "INPUT=$headers"
        echo "WARN_AS_ERROR=NO"
        echo "GENERATE_TAGFILE="
        echo "TAGFILES="
    } | doxygen - > "$work/doxygen.txt" 2>&1) || true
    echo "  $(doxygen --version | sed 's/^/Doxygen /')"
    # shellcheck disable=SC2086
    python3 "$here/surface.py" "$work/m.json" "$work/lib.json" "$work/dox/xml" $SURFACE | sed 's/^/  /'
else
    echo "  not run: no doxygen on PATH"
fi
[ "$missed" -eq 0 ]
