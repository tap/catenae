<!-- Copyright 2026 Timothy Place -->

# GRIN review ledger · 22 December 2026

Three independent AI reviewers worked from the accepted interview and the
original branch at 747a9c6. Each wrote a separate report, provided executable
witnesses and read the relevant revised design again. These are internal
technical reviews. No human reviewer approval is implied. Retain the preliminary
A1–A10 [self-review](2026-12-21-osc-design.md) and
[response](2026-12-21-osc-design-response.md) as historical evidence.

The following dispositions accept all recommendations below as design changes
or required experiments. Production gates stay open until their checks pass.
The original deliberately limited probes remain reproducible counterexamples.

| Finding | Design response and outstanding evidence |
|---|---|
| [W1](grin-wire.md) | Match validated path values and operations. Reject equal-length substitutions in generated bindings. |
| W2 | Publish output only after uniqueness. Reviewer candidate passes. Extend unchanged-output tests to all errors. |
| W3 | Apply finite policy at binding. Verify every native representation and opt-in exception. |
| W4 | Deduplicate concrete destinations. The finite oracle covers stars, question marks and overlapping alternatives. Complete grammar still required. |
| W5 | Count brackets, leaves and bytes independently. Test runtime Boolean prefix selection in the full builder. |
| W6 | Immutable ownership until release. Stress generation retirement with retained views. |
| W7 | Disjoint operations and literal targets. Distinguish snapshot from update. Test out-of-order bootstrap before enabling subscriptions. |
| W8 | Retain raw payload identity. Add independent on-wire comparisons for all float classes and extensions. |
| [T1](grin-time.md) | Distinct committed and arrival types. Test against real mixed play before sharing code. |
| T2 | Classify stale maps before lateness. Test era boundaries and late absolute groups with fresh anchors. |
| T3 | End-to-end credits include urgent headroom. Exercise blocked reclamation. |
| T4 | Two overlapping windows bound per-call work. Prove shortest-call deadline with concentrated splits. |
| T5 | Swap a complete candidate and retire old state. Verify observers see no intermediate values. |
| T6 | Quiesce before reset. The real queue test filters stale epochs. Test concurrent restart separately. |
| T7 | Single-owner admission fixes eligible membership. Verify ties while producers pause. |
| T8 | Increase horizon by the second maximum call. Test 127 at start 1 in sim.py. Keep immediate D69 delivery separate when necessary. |
| T9 | Commit reserves irrevocable credits. Seal closes membership. Test concurrent urgent arrivals before and after seal. |
| [M1](grin-minimal.md) | Keep manual baseline and include linked runtime helpers on each target. |
| M2 | Separate unused inclusion from instantiated feature cost. Repeat across compilation units and link modes. |
| M3 | Return exact initialized extent. Test oversized scratch buffers with sentinels. |
| M4 | Adapter retains suffix through stalls. Host trace passed. Test abort releasing token exactly once. |
| M5 | Allocate upstream IDs per session. Two colliding peers and reversed replies pass in bridge.py. Test expiry and rollover. |
| M6 | Reject transactions spanning links at preflight. Test failure before first transmit. |
| M7 | Compare defaults, units and policies. Unknown semantics require migration. Generate negative compatibility fixtures. |
| M8 | Standalone comparator skip now visible. Mandatory driver requires reference and passed. Extend beyond pairs and add independent implementation. |

See [revised interface](../design/osc/interfaces.md),
[time investigation](../design/time-and-events.md) and
[reproduction record](../sketches/osc/studies/README.md).
