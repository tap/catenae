<!-- Copyright 2026 Timothy Place -->

# Response to the Schroeder design audit

2026-12-22. The [audit](2026-12-22-schroeder-design.md) reviewed ec671b5.
The maintainer accepted the direction below. [PLAN.md](../../PLAN.md) records
the decisions and the [revised design](../design/schroeder.md) defines the
trials. A disposition specifies future proof obligations. It does not certify
a production implementation.

## The decisions

| Audit question | Interview | Disposition |
| --- | --- | --- |
| Q1 | 1 · A followed by C when justified | SA1. Fixed M first. Keep the caller-backed variant independent. |
| Q2 | 2 · D | SA2. Reset-only gain now and a separate energy-preserving modulation design later. |
| Q3 | 3 · C | SA3. First production formats float and double. Study fixed formats concurrently, with the full numerical policy in section 2. |
| Q4 | 4 · C with D investigated | SA4. Begin the buffered study now. Investigate common lags and first-class buffered operations. The existing streaming contract stands. |

## Major

| Finding | Response and verification still due |
| --- | --- |
| 1 | SA1 separates fixed banks from fitted delays. Compare dispatch and D67 backing only when a runtime use warrants it. Test rebinding and capacity before accepting such a type. |
| 2 | SA3 requires a pre-conversion count guard, checked product and conservative residue proof. Test adjacent gains at the frame limit on both word sizes. |
| 3 | Carry the two rail and decay witnesses into each fixed implementation. Require explicit saturation, no overflow and eventual zero. Reject formats that fail until corrected. |
| 4 | SA2 forbids live replacement. Verify reset against fresh state. A future normalized stage must account for stored energy and quantization independently. |

## Minor

| Finding | Response |
| --- | --- |
| 5 | Test 112, its right neighbor and the complete fallback separately. Leave extrema and ties to the consumer. |
| 6 | Record replay cost per decision and worst callback, plus state and stack. Compare against continuous cost only with the semantics identified. |
| 7 | Pin grouping, format and contraction for replay parity. Check accuracy separately against real arithmetic. |
| 8 | Cost each independent history. Compare single-line storage and disclose any shared-ring assumption. |

## Notes

| Finding | Response |
| --- | --- |
| 9 | Keep type-level exact latency false. Check both extrema against stored nominal and outward-rounded deviation, including zero gain. |
| 10 | Use the finite impulse test for regression. Add the remainder and full-history bounds for the implemented arithmetic. |

## Effect on the plan

The maintainer advanced the finite-window feasibility work beyond the audit's
conditional recommendation. Adopting a new public concept still needs review.
The section has uses beyond speech. Its first implementation can proceed
independently of the downstream continuation decision.
