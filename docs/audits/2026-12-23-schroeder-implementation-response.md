<!-- Copyright 2026 Timothy Place -->

# Response to the Schroeder implementation audit

2026-12-23. [Findings and reproduction](2026-12-23-schroeder-implementation.md).
The fixed float and double section can proceed to review. Its contract
and the shared chain check are the changes to review together.

| Finding | Disposition and evidence |
| --- | --- |
| 1 | Use IEEE field masks to classify the coefficient and signed zeros. The standalone comparison checks bits. The GCC warning file is part of the local build. |
| 2 | Restrict M to 1 through floor((2^32−1)/288) so the default always fits. `LargestDelayAcceptsDefaultWithoutAllocatingTheLine` tests both formats. `schroeder_delay_limit.cpp` rejects the next size. |
| 3 | In `chain::tail_back` check addition before forming a size_t sum, then check the final count against the 32-bit progress field. CAT-CHAIN-032 uses the existing argument-range check in both modes. `ComposedTailMustFitTheFlushCounter` accepts the practical count and traps the exact count. The check applies to every chain. The existing requirement for representable rate conversions remains. |
| 4 | Copy each delayed sample directly when the coefficient is either signed zero. Test negative zero, both signs of the smallest subnormal and both rails under both flush modes. |
| 5 | Keep the validated designer and explicit constructor. The stage exposes `gain()` and has no mutable design interface. On replacement reset all associated states. |
| 6 | Place the floating-point control read inside a compile-time audit branch. The mismatch test exercises both levels. |
| 7 | Reserve the cursor and worst alignment gap under PTRDIFF_MAX before dividing by the sample size and M. `schroeder_storage.cpp` covers the rejected channel count. |
| 8 | Document finite-precision drift as CAT-SCHROEDER-006. Test the observed fixed point with a seeded cell. Retain one float per cell and recommend double for decay times sensitive to this error. |
| 9 | Add the common stage harness, public comments, impulse magnitude and phase-slope checks, the layout workloads and the float callback link image. The image takes a validated section so the offline double-precision designer stays out of the callback measurement. |
| 10–11 | Keep the seeded delay sweep and the experimental correlation and integer programs separate from the public library. |

## Local checks

GCC 14.2 ran the pinned GoogleTest 1.14 tests using the project's harness,
check trap, floating-point setup, warning set and disabled contraction.
All 15 tests and the four compile-fail cases with their controls passed
on C++17, 20 and 23, each with boundary and audit checks and flushing on
and off. C++17 audit with flushing off also passed ASan and UBSan. The
standalone verifier exercised the same twelve combinations. Clang-Tidy
18 ran over the tests and the new benchmark paths.

The existing `test_chain.cpp` battery also exercised the changed tail code.
GCC 14.2 diagnosed identical branches in the original ternary for
`delay<float, 2, 32> | deinterleave<float, 2>`. This reproduced with
the unchanged `chain.h` at `6612959`. Selecting the tail in a small
helper with an early return preserves the choice when the two counts
differ. All 23 existing chain tests passed with the full warning set in
C++17, boundary and audit, with flushing enabled.

An isolated CMake build ran the ten layout executables, six comparisons
and one host link check. These are local checks on the changed code.
Full repository builds, target link images, generated reference and
target costs are for CI. Target cost baselines remain unchanged.

From the project root with a configured build, run the relevant battery,
then repeat with the other language, check and floating-point settings.

```sh
cmake -S . -B build -DCATENAE_BUILD_BENCH=ON
cmake --build build
ctest --test-dir build --output-on-failure -R 'schroeder|Schroeder'
flags=$(grep '^-' tools/warnings/gcc.txt)
g++ -std=c++17 -O2 -ffp-contract=off -fno-rtti -fno-exceptions -Werror $flags \
  -Ibuild/generated/include -Iinclude docs/sketches/schroeder/verify.cpp -o /tmp/sa-verify
/tmp/sa-verify
```
