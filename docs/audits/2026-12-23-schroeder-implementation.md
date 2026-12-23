<!-- Copyright 2026 Timothy Place -->

# Adversarial implementation audit of the fixed Schroeder section

2026-12-23. The subject is [e755b60](https://github.com/tap/catenae/commit/e755b60eeda55de5b99f9bfa8be59cf240d07c1f),
after the [design audit](2026-12-22-schroeder-design.md). The
[response](2026-12-23-schroeder-implementation-response.md) records the fixes
and remaining limits. The original programs and claims below refer to the
audited revision.

## Verdict

Hold the original revision. The advertised type could reject the default
spec, the public header failed the warning policy and a pair of admissible
sections could wrap the chain's flush progress. Four major findings need a
code change. Five minor findings concern the contract, real-time path and
test coverage. Two notes delimit the conclusions.

The review covered the recurrence and its bounds, C++ and library contracts,
the generic stage harness, measurements and linkage. Independent probes
challenged the type and design separately. For composition, the reviewer
advanced a silent chain's progress counter to the last 16 representable
frames. The probe never allocates a multi-billion-frame buffer.

## Major

1. **The public header fails the project's GCC build.** In
   `schroeder_allpass.h` lines 57 and 167 the designer and the sample loop
   compare floating-point values with zero under `-Wfloat-equal -Werror`.
   The original standalone check omitted the warning and itself used
   floating equality twice. Rebuild with the full warning file.
2. **A valid type rejects its default.** The declared ceiling was
   floor((2^32−1)/144). At g = 0.5 the drain needs 72 blocks of four
   visits each. M = 14,913,080 works and M = 14,913,081 refuses the
   default in both formats, against CAT-STAGE-027. The latter still
   accepted g = 0. Exercise the adjacent sizes without allocating the line.
3. **A pair can flush indefinitely.** Each double M = 32 section at
   g = .999998 declares 2,304,002,304 exact frames. On the 64-bit host
   the sum is 4,608,004,608. The 32-bit `flushed` field of `chain`
   wraps across the last 16 frames. Remaining frames jump from 313,037,328
   to 4,608,004,608. On a 32-bit host the addition itself would wrap.
   The bug is in shared composition. A bound on one section cannot fix it.
4. **Zero gain did arithmetic on a copy.** Signed zeros changed sign
   and the thread's flush mode could erase subnormal samples. A zero
   coefficient must copy the line without arithmetic in both modes.
   The test compares object representations after an in-place delay.

## Minor

5. **An incomplete parameter interface.** The section presents
   `design_type` and `design()` without the live setter. The
   [stage contract](../contracts/stage.md) uses the three together.
   Keep SA2 and expose the fixed value without advertising live changes.
6. **Audit work in the boundary build.** `check_audit` takes its condition
   by value. Evaluating the floating-point control register can involve a
   volatile instruction. Elide the call itself at compile time.
7. **The state guard undercounts a cursor.** On LP64 one float does
   not reserve room for a size_t cursor. Account for padding and the
   maximum addressable object before forming the product.
8. **Precision near unity.** At M = 1 and g = −1 + 64 float epsilons,
   a constant input of 1 reached 0.988281488 after five million samples.
   At 0.1 the output was 0.098144539. Finite decay on silence does not
   establish unity magnitude in rounded arithmetic. Publish this limit
   and test the plateau independently of the warm-up.
9. **Missing integration evidence.** The battery omitted the common
   harness and the audit-mode mismatch test. The delay test evaluated
   the analytic formula alone. Public fields lacked documentation.
   Exercise real impulse data, the layout workloads and the float link
   gate. Keep performance baselines tied to the target runs.

## Notes

10. **Delay metadata.** The seeded sweep in the
    [implementation probe](../sketches/schroeder/audit/implementation.cpp)
    checked both analytic extrema against the stored nominal and deviation
    in long double. All 774,167 accepted cases out of 1.2 million draws
    passed on GCC 14.2, x86-64. This is a regression check alongside the
    argument in [the implementation notes](../sketches/schroeder/RESULTS.md).
11. **Scope.** The correlation trials are evidence for SA4. They establish
    no new library contract. Keep the streaming analyzer, fixed formats,
    variable coefficients and caller-owned delay storage outside this change.
    The [catedyn decision](https://github.com/tap/catedyn/pull/11) ends the
    speech experiment independently of this filter.

## Reproduce

Run from a configured checkout of this PR. The optional second build uses
the old headers from Git to exercise the old counter. The new code checks
this case in GoogleTest through the library's check trap.

```sh
set -eu
cmake -S . -B build -DCATENAE_CHECKS=boundary
probe=docs/sketches/schroeder/audit/implementation.cpp
c++ -std=c++17 -O2 -ffp-contract=off -Ibuild/generated/include -Iinclude "$probe" -o /tmp/sa-audit
/tmp/sa-audit
old=$(mktemp -d)
git archive e755b60eeda55de5b99f9bfa8be59cf240d07c1f include | tar -x -C "$old"
c++ -std=c++17 -O2 -ffp-contract=off -DREPRODUCE_OLD_FLUSH \
  -Ibuild/generated/include -I"$old/include" "$probe" -o /tmp/sa-before
/tmp/sa-before
```

The probe targets a hosted build. The progress shortcut deliberately uses
the old implementation's state layout. Report the word size, flags and
floating-point mode with results from other systems.
