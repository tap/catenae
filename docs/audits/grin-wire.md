<!-- Copyright 2026 Timothy Place -->

# GRIN review of wire semantics, declarations and lifetime

Independent AI reviewer, 22 December 2026. Scope is the O1–O49 interview
record and the OSC study at `747a9c6`. The earlier sketch tests a subset.
A major finding blocks promotion of the affected capability. A moderate
finding limits an evidence or compatibility claim. The dispositions below
are the reviewer's recommendations, pending maintainer acceptance.

## Reproduction

From the repository root run the following on a Linux host with GCC.

```sh
ASAN_OPTIONS=detect_leaks=0 sh docs/sketches/osc/review-wire/run.sh
```

[Witnesses](../sketches/osc/review-wire/wire.cpp) and the
[response experiment](../sketches/osc/review-wire/response.cpp) passed on
GCC 14.2 x86-64 under C++17, 20 and 23, then C++17 ASan and fatal UBSan,
with leak checks disabled. All probes use synthetic messages and the
original implementation without edits. Assertions must remain enabled.
The first executable characterizes the old behavior. Once the implementation
changes, port the positive invariants in the second executable to permanent
regressions and retain the first against the recorded revision.

## Findings and proposed dispositions

| ID | Severity | Evidence and consequence | Proposed disposition and exit test |
|---|---|---|---|
| W1 | Major | O20, O25. The declarations of /gain and /mute have exactly the same C++ type. Reversing registration changes gain's route from 0 to 1. A type-only compatibility predicate could mistake one control for the other. | Compare normalized descriptor **values** for identity. Use local ordinals only inside one interface generation and invalidate pending bindings on a shape change. Test reordered, renamed and same-type nodes, including a changed unit. |
| W2 | Major | O45. An ambiguous literal match returns false and changes the caller's route from 99 to 1. The existing group wrapper protects publication, but the lower-level lookup alone has no unchanged-output guarantee. | Reject duplicate declarations before use. Stage dynamic lookup before assignment. The response experiment retains both sentinel fields on failure. Test the same invariant for exhausted destination sets. |
| W3 | Major | O40. A structurally valid /gain update carries a quiet NaN and either infinity through preparation. This is correct for raw words. Using the result directly as an ordinary numeric control bypasses the required domain check. | Apply a binding predicate before committing any item. The response experiment rejects four nonfinite representations in the second slot, keeps both old controls and accepts signed zero, a subnormal and the largest finite value under a finite-only policy. Add range and unit checks at the destination. |
| W4 | Major | O46. /gai? passes structural validation but literal lookup misses /gain. The one-route microbenchmark cannot price complete OSC matching. | Preserve the exact fast path. Resolve the incoming pattern against concrete methods, deduplicate hits by method, maintain declaration order and check all expansion budgets before dispatch. Compare against enumerated matches including zero, one and many destinations. |
| W5 | Major | O41, O42, O48. Four nested bracket pairs around TiFf consume 12 tag characters after the comma, four scalar arguments and eight payload bytes. TFNI consumes zero payload bytes. T and F change the signature bytes for the same Boolean declaration. | Bound tag bytes, logical leaves, depth, payload bytes and dispatch work independently. A prepared Boolean encoder must vary the tag itself. Verify the exact maxima and the first rejected value of each bound separately. |
| W6 | Major | O20, O27, O41. Reusing caller storage for /mute changes a previously returned /gain view and its payload. The owned group still contains the initial gain. No invalid memory access is required for the stale-view error. | Retain an immutable packet lease through both passes. Queue owned data or an explicit transferable lease. Test source reuse after enqueue and retention of variable-length arguments until the last subscriber releases them. |
| W7 | Major | O21, O28, O33, O38. A zero-argument query and zero-argument invocation at the same path have identical bytes. A write and a reply may also be identical at a dual-role endpoint. Strict typing alone cannot resolve either pair. This is a protocol deduction. | Make profile construction reject overlapping operations unless disjoint direction or session context resolves them. Prefer distinct reply operations and correlation for concurrent reads. Replay a delayed reply through a peer endpoint and require zero unintended writes and no echo. |
| W8 | Moderate | O37, O40. The original OscTap interoperability loop uses finite multiples of 1/16 only. The new negative-zero writer case and raw-word decode cases attest to different paths. A floating argument passed by value cannot establish universal signaling-NaN payload preservation across target ABIs. | Keep an explicit integer-bit representation through forwarding and re-encoding. Compare raw words across target byte orders, signed zero, quiet and signaling payloads without floating arithmetic. Require separate trials of native-value conversion. |

## Second pass on the response experiment

The response stages a copy, tests uniqueness before writing the result, and
checks binary32 exponent bits before publishing a complete flat group. It
retains the original codec's transport of all words. This resolves the two
narrow experiments in W2 and W3. The additional group copy and stack cost
must be included in any future measurement of this binding. The demonstration
uses only /gain and /pan with four slots and a single owner, so it supplies no
evidence for cross-thread publication, application ranges, multi-destination
patterns or release of borrowed dynamic data. All production gates remain open.

## Independent second reading of the revised interface design

The [interface proposal](../design/osc/interfaces.md) now covers W1 through W8
at the contract level. Value-based identity and generations address W1.
Staging and binding checks address W2 and W3. The pattern budget and separate
tag, leaf and payload measures address W4 and W5. Borrow expiry and release
rules address W6. Reserved operations and session correlation address W7.
Raw words separate the W8 guarantee from native ABI behavior. The sizes of the
16-character gain and mute examples recompute to 28 and 24 bytes respectively.

Three residual tests are required before accepting those contracts.

- W4. A pattern with overlapping alternatives must visit a concrete method
  once. A generic wildcard must never reach a reserved protocol operation.
- W6. Stall a reader through multiple registry replacements. Ensure bounded
  generation storage reports exhaustion before reusing a live generation.
- W7. Distinguish the first snapshot from updates if the link can reorder.
  Deliver revision 9 ahead of the initial revision 8 and ensure the client
  never regresses or trusts an uninitialized cache. Exercise a literal-only
  target argument in the example query protocol.

This reading is a design check. Production equivalence, generation lifetime
and the session protocol still need executable tests.
