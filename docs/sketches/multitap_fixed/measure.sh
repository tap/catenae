#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Everything this sketch measures, in one run: builds compose into BIN, runs every mode of the model
# and of the composition and the comparison of the two, and writes each output under out/.
#
#   docs/sketches/multitap_fixed/measure.sh BIN [STEP ...]
#
# From a checkout with the library built at the boundary level in build-merge (CATENAE_BUILD names
# another build tree; build.sh says what it needs of it). BIN is a scratch directory; nothing but
# out/ is written inside the repository. With no STEP every step runs; a STEP is one of
#
#   build     build.sh: compose five ways, library, the seven cost programs and the ratchet's ten rows
#   agree     agree.py: the model against the composition              out/agreement.txt and the four
#                                                                      digest files of scenarios.txt
#   held      held_tree.sh: the held step applied to the library       out/held_tree.txt
#   model     every measuring mode of model.py                         out/model_<mode>.txt
#   stages    compose stages, compose sizes                            out/compose_stages.txt, _sizes.txt
#   worst     compose worst, each range and step                       out/compose_worst.txt
#   cost      cost.sh: callgrind's count of the held step in the       out/cost.txt
#             ratchet's build, its two rows and two workloads
#   search    compose search, each range and step, and under the       out/compose_search.txt
#             sanitizer
#
# Every draw is seeded and no output holds a time or a path of the machine, so a second run writes
# the same files (a new compiler or valgrind may move out/cost.txt). Two processes run at a time at
# most: build, agree and held run alone, since each uses two; the rest are a queue of two.
#
# The whole run is about an hour and a half on four cores of 2026, most of it the search: each of
# its runs glides to rest, 65 thousand million steps a (range, step), and the sanitizer's build takes
# two to three times as long. SEARCH_RUNS (3000) sets its runs; the other steps take 25 minutes.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
bin="${1:?usage: measure.sh BIN [STEP ...]}"
shift
mkdir -p "$bin"
bin="$(cd "$bin" && pwd)"
out="$here/out"
work="$bin/measure"
mkdir -p "$out" "$work"
steps=("$@")
if [ "${#steps[@]}" -eq 0 ]; then
    steps=(build agree held model stages worst cost search)
fi
runs="${SEARCH_RUNS:-3000}"
export PYTHONDONTWRITEBYTECODE=1 # no __pycache__ in the checkout (cost.sh reads scripts/icount.py's environment)
model=(python3 "$here/model.py")
cd "$root"

wanted() {
    local s
    for s in "${steps[@]}"; do
        if [ "$s" = "$1" ]; then
            return 0
        fi
    done
    return 1
}

# The sanitizer's and the search's stderr, less the search's progress lines and the checkout's path.
plain() {
    grep -v '^  [0-9]* runs, [0-9]* steps$' "$1" | sed "s|$root/||g; s|$bin|BIN|g" || true
}

# --- alone: each of these uses two processes --------------------------------------------------------

if wanted build; then
    bash "$here/build.sh" "$bin" > "$work/build.log"
fi

if wanted agree; then
    status=0
    python3 "$here/agree.py" "$bin" "$out" > "$work/agreement.txt" || status=$?
    { cat "$work/agreement.txt"; echo "# agree.py's exit status: $status"; } > "$out/agreement.txt"
fi

if wanted held; then
    {
        echo "# The held step applied to the library: held_step.patch over HEAD, and feedback_delay's battery"
        echo "# and the multitap's over it, built Release at the boundary level (held_tree.sh)."
        echo
        echo "## git apply --check docs/sketches/multitap_fixed/held_step.patch"
        status=0
        git apply --check "$here/held_step.patch" 2>&1 || status=$?
        echo "exit status $status"
        echo
        echo "## docs/sketches/multitap_fixed/held_tree.sh BIN/held_tree"
        status=0
        bash "$here/held_tree.sh" "$bin/held_tree" 2>&1 || status=$?
        echo "exit status $status"
        echo
        echo "## docs/sketches/multitap_fixed/held_tree.sh BIN/held_tree_clamped clamped"
        status=0
        bash "$here/held_tree.sh" "$bin/held_tree_clamped" clamped 2>&1 || status=$?
        echo "exit status $status"
        echo
        echo "## docs/sketches/multitap_fixed/held_tree.sh BIN/held_tree_speed speed"
        status=0
        bash "$here/held_tree.sh" "$bin/held_tree_speed" speed 2>&1 || status=$?
        echo "exit status $status"
        echo
        echo "## docs/sketches/multitap_fixed/held_tree.sh BIN/held_tree_both both"
        status=0
        bash "$here/held_tree.sh" "$bin/held_tree_both" both 2>&1 || status=$?
        echo "exit status $status"
    } > "$work/held_tree.txt"
    cp "$work/held_tree.txt" "$out/held_tree.txt"
fi

# --- a queue of two -----------------------------------------------------------------------------------

jobs_file="$work/jobs.txt"
: > "$jobs_file"
job() { # NAME COMMAND...: stdout to work/NAME.out, stderr to work/NAME.err, the exit status to work/NAME.status
    printf '%s\n' "$*" >> "$jobs_file"
}

if wanted search; then
    # The longest first, so that the queue's two lanes end together.
    job search_ubsan_multitap_held "$bin/compose_ubsan" search multitap held "$runs"
    job search_ubsan_feedback_library "$bin/compose_ubsan" search feedback library "$runs"
fi
if wanted model; then
    job model_search "${model[@]}" search 3000 20000 all
    job model_corner "${model[@]}" corner
    job model_floor_rest "${model[@]}" floor-rest
    job model_floor_glide "${model[@]}" floor-glide
    job model_orders "${model[@]}" orders
    job model_steps "${model[@]}" steps
    job model_coverage "${model[@]}" coverage
    job model_state "${model[@]}" state
    job model_designer "${model[@]}" designer
fi
if wanted stages; then
    job compose_stages "$bin/compose" stages
    job compose_sizes "$bin/compose" sizes
fi
if wanted worst; then
    for range in multitap feedback; do
        for step in library held; do
            job "worst_${range}_${step}" "$bin/compose" worst "$range" "$step" 200 20000
        done
    done
fi
if wanted cost; then
    job cost bash "$here/cost.sh" "$bin"
fi
if wanted search; then
    for range in multitap feedback; do
        for step in library held; do
            job "search_${range}_${step}" "$bin/compose" search "$range" "$step" "$runs"
        done
    done
    job search_ubsan_multitap_library "$bin/compose_ubsan" search multitap library "$runs"
    job search_ubsan_feedback_held "$bin/compose_ubsan" search feedback held "$runs"
fi

running=0
while IFS= read -r line; do
    name="${line%% *}"
    command="${line#* }"
    (
        status=0
        # shellcheck disable=SC2086
        $command > "$work/$name.out" 2> "$work/$name.err" || status=$?
        echo "$status" > "$work/$name.status"
    ) &
    running=$((running + 1))
    if [ "$running" -ge 2 ]; then
        wait -n
        running=$((running - 1))
    fi
done < "$jobs_file"
wait

# --- the queue's outputs, in a fixed order -----------------------------------------------------------

if wanted model; then
    for mode in search corner floor_rest floor_glide orders steps coverage state designer; do
        cp "$work/model_$mode.out" "$out/model_$mode.txt"
        if [ "$(cat "$work/model_$mode.status")" != 0 ] || [ -s "$work/model_$mode.err" ]; then
            { echo "# exit status $(cat "$work/model_$mode.status"); stderr:"; cat "$work/model_$mode.err"; } >> "$out/model_$mode.txt"
        fi
    done
fi

if wanted stages; then
    {
        echo "# BIN/compose stages        (exit status $(cat "$work/compose_stages.status"): 0 only if nothing differs)"
        echo
        cat "$work/compose_stages.out"
        plain "$work/compose_stages.err"
    } > "$out/compose_stages.txt"
    { echo "# BIN/compose sizes"; echo; cat "$work/compose_sizes.out"; } > "$out/compose_sizes.txt"
fi

if wanted worst; then
    {
        echo "# compose worst: an adversary in the random search's place, one Hermite tap in q31, the point alone."
        echo "# A beam: on every frame a tap may keep its design or take one of 85 (a time of 1, 2, half the longest,"
        echo "# a frame under it or the longest; a glide of 1 to 9, 15, 16, 31, 32, 63, 1,024, 65,536 or 2^24 frames);"
        echo "# of each frame's children about 20,000 are kept, at each sigma the highest and the lowest v, 2 v + w"
        echo "# and read point; 200 frames deep. A step that would leave the int64 is counted and, unless the held"
        echo "# step holds it, dropped."
        for range in multitap feedback; do
            for step in library held; do
                echo
                echo "## BIN/compose worst $range $step 200 20000        (exit status $(cat "$work/worst_${range}_${step}.status"))"
                cat "$work/worst_${range}_${step}.out"
                plain "$work/worst_${range}_${step}.err"
            done
        done
    } > "$out/compose_worst.txt"
fi

if wanted cost; then
    {
        echo "# docs/sketches/multitap_fixed/cost.sh BIN        (exit status $(cat "$work/cost.status"))"
        echo "# $(g++ --version | head -1); $(valgrind --version)"
        echo
        cat "$work/cost.out"
        plain "$work/cost.err"
    } > "$out/cost.txt"
fi

if wanted search; then
    {
        echo "# compose search: the seeded search of the read point's word. One Hermite tap in q31, the point alone"
        echo "# (no line): $runs runs of four designs each, seed 7, each run to rest. compose is -O2 and stops a run"
        echo "# before a step whose behaviour is undefined; compose_ubsan is the sanitizer's build"
        echo "# (-fsanitize=undefined -fno-sanitize-recover=undefined) and takes that step, which stops it."
        echo "# Each block: the command, its exit status, its output, and what it wrote to stderr less its progress."
        for build in compose compose_ubsan; do
            for range in multitap feedback; do
                for step in library held; do
                    name="search_${range}_${step}"
                    if [ "$build" = compose_ubsan ]; then
                        name="search_ubsan_${range}_${step}"
                    fi
                    echo
                    echo "## BIN/$build search $range $step $runs        (exit status $(cat "$work/$name.status"))"
                    cat "$work/$name.out"
                    if [ -s "$work/$name.err" ]; then
                        echo "  stderr:"
                        plain "$work/$name.err" | sed 's/^/    /'
                    fi
                done
            done
        done
    } > "$out/compose_search.txt"
fi

# No output keeps a trailing space, so that a tool which strips them leaves the files as measured.
sed -i 's/[[:space:]]*$//' "$out"/*.txt

echo "measured: ${steps[*]}; the outputs are in $out"
