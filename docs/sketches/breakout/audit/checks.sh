#!/usr/bin/env bash
# The lead's checks for the audit of the breakout's plan (docs/audits/2026-12-16-breakout-plan.md).
# Usage: docs/sketches/breakout/audit/checks.sh CATENAE_ROOT CATENAE_BUILD WORK [SECTION]
# CATENAE_BUILD is a built checkout at the boundary level with the link tests (the default build):
# its tests/link/ holds a core and a configuration at each level. Writes only under WORK.
#
# Copyright 2026 Timothy Place
set -u
C=$(cd "$1" && pwd)
B=$(cd "$2" && pwd)
W=$3
ONLY=${4:-all}
A=$C/docs/sketches/breakout/audit
mkdir -p "$W"
CXX=${CXX:-g++}
FLAGS="-std=c++17 -O2 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Wconversion -Werror -I$C/include"
BOUNDARY="-I$B/tests/link/boundary/include"
AUDIT="-I$B/tests/link/audit/include"
section() { [ "$ONLY" = all ] || [ "$ONLY" = "$1" ]; }

if section level; then
    echo "== level: an outside function with an audit check, at two levels"
    for tag in plain tagged; do
        define=""
        [ $tag = tagged ] && define="-DTAGGED"
        $CXX $FLAGS $define $BOUNDARY -c "$A/level_lib.cpp" -o "$W/lib_boundary_$tag.o"
        $CXX $FLAGS $define $AUDIT -c "$A/level_lib.cpp" -o "$W/lib_audit_$tag.o"
        $CXX $FLAGS $define $AUDIT -c "$A/level_main.cpp" -o "$W/main_audit_$tag.o"
        echo "$tag: the function's symbol at boundary: $(nm "$W/lib_boundary_$tag.o" | awk '/ T /{print $3}')"
        echo "$tag: the function's symbol at audit:    $(nm "$W/lib_audit_$tag.o" | awk '/ T /{print $3}')"
        if $CXX "$W/main_audit_$tag.o" "$W/lib_boundary_$tag.o" "$B/tests/link/libcatenae_link_core_audit.a" \
            -o "$W/mixed_$tag" 2>"$W/mixed_$tag.log"; then
            echo "$tag: an audit image over the boundary object links, and prints: $("$W/mixed_$tag")"
        else
            echo "$tag: an audit image over the boundary object does not link: $(grep -o 'undefined reference to.*' "$W/mixed_$tag.log" | head -1)"
        fi
        $CXX "$W/main_audit_$tag.o" "$W/lib_audit_$tag.o" "$B/tests/link/libcatenae_link_core_audit.a" -o "$W/same_$tag" \
            2>"$W/same_$tag.log" && echo "$tag: an audit image over the audit object prints: $("$W/same_$tag")"
    done
fi

if section kernel; then
    echo "== kernel: the dynamics' functions that hold an audit check and take no type of catenae's"
    grep -nE 'narrow<|check_audit|check_always' "$C/include/catenae/detail/dynamics_kernel.h" "$C/src/dynamics_design.cpp" \
        "$C/include/catenae/agc.h" | sed "s|$C/||" | cut -c1-150
fi

if section adl; then
    echo "== adl: two stages of another namespace with no base of catenae's, joined with |"
    for define in "" "-DUSING"; do
        if $CXX $FLAGS $BOUNDARY $define -fsyntax-only "$A/adl.cpp" 2>"$W/adl.log"; then
            echo "adl.cpp $define: compiles"
        else
            echo "adl.cpp $define: $(grep -o "error: .*" "$W/adl.log" | head -1 | cut -c1-120)"
        fi
    done
    echo "the four stages' bases:"
    grep -nE ': public (one_to_one|detail::)' "$C/include/catenae/compressor.h" "$C/include/catenae/expander.h" \
        "$C/include/catenae/limiter.h" "$C/include/catenae/agc.h" | sed "s|$C/||" | cut -c1-150
fi

if section multiband; then
    echo "== multiband: two bands from what catenae has"
    $CXX $FLAGS -I"$B/generated/include" "$A/multiband.cpp" "$B/libcatenae.a" "$B/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o" \
        -o "$W/multiband" && "$W/multiband"
    echo "== a keyed compressor as a band"
    $CXX $FLAGS -I"$B/generated/include" -fsyntax-only "$A/keyed_band.cpp" 2>&1 | grep -o 'static assertion failed: .*' | head -2
fi

if section order; then
    echo "== order: what the dynamics' batteries, workloads and probes include of the examples"
    (cd "$C" && grep -nE '#include "(leveling|leveling_tables|dynamics_tables)\.h"' tests/test_agc*.cpp tests/test_dynamics*.cpp \
        tests/test_detect.cpp tests/test_keyed_dynamics.cpp bench/icount/agc_main.cpp bench/icount/dynamics_main.cpp \
        bench/probe/dynamics*probe.cpp bench/probe/agc*probe.cpp examples/fixed_point.h)
    echo "the carried battery's other paths into catenae's tree:"
    (cd "$C" && grep -nE '#include "(catenae_fixtures|catenae_test)/|#include "loudness.h"|CATENAE_TEST_EMULATED' tests/test_agc*.cpp \
        tests/test_dynamics*.cpp tests/test_detect.cpp tests/test_keyed_dynamics.cpp tests/detect_support.h examples/leveling.h |
        awk -F: '{print $1": "$3}' | sort | uniq -c | sort -rn | head -24)
fi

if section gate; then
    echo "== gate: what expander already is"
    (cd "$C" && sed -n 2p include/catenae/expander.h && grep -nE 'ratio;|range_db;|hold_frames;' include/catenae/dynamics_design.h | sed -n 2,4p)
    echo "detect.h: $(sed -n '/^namespace detail {/,/^} \/\/ namespace detail/p' "$C/include/catenae/detect.h" | wc -l) of $(wc -l <"$C/include/catenae/detect.h") lines are namespace detail"
fi

if section history; then
    echo "== history: commits to the nine files (the clone is shallow: its earliest is where it was cut)"
    (cd "$C" && git log --no-merges --format='%h %ad %s' --date=short -- include/catenae/agc.h include/catenae/agc_design.h \
        include/catenae/compressor.h include/catenae/limiter.h include/catenae/expander.h include/catenae/dynamics_design.h \
        include/catenae/detect.h include/catenae/detail/dynamics_kernel.h src/dynamics_design.cpp | cut -c1-110)
fi

if section words; then
    echo "== words: what PLAN.md and the key's design say that the plan does not name"
    (cd "$C" && grep -no 'dynamics without a side' PLAN.md; grep -no "the signed shifts stay \`detail\`'s" PLAN.md;
        sed -n '/^4\. \*\*The harness and the pages/,/^$/p' docs/design/key.md;
        grep -c checksum bench/baselines.json | sed 's/^/bench\/baselines.json: lines that say checksum: /';
        grep -n 'CODE_DIRS' scripts/check_detail.py | head -1;
        grep -nE 'detail/shift.h' docs/deviations.md NOTICE.md tests/test_convert_shift.cpp | cut -c1-120)
fi

if section scripts; then
    echo "== scripts: the source checks pointed at a second tree"
    M=$W/mock
    rm -rf "$M" && mkdir -p "$M/include/catedyn" "$M/src" "$M/tests" "$M/requirements" "$M/docs"
    printf '%s\n' '/// @file gate.h' '/// @brief A gate.' '//' '// Copyright 2026 Timothy Place' '' '#ifndef CATEDYN_GATE_H' \
        '#define CATEDYN_GATE_H' '' '#include "catedyn/namespace.h"' '' 'CATEDYN_BEGIN_NAMESPACE' '' '' '/// A gate.' \
        'struct gate {};' '' '' 'CATEDYN_END_NAMESPACE' '' '#endif // CATEDYN_GATE_H' >"$M/include/catedyn/gate.h"
    printf '%s\n' '// Copyright 2026 Timothy Place' '' '#include "catenae/detail/log_domain_tables.h"' '' \
        'int level() {' '    return static_cast<int>(catenae::detail::k_audit_level);' '}' >"$M/src/gate.cpp"
    printf '%s\n' '// Copyright 2026 Timothy Place' '' '// @relation(CDY-GATE-001, CAT-STAGE-017, scope=function)' \
        'TEST(gate, Opens) {' '}' >"$M/tests/test_gate.cpp"
    cp "$C/requirements/catenae.sgra" "$M/requirements/"
    printf '%s\n' '[DOCUMENT]' 'TITLE: gate' 'METADATA:' '  COPYRIGHT: Copyright 2026 Timothy Place' '' '[GRAMMAR]' \
        'IMPORT_FROM_FILE: catenae.sgra' '' '[REQUIREMENT]' 'UID: CDY-GATE-001' 'TITLE: It opens' 'KIND: Promise' \
        'WHEN: A level passes the threshold.' 'THEN: It opens.' 'RATIONALE: A gate opens.' >"$M/requirements/gate.sdoc"
    : >"$M/docs/deviations.md"
    for check in check_guards check_layout check_umbrella check_detail check_requirements; do
        echo "$check --root: $(python3 "$C/scripts/$check.py" --root "$M" 2>&1 | head -2 | tr '\n' ' ' | cut -c1-200)"
    done
    echo "where each is written to catenae's tree:"
    (cd "$C" && grep -nE 'CATENAE_|include/catenae|CODE_DIRS =|"CAT-|IDENT =' scripts/check_guards.py scripts/check_layout.py \
        scripts/check_umbrella.py scripts/check_detail.py scripts/check_requirements.py | grep -v '^[^:]*:[0-9]*:\s*#' | cut -c1-140 | head -14)
fi

if section workshop; then
    echo "== workshop: where the harness is written to catenae's tree"
    (cd "$C" && grep -nE "catenae_icount_|catenae_probe|libcatenae\.a|catenae\.dir|bench/README.md|^PROBES = " scripts/icount.py \
        scripts/ceilings.py | cut -c1-140 | head -14;
        grep -nE 'catenae_c_manifest|CATENAE_C_MANIFEST' notebooks/catenae_py.py capi/catenae_c.h | cut -c1-120 | head -6;
        grep -nE 'BUILD_DIR=' tests/compile_fail/CMakeLists.txt tests/link/CMakeLists.txt | cut -c1-140;
        grep -nE 'gain_q31|mix_q31' scripts/ceilings.py bench/probe/dynamics_fixed_probe.cpp | cut -c1-140 | head -4)
fi

if section focus; then
    echo "== focus: what leaves, beside what stays"
    DYN="include/catenae/agc.h include/catenae/agc_design.h include/catenae/compressor.h include/catenae/limiter.h
        include/catenae/expander.h include/catenae/dynamics_design.h include/catenae/detect.h
        include/catenae/detail/dynamics_kernel.h src/dynamics_design.cpp"
    (cd "$C" &&
        echo "lines of the nine files: $(cat $DYN | wc -l)" &&
        echo "lines of include/ and src/: $(find include src -name '*.h' -o -name '*.cpp' | xargs cat | wc -l)" &&
        echo "of them written by a generator (*_tables.h, async_bank_*.cpp, window.cpp): $(find include src -name '*_tables.h' \
            -o -name 'async_bank_*.cpp' -o -name 'window.cpp' | xargs cat | wc -l)" &&
        echo "public headers: $(ls include/catenae/*.h | wc -l), the dynamics' 7" &&
        echo "requirements: $(cat requirements/*.sdoc | grep -c '^UID: CAT-'), the dynamics': $(cat requirements/agc.sdoc \
            requirements/compressor.sdoc requirements/limiter.sdoc requirements/expander.sdoc requirements/detect.sdoc \
            requirements/dynamics_design.sdoc requirements/agc_design.sdoc 2>/dev/null | grep -c '^UID: CAT-')" &&
        echo "test images: $(tr ';' '\n' <"$B/tests/catenae_test_images.txt" | grep -c .), the dynamics': $(tr ';' '\n' \
            <"$B/tests/catenae_test_images.txt" | grep -cE 'agc|detect')")
fi

if section clients; then
    echo "== clients: who calls the published log domain once the nine files are gone"
    (cd "$C" && for name in log2_q7_24 exp2_q4_27 exp2_q31 apply_q4_27 leading_zeros one_q7_24 one_q4_27 held_t ieee_fields; do
        echo "$name: $(grep -rlw "$name" include src examples bench capi | grep -vE \
            'agc|compressor|limiter|expander|dynamics|detect|leveling|log_domain|ieee_fields.h|stage_traits.h' | tr '\n' ' ')"
    done)
fi

if section ratchet; then
    echo "== ratchet: two of the dynamics' rows counted on this host against the baseline, before any move"
    cmake -S "$C" -B "$W/bench" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_BENCH=ON -DCATENAE_BUILD_TESTS=OFF \
        -DCATENAE_BUILD_EXAMPLES=OFF >"$W/bench_configure.log" 2>&1
    cmake --build "$W/bench" --target catenae_icount_dynamics catenae_icount_dynamics_q31 -j8 >"$W/bench_build.log" 2>&1
    rm -rf "$W/count" && mkdir -p "$W/count"
    cp "$W/bench/bench/catenae_icount_dynamics" "$W/bench/bench/catenae_icount_dynamics_q31" "$W/count/"
    python3 -c "import json, sys; b = json.load(open(sys.argv[1]))['host']; json.dump({'host': {k: b[k] for k in \
('dynamics', 'dynamics_q31')}}, open(sys.argv[2], 'w'))" "$C/bench/baselines.json" "$W/two_rows.json"
    python3 "$C/scripts/icount.py" --key host --build-dir "$W/count" --baselines "$W/two_rows.json" 2>&1 | grep insns
    echo "the host key's rows of the dynamics': $(python3 -c "import json, sys; print(sum(1 for k in \
json.load(open(sys.argv[1]))['host'] if any(w in k for w in ('agc', 'dynamics', 'compressor', 'expander', 'limiter', 'deesser'))))" \
        "$C/bench/baselines.json")"
fi
