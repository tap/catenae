<!-- Copyright 2026 Timothy Place -->

# GRIN · maintainer decision register

Interview through 22 December 2026. **GRIN Reflects Interfaces Natively** is
the approved name. O numbers refer to these interview positions. The initial
sketch also used O numbers for experiment phases. Those phases are historical
and replaced by the S series in [delivery](delivery.md). No Catenae D number
is assigned. An agreement to investigate authorizes a comparison. It does
not select its winner or attest implementation.

## Scope and independence

| ID | Agreed direction |
|---|---|
| O1 | Target complete OSC 1.0. Keep explicitly limited profiles identifiable. |
| O2 | Support extended tags and arrays through selectable profiles. |
| O3 | Investigate OSC 1.1 features individually and record each interoperability choice. |
| O4 | Start fresh without oscpack source compatibility. |
| O5 | Provide compile-time message schemas. |
| O6 | Give bounded runtime construction and interpretation equal standing. |
| O7 | Support the complete OSC 1.0 pattern language under explicit bounds. |
| O8 | Compose address spaces declaratively at compile time. |
| O9 | Offer UDP and TCP as optional hosted facilities. |
| O10 | Separate serial and SLIP framing from packet operations. |
| O11 | Make sample-accurate scheduling first-class on compatible chains. |
| O12 | Prohibit dynamic allocation in the core. |
| O13 | Inherit applicable Catenae embedded expectations. |
| O14 | Investigate shared event machinery with MIDI and preserve its contract. |
| O15 | The measured breakout supports a separate GRIN library. See O103. |
| O16 | Provide a declarative control language over a separately usable protocol. |

## Interfaces

| ID | Agreed direction |
|---|---|
| O17 | Compose methods, named groups, indexed groups and address spaces recursively. |
| O18 | Provide methods and parameters. Investigate distinct event and property concepts. |
| O19 | Make semantic metadata optional, composable and removable when unused. |
| O20 | Separate declaration, mutable state and implementation bindings. |
| O21 | Describe read, write and notification capabilities independently of wire conventions. |
| O22 | Support indexed groups with explicit origins. Investigate bounded dynamic counts. |
| O23 | Support static and bounded runtime spaces. Investigate hosted unrestricted composition separately. |
| O24 | Adapt Catenae units explicitly. Investigate sharing vocabulary without a codec dependency. |
| O25 | Derive validity, counts, bounds, catalogue and dispatch information at compile time where possible. |

## Communication

| ID | Agreed direction |
|---|---|
| O26 | Model host and remote as complementary interpretations of a declaration. |
| O27 | Keep authoritative state at the host and a cache at the remote. |
| O28 | Offer pure OSC query conventions as selectable policies. |
| O29 | Keep OSCQuery in a hosted adapter. |
| O30 | Make query submission nonblocking and completion asynchronous. |
| O31 | Distinguish accepted target, effective snapshot and observation. |
| O32 | Bound subscriptions and notify on authoritative changes from any source. |
| O33 | Offer request correlation, timeouts and stale-response rejection. |
| O34 | Support snapshots, ordered updates and resynchronization. |
| O35 | Keep transport independent of query semantics. |
| O36 | Allow simultaneous host and remote roles in one endpoint. |

## Protocol

| ID | Agreed direction |
|---|---|
| O37 | Provide explicit OSC types and checked mappings from native types. |
| O38 | Default to exact signatures. Allow declared numeric and custom coercion. |
| O39 | Reject range violations by default. Expose clamp, wrap, fold and custom policies. |
| O40 | Retain raw float bits and infinitum semantics. Validate numerical bindings separately. |
| O41 | Provide bounded strings and blobs plus explicit borrowed views. |
| O42 | Support recursive heterogeneous, fixed and bounded variable arrays. |
| O43 | Map user records to standard types. Investigate custom tags separately. |
| O44 | Treat messages and recursively nested bundles as packets with static and dynamic forms. |
| O45 | Validate whole packets before dispatch. Offer transactional admission, default for direct Catenae bundle controls. |
| O46 | Resolve complete bounded patterns in declaration order with a literal fast path. |
| O47 | Return structured errors and keep reporting an application policy. |
| O48 | Compose protocol capabilities separately from resource limits. Check compatibility. |
| O49 | Enable constant encoding where C++17 permits it and prepare fixed prefixes. |

## Time and events

| ID | Agreed direction |
|---|---|
| O50 | Distinguish dates, durations, ticks, frames and offsets in types. |
| O51 | Represent immediate explicitly and respect destination latency. |
| O52 | Supply synchronization and clock sources independently. |
| O53 | Model offset, rational rate, mapping age and uncertainty. Investigate drift estimation. |
| O54 | Default to ceiling at the frame boundary. |
| O55 | Investigate absolute and committed schedules with a configurable horizon. |
| O56 | Apply late groups at earliest eligibility and count them by default. Allow drop or tolerance. |
| O57 | Offer optional cancellation and replacement before commitment with generation-safe handles. |
| O58 | Order by due frame, source, submission, direct message and matched declaration. |
| O59 | Offer transactional bindings with one visible commit after off-thread preparation. |
| O60 | Study shared playback with distinct arrival and execution origins. |
| O61 | Reuse mailboxes, queues and junctions according to their contracts. |
| O62 | Keep one producer per queue with explicit aggregation. |
| O63 | Bound resources, count exhaustion and investigate urgent reservations. |
| O64 | Bound execution separately from storage and investigate admission by density. |
| O65 | Invalidate incompatible epochs and explicitly handle pending work. |
| O66 | Use virtual time, deterministic simulation and executable studies. |
| O67 | Investigate a general time and event vocabulary within Catenae independent of OSC and MIDI. |

## Transport and integration

| ID | Agreed direction |
|---|---|
| O68 | Compose small sender, receiver, framer, connection and discovery concepts. |
| O69 | Allow encoding, framing and sending separately or by convenience composition. |
| O70 | Support datagram boundaries, length prefixes and SLIP. Investigate COBS and custom framing. |
| O71 | Offer nonblocking UDP with sender, address family, interface and group support. |
| O72 | Offer TCP client and server with bounded connections, framing and backpressure. |
| O73 | Specify embedded integration contracts. Prioritize UART, CDC, SPI, lwIP and shared memory. |
| O74 | Permit zero-copy views with explicit transfer, retention and release. |
| O75 | Model incremental progress with explicit state machines. |
| O76 | Let applications own threads. Hosted runners are opt-in. |
| O77 | Distinguish logical identity, transport address and OSC path. |
| O78 | Investigate routing, bridging, prefix rewriting and reply paths. |
| O79 | Offer optional service advertisement and browsing plus static configuration. |
| O80 | Investigate OSCQuery client, server, export and remote validation. |
| O81 | Introspect capabilities locally or by optional exchange. |
| O82 | Investigate bounded application reliability with distinct milestones. |
| O83 | Separate access descriptions from enforcement. Integrate external authentication and protection. |
| O84 | Design an optional versioned C ABI over the single implementation. |
| O85 | Investigate reproducible exported interfaces, language bindings, fixtures and documentation. |
| O86 | Build a simulated end-to-end application before Pi, Pico and Android hardware integration. |
| O87 | Measure scalability across linked resources, execution, compiler costs and dependencies. |

## Engineering

| ID | Agreed direction |
|---|---|
| O88 | Adopt Catenae portable rules and document external concessions. |
| O89 | Prefer a source-built hybrid and amalgamation. Compare header-only cost. |
| O90 | Derive provable static bounds and measure remaining costs. |
| O91 | Measure P0–P8 and feature increments independently. |
| O92 | Establish methodology first, then approve budgets and ratchets from evidence. |
| O93 | Inherit applicable targets. Add M0 class, RP2350 and big endian. Investigate Wasm. |
| O94 | Classify execution properties by operation and deadline. |
| O95 | Use explicit nonthrowing results, checks for caller misuse and optional diagnostics. |
| O96 | Trace contracts to positive, negative, differential and adversarial verification. |
| O97 | Retain pinned OscTap and additional independent interoperability references outside production. |
| O98 | Provide executable MyST studies alongside compiled tests. |
| O99 | Document grammar, semantics, composition laws and invalid cases. |
| O100 | Use independent evidence-based reviews, dispositions and re-review significant revisions. |
| O101 | Separate source, ABI, wire, semantic, behavioral, resource and export compatibility. |
| O102 | Align builds and tools with Catenae and test forbidden dependencies. |
| O103 | GRIN owns the portable library. [Catenae](../../../grin/README.md) owns the optional DSP integration and pins a tested upstream revision. |
| O104 | The maintainer selected MIT for GRIN. See [O104a–i](https://github.com/tap/grin-osc/blob/dfc59051795f0f697863a29783a65d23f14b90b9/docs/design/osc/decisions.md#licensing-and-provenance). Catenae licensing remains separate. |
| O105 | Deliver S0–S18 incrementally through separately verified PRs. |
| O106 | Define scope boundaries and require measured justification for additions. |

## Post-audit acceptance

On 22 December 2026 the maintainer accepted the revised design for incremental
implementation, including the [review responses](../../audits/grin-response.md)
and the remaining experiments. S3 is accepted. This records a design decision
only. The individual verification obligations remain with their delivery stages.

| ID | Agreed direction |
|---|---|
| O107 | Reject ambiguous operations at compile time for static interfaces, at configuration for dynamic ones. Allow simple conventions only with disjoint contexts. |
| O108 | Separate pending, committed and sealed scheduling. For unaligned windows budget two maximum calls plus wake, preparation, publication and uncertainty. Preserve D69 immediate delivery. Compare alternatives before selecting an implementation. |
| O109 | Limit transactional admission to one execution authority. Reject cross-authority transactions before forwarding. Require explicit opt-in for best-effort distribution. |
| O110 | Require established semantic compatibility for automatic writable binding. Indeterminate cases need migration or explicit application policy. Raw OSC stays independent. |
| O111 | Retain minimal baselines for representative workloads. Compare linked helpers and measure incremental cost. Require a reason for overhead and avoid an arbitrary zero-overhead threshold. |
| O112 | Begin S4 and establish initial target budgets there. Obtain maintainer approval of numerical ceilings before accepting S4. This refines O92 and moves the budget gate from S3 to S4. |
