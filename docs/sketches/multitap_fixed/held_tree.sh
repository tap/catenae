#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# The held step applied to the library: feedback_delay's battery and the multitap's over a copy of
# the tree with held_step.patch applied.
#
#   docs/sketches/multitap_fixed/held_tree.sh OUT [clamped|speed|both]
#
# OUT/tree is the repository's HEAD (git archive) with the patch applied; with `clamped`, the patch's
# glide_error is spelled (max(position, least + goal)) - goal, the same value for every goal that is
# not negative and fewer instructions on this host (cost.sh); with `speed`, the step holds its new
# speed to 2^61 in magnitude as well (held_step.h, MTF_HOLD_SPEED); with `both`, both. OUT/build is a
# Release build at the
# boundary level, of the two images alone, with two jobs. The configure takes GoogleTest from
# CATENAE_BUILD's _deps (build-merge's by default) where that is there, and fetches it otherwise.
# What it prints is the same on every run: no time, and the tree named by the hashes of its include,
# src and tests, which a commit of this sketch does not move.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
out="${1:?usage: held_tree.sh OUT [clamped|speed|both]}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"

rm -rf "$out/tree"
mkdir -p "$out/tree"
git -C "$root" archive HEAD | tar -x -C "$out/tree"
(cd "$out/tree" && patch -p1 --quiet < "$here/held_step.patch")
if [ "${2:-}" = "clamped" ] || [ "${2:-}" = "both" ]; then
    python3 - "$out/tree/include/catenae/detail/glide.h" <<'PY'
import sys
path = sys.argv[1]
text = open(path).read()
old = "        return position < least + goal ? least : position - goal;\n"
new = "        const std::int64_t floor = least + goal;\n        return (position < floor ? floor : position) - goal;\n"
assert text.count(old) == 1
open(path, "w").write(text.replace(old, new))
PY
fi
if [ "${2:-}" = "speed" ] || [ "${2:-}" = "both" ]; then
    python3 - "$out/tree/include/catenae/detail/glide.h" <<'SPEED'
import sys
path = sys.argv[1]
text = open(path).read()
old = "        speed                = v - glide_times_a(g.mantissa, (2 * v) + w, g.shift);\n"
new = ("        const std::int64_t next = v - glide_times_a(g.mantissa, (2 * v) + w, g.shift);\n"
       "        constexpr auto     most = static_cast<std::int64_t>(k_glide_most_speed);\n"
       "        speed                   = next > most ? most : next < -most ? -most : next;\n")
assert text.count(old) == 1
open(path, "w").write(text.replace(old, new))
SPEED
fi
rm -rf "$out/head"
mkdir -p "$out/head"
git -C "$root" archive HEAD | tar -x -C "$out/head"
echo "the tree: HEAD's (include $(git -C "$root" rev-parse --short HEAD:include), src $(git -C "$root" rev-parse --short HEAD:src), tests $(git -C "$root" rev-parse --short HEAD:tests)) with held_step.patch${2:+, $2}; it differs from HEAD in:"
(cd "$out" && diff -rq head tree | sed 's/^/  /') || true
rm -rf "$out/head"

gtest="${CATENAE_BUILD:-$root/build-merge}/_deps/googletest-src"
options=(-DCMAKE_BUILD_TYPE=Release)
if [ -d "$gtest" ]; then
    options+=("-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$gtest")
fi
rm -rf "$out/build"
cmake -S "$out/tree" -B "$out/build" "${options[@]}" > "$out/configure.log"
grep -E "^CATENAE_CHECKS:|^CMAKE_BUILD_TYPE:" "$out/build/CMakeCache.txt"
cmake --build "$out/build" --target catenae_tests_feedback_delay catenae_tests_multitap -j2 > "$out/build.log" 2>&1
echo "warnings in the build: $(grep -c 'warning' "$out/build.log" || true)"
status=0
for image in catenae_tests_feedback_delay catenae_tests_multitap; do
    "$out/build/tests/$image" > "$out/$image.txt" 2>&1 || status=1
    echo "$image: $(grep -c '^\[       OK \]' "$out/$image.txt") tests passed ($(grep -c '^\[       OK \] .*fixed' "$out/$image.txt" || true) of them of its fixed-point suites), $(grep -c '^\[  FAILED  \]' "$out/$image.txt" || true) failed lines; $(grep '^\[  PASSED  \]\|^\[  FAILED  \].*tests\?, listed' "$out/$image.txt" | tr -s ' ' | head -1)"
done
exit "$status"
