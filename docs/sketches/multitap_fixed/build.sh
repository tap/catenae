#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Builds compose, the fixed-point multitap composed over the library, into the directory given.
#
#   docs/sketches/multitap_fixed/build.sh OUT
#
# It links the library's compiled core for the glide's designer and feedback_delay's. CATENAE_BUILD
# names a build tree of the library at the boundary level (its libcatenae.a and generated config.h);
# it defaults to build-merge at the repository's root, and where that is not there the script
# configures one under OUT (Release, boundary) and builds the target `catenae` alone, so it runs from
# a clean checkout. It uses two jobs at most.
#
# Five programs of one source, compose.cpp:
#
#   compose          -O2, the flags the battery's numbers are pinned under (contraction off).
#   compose_ubsan    -O1 -fsanitize=undefined -fno-sanitize-recover=undefined, MTF_SANITIZED: an
#                    overflow stops it with its file and line, and `search` takes the step that
#                    overflows instead of stopping the run before it.
#   compose_wrapv    -O2 -fwrapv: signed overflow wraps. With the library's step a scenario whose read
#                    point leaves the int64 has undefined behaviour; this build gives it the two's
#                    complement reading, so that such a scenario has one digest to compare.
#   compose_bounded  -O2 -DMTF_HOLD_SPEED: the held step with the new speed held to 2^61 as well
#                    (held_step.h), which no run reaches: it prints what compose prints.
#   compose_ubsan_held  compose_ubsan built against the headers with held_step.patch applied
#                    (OUT/held), so that the feedback_delay it runs beside a tap is the patched stage.
#
# library (library.cpp, -O2): the library's own multitap<double> and delay_line beside the model's
# transcriptions of them.
#
# And cost, the feedback delay's gliding workloads that callgrind counts (cost.sh), built seven times
# with the ratchet's flags, -O3 -DNDEBUG (CMake's Release, which bench.yml builds):
#
#   cost_head        against the tree's headers.
#   cost_held        against a copy of them with held_step.patch applied (OUT/held).
#   cost_move        the patch's held move alone, the error as the tree has it.
#   cost_error       the patch's held error alone, the move as the tree has it.
#   cost_clamped     the patch with the error spelled (max(position, least + goal)) - goal, the same
#                    value for every goal that is not negative.
#   cost_speed       the patch with the new speed held to 2^61 in magnitude as well.
#   cost_both        the patch with both: the error spelled as a clamp and the new speed held.
#
# And the ratchet's own two rows that glide in fixed point, bench/icount/feedback_delay_main.cpp at
# kinds 9 and 13 (feedback_delay_glide_q31 and _q15), with the same flags, against five of those
# header trees: row_<head|held|clamped|speed|both>_<9|13>.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
out="${1:?usage: build.sh OUT}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"

build="${CATENAE_BUILD:-$root/build-merge}"
if [ ! -f "$build/libcatenae.a" ]; then
    build="$out/catenae-build"
    cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF \
        -DCATENAE_BUILD_CAPI=OFF > "$out/catenae-configure.log"
    cmake --build "$build" --target catenae -j2 > "$out/catenae-build.log"
fi

cxx="${CXX:-g++}"
# -Wno-maybe-uninitialized: GCC 13 reports feedback_delay's loop stage, the empty dc_blocker, as
# maybe uninitialized where it is inlined into a caller here.
common=(-std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off -Wall -Wextra -Wno-maybe-uninitialized
    -I "$root/include" -I "$build/generated/include" -I "$here")

"$cxx" "${common[@]}" -O2 "$here/compose.cpp" "$build/libcatenae.a" -o "$out/compose" &
"$cxx" "${common[@]}" -O1 -g -fsanitize=undefined -fno-sanitize-recover=undefined -DMTF_SANITIZED=1 \
    "$here/compose.cpp" "$build/libcatenae.a" -o "$out/compose_ubsan" &
wait
"$cxx" "${common[@]}" -O2 -fwrapv "$here/compose.cpp" "$build/libcatenae.a" -o "$out/compose_wrapv" &
"$cxx" "${common[@]}" -O2 -DMTF_HOLD_SPEED=1 "$here/compose.cpp" "$build/libcatenae.a" -o "$out/compose_bounded" &
wait
"$cxx" "${common[@]}" -O2 "$here/library.cpp" "$build/libcatenae.a" -o "$out/library"

# The headers with the held step, and its three variants.
rm -rf "$out/held" "$out/held_move" "$out/held_error" "$out/held_clamped" "$out/held_speed" "$out/held_both"
mkdir -p "$out/held"
cp -r "$root/include" "$out/held/include"
(cd "$out/held" && patch -p1 --quiet < "$here/held_step.patch")
for variant in move error clamped speed both; do
    mkdir -p "$out/held_$variant"
    cp -r "$out/held/include" "$out/held_$variant/include"
done
cp "$root/include/catenae/feedback_delay.h" "$out/held_move/include/catenae/feedback_delay.h"
python3 - "$out" <<'PY'
import sys
out = sys.argv[1]
def edit(variant, old, new):
    path = f"{out}/held_{variant}/include/catenae/detail/glide.h"
    text = open(path).read()
    assert text.count(old) == 1, (variant, old)
    open(path, "w").write(text.replace(old, new))
clamp = ("        return position < least + goal ? least : position - goal;\n",
         "        const std::int64_t floor = least + goal;\n        return (position < floor ? floor : position) - goal;\n")
hold = ("        speed                = v - glide_times_a(g.mantissa, (2 * v) + w, g.shift);\n",
        "        const std::int64_t next = v - glide_times_a(g.mantissa, (2 * v) + w, g.shift);\n"
        "        constexpr auto     most = static_cast<std::int64_t>(k_glide_most_speed);\n"
        "        speed                   = next > most ? most : next < -most ? -most : next;\n")
edit("both", *clamp)
edit("both", *hold)
edit("error", "        position = glide_moved(position, size, v < 0);\n",
     "        position = v < 0 ? position - static_cast<std::int64_t>(size) : position + static_cast<std::int64_t>(size);\n")
edit("clamped", "        return position < least + goal ? least : position - goal;\n",
     "        const std::int64_t floor = least + goal;\n        return (position < floor ? floor : position) - goal;\n")
edit("speed", "        speed                = v - glide_times_a(g.mantissa, (2 * v) + w, g.shift);\n",
     "        const std::int64_t next = v - glide_times_a(g.mantissa, (2 * v) + w, g.shift);\n"
     "        constexpr auto     most = static_cast<std::int64_t>(k_glide_most_speed);\n"
     "        speed                   = next > most ? most : next < -most ? -most : next;\n")
PY

# The sanitizer's build again, over the patched headers: its feedback_delay is the patched stage.
"$cxx" -std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off -Wall -Wextra -Wno-maybe-uninitialized \
    -I "$out/held/include" -I "$build/generated/include" -I "$here" -O1 -g -fsanitize=undefined \
    -fno-sanitize-recover=undefined -DMTF_SANITIZED=1 "$here/compose.cpp" "$build/libcatenae.a" -o "$out/compose_ubsan_held" &

cost=(-std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off -Wall -Wextra -Wno-maybe-uninitialized -O3 -DNDEBUG -g
    -I "$build/generated/include" -I "$here")
"$cxx" "${cost[@]}" -I "$root/include" "$here/cost.cpp" "$build/libcatenae.a" -o "$out/cost_head"
wait
for variant in held held_move held_error held_clamped held_speed held_both; do
    "$cxx" "${cost[@]}" -I "$out/$variant/include" "$here/cost.cpp" "$build/libcatenae.a" -o "$out/cost_${variant#held_}"
done

# The ratchet's rows: its source, its flags (Release's -O3 -DNDEBUG, no exceptions, no RTTI), the
# library's default handler, and each header tree.
row=(-std=c++17 -fno-exceptions -fno-rtti -O3 -DNDEBUG -g -I "$build/generated/include" -I "$root/tools/probe")
"$cxx" "${row[@]}" -I "$root/include" -c "$root/src/handler/trap.cpp" -o "$out/trap.o"
for variant in head held held_clamped held_speed held_both; do
    include="$out/$variant/include"
    if [ "$variant" = head ]; then
        include="$root/include"
    fi
    for kind in 9 13; do
        "$cxx" "${row[@]}" -I "$include" -DCATENAE_FEEDBACK_DELAY_KIND="$kind" "$root/bench/icount/feedback_delay_main.cpp" \
            "$out/trap.o" "$build/libcatenae.a" -o "$out/row_${variant#held_}_$kind" &
    done
    wait
done
echo "built in $out against $build"
