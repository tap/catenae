<!-- Copyright 2026 Timothy Place -->

# GRIN · acceptance and delivery

The [register](decisions.md) gives direction. The following gates connect
requirements to tests. Evidence from the [study](../../sketches/osc/studies/README.md)
is exploratory. The maintainer approved the first [host ceilings](https://github.com/tap/grin-osc/blob/dfc59051795f0f697863a29783a65d23f14b90b9/README.md#approved-initial-ceilings--o112)
for x86_64-linux-gnu GCC 14.2.0 at -Os, boundary, without LTO. The cursor
limits for one write, four writes and four reads are 128, 192 and 192 linked
text bytes, zero writable static bytes and no unresolved helpers. Continue
implementation with embedded verification open. S4 acceptance remains pending.

| Stage | Positions | Deliverable and stop condition |
|---|---|---|
| S0 | O1–16, O87–112 | Scope, decision ledger and dependency direction. Reject implicit OSC 1.1 or compatibility claims. |
| S1 | O17–49, O87–93 | Formal grammar, resource equations, reference vectors and executable alternatives. Retain the smallest baseline. |
| S2 | O94–100 | Audit by discipline and second review. Every major finding needs a disposition and test owner in the affected stage. |
| S3 | O103–112 | Accepted on 22 December 2026. Revised contracts and investigation plan approved for incremental implementation. |
| S4 | O88–95, O102, O111–112 | Vocabulary, status, traits, caller storage, bounded byte cursors, check levels, ABI namespace and forbidden-symbol probes. Compare minimal linked baselines. Stop before S4 acceptance for maintainer approval of initial target budgets. |
| S5 | O1–4, O37–41, O47 | Build the OSC wire codec on the S4 cursors. Test capacity at n−1, n and n+1, alignment, truncation, signed sizes and bit identity. |
| S6 | O5–6, O42–45, O48–49 | Prepared and dynamic construction. Compare iterative and bounded recursive walkers. Enforce whole-packet validation and compile-fail checks. |
| S7 | O8, O17–25 | Interface descriptors, unit adapters and catalogue export. Test invalid ranges, duplicate paths and stale generations. |
| S8 | O7, O46 | Matchers including sets, negation, ranges and alternatives. Verify bounded work and failures against an independent enumerator. |
| S9 | O26–36, O107 | Simultaneous endpoint roles. Verify session lifecycle, mixed-origin changes and absence of echo loops. |
| S10 | O14, O50–67, O108 | Separate time experiment. Compare frame traces with native D69 before any vocabulary change. |
| S11 | O11, O55–65 | Run actual mixed chains, transactional swaps, dense arrivals, drift, reset, saturation, partition and real-time tests. |
| S12 | O10, O68–70, O73–76 | Bounded framing, bytewise progression, CDC, UART, SPI, lwIP and shared-memory examples. Verify release after cancellation. |
| S13 | O9, O71–72 | Hosted v4/v6 loopbacks, short reads and writes, connection churn and backpressure with platform adapters. |
| S14 | O28–35, O77–78, O81–83, O109 | Test authorization, retries, duplicate requests, partial admission, loss, session restart and incompatible bridge routes. |
| S15 | O29, O79–80, O110 | Browse and advertise, export and consume OSCQuery with an independent peer. Exercise loss and reconnection. |
| S16 | O84–85, O101 | C ABI, reproducible export and bindings. Detect semantic breaks despite identical signatures. |
| S17 | O86 | Simulate the reference application and replace one participant at a time. Require agreement with the simulated trace. |
| S18 | O15, O89–106 | Breakout and packaging study. Build solely against public interfaces, compare dependency closure and costs, then seek repository and licensing decisions. |

### Workloads and regression rules

Current [performance report](https://github.com/tap/grin-osc/blob/dfc59051795f0f697863a29783a65d23f14b90b9/bench/README.md) and
[qualification limits](https://github.com/tap/grin-osc/blob/dfc59051795f0f697863a29783a65d23f14b90b9/ACCEPTANCE.md). The results cover
bounded workloads on the stated tools. Remaining requirements follow the table.

| Profile | Increment | Implementation evidence |
|---|---|---|
| P0 | Constant encode | Manual, hybrid and single translation unit with and without LTO |
| P1 | Changing float | Manual and prepared encoder on host, Arm and Wasm |
| P2 | Known route | Exact signature read and malformed padding |
| P3 | General supported packet | Tagged decoder, strings, arguments, nested bundles and malformed tails |
| P4 | 16 parameters | Direct, scanning and sorted literal lookup |
| P5 | 128 scheduled parameters | Combined lookup and reverse-order commits plus separate order sweep |
| P6 | 512 mixer parameters | Literal and wildcard density, varying signatures |
| P7 | 4096 distributed parameters | Local regular and irregular catalogue, indexed lookup and semantic comparisons |
| P8 | Hosted discovery and OSCQuery | Cached, direct and GRIN HTTP plus direct and GRIN loopback DNS-SD |

For each P build an empty harness, the smallest equivalent direct implementation
and the candidate with identical inputs, target flags and observable outputs.
Compare an unused include, an instantiated option and a retained feature.
Vary method count, signature diversity, regularity, metadata, nesting,
match density, valid and last-byte rejection separately. Measure linked text,
rodata, data, bss, maximum call-path stack including runtime, workspace, startup,
instruction count, deadline and compiler wall time and peak memory. Attribute
per-byte, argument, destination and event slopes. Compare header-only, hybrid
and amalgamated builds with and without LTO. Inspect maps for allocation,
unwanted I/O, hidden constructors, exception/RTTI dependencies, software float
helpers and audio symbols in codec-only builds. Any unresolved call-path bound
blocks a hard real-time claim.

Use Catenae's [measurement practice](../../../bench/README.md) on applicable
targets. Retain machine-readable raw results, tool versions, source revisions,
compiler options and commands. Distinguish emulated instructions from elapsed
hardware cycles. Set per-target ceilings and one-way count ratchets only after
maintainer approval. Fail on missing required legs, forbidden dependencies,
semantic regressions or exceeded ceilings. Review any changed baseline with
a cause, alternatives and before/after evidence. Do not auto-refresh it.

Run GCC, Clang and MSVC in C++17, 20 and 23 where available, strict warnings,
CMake, waf and direct/amalgamated builds. Exercise M0/M0+, M4 soft and FPU,
M33, M55, RP2350, AArch64, x86-64, applicable Hexagon and big endian.
Investigate WebAssembly separately. Verify initialization, exact snapshots,
property and compile-fail cases, link checks, ASan, UBSan, TSan and real-time
instrumentation on applicable hosts. Retain regression seeds and use separate
bounded fuzz targets for packets, framing and traversal. Reference direction
must pass both ways against pinned OscTap, independent vectors and another
implementation. Keep release gates distinct from the optional local runner.

### Integration and boundaries

First simulate a controller, a dual-role bridge and a DSP endpoint with a
shared catalogue for system identity, audio gain, mute, filter, meters,
panel encoder, LED and clock quality. Discover, compare, snapshot, watch,
write, schedule a filter pair, change a physical control, lose a reply,
reconnect and verify target, effective value and observation traces. Replace
controller with Android, bridge with Pi 5 and serial peer with Pico 2 W.
Verify concurrent UI and physical edits. Require a final matching snapshot
and record late, lost, stale and rejected groups.

Maintain separate release reports for C++ source, C ABI, wire, interface,
behavior, resource ceilings and export schema. A compatible wire change can
still require semantic migration. Preserve the authorship and provenance of
independent implementations, public examples and test-only comparators.
No OscTap source is vendored. The GRIN distribution uses MIT. Catenae licensing remains pending. Keep the breakout
trial reversible. The protocol and interface build without DSP, hosted
adapters are optional and the Catenae bridge uses public contracts only.

No application framework, GUI toolkit, operating system, network stack,
database, proprietary mandatory protocol, driver suite, plugin host, package
manager or mandatory generator belongs in the portable library. Require a
consumer, a measured cost and an explicit decision to expand that boundary.
