<!-- Copyright 2026 Timothy Place -->

# Audit of the Schroeder section and finite-window correlation

2026-12-22. [Design](../design/schroeder.md) and sketch at
`ec671b583637406bdd5a6ef1813a3b47b93f42dc`, against the consumer in
[catedyn #10](https://github.com/tap/catedyn/pull/10) at `295c351`.
This is the pre-decision record. No finding changes a requirement or settles a choice.

Following the [taps audit](2026-12-18-taps-design.md), the checks cover C++,
arithmetic, behaviour against a separate model, conformance and evidence.
One reviewer covered all five subjects. This provides no independent panel consensus.
Major means an answer or a proof is needed before the affected implementation.
Minor means a local correction. A note records a constraint on interpretation.

## Result

Four major findings, four minor findings and two notes. Proceed with a fixed
section sketch for the banks. Hold the configurable search interface, fixed
formats and public tail promise. No change to the running analyzer is justified
by the comparison. The expensive part is replay at a decision boundary.

## Reproduce the evidence

[Lead program](../sketches/schroeder/audit/lead.cpp). Run from the root.
Each numerical witness below is identified by its printed name. The original
check and the lead program supply their own check handlers.

```sh
set -eu
for level in boundary audit; do
  cmake -S . -B "build-$level" -DCATENAE_CHECKS="$level"
  for std in 17 20 23; do
    for src in check audit/lead; do
      c++ -std=c++"$std" -O2 -Wall -Wextra -Werror -ffp-contract=off \
        -fno-exceptions -fno-rtti -I"build-$level/generated/include" -Iinclude \
        docs/sketches/schroeder/"$src".cpp -o /tmp/schroeder-audit
      /tmp/schroeder-audit
    done
  done
done
```

GCC 14.2 on Linux x86-64. The audit used the public header closure and
tools/config/config.h.in with the two levels, flush setting on and own FFTs.
The commands above use CMake to write the equivalent configuration in a full
checkout. Both programs also ran at audit, C++17 with -O1 in place of -O2,
`-fsanitize=address,undefined -fno-sanitize-recover=all -no-pie` and
`ASAN_OPTIONS=detect_leaks=0` because LeakSanitizer cannot run under this tracer.

## Major

**1. A delay in the type cannot stand for the fitted search.** Section 2 fixes M.
The consumer's rx.py propose() returns a data-dependent m, including divisors
in the fallback. A runtime integer cannot instantiate that template. Even
the sparse case needs distinct histories when the choice changes. This does
not block the fixed bank. Keep one specialization per bank delay. If measured
results warrant fitting, compare a finite dispatch table with a bounded
runtime delay chosen at reset. The latter needs lifetime, capacity, metadata
and reset rules of its own. Do not promise parity for both paths with one API.

**2. A valid gain can give an impossible tail.** Section 2 requires a refusal
but gives no operational acceptance test. Lead (tail) uses the double just
below unity. The practical target alone takes roughly 1.31e17 echoes.
At M=112 the frame count exceeds a 32-bit size. At M=256 it exceeds even
a 64-bit size. This is before the residue allowance. An unchecked cast from
the computed floating count can itself be undefined. Specify a portable
upper count, compare against the divided limit before conversion and before
multiplication, and test the next representable values on both sides. Cover
g=0 separately. Verify a conservative inequality after rounding using the
stored coefficient, for both tail queries. The numerical probe estimates
scale only. It cannot certify the last integer near unity.

**3. Q15 can overflow before the clamp and can remain audible to the
numerical contract after it.** Section 2 anticipates both risks. Lead (rails)
makes the wide sum reachable from rest with 24 alternating rails and another
positive rail, even with clamped feedback. With gain word 20316 every product
fits but the last sum is 2405097800. With 27853 it is 2858863532. A final clamp
after signed overflow is too late. Lead (silence) drives one impulse of 16
Q15 counts then zeros. Nearest rounding leaves magnitudes 1 and 3 after 49 zeros,
respectively. The map round(−g y) then only reverses their signs. One Q15 word
already exceeds the practical threshold. Require a widened or proven split
sum and a specified decay rule that reaches zero. Recheck negative gains,
tie handling and unclipped internal guard bits separately. Do not use the
real-valued impulse proof as the fixed-point test.

**4. Replacing the configuration under a live history invalidates the
energy argument.** Section 2 forbids it, but a caller can pass the same
plain state to two configurations. Lead (live replacement) takes M=1,
g=+0.85 for a unit impulse and −0.85 thereafter. The second output is
1.7225. The first 64 outputs carry 11.414414 units of energy. This is a
counterexample to relaxing the reset rule, not a defect in the fixed
transfer. Define the lifetime at the chain boundary. Require reset on
replacement, document the stale-state precondition and test it in audit
builds if detectable. CAT-STAGE-014 applies to changeable parameters.
Do not expose a generic live setter on this first version. Treat a normalized
modulated section as a separate proposal.

## Minor

**5. The endpoint has no right neighbor.** Section 3 correctly warns about
the lag limit. Make the tiers explicit. Lag 112 suffices for the fixed list,
113 is needed to classify an isolated local extremum at 112, and the full
319 covers the fallback over a 320-frame window. A plateau also needs an end
rule. Add a fixture for each, including the first short hop.

**6. Replay and a running meter have different costs.** Lead (mono) reports
input-independent products for full-window replay on every hop, excluding
reset and reduction. At hop 80 and K=112 it is 7,232,000 per second. With
K=319 it is 20,480,000 and the host state is 16,656 bytes. At hop 160
the corresponding full scan is 10,240,000 products and 11,536 bytes.
A continuously running 113-product meter is a different measurement. Report
the busiest hop and target state size before using the result in an M0 budget.

**7. Numeric parity needs a rounding order.** Section 3 says to match replay.
Changing Hop changes the parenthesization in close_hop(), even for the same
window. For binary32 samples [1,1,0,0,1,−1,−2^−25,0] from rest, lag one has
products [0,1,0,0,0,−1,2^−25,0]. Hop 8 gives 2^−25 and Hop 4 gives zero
under nearest-even. Compare like Hop,
contraction and format. Define ties downstream. Use integers for exact
comparisons and a separate real reference for accuracy.

**8. The size of a bank depends on the storage contract.** Independent direct
sections need two histories per branch. For the eight mono delays in PR 10
the sum of delays is 416. At two bytes per word that is 1664 bytes before
metadata. Sharing one 96-word input ring gives 1024 bytes instead. The
640-byte saving requires an interface the proposed section does not offer.
Start with independent state and compare the single-line form before
extracting shared storage.

## Notes

**9. D43 holds.** A zero-gain instance is a delay. The type also includes
frequency-dependent designs. Keep has_exact_latency false and include the
stored nominal's rounding error in the deviation. Check both gain signs and
a delay whose integer cannot be stored exactly in a float.

**10. The sketch checks a finite prefix.** check.cpp sums 256 echoes for its
listed gains. That is a useful regression, not a bound for every accepted
gain. Append a geometric remainder proof and a full-scale driven-history test
when implementing CAT-STAGE-019.

## What held

The direct and normalized impulse comparisons passed. Lead (stereo) compares
all 320 raw lags in two channels at both hops, including the most negative
Q15 word, a seven-frame split and an independent enumeration of finite pairs.
All agreed. CAT-AUTOCORRELATION-001 permits pre-window history, so the original
ranking difference is intentional. The proposed sparse product count follows
by summing W−k. The magnitude, impulse and real-arithmetic tail formulas
agree with expansion of the transfer function.

## Not checked

No implementation of the proposed stage exists in this revision. No board
timing, complete build matrix, leak check, floating environment sweep, Q31
or Q4.27 proof, or measured public-stage storage. The probes test design
choices independently of a future implementation.

## What is the maintainer's

| Choice | Recommendation | Findings |
| --- | --- | --- |
| Q1. Which delay model ships first? | Fixed M only. Gate runtime delay on evidence from the fitted path. | 1, 8 |
| Q2. Can the design change while running? | Require reset. Evaluate normalized modulation separately. | 4 |
| Q3. How wide is the first numerical contract? | Float and double after bounded-count and residue proofs. Hold fixed point until the rail and silence witnesses pass. | 2, 3, 9, 10 |
| Q4. Extend the meter now? | Keep the running contract. Use replay as oracle, then benchmark the selected-lag operation if demanded. | 5–7 |

## What this does to the plan

Record the answers in a separate response and revise the design against them.
Require the implementation battery to turn each relevant witness into a
regression. Keep the analyzer and the consumer's choice of filter separate.
