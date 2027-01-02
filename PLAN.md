# catenae — plan

**catenae**: Chainable Audio Transforms for Embedded, Native & Accelerated Environments.

A C++17 library of audio processing *stages*, the *chain* that composes them, the *junctions*
that join chains across threads and clocks, the *mailboxes* that carry a value between
threads, the *exchanges* that hand a table over and back, and the *queues* that carry every item. Each has a contract stated as numbers, and a chain is a type the caller writes.

Nothing is built yet. This file says what will be: the decisions, the contracts, the
milestones. How it came to be this way is elsewhere, by rule (one home per fact):

| Where | What |
|---|---|
| `git log -- PLAN.md` | The thirty-odd drafts and what each changed |
| `docs/audits/` | The three audits (63, 53 and 23 findings, with evidence), where each finding went, the alternatives each decision set aside, and the layout spike's tables |
| `docs/sketches/config-state/` | Part of sections 3 to 6 as code that compiles and runs, with the Cortex-M33 measurements quoted here; its README lists what it covers and what it does not |

Every decision in section 1 is the maintainer's, settled on or before 2026-11-25.

## 1. Decisions

### Identity and scope

| # | Decision |
|---|---|
| D1 | The name is `catenae`; the repository is `tap/catenae`. |
| D14 | catenae is not part of the TapHouse family. Its namespace is `catenae::` and its banner is `Copyright 2026 Timothy Place` (the maintainer alone since 2026-12-03, where it also named the contributors). |
| D33 | The license is not chosen. It is decided after the coding is complete; until then there is no license file and no SPDX line. `NOTICE.md` records where every carried file came from and the license it had there (DspTap and SampleRateTap are MIT). |
| D3 | DspTap and SampleRateTap are sources of material, not dependencies: no submodule, no link. Code is carried in by copy, ported, and recorded in `NOTICE.md` with the commit it came from. |
| D15 | catenae stands alone. SampleRateTap and DspTap are retired, and catenae is where their converters, kernels and designs live from here. Its proof of them is its own: every quality a card states is measured on catenae's output by catenae's battery, and the fingerprints first recorded from SampleRateTap at `4496888` are catenae's pins, which move only in a change that means to move the numbers (`docs/contracts/conventions.md`, "Pins"). `NOTICE.md` stays as the record of what was carried and the license it had there. catenae's contracts owe `tap::dsp::sync_stage` nothing. (The maintainer's choice of 2026-12-03, where this row read "catenae and SampleRateTap coexist for good"; the wording here accepted on 2026-12-04.) |
| D16 | Once the architecture is stable, catenae duplicates all of SampleRateTap (`rational`, `bridge`, `async`), re-implemented on catenae's contracts. "Stable" is decided on the evidence of the fit milestone, CF (section 10). |
| D57 | **Recursive stages by 3.** *The maintainer's choices of 2026-12-04, on an exploration whose plan, audit, findings and responses are `docs/sketches/third-band/`.* Beside the two-path recursive half-band catenae has a three-path stage by 3, a template of its own: `iir_thirdband<S, Ch, Ratio, Profile, Divisor, Phase>` with `iir_up3` and `iir_down3`, H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)], at the four profiles and the divisors 1, 2, 4 and 8. It is new design from the literature (Renfors and Saramäki, 1987), not carried from either library. It is there for cost and latency both. The bar was at most two thirds of the FIR `up3`'s and `down3`'s ratchet instructions a frame of the lower rate, in `float` and in Q15 on the M4F, and at most half their stated latency; the exploration's skeleton met it at every profile, at 11 to 16 % of the instructions in `float`, 33 to 38 % in Q15, and 10 to 17 % of the latency. The nonlinear designs are made by a designer in C++ in `tools/tablegen`, from a fixed start in fixed counts, and are the generator's output bit for bit on every host. The near-linear form is the near-linear half-band's sibling and is not held to that bar, which neither meets; its rows are committed, written by a pinned Python generator. In fixed point the joints have a third guard bit at every design, Q3.28 and Q3.59, and the decimator's mean of three is exact, round half up; fixed point follows `float` and `double` in the next pull request. `iir_up_by` and `iir_down_by` take 3, 6, 12 and 24 with the stage by 3 at the high-rate end, and no half-band design is added. The guard band filter is reused with no new kind; a stage by 3 folds two frequencies onto one, and its rule is the power sum of the two aliases at or below -A/2. |
| D66 | **The dynamics in a library of their own.** *The maintainer's choices of 2026-12-16, on a survey and a spike of the day before: the dynamics' nine files lifted into a namespace of their own and built against the public headers, both of their examples printing what they print here, but for twelve names of `catenae::detail`. Numbered when it lands.* `compressor`, `limiter`, `expander` and `agc`, with `detect`, their designs, kernel and designer, and their battery, requirements, examples, pages, notebooks, C ABI sections and harness rows, move to `tap/catedyn`: catenae keeps to the chain, its contracts and the stages under them, and a library of stages outside it shows that one is written on the public surface alone. catedyn starts fresh, carrying no history: its `NOTICE.md` records the commit of catenae each file came from. Its namespace is `catedyn::`, its traits specialised in plain `namespace catenae`, as any outside author's are. What the stages reached for in `detail` is made public here first, *the seam*: `check_always` and `check_audit` (`check.h`, CAT-CHECK-007); `shift_left` and `shift_right` (`catenae/shift.h`), which replaces the choice of 2026-12-03 that kept them in `detail`; the integer log domain (`catenae/log_domain.h`: `log2_q7_24`, `exp2_q4_27`, `exp2_q31`, `apply_q4_27`, `leading_zeros`, and its two ones, `one_q7_24` and `one_q4_27`, CAT-LOG-DOMAIN-005); `held_t` (`stage_traits.h`, CAT-STAGE-024); and `ieee_fields` (`catenae/ieee_fields.h`, CAT-IEEE-FIELDS-001), its members `exponent` and `magnitude`. A value converted was public already, `convert<From, To, Ch>::value`, and the dynamics now call it. `catenae/stage.h` brings the shifts and the fields. The public names where one changed (the two ones, the fields' members) are the change's, for the maintainer to confirm. It amends the charter's line "dynamics without a side chain" (section 2), D59 and section 3.5 (`agc`, and the gain keyed by a second signal), D65 (the keyed stages, and its fourth pull request, which is split: catenae's half is CB's), section 3.3's examples that write a compressor's spec, the rows of C3, C6 and CC in section 10 and section 13's key; each keeps its words until the removal's pull request. His further choices of the same day (`docs/design/breakout.md`, E4 and E10 to E22) are an answer to an assessment of the plan's first draft and, after the plan was audited (`docs/audits/2026-12-16-breakout-plan.md`), his answers to that record's thirteen questions. catedyn is to grow, which is what justifies a library of its own: a noise gate, a multiband compressor, a ducker and a broadcast chain are on its roadmap; and `tap/catedyn` stays, over a second library inside catenae's tree. The line: a stage that measures a level, of its input or of a key, computes a gain from that level and applies it belongs outside; `limiter` and `agc` go with the other two by his choice, where that test and the test of who would use a component disagree. The proof comes first: the seam; what the build offers an author outside; catenae's source checks and ratchet taught a second tree's names, still its workshop and promised to no one; catedyn seeded by a script from catenae at a pin, catenae's copy the source while there are two; its rows counted exactly beside catenae's in one job; and a gate, `expander`'s sibling with hysteresis, by a design of its own there. The stages leave by his decision after the proof, which is a way out if the proof fails and not a fork. The check level reaches a library outside by a public word, the macro `CATENAE_CHECKS_NAMESPACE`, which that library spells into an inline namespace of its own. The test support (the generic harness, the check trap, the function that makes a test image, the flags' targets, the compile-fail and link cases as functions) is offered public and provisional, outside C9's freeze. The key's fourth pull request is split: the harness's checks of a key, a keyed example with its page and notebook, the C ABI's eighth kind of row and the probe set `key` are catenae's, taken up ahead of the MIDI queue; ducking, the de-esser and Leveling in the `detect` form are catedyn's. No band split was asked of catenae until D76, by which the crossover, the filter bank, the holder of bands and the meter are catenae's and the multiband compressor on them is catedyn's; and whether `parallel` carries a key waits for the ducker's design, the multiband compressor's taking none. His answers to the plan's own questions, the same day (its E23 to E34, nine as recommended): the seam's public spellings stand. The statement of the line: "catenae provides the fundamental operations of audio signal processing and the means of composing them: what a portable, deterministic, real-time system is built from. A library of specialised processing builds on it, with stages, generators, analyzers and chains of its own." And the rule beside it: catenae names no outside library; no header, test, example, requirement, guide page or record of catenae's needs catedyn in order to build, pass or be read, and its prose may say that catedyn exists. catedyn builds against a checkout of catenae at a pinned commit, found beside it, with no submodule and no `FetchContent`, his own choice. There are two guides. catedyn's requirements are `CDY-`, their numbers kept while the carry script runs and closed up once at the removal, his own choice. The proof comes before C9's freeze, whole; the removal may fall either side. catenae's CI does not build catedyn, whose nightly builds against catenae's `main`. catedyn has its own `PLAN.md`, `CLAUDE.md` and workflows, adopts catenae's rules by name, builds with CMake alone and runs every leg from its seed. Its `main` is seeded with a `README.md` and a `NOTICE.md` alone (`ca412f1` of `tap/catedyn`), and everything after arrives by pull request. Its licence is as catenae's, none chosen. Its roadmap ran the gate, the broadcast chain, the ducker, the multiband compressor, his own choice, of which D76 brings the last ahead of the ducker. |
| D71 | **The cancellers in a library of their own.** *The maintainer's choices of 2026-12-18, on the cancellers built on the branch `AEC` (their design, `docs/design/cancellers.md`, and its nine parts there, the branch's head `4a3c42d`). Numbered when it lands.* `AEC` does not merge into `main`: it stays as the record, and what was built on it moves once to `tap/cat-af`, a library of its own written on catenae as `tap/catedyn` is (D66), in namespace `cat_af::`, its macros and guards `CAT_AF_` and its requirements `CAF-`, built against a checkout of catenae at a pinned commit, its `NOTICE.md` naming `4a3c42d`. `frequency_shifter` stays here with its pair, `hilbert_pair_design` in `iir_tables.h`: it shifts any signal, and a feedback loop's decorrelation is one use of it. What the moving code reached for in `catenae::detail` is made public, as D66's seam was: the generators' source, `catenae/xorshift.h`; a boundary code of general use, `check::argument_out_of_range`, code 14, an argument to a stage's own function outside what the stage holds; and the FFT back ends' word, `CATENAE_FFT_NAMESPACE`, as D66 made the level's public, since what of the library holds a transform must carry the back ends as catenae's own do, and the macro that opens catenae's FFT namespace is catenae's alone; and the controlled filter's tangent, `svf_fit_g`, which a band-pass's coefficients made at reset ask for with no maths library. A test image takes its tests' limit, an emulated image's limit, a prefix for its tests' names and a place off the site's list (`catenae_add_test_image`'s `TIMEOUT`, `EMULATED_TIMEOUT`, `TEST_PREFIX` and `NOT_ON_SITE`). The library's C ABI sections, notebooks, guide pages, probes and ceilings follow catenae's CB7, as catedyn's do. Its notebook drives the howl guard's soundcheck and its clear as a host does, so the C ABI takes a twelfth kind of row here, by the maintainer's choice of 2026-12-18: `E(name, event)`, an entry's event sent to its state between calls (CAT-CAPI-012), every manifest's sections taking one more argument, which a library written on catenae adds at its next pin. |
| D73 | **Pitch: detection and shifting in a library.** *The maintainer's choices of 2026-12-23 and, for the detector, 2026-12-30, on issue 132, *Pitch detection and shifting: catenae's, or a library's on it?*, which names three of DspTap's primitives that catenae does not have: the YIN detector (de Cheveigné and Kawahara, 2002), TD-PSOLA, and a phase vocoder with Laroche and Dolson's peak locking and an LPC envelope for formants. Numbered when it lands.* A pitch shifter is a library's, written on the public surface, as section 2 already had a process with its own framing: TD-PSOLA and the phase vocoder with its LPC envelope are not catenae's. A pitch detector is that library's too, *the maintainer's choice of 2026-12-30, which replaces his of 2026-12-23*: it goes with the shifters, to `tap/catinuum`, a library for pitch and time written on catenae as `tap/catedyn` and `tap/cat-af` are, its name his choice of the same day and its repository made then, whose first pull request is YIN by D75's design. By the earlier choice the detector was catenae's, by a design of its own, which is why D75 and its design are here. It is still an analyzer (D11, whose contract page names a pitch tracker), and one written outside meets the analyzer contract as one written here does: the sketch under D75's design builds the detector whole over the public headers, and the generic checks of an analyzer are offered to an author outside. Whatever such a stage needs of the contracts and cannot reach is a defect of the public surface, mended here in general terms for any author (`docs/design/breakout.md` section 2, rule 3); what a reading of the three found a library to lack is in section 13. It amends section 2's line on pitch shifters, which gains its sentence on a detector. *The maintainer's choice of 2026-12-26:* the analyzer contract is mended ahead of the detector, in a pull request of its own, before C9, and it is, pull request 176: an analyzer that declares a backing, a control, a key or a hop of 0 does not compile, its results are the same bits however its input is split, and the generic checks of an analyzer are offered to an author outside (section 6.2, `docs/contracts/analyzer.md`). *The maintainer's choice of 2026-12-30:* C9 does not wait for the detector, which is no longer catenae's. |

### Language and rules

| # | Decision |
|---|---|
| D2 | C++17, strictly: one code path, no C++20 feature, not even behind a feature test. Checked: every file compiles without a warning at `-std=c++17`, 20 and 23, and the instruction-count ratchet's numbers are equal across the three. Where the standard library only has a type later, catenae writes its own with the standard's interface (`span`, `expected`). |
| D21 | No exceptions and no RTTI, ever. Every build is `-fno-exceptions -fno-rtti`; there is no second configuration. Whatever can fail returns a `status` or an `expected<T, status>`, and only outside the audio path. |
| D22 | No heap. The library never calls `new`, `malloc` or an allocating container. Memory is a state whose size is fixed by template arguments, a constant table in ROM, or storage the caller supplies. |
| D23 | Written with MISRA C++:2023 and ASIL B in mind, as a precaution: there is no requirement and no checker. What is expensive to retrofit is designed in (section 8); nothing is claimed. |
| D20 | Naming and formatting are the Tap rules, enforced by `.clang-format` and `.clang-tidy` in CI; the files are owned here, with no drift check against TapHouse. The layout differs from the Tap copy where the maintainer chose (2026-12-03, `STYLE.md` section 2), and `scripts/check_layout.py` holds what `.clang-format` cannot. |
| D30 | Public constants have no prefix and read as the standard library's traits do (`rate_ratio`, `is_in_place`). `k_` is for private members and `detail`. A script in the tidy job enforces it, because `clang-tidy` cannot see a constant's access. |
| D40 | Include guards in the C++ Core Guidelines' style, not `#pragma once`: `CATENAE_<PATH>_<FILE>_H`, spelled from the header's path, checked in the tidy job. |
| D31 | Warnings are errors and the sets are strict (section 7.3), on catenae's code and on a consumer's view of each header. A suppression is a recorded deviation. |
| D12 | The Tap libraries' discipline carries over: contracts as numbers pinned by tests; processing `noexcept`; published literature only; honest limits stated and pinned. |

### The architecture

| # | Decision |
|---|---|
| D13 | A chain is written by the caller as a type. Nothing is looked up from a rate pair or built from a run-time description. |
| D6 | A stage declares its input and its output as *port types*. Two stages join when one's output port and the next one's input port are the same type, and a control port and a plain port of one channel in its sample type join in either direction (D61). |
| D17 | A port has a signal kind, each its own template: time-domain audio, frames of transform coefficients, wire bytes, and a control (D61). A time-domain stage after an analysis does not compile. |
| D5 | The native layout is interleaved. |
| D42 | The channel count is a compile-time number in both layouts. A planar port is `Ch` spans, one per channel. Run-time counts are outside the library: a caller chooses among the configurations it instantiated, or runs one mono configuration over as many states as there are channels, each with a backing of its own where the stage takes one (D67). That fan-out is for stages and chains; a junction is instantiated at its full channel count. |
| D7 | Planar is a typed region inside a chain: converter stages at its ends, `planar_section` for convenience. |
| D8 | Byte order and packing exist only in edge stages, `unpack` and `pack`, whose outer port is a `wire_port` that no other stage accepts. Inside a chain every sample is native. |
| D18 | The stage contract is fixed-ratio: a compile-time L/M, and `outputs_for` exact. The ratio is the long-run one (D35). |
| D34 | **Configuration apart from state.** A stage is a small constant value, its *configuration*. What it remembers is a separate *state*: plain storage with no constructor, so a static one lives in `.bss` with no flash and no start-up code. `a \| b \| c` composes configurations; `state_of<Chain>` is one instance's memory. A state may view storage the caller supplies for it, a *backing*, whose size its design gives (D67). One configuration serves many states. A parameter is part of the configuration. |
| D54 | **A configuration is small and trivially copyable** (asserted). A single stage's own configuration is at most 512 bytes; anything larger is a table held by view. What holds stages (a chain, `oversample`, `planar_section`, the holder of bands, `parallel`, and `steady`, `named` or a `feedback_delay` around one of these) holds their configurations in a plain aggregate and is exempt from the size, each stage in it being held to the 512 bytes, so a chain's configuration can be copied, posted through a mailbox and constant-initialised like a stage's. |
| D49 | **Reset.** The configuration resets the state, in place, before the first call. Storage that is all zero means not yet reset, not at rest. A stage says how its state comes to rest, one way or the other: it writes `reset(state&) const noexcept` (its rest state is not zero, or depends on its configuration), or it declares `rests_at_zero = true` and its state is zeroed in place. `stage_traits` asserts exactly one of the two, or, for a stage whose state views a backing, neither and a reset that takes the backing and brings it to rest (D67), so a reset that is mistyped is an error and not a silent zeroing. A chain's reset calls each stage's on its own part of the state. A state is a plain aggregate: trivially copyable, standard-layout, no constructor, no default member initialisers. A missing reset is a broken precondition, checked at the `audit` level through a `ready` word in the chain's state. A junction's state and a mailbox rest at zero and carry no such word. |
| D50 | **Workspace apart from state.** What a call needs and no instance keeps (the buffers between stages, a stage's scratch) is a *workspace*: one per thread, shared by every state of that chain type, never initialised, never reset. The entry is `process(state&, workspace&, in, out)`, and a chain that holds a control or a key has entries that take each after `out` and none without them (D61, D65); a chain that holds a stage with a backing has a reset that takes each and none without them (D67); `memory_of<Chain>` holds both for a single instance, and a backing is the caller's. |
| D35 | **A 1:1 ratio is not n frames out for n in.** A stage publishes how its output arrives, counted from the reset state: its `input_group`, the smallest block it always turns into exactly n L/M frames; its `max_shortfall` and `max_lead`, how far its output can trail and run ahead of what it is owed; and its `output_quantum`, the multiples it writes in. A chain composes all four, and `is_frame_synchronous` is derived (`input_group == 1`), never declared. A fixed block must be a whole number of input groups. `steady<>` wraps a bursting 1:1 configuration with a FIFO that is primed by its shortfall and has room for its lead, and presents a frame-synchronous one with the shortfall as its stated latency. The pull side keeps a holdover and delivers exactly the frames asked for. |
| D37 | **Designs.** Anything computed from run-time numbers is a *design*, made by `make()`, which can fail; a stage is built from a design and cannot. A design carries its sample format, holds its coefficients in the kernel's type, and stores its latency and tail as numbers. Small designs are returned by value; table designs are generated ROM tables or are built into storage the caller supplies, as a state's backing is (D67). A design that fixes a size (a tap count) is a type, and a template argument of its stage. A design is a class, not an open aggregate: only `make()` and a checked `from_table()` produce one. |
| D39 | **Latency.** Every stage reports `{nominal, deviation}`; a stage with `has_exact_latency` also publishes an exact rational, a constant of its type. `oversample<Factor, Stage>` adds the delay that makes an oversampler's latency a whole number of frames. |
| D9 | One latency report per stage and one flush contract: a tail and a stated residue. Flushing is resumable: a call fills the buffer it is given, which holds at least one burst, and the flush is finished when `flush_remaining` is 0. |
| D10 | Capabilities are published constants read through `stage_traits<T>`, and nothing is inferred from a member that is missing: a stage that rests at zero says so (D49). A type opts in as a stage by specialising `is_stage<T>`. Three exceptions are stated as such: a stage with no `controls` member takes no control (D61), one with no `key_port` member takes no key (D65), and one with no `backing_value` member takes no backing (D67). |
| D27 | **Checks.** Joints inside a chain are proven at compile time and cost nothing at run time. A run-time *boundary* check exists only where the caller's buffers enter (`process`, `flush`, `push`, `pull`, `feeding`, `fed_by`), is written once from the traits, and is on in every build; with fixed-size blocks it is compile-time too, except that an entry that takes a control or a key checks its length once at run time (D61, D65), and a reset that takes a backing checks each one's length (D67). A number a caller gives that names what a stage or an `exchange_slots` does not hold is one too, code 14 (D74). An *audit* check, on the library's own promises, is an explicit build option; it also checks that a control or a key given to a chain's entry does not overlap the output, and a chain with a backing records each one's size and place at its reset, checks the size against its stage's design on every call, and checks that no backing overlaps another, the state or a call's buffers (D67). The level is part of an inline namespace that the handler's name carries too, so a file with a run-time check or a call into the compiled core does not link against another level. |
| D19 | A *junction* is a first-class concept with its own contract, for the place where two threads or two clocks meet. Like a stage it is a configuration and a state, and its state is plain storage: the words its two sides share are plain 32-bit words read and written through atomic operations, not `std::atomic` members, so a static one has no start-up code at any standard. The asynchronous converter is one. A chain never contains one. Two threads meet only through a junction, a mailbox, an exchange (D74), or a queue and its frame clock (D44, D69); the queue and the clock are configurations and states as a junction is, and join no chain. |
| D51 | `handoff` has a fill policy stated as numbers: a target fill; silence until the ring holds it; on the pull that starts paying out, the oldest frames above the target discarded; filling again after an underrun; the newest frames dropped on an overrun. So a pull that starts, or starts again, sees exactly the target whichever side began first and however early, and the target is the nominal latency. The target is at least the largest pull plus the largest push, less a number that divides every push and every pull (1 when their sizes vary); the library asserts it wherever it makes the pull itself. Every junction has a consumer-side `restart` beside the at-rest `reset`. Its requirements are CAT-HANDOFF-001 to CAT-HANDOFF-016 (`requirements/handoff.sdoc`). |
| D52 | The exact pull makes at most one pull on its junction per request, and none when its holdover covers the request, because a junction may clock a servo or a fill policy from its pulls. The largest request is a template argument that sizes the staging and fixes the largest pull, which is published. A two-step pull (declare the request, then take it in pieces) would need no staging and is deferred. |
| D44 | A *mailbox* carries one value between two threads: one poster, one taker, the newest wins, nobody waits. A new configuration reaches the audio thread this way and a reading leaves it. A posted value owns everything it refers to; a design that views a table crosses through an *exchange* instead, which says when the table before it may be written again (D74). A change is set on the thread that runs the chain, between calls; when it is heard, and whether it is smoothed, is the stage's matter. A *queue* carries every item, in order, from one producer to one consumer, never waiting, and drops and counts an item that arrives when it is full; a frame clock beside it stamps an item from any number of producers, which read it while the audio side alone writes it, lock-free and not wait-free (D69). |
| D11 | Read-only analysis is a sibling `analyzer` concept; `tap<Ch, Analyzer>` puts one in a chain and passes the audio through. |
| D43 | `parallel<ChainA, ChainB>` runs two chains on two groups of one port's channels with their latencies aligned. Both arms are frame-synchronous, their ratios match, and each has an exact latency that is a whole number of frames and a constant of its type (all asserted), so the aligning delay is sized by the types. An arm with a designed recursive filter has no such latency, and that pair is written `parallel<A, B, align::by_caller>`: the same two arms with only frame-synchrony and equal ratios asserted, no delay inserted and no exact latency reported, in which the caller places a `delay` in an arm by hand. A form that re-aligns at run time is deferred. A stage with two audio inputs stays out of the charter. A stage with a key is not one: it reads a second signal and outputs only its input (D65). Either arm may hold a stage with a backing, which `parallel` carries (D67). |
| D55 | **Generators.** *Proposed 2026-12-02, on the audit of 2026-12-01 (finding 39) and the maintainer's word that a concept be made. Accepted 2026-12-09 with D61, as he had settled that its shape and D61's amendment of it would be decided together (`docs/design/control.md`, S24). The amendment's shape was decided with D62 on 2026-12-10 (`docs/design/oscillator.md`, section 3), and the words below, section 6.4, the contract page and the header were reworded, from the list in the control design's 8.3 and the oscillator design's 2.3, in D62's first pull request, which made it.* A *generator* is a sibling concept of a stage and an analyzer, for what writes a signal and reads no audio: a configuration and a plain state (D34, D49) with an output port, `generate(state&, out) const noexcept` that fills exactly the frames it is given room for, and no input port, ratio, latency or tail, since nothing arrives for it to trail. It may declare control ports (D61), its `controls`, each of a unit of its own: then it has two forms, `generate(state&, out, controls...)` and `generate_held(state&, out)`, the held one what a flush runs, and no `generate` of two arguments, and a control's rest is its own to say, from its design. It opts in through `is_generator<T>` and is read through `generator_traits<T>`. Two stages put one in a chain, both 1:1 and in place, each carrying its generator's controls as its own: `emit<Ch, Generator>` writes one generated frame for each frame that arrives, the input its clock and never read, so a chain it heads is run over the buffer it fills; `inject<Ch, Generator>` adds the generator's frames to the audio passing through, each block given its part of every control. The chain's contract does not change. The library's test signals are generators: `tone`, `noise`, `pink_noise` at a set RMS and crest factor, and `impulse_train`, in `float` and `double` first (D47: a fixed-point generator is new design, a milestone of its own for every generator by D62). An oscillator whose pitch is a signal is a generator with a control port (D62), and a voice is triggered by an event (D61). |
| D56 | **A redesign that ramps.** *Accepted 2026-12-04, on the audit of 2026-12-01 (finding 39: a filter redesign is a step under a live history) and the maintainer's choices of that day, each named here.* `ramped_biquad<S, Ch, Sections>` is a stage of its own beside `biquad`, whose redesign stays a step (CAT-BIQUAD-002). At rest it is `biquad` of its filter, bit for bit. A design with another filter starts a linear ramp of every coefficient of every section from the rows applied now to the new filter's, over a length the design holds: `ramped_biquad_design<S, Sections>` is an aggregate of a `biquad_design` and `ramp_frames`, so one `set_design` carries both and a mailbox carries one value. Each frame's rows are computed from the goal, as `gain`'s level is, and not accumulated: in float an added step is rounded to the coefficient's grid the same way every frame, and a coefficient between 1 and 2, where a low filter's a1 lies, moves in steps of 1.2e-7, so a step under half of that would be rounded away each frame and a fine change over a long ramp would not move until its last frame (CAT-RAMPED-BIQUAD-002). In `float` and `double` each coefficient is read ahead, in the frame its product is used (the maintainer's choice of 2026-12-31): the transposed section's first history holds a product for the next frame's output and its second one for the frame after that, so a frame runs b0 of its own rows, b1 and a1 of the next frame's and b2 and a2 of the one's after it, and its output is direct form I's by its own rows in exact arithmetic, with nothing more done at rest. The two frames whose products are already made when a design is set keep the rows they were to have, so the line takes the ramp's other R - 2 frames and no change takes fewer than 3: a length of 0 is 3 frames, and no longer `biquad`'s jump. A ramp and not a first-order smoother, because a ramp ends: after its last frame the stage is `biquad` of the new filter, at `biquad`'s cost, and what the design reports is true of it. It reports the filter's latency and residue and the filter's tails plus the ramp's length, since a configuration cannot see whether a ramp is running; so that the tail covers whatever ramp is, a length set shorter than what a running ramp has left gives its rest the new length (the maintainer's choice of 2026-12-05, CAT-RAMPED-BIQUAD-006). Its requirements are a StrictDoc document (D32). It is in every format `biquad` has (the maintainer's choices of 2026-12-06, on the exploration `docs/sketches/fixed-ramp/`): in fixed point a ramp runs at the larger of the two filters' gain shifts, the other's last numerator divided down to it, its rows integers computed from the goal with steps 30 bits finer than the rows, and every channel's last joint and its previous value taken to the shift of the rows that read them where the ramp starts and where it ends, so the output keeps its level; at a length of 0 that is the whole of the jump (CAT-RAMPED-BIQUAD-016). With it a fixed-point section's overflow is chosen by a value template parameter of `biquad`, `butterworth`, `ramped_biquad` and `ramped_butterworth`, `biquad_overflow { unchecked, saturates }`, a closed set as `iir_phase` is: `unchecked`, the default, wraps as the kernel always has, so no one's bits move; `saturates` clamps a joint to its word, the same bits wherever none leaves it, at a coarse sum and a compare more in each section; a float or double stage takes only the default (CAT-BIQUAD-018 and 019). Neither brings back every state a redesign between unlike filters can leave (CAT-BIQUAD-020, CAT-RAMPED-BIQUAD-020). The ramp is for a change a listener would call an adjustment, and its limits are measured and pinned (CAT-RAMPED-BIQUAD-011 to 013 and 021 to 023): a constant is left by the rounding of the rows between alone, 3.5e-5 in `float` between 0.01 and 0.1 of the rate, as the filter at rest leaves it, and 1.3 % between 20 and 40 Hz at 48 kHz over a second, where the two at rest leave it by 0.33 % (011), a change of a cut's order between odd and even included (021); a short ramp to a low corner is loud under a tone above it, a full-scale tone through a fourth-order high-pass moved from 200 to 20 Hz reaching 8.3 full scales at a length of 0 and 2 over 64 frames, where `biquad` stepped reaches 2.4, and passing its level by 0.12 over 480 (023); a tone in or near both filters' transition is heard through any ramp, by up to 0.3 of full scale across a change of order's parity, where two `biquad`s faded by the host, the new one run ahead, pass their level by about 0.01 (022); the rows between two filters are no design, and between unlike filters a ramp can be louder than either and than the jump, and a jump louder than either; and stability while the rows move is not proven. |
| D58 | **A filter whose design moves.** *Accepted 2026-12-05, on the trial's findings T4, T8 and T11 (`docs/trial.md`), with five choices of its design document (`docs/design/svf.md`, section 15) the maintainer made the same day; reworded 2026-12-06 with the ten choices of that document's audit (`docs/audits/2026-12-06-svf-design.md`), which he made that day; numbered D58 when it landed, by the maintainer's rule of 2026-12-06 that each takes the next free number then, `ramped_biquad`'s row and the stages by 3's having reached `main` first as D56 and D57, and for the third section and the order with D78, 2026-12-31.* `svf<S, Ch, Sections>` is the state-variable filter by trapezoidal integration (Simper, "Solving the continuous SVF equations using trapezoidal integration and equivalent currents"; Zavalishin, "The Art of VA Filter Design"), of 1, 2, 3 or 4 sections, a count of its type as `biquad`'s is. Its design, `svf_design<S, Sections>`, holds each section's `g`, `k` and three output mixes in the kernel's type, the two numbers a frame derives from them (`a1`, the reciprocal of 1 + g (g + k), and `a2 = g a1`) beside them so that a stage not ramping divides nothing, and its latency and its tails (D37), made from an `svf_spec<S>` (one of ten responses under Simper's names, `bell` and `peak` among them, a frequency in cycles per sample, a Q, a resonance, a morph position, a gain in dB and a ramp in frames) or by a checked `from_table()`. The row is stable for every positive `g` and `k`, but a stage runs `g` with an `a1` and an `a2` that were each rounded, and those can be less damped than the row or not damped at all: so `k` is bounded, from 1/100 to 16 in every format (a Q from 1/16 to 100), and both makers refuse a design whose words' damping, `2 (1 - a1 - g a2)`, computed exactly, is not the row's `2 k a2` within an eighth. One section takes its Q as `biquad_spec` has it; two to four are the Butterworth spread, their last section sharpened by the resonance, 0 to 1, and a bell or a shelf past one section is refused by `make()` as `unsupported`; an `order` in the spec makes a low-pass or a high-pass the Butterworth of any order up to twice the sections, the sections it does not need passing their input (D78). **The designer works in the stage's type, not in `double`**: the spec is a template whose members are `double` for a `double` stage and `float` for every other, a fixed-point design being made in `float` and rounded to its words. A sweep is a series of `make()` calls, and this form's coefficients do not cancel as the direct form's do, so a `float` design is made with the maths library in single precision and links no software double, and its numbers come from the words the stage holds without a search (its nominal latency the group delay of those words at the reference its response names, its deviation that delay's largest departure over points each section's corner places, both read by the scan every recursive designer shares, in the design's own type, its tails a recurrence of at most 64 passes over the sections' decays, each taken from the stored `g`, `a1` and `a2` and never through a pole radius, its exact tail counted to the level at which the host's flush-to-zero can hold the states, a bound the design states, and its residue that level through the mixes), not in `double`, as `biquad_design` reads its rows (what each costs on the Cortex-M33 is on its card): the battery holds the tails and the residue against the stage's own kernel, run in its type from its largest states with flush-to-zero on and off, never shorter and by a pinned margin longer, and holds a `float` design against the `double` one across the frequencies. An image that links the `float` designer is held to no software double by the link-stage gate (D36). A design set between calls is ramped to: `g`, `k` and the mixes move linearly from their values now to the new design's over the design's ramp, what a frame needs besides (the reciprocal of 1 + g (g + k)) being derived from them, so each frame of a ramp is a filter inside the design's bounds; the ramp's last frame applies the new design exactly, and a ramp of 0 jumps. With no input no sequence of designs adds to the states (the sum of their squares cannot grow); with an input no bound is claimed, and what is measured is on the card. So smoothing a redesign is this stage's, as ramping a level is `gain`'s (section 9.2), and `biquad` keeps its step. The audio path calls no maths library. The ramp is a smoother and not a sweep: a sweep is a series of designs its caller posts, each exact, and the ramp's law between two of them (linear in `g`, which is linear in frequency well below the rate and ahead of it toward half; a bell part way between two bells is a bell, though not the one at a gain between them, and a shelf part way is not a shelf) is stated on the card. The morph position is a linear blend of two neighbouring published mixes, which the card says. The stage is written from the literature and is not TapTools' output; the trial's `svf` and its comparison go when it lands, their findings kept. Its formats are `float`, `double` (the golden model), q15, q31 and Q4.27, all of them this work's. Fixed point is new design (D47) and ramps the same quantities, in one integer kernel for the three formats: 64-bit states, wider than the sample, since this form multiplies its own states and an integrator's step below a state's last bit would stall it; `g`, `k` and the mixes in Q5.26, with the frequencies and the gains they bound; the reciprocal followed through a ramp without a divide a frame where the design moves slowly enough for it; the two states saturating, since a state that wraps can ring for good and one that saturates cannot; and headroom, a design being accepted where the sum of the magnitudes of its impulse response to each state is inside the limit, which a fixed-point `make()` counts over the frames of the design's practical tail, so that such a `make()` costs those frames and a design wanted cheaply is a table; with what a moving design can still exceed, each on the card with its floors. A cutoff at signal rate waits on a control input (D61). |
| D59 | **Level control.** *Proposed 2026-12-05 on the maintainer's question whether the library should have an automatic gain control. He accepted its shape the same day: the weighting as a stage type, the level a mean square, the reading of section 2 below, and the name. Its first design was audited that day (`docs/audits/2026-12-05-agc-design.md`), and on 2026-12-06 he accepted what the audit proposed: the method changed before anything is built and audited again; a programme leveled toward a loudness, what each kind of material comes out at stated; the citations as the design's section 14 has them; and in fixed point a detector's copy in Q4.27. The second audit (`docs/audits/2026-12-06-agc-design-second.md`) found that the second design had gone a step past the gate he accepted and was the worse for it, and the design returned to that gate. The same day he decided the eight things the design's section 13 then put to him, each as proposed: the gain's step carries its rounding (Kahan's compensated sum, kept between the gain and the gain asked for), so no release is refused in `float`; a stage with a `design_type` is constructible from one together with the stage it holds where it holds one (CAT-STAGE-014, section 3.3); the gain rests at unity; the gate, which no published source describes, stands as the stage's own and is named so on its card (D12 is met by what each source is and is not cited for, and by the limits stated and pinned); `float` refuses no time for being long; the 512 bytes of D54 follow the weighting's, as `named`'s follow its stage's; the example's times; and the names, with a microphone's high-pass in the audio ahead of the stage and not a weighting. The integer method for fixed point was audited on 2026-12-07 (`docs/audits/2026-12-07-agc-fixed-point.md`) and the design's section 9 revised by it, and the same day he decided the five things its section 13 then put to him, each as proposed: a time whose step rounds to 0 in Q0.32 is refused, as `float` refuses a step that is 0 and the dynamics family a coefficient that rounds to 1; a gate whose units round to 0 is refused, each refusal being of the rounded word; the example's strip in q31 runs in Q4.27 between two conversions, its high-pass included, so nothing clips ahead of its limiter; the fixed-point numbers are named `_coefficient` for what they hold; and a fixed-point weighting runs in place over the detector's copy, one that cannot being refused at compile time. The third pull request built fixed point by that method and removed the design and its models, which stand at commit `e35c621` (`docs/designs/agc.md`, `docs/sketches/agc/`), where the audits find them; what is decided is here, and the rest is on the card, in the requirements and on the guide's page. Nothing is open.* `agc<S, Ch, Weighting>` is a stage, 1:1 and in place, with no latency and no tail, that moves one gain for all its channels so that the level it measures is brought toward a target. The level is the mean square of a copy of the input that `Weighting` has filtered, or of its key (D65), the gain moves only while that mean and a faster one are both at or above a gate, and the audio itself never passes through `Weighting`. `Weighting` is any frame-synchronous 1:1 stage over the detector's port, which is `port<S, Ch>` in `float` and `double` and `port<q4_27, Ch>` in fixed point: none by default, the two K-weighting sections for a programme. What is a number (the target, the two limits of the gain, the four times, the gate, each channel's weight and the level's reference) is the design's; what is a filter is the type's. It is a leveler: it does not detect speech, it does not normalize a programme to a loudness, it does not look ahead, and its times count only the frames on which its gain moves. It has one audio input and may take a key (D65). By D66 the dynamics left the library on 2026-12-18 (CB's removal): what this row decided of them, and built here, is catedyn's, and its words are the record of what happened. |
| D61 | **Controls and events.** *Accepted 2026-12-09, on the trial's findings T1 and T2 (`docs/trial.md`) and on section 13's control input. Its design, in the detail the work is written from, is `docs/design/control.md`, over the sketch `docs/sketches/control/`; what the maintainer settled is its section 1, S1 to S82, on 2026-12-08 and 2026-12-09. It was audited twice on 2026-12-09 (`docs/audits/2026-12-09-control-design.md`, 64 findings, 16 major, and `docs/audits/2026-12-09-control-design-second.md`, 51 findings, 7 major) and revised by the choices he made of each record, seventeen and eleven, and by every finding (the response file beside each); three of his choices are his own over the recommendation (S50, S74 and S76). Numbered when it lands, by his rule of 2026-12-06. It changes contracts, and each row it amends below, and each section that states one, keeps its words until the pull request that changes the header it describes. Its first pull request, the contract, is written: D6, D10, D17, D27 and D50 and sections 3.1, 3.2, 3.4, 4 and 5 are reworded by it.* A *control* is a signal a stage reads beside its audio: one channel, one value a frame, which drives every channel of its stage; a real number in a stated unit that means the same in every format; and absolute, the parameter itself and not a modulation about the design's value. The units are types (`catenae/unit.h`): a frequency, a fraction of Nyquist on [-1, 1), q31 in every fixed-point stage whatever its audio's format, its word a 32-bit phase increment; octaves about Nyquist, Q7.24, for which `q7_24` becomes a public format beside `q4_27`; a level, a linear factor, Q4.27; and a phase in half-cycles, q31. One stage, `octaves_to_frequency`, turns octaves into a frequency, so every stage that takes a frequency takes one unit, and `offset`, with `gain` and `convert` in `q7_24`, are what a chain that makes a control needs beside it. A control is a port of its own, the fourth signal kind: `control_port<Format, Unit>`, so that a chain's type proves a frequency goes only where one is taken. A plain port of one channel joins a control port of its sample type, and a control port a plain one. A stage that takes controls lists them as `controls` and has two forms of its work: `run`, which takes each control after the output, and `run_held`, which takes none and holds every control where it rests or at its last value, as a flush does; it has no `run` of four arguments, so a holder that knows nothing of controls does not compile around it. A stage with no `controls` member takes none. A holder publishes the controls inside it, and the chain's call names each by the stage it drives and by its unit, `process(state, workspace, in, out, control<cutoff, unit::frequency>(c))`, in any order; one that is missing, extra or given twice does not compile, and a stage with a control has one type or name in its whole chain (by D70 an `emit` or an `overlay` with no name is found by its generator's type too, and one type or name finds one such stage). A control's length is in no type, so the entry checks it at the boundary. A control may enter only where every stage ahead of its stage is frame-synchronous and of ratio 1, a rule that is sufficient and not exact, refused when the chain's type is formed elsewhere. `named` carries a control, `emit` and `inject` a generator's, and `steady` one to a stage ahead of its block stage; `parallel`, `planar_section`, `oversample`, `agc`'s weighting, `feeding` and `fed_by` refuse a stage with one. A stage computes what its control determines once a frame for all its channels, clamps a control to its design's range, and takes one that is not a number as the range's lowest. An *event* is what a design, being a value, cannot say happened. It is applied between calls, on the thread that runs the chain, and a call carries none: a host that wants one at frame k splits the call at k, which is exact for a stage with only frame-synchronous stages of ratio 1 ahead of it, since every stage gives the same bits however its input is cut into calls, and a Limit behind any other. The first stage to take a control is `svf<S, Ch, Sections, svf_control::frequency>`, `svf_control::none` the default, so today's stage keeps its type, its bits and its cost. Its design is a type of its own, `svf_controlled_design<S, Sections>`, which holds an `svf_design` and the range the control may reach, made from an `svf_spec` and an `svf_control_range` in cycles per sample. `g` follows the control by a fit of the tangent whose tables `tools/tablegen` writes from committed rows, `k` and the mixes ramp to a new design as they do today, and the design reports its tails, its residue and its latency's deviation as the largest over stated points of its range, what lies between them a Limit. In fixed point `make()` counts its sums over the range, at its two ends, two points to the octave and the fractions of the rate to 24ths at which the row's `g` stands with a 64th of an octave either side, and accepts a range wider than a point where the largest, raised by 1/16, is within the kernel's limits; acceptance promises that nothing saturates at any steady corner of the range, and under a moving control a state can pass that sum, a Limit under which the kernel saturates and returns. The generators' contract is decided with this one (D55). Later: the key (D65) and the UART's MIDI queue of Universal MIDI Packets (D69). Last in this work, and by a design document of its own too: a chain that holds the chain that makes its control, without which the work is not done. Out: a run-time graph, a control at another rate than its stage's input or of more than one channel, an event inside a call. It amends D6 (two joints that are not one type: a plain port of one channel into a control port, and back; CAT-PORT-003 with it), D10 (a stage with no `controls` member takes none, an exception stated as one), D17 (a fourth kind), D27 (a fixed block's sizes are still its type's, and an entry that takes a control makes one boundary check of its length at run time; the audit level gains a check that a control does not overlap the output), D29 (`q7_24` among the formats), D50 (a chain that holds a control has entries that take each control after `out`, and no entry without them), D55 (a generator may declare control ports, with a held form of `generate`) and D58 (the fourth template argument and the controlled design's type). It amends neither the charter nor D19, D43 and D44, which the key's and the queue's decisions reword. With it a header comment's budget becomes 72 lines where it was 60 (section 11.2), in the pull request that needs it. |
| D62 | **An oscillator with FM and sync.** *Accepted 2026-12-10, on the trial's findings T2 and T3 (`docs/trial.md`) and on D61's fourth step, the generators' amendment. Its design, in the detail the work is written from, is `docs/design/oscillator.md`, over the sketch `docs/sketches/oscillator/` (a numpy model, and a skeleton in C++ held to it and counted on the five keys); what the maintainer settled is its section 8: O1 to O17 on the draft, the eleven choices of its audit (`docs/audits/2026-12-10-oscillator-design.md`, 49 findings, 5 major), each as recommended, and O18 to O27 on the revision (`docs/audits/2026-12-10-oscillator-design-response.md`), all on 2026-12-10. Numbered when it lands, by his rule of 2026-12-06. Its first pull request changes contract headers, and each row it amends keeps its words until the pull request that changes the header it describes.* An *oscillator* is a generator, `oscillator<S, Ch, Control, Kernel>`, made from `oscillator_design<S>`: a shape (a saw, a pulse, a triangle or a sine), a frequency and a phase in `double` as `tone_design`'s are, an amplitude, and a pulse's width. `Control` is a set, `oscillator_control` (none, a frequency, sync, or both), and `Kernel` how an edge is band-limited, `two_point` the default and the only one for now. A design's frequency is taken as `tone` takes one, so a sine is `tone` at every design. An edge is the two-point polynomial residual of the step and of the ramp, placed at its fraction of a frame over a 32-bit phase (Välimäki and Huovilainen; Esqueda, Välimäki and Bilbao), so no sample passes the amplitude in exact arithmetic, and the clamp is for the last rounding, a design set between calls and a synced sine. A frequency control, in D61's unit, moves the increment every frame and its turn is corrected; a controlled oscillator rests where its control's conversion of the design's frequency puts it. Sync is a control in D61's phase unit, from a `phasor<S, Control>` or any source of a phase: the oscillator restarts where the source wraps, at that point of the frame, its step and its slope corrected (Brandt). The pair is the *sync source* and the *synced oscillator*. The card names the oscillator at twice the rate into `down2` as the way to fewer aliases, its largest sample and where it stands above the four-point kernel each a Limit. Its pull requests are the design's section 9: the generators' amendment, `emit` and `inject` running `run` from a base chosen by the generator's list of controls, with five refusals; `oscillator` and `phasor` in `float` and `double`, with which the trial's `vco` is removed; and the pages, after `svf`'s cutoff. Then, each by a design document and a decision of its own and in this order: fixed point, every generator in q15 and q31 (`oscillator`, `phasor`, `tone`, `noise`, `pink_noise` and `impulse_train`); phase modulation, a phase offset as a control, how it stands beside sync its design's to choose; a pulse's width at signal rate, with a unit of its own; and a second kernel, the four-point polynomial weighed beside a table. The trial's T8 is closed, `convert` staying among `float` and the fixed formats and `double` the golden model outside chains; T14 is decided, `detail/with.h` and `detail/made.h` becoming public in a change of their own before the `vco` is removed. It amends D55 (with D61, the generators' amendment in that shape), D61 (a stage that declares an empty list of controls and no `run` is refused, the audit's note 29) and section 13 (no fixed-point generator is deferred). |
| D64 | **Names: overlay, from_spec, channel strip, and no block.** *Accepted 2026-12-11, the maintainer's choices of that day on a review of four names; numbered after D63, which is CA's on its own branch. It renames and changes no behaviour, and the rows and documents written before it (this section's, `docs/audits/`, `docs/sketches/`, `docs/design/`, `docs/fit.md`, the notebooks' prose) keep their words, read through the list below.* `inject<Ch, Generator>` is `overlay<Ch, Generator>` (`catenae/overlay.h`, CAT-OVERLAY-*). A stage's and a designer's static factory is `from_spec()` where it was `make()`, and every one takes a spec: `butterworth_design::from_spec(butterworth_spec{cutoff})`, `k_weighting_design` and `loudness_meter` from a `loudness_spec{sample_rate_hz}`, `fft_plan<S>::from_spec(fft_spec{n}, workspace)`, and the asynchronous converter and its servo from an `async_servo_spec` that holds the rate, `rate_hz`, 48 kHz by default. The FFT FIR's design and stage, made from a design of taps, are `from_taps(taps, table, workspace)`, and the constant tables' private builders `build()`. The guide's example `strip` is `channel_strip` (`examples/channel_strip.h`). And *block*, which another library the maintainer uses beside this one means otherwise, is retired in each of its senses: what one call passes is a *buffer*; a stage that takes its input a group of frames at a time is a *segmented stage* (`examples/segmented_region.h`), and the FFT FIR's `Block` its `Hop` (`fft_fir_hop_for`, `max_fft_fir_hop`); a buffer whose count of frames is in its type is a *fixed extent*; and the most frames a chain hands its stages at a time is its *chunk* (`Chunk`, `with_chunk<N>(chain)`, `chunked_chain`, `chain::chunk`, `default_chunk`); how a caller cuts its input into calls is a *split*, so a stage gives the same bits under any split, and the harness's check is `splitting_is_bit_exact`. Block floating point and BS.1770's gating blocks keep the word, which is theirs. Unchanged by choice: the C ABI's names, which are fixed when the library is, the bench's record keys and probe names, which name recorded rows, and the detail kernels' own template parameters. |
| D65 | **A key.** *Accepted 2026-12-11, on section 13's key and section 3.5's gain keyed by a second signal, which D61 left to a design and a decision of their own. Its design, in the detail the work is written from, is `docs/design/key.md`, over the sketch `docs/sketches/key/` (a patch over the library, the keyed dynamics over its kernel, and their counts on four cores); what the maintainer settled is its section 1: K1 to K30 on the draft and K31 to K37 on its audit (`docs/audits/2026-12-11-key-design.md`, 60 findings, 6 major), each of the audit's seven as recommended, the design revised by them and by every finding (`docs/audits/2026-12-11-key-design-response.md`), all on 2026-12-11. Numbered when it lands, by his rule of 2026-12-06, after D63, which is CA's on its own branch, and D64. Its second pull request changes contract headers, and each row it amends keeps its words until the pull request that changes the header it describes; all four are written, the second rewording D10, D27, D50 and sections 3.2, 3.4 and 4, the third D59 and section 3.5, and the fourth the charter, D43, D61 and sections 4, 7.5 and 13.* A *key* is a second audio signal a stage reads beside the audio it processes and does not output: a voice ducking music, a kick opening a gate, the leveler moved by another signal's level, and room left for a vocoder's modulator, which a design of its own builds. A stage takes at most one, declared `key_port`, a plain interleaved `port<S, K>` of its own sample type and channel count (a planar one refused), beside `input_port` and `output_port`; the traits publish it as the first entry of the stage's list, `has_key` the key and `has_controls` a control besides it. Its `run` takes the key after `out` and before the controls, and its `run_held`, which a flush calls, reads the key as silence, so a compressor releases toward its rest and a keyed gate closes. The chain's call gives it as `key<Stage>(values)`, by the stage's type or name, anywhere among the controls; one missing, extra, twice, of another type or bare does not compile, each refusal in a key's words, and its length is checked at the boundary by `check::key_length`, code 11, and at the audit level for overlap with `out`. It enters by a control's rule, every stage ahead of its stage frame-synchronous and of ratio 1; a latency ahead is the caller's to match, read from `latency_before<T>()`, and the chain inserts no delay. `named` and `steady` carry it; `parallel`, `planar_section`, `oversample`, an STFT region, `agc`'s weighting, a detector's filter, `feeding` and `fed_by` refuse it, and a generator takes none. `compressor<S, Ch, Detect, Chunk>` and `expander<S, Ch, Detect, Chunk>` take what they detect as a type: `detect::input<>`, the default and today's type and bits; `detect::input<F>`, a copy of the input a filter stage `F` has filtered (a de-esser, compression that listens to one band); `detect::key<K>`; and `detect::key<K, F>`. `Chunk`, 64 frames by default, is the length of the filter's copy, Q4.27 in fixed point; a filter may have a latency, by which the detection is late, a Limit on the card; and `holds_view`, `is_chain` and D54's 512 bytes follow the filter, as `agc`'s follow its weighting. A key of K channels is reduced as the stage reduces its input: the compressor and the expander by the largest magnitude, the leveler by each channel's weighted mean square, summed, so a mono key of a stereo programme reads 3.01 dB low, which its card states. `agc`'s third argument takes the same forms, `agc<S, Ch, W>` staying the type it is and `agc<S, Ch, detect::input<W>>` a second type with its bits, and a keyed leveler's design is `agc_design<S, K>`. The keyed stages come in every format each stage has; `limiter` takes no key; the expander's loops write its rest in their source. The C ABI gains an eighth kind of row, a chain whose stage takes a key, its count after `written`, status `CATENAE_C_KEY_LENGTH` (11); the key's contract is a section of `docs/contracts/control.md`; the example is a voice-over ducking music and a de-esser, and the guide's page *A key*, after *A filter an LFO sweeps*. Its pull requests are the design's section 11, in CC's row after the oscillator's parts, each with its ratchet rows and probe figures: the detector, `detect::input<F>`, which changes no contract; the key's port and the chain's entries, over fixtures; the keyed `compressor`, `expander` and `agc` in every format; and the generic harness's checks of a key, the probe set `key`, the example, the C ABI's section, the notebook and the guide's page. It amends the charter (dynamics, with a key where a stage takes one; two signals meet also as a stage's key), D10 (a stage with no `key_port` takes no key, an exception stated as one), D27 (an entry that takes a key checks its length once at run time, and the audit level its overlap), D43 (a stage with a key is not one with two audio inputs), D50 (a chain that holds a key has entries that take it after `out`), D59 (the level may be its key's), D61 (the key is this decision) and sections 3.2, 3.4, 3.5, 4, 7.5 and 13, in the words of the design's section 8. By D66 the dynamics left the library on 2026-12-18 (CB's removal): what this row decided of them, and built here, is catedyn's, and its words are the record of what happened. |
| D67 | **Storage the caller supplies.** *Accepted 2026-12-16, on the trial's T5 (`docs/trial.md`) and section 13's delay whose length is set at run time (D43). Its design, in the detail the work is written from, is `docs/design/caller_storage.md`, over the sketch `docs/sketches/caller_storage/` (the delay over the library, a patch of the contract through which the chain holds it, and their counts on five keys); what the maintainer settled is its section 1: M1 to M16 on the draft and M17 to M25 on its audit (`docs/audits/2026-12-16-caller-storage-design.md`, 63 findings, 10 major), each of the audit's nine as recommended, the design revised by them and by every finding (`docs/audits/2026-12-16-caller-storage-design-response.md`), all on 2026-12-16. Numbered when it lands, by the maintainer's rule of 2026-12-06, after D63, which is CA's on its own branch, D64, D65 and D66, which is CB's. Its first pull request changes contract headers, and each row it amends keeps its words until the pull request that changes the header it describes.* A *backing* is storage the caller supplies for one state of one stage, which that state views: a line whose length is known only at run time, in a static array, an arena or any memory the caller owns. A stage that takes one declares `backing_value`, `backing_size()` from its design, and `reset(state&, span<backing_value>)`, and neither `reset(state&)` nor `rests_at_zero`; the traits publish `backings`, `has_backing` and `owns_backing`. The chain's reset takes each as `backing<Stage>(values)`, by the stage's type or name, or by the name of a holder in which it is the one stage with a backing (`docs/design/steady.md`, decided 2026-12-25), in any order, and a chain with one has no reset without it; one missing, extra, twice, of another value type, bare, const, a temporary or no container does not compile, each refusal in a backing's words. Its length is checked at the reset at the boundary by `check::backing_length`, code 12; at the audit level the chain records each backing's size at the reset and checks it on every call by `check::backing_changed`, code 73, and checks the backings' overlap with each other, the state and a call's buffers. A state's longest is fixed while it is bound; a different one is a reset with a backing of its size. `named`, `steady` and `parallel` carry a backing and publish `backing_sizes()`; `planar_section`, `oversample`, `agc`'s weighting, a detector's filter, `feeding`, `fed_by` and a generator refuse one. A copy of a state that views a backing is not a second instance, and a backing lives and is used by nothing else while its state runs, assumptions of use. The first stage over it is `delay_line<S, Ch, Read>`, beside `delay<S, Ch, Frames>`: its time a design's whole frames and fraction, its longest a number of the design; its read between frames a template argument, truncated, linear or Hermite (Keys' cubic convolution at a = -1/2), Hermite the default, each a fixed filter whose weights the designer computes once; a change of time a linear crossfade of two reads (Välimäki 1995, 3.5.4), written `a + g(b - a)` and exact on its last frame, a design set during it fading a third read in at once against the held blend, and one set during that taken on the frame its fade ends; its latency the time with the read's deviation to half of Nyquist, its tail and practical tail its longest and the read's reach; no feedback, an echo that repeats being the next design's. `float` and `double` first, fixed point a later part. The C ABI gains a ninth kind of row, a chain that holds a backing, its `init` taking each backing's pointer and count, status `CATENAE_C_BACKING_LENGTH` (12), and its sizes an exported function. Its pull requests are the design's section 10, in CL's row: the contract; `delay_line` in `float` and `double`; the pages; and fixed point. It amends D10 (a stage with no `backing_value` takes no backing, a third exception stated as one), D27, D34, D37 (a size that a backing the caller supplies holds is not a type), D42, D43, D45, D49 and D50, sections 3.2, 3.4, 4, 7.5, 9.7 and 13, the glossary and three contract pages, in the words of the design's section 7. The delay's time at signal rate is the echo's design's. |
| D68 | **A feedback delay.** *Accepted 2026-12-16, on D67's M9 and M20: the delay with feedback that M9 named the next design, and the delay's time at signal rate that M20 left to it. Its design, in the detail the work is written from, is `docs/design/feedback_delay.md`, over the sketch `docs/sketches/echo/` (the stage over the library's public headers and the caller-storage sketch's reads, and its counts on five keys); what the maintainer settled is its section 1: E1 to E16 on the outline, E17 to E23 on its audit (`docs/audits/2026-12-16-echo-design.md`, 43 findings, 9 major), six of the audit's seven as recommended and E21 the maintainer's own, the design revised by them and by every finding (`docs/audits/2026-12-16-echo-design-response.md`), and E24, the stage's name, the maintainer's own over E12, all on 2026-12-16. Numbered when it lands, by the maintainer's rule of 2026-12-06, after D67. Its first pull request changes `unit.h` and `sample_format.h`, and each row it amends keeps its words until the pull request that changes the header it describes.* `feedback_delay<S, Ch, Read, Loop, Chunk, Control>`, beside `delay` and `delay_line`, is a delay whose line is a backing and whose repeats return through a stage the caller names, `Loop`, held by value, frame-synchronous, of ratio 1 and the stage's own ports, run a chunk of `Chunk` frames at a time (32 by default) over the chunk's reads in its workspace, its state and workspace in the stage's; it refuses a loop stage that takes a control, a key or a backing, and a generator. The default loop stage is `dc_blocker<S, Ch>`, a stage of the library, the DC blocker of TapTools' delay at R = 0.999 at every rate, its corner and a repeat's loss stated. The line is read before it is written, so the least time is `Chunk`, `Chunk + 1` for Hermite. The read is `delay_line`'s, truncated, linear or Hermite. A new time is reached by a critically damped glide of two one-poles in cascade, carried as a position in a signed Q32.32 word and a speed, its step rounded away from zero, its words rounded so its poles stay real, `glide_frames` the frames to 1 % (reached on the frame after), 0 a jump; the pitch bends as the read point moves, a lengthening glide of at least K(G) times its jump never reads backward, and content above 0.5/s cycles a sample folds at a playing speed s, a Limit stated as a band. The feedback is on (-1, 1) and the mix one value from dry to wet at equal power, c(x) = (1 - u)(1 + u r(u)), u = x^2, its rows from a generator in mpmath, both ramped linearly over `ramp_frames`. Its output is the read before the loop stage. Its latency is nominal 0 and not exact; `tail_frames()` a bound for any loop stage of gain at most 1, the loop's tail counted in each period and the repeats from the line's largest level, and a practical tail without the loop's, both saturating; its residue 1e-6; subnormals stated under flush-to-zero and without it; a non-finite input leaves the output non-finite until a reset, at any mix and feedback. `Control = feedback_delay_control::frames` takes a control of a fifth unit, `unit::frames`, a time in frames, each frame's value the read point with no glide, held to the range in the format and again in integers, a NaN its least, `run_held` reading at the last value; in fixed point the unit's format is Q23.8 in an `int32_t`, the named format `q23_8`. `float` and `double` first, fixed point a later part. The trial's delay's arithmetic is carried into the battery as a model in `double`, the stage compared with it at any time to a feedback of 0.99, 1e-5 in `float` and 1e-11 in `double` of the output's peak, and `trial/` goes whole, T1 to T14 to `docs/trial.md`. The C ABI gains a kind of row that takes both a backing and a control. Its pull requests are the design's section 11, in CD's row: the stage in `float` and `double`; the pages; and fixed point. It amends D61's units and CAT-UNIT-001, D65's and D67's refusal lists (a new holder), D45, section 13, the glossary and the control contract page, in the words of the design's section 2.3. |
| D69 | **The MIDI queue.** *Accepted 2026-12-16, on section 13's MIDI queue, which D61 left to a design and a decision of its own. Its design, in the detail the work is written from, is `docs/design/midi.md`, over the sketch `docs/sketches/midi/` (the queue, the frame clock, the parser, the translation and the helper, their checks and a runner that breaks the sketch one way at a time, their counts on four cores, and a UART's receive interrupt under QEMU); what the maintainer settled is its section 1: M1 to M21 on the outline and the draft and M22 to M29 on its audit (`docs/audits/2026-12-16-midi-design.md`, 50 findings, 12 major), each of the audit's eight as recommended, the design revised by them and by every finding (`docs/audits/2026-12-16-midi-design-response.md`), all on 2026-12-16. Numbered when it lands, by his rule of 2026-12-06, after D66 to D68, which reached main first. Its third pull request gives `check` a code, and each row it amends keeps its words until the pull request its design's section 8 names.* A *queue*, `queue<T, Capacity>`, is a third primitive beside the mailbox and the junction, with a contract page of its own, `docs/contracts/queue.md`: it carries any `T` that is trivially copyable, trivially default constructible and holds no view, from one producer to one consumer, keeps every item in order until it is full, never waits on either side, and drops and counts the item that arrives when it is full. It is a configuration and a state, all zero empty, its capacity a power of two to 2^31, and it joins no chain. The MIDI queue, `midi_queue<Capacity>`, carries Universal MIDI Packets (M2-104-UM), a slot four words and a stamp whatever the packet's size; each source has a queue of its own. A *frame clock*, the queue's companion on the same page, stamps a packet with the frame it arrived in: the audio side alone publishes each buffer's first frame and a counter's reading when it began, and any number of producers turn a reading into its frame, exactly over the counter's range, by a ratio of ticks to frames its spec states as integers, lock-free and not wait-free. Two threads meet only through a junction, a mailbox, or a queue and its frame clock. `byte_parser` turns MIDI 1.0's bytes into packets by MIDI 1.0's rules, its group its design's, and `translator` takes the MIDI 1.0 protocol's channel voice messages into the MIDI 2.0 protocol's on arrival, by M2-104-UM's Appendix D.3, an RPN of index 0 to 31 zero-extended as M2-115-U says, a bank current until a new one, and a CC 6 held until a CC 38, another CC 6 or a new number, a Limit on its card. They and the clock are compiled into the library; the queue and the helper are headers. The helper `play` takes a chain's call with its `sources`, the clock and the queues each at its own capacity, takes, checks and returns what `process` does, and splits the call at each packet due in it, a packet's stamp and the clock's latency, calling the caller's handler between the pieces on the audio thread; what a packet does is the handler's, and the library gives no mapping from a message to a control and no stage that reads MIDI. A call longer than the clock's latency is a boundary check, `check::call_above_latency`, code 13 (D67's backing took 12 first); a packet whose frame has passed is applied where the call stands and counted late; a chain whose `input_group` is above 1 does not compile. A packet is applied at its frame exactly behind frame-synchronous stages of ratio 1, and behind a stage of another rate in a chain of input group 1 at that frame times the rate, a Limit on the card. This work receives: sending, MIDI-CI and UMP stream messages, polyphony and a stage that reads MIDI are later or out. The C ABI gains an eleventh kind of row (D67's backing took the ninth first and D68's the tenth), a chain driven by queues and a handler given as a C function. Its four pull requests are the design's section 11, in CC's row after the key's: the queue; the frame clock, the parser and the translation, with the bare-metal UART test; the helper; and the harness and the pages. It amends D19 and D44, section 6's cores and assumptions of use, sections 7.3, 7.5 and 8, the charter, section 11.2's rule 6 and 11.3's table, D61's sentence and section 13, each in the pull request its design's section 8 names. |
| D72 | **Several reads of one line.** *The maintainer's choices of 2026-12-18 and 2026-12-19, on issue 130, *Several reads of one line on a backing*. Its design, in the detail the work is written from, is `docs/design/taps.md`, over the sketch `docs/sketches/taps/` (a patch that makes the line public and moves both stages onto it, a multitap over it, and their counts in the ratchet's build on five keys); what the maintainer settled is its section 1: H1 to H8 on the draft, H9 to H17 on its audit (`docs/audits/2026-12-18-taps-design.md`, 46 findings, 8 major), each of the audit's nine as recommended, the design revised by them and by every finding (`docs/audits/2026-12-18-taps-design-response.md`), and H18, section 9's sixteen items kept as written. Numbered when it lands, after D71, the cancellers'.* The line over a backing is public: `line<S, Ch>` (`catenae/line.h`), a trivially copyable aggregate of the backing's pointer, its length in frames and the frame written next, 12 bytes where a pointer is 32 bits and 16 where it is 64, all zeros viewing nothing, with `values_for`, `bind`, `after`, `before`, `frame`, `push`, `sum`, `read` and `rounded`; beside it `delay_read`, `delay_line_read<S, Read>`, `delay_read_points`, `delay_read_before`, `delay_read_after`, `delay_read_longest`, `line_frames_for`, `line_least_frames`, `line_most_frames` and `delay_weights`, all inside C9's freeze. A read's time is counted from a frame the stage names; the sum is exact, the format's in `float` and `double` and an `int64` in Q1.30 of the value in fixed point, rounded once, half up, and saturated. The line checks its indices at the audit level alone and has no clamp: a stage holds each time to `line_least_frames` and `line_most_frames` where the time enters, an assumption of use. `delay_line` and `feedback_delay` keep their lines as `line`s with no bit moving. The second part is `multitap<S, Ch, Taps, Read>`, its taps in its type and its design by value, refused past 512 bytes, each tap's change of time a glide as `feedback_delay`'s, its output the taps as channels (`Taps x Ch`, tap by tap) with each tap's gain and pan `mix`'s after it, its latency 0, each tap late by its own time; the glide moves to `detail`, shared by the two stages. Fixed point follows a model and the maintainer's reading of it (H17). Its pull requests are the design's section 10, in CH's row: the line; the multitap in `float` and `double`; the pages; and fixed point. It amends the glossary and the stage contract page in the words of the design's section 7. |
| D74 | **A response of any length, and the exchange that replaces it.** *The maintainer's choices of 2026-12-23 to 2026-12-25, on issue 131, *A partitioned convolution with an impulse response loaded at run time*. Its design, in the detail the work is written from, is `docs/design/partitioned_fir.md`, over the sketches `docs/sketches/partitioned_fir/` (the stage and its designer counted on the host, the M4F and the M55; the exchange, with a model that visits every interleaving of its two sides; the two together between threads; and the structure beside four others); what the maintainer settled is its section 1: the draft's questions V1 to V22, its audit's Q1 to Q14 (`docs/audits/2026-12-23-partitioned-fir-design.md`, 66 findings, 3 major), what the draft raised for other contracts, R1 to R9, the design revised by them and by every finding (`docs/audits/2026-12-23-partitioned-fir-design-response.md`), and V23, which the revision raised. They accepted its section 13's 41 items as written and decided the design on 2026-12-25. Numbered when it lands, after D73. Each row and section it amends keeps its words until the pull request that changes what it describes. No code of the stage is written until the maintainer says that a reading by someone qualified is done (the design's section 2.2); on 2026-12-30 the maintainer had the exchange, with the `settled(state)` of `fft_fir` and of `steady`, built ahead of it.* `partitioned_fir<S, In, Out, Hop, Change>` is a segmented stage that convolves each of `In` channels with a response of any length for each of `Out`, a path that is absent costing no term. It is overlap-save in partitions of 3 `Hop` taps, each transformed over 4 `Hop` frames, the 3 fixed (Eneman and Moonen, 2003): one forward transform an input and one inverse transform an output each hop, and between them the partitions' products, summed oldest first. All of a hop's work is in the call that completes it. The input's spectra are a ring on a backing (D67) whose value is a bin. The responses' spectra are a table in the caller's storage that the design views, by `sized_table_view<T>`, a view whose length is a number; so the count of taps is in no type. The designer makes the table in the stage's own type, from a spec that views the taps and states in taps the longest response the ring will be given, `longest_taps`, rounded up to whole partitions. Every design given to a state carries that bound, silence too. One made for another bound is not refused at the boundary level: a longer response is cut to the ring, a Limit, and a chain finds it at the audit level by code 73. A design set between calls is taken up by the hop that completes next, as `fft_fir`'s is, with no wait for a tail: whole, a step, by default, or, where the type says `fade`, by a linear fade over that one hop, the state then viewing the last hop's table. Its latency is 0 and not exact, a response's own delay being its content. It has two tails: the exact is (3 B + 1) `Hop` - 1 frames, B the partitions its ring is bound for, and the practical, a flush's default, (3 P + 1) `Hop` - 1, P the longest path of the design that stands, or `Hop` where a stage that fades has no path. `fft_fir` stays the cheaper stage for a response of at most `Hop` + 1 taps, and both cards say so. `float` and `double` come first, and fixed point is a later part, after a model and the maintainer's reading of it. `exchange<T>` hands a design that holds a view from a control thread to the audio thread, and says when the storage it viewed may be written again: once a design posted after it has been taken and every state that runs through the stage has settled on that one. It is an object made of two of the mailbox's triple buffers, factored out of `mailbox.h` with no instruction of the mailbox moving; its generations are 64 bits and none wraps; and no call waits. The audio thread's part is one call before the run, `take_into(stage, states...)`, which names every state that runs through the stage. It asks each by `settled(state)`, the exchange's requirement and not the stage contract's, which `fft_fir` gains, always true, and which `steady` passes on where the stage it holds has it, both with the exchange. `exchange_slots<N>` is the control thread's record of which of its N tables may be written; two are enough, and a design that views one is posted through it alone. The exchange is a fourth place where two threads meet. The C ABI gains a thirteenth kind of row, `L`, a design made from arrays of taps. It amends D19 (the fourth place), D27 and CAT-CHECK-002 (a slot's number is checked at the boundary level), D34 (a state may view the table of a design it is fading from), D37 (a table the caller supplies may have its size a number of the design; a refused table is a status; and a design may be made over no table), D37 and D39 (a latency that leaves a response's own delay out), D44 (what an exchange carries views its table, and the sentence on when a change takes effect goes), D45, the charter, sections 3.3, 3.4, 6, 7.3, 7.5, 8 and 11, the glossary and the mailbox's contract page, in the words of the design's section 11. The change to `steady` and to a holder's name that it stands on is `docs/design/steady.md`, decided the same day, with no row of its own: it amends D67's row and D70's. |
| D75 | **YIN, a pitch detector: its design, which a library takes.** *The maintainer's choices of 2026-12-26 and 2026-12-27, on issue 132, after D73 made the detector catenae's; accepted 2026-12-27. On 2026-12-30 the maintainer moved the detector to `tap/catinuum`, the library for pitch and time (D73 as it now reads): this row is the record of the design, which that library takes as written, and of it only the analyzer contract's mend was catenae's, which is done, pull request 176. Where the row and the design say the card, the example, the guide, the C ABI, the ratchet and the glossary, they are that library's own. Its design, in the detail the work is written from, is `docs/design/yin.md`, over the sketch `docs/sketches/yin/` (the detector whole over the public headers, a model of the paper, and their measurements and counts); what the maintainer settled is its section 1, Y1 to Y12, and Y13 and Y14 of 2026-12-30, the move and the detector cleared. It was read twice on 2026-12-26, by three reviewers and then by two (`docs/audits/2026-12-26-yin-design.md`). *The three are catinuum's files, at those paths in `tap/catinuum`: its first pull request carried them from catenae's `528ee164`, and on 2026-12-31 the maintainer had catenae's copies removed; that commit of `main` holds them as they stood here.* No code of it was to be written, here or there, until the maintainer said that a reading by someone qualified was done (the design's section 2.2); on 2026-12-30 he said that the detector is cleared, and its code may be written.* `yin<S, Ch, Longest, Hop, Window>` is an analyzer: every `Hop` frames, over the last `Window`, each channel's period, in fractional frames of its input and 0 for no pitch, and its aperiodicity, the depth of the best dip. It is steps 1 to 5 of de Cheveigné and Kawahara (2002), the period read from the paper's own difference function by a sinc over 16 lags (Boersma, 1993, equation 22) where the paper fits a parabola, and a dip's depth by the paper's own parabola on its normalised one; step 6 is left out, and the card says so. A dip whose sums hold no more than rounding is no pitch, so a constant and digital silence have none. It knows nothing of the rate. The caller's chain brings any rate near 12 kHz ahead of it, `sanitize`, a recursive cascade by 2, 3, 4, 8 or 16 and a second-order low-pass at 0.2 cycles per sample, the host picking the chain's type when it learns its rate; the card, the example, the guide and the C ABI show that chain and say what happens without each part, and a ready-made one may come later. So an analyzer has no backing. `yin_spec` asks for the lowest and highest pitch, 0 being the type's own range, and the threshold, and `yin_design` holds the lags searched; a design set between calls is whole at the next result. An `rms_meter` beside it gives the level. The evidence is synthetic signals and a synthetic room, and no recorded database. `float` and `double` come first, and fixed point is a later part, after a model and the maintainer's reading of it. The analyzer contract's mend, D73's choice of 2026-12-26, came ahead of it. It amended D73 (the design is written) and section 13; the design's amendments of the glossary and of CAT-STAGE-027, whose zeros would gain "a bound of a search", are not made here. |
| D76 | **Bands.** *The maintainer's choices of 2026-12-23 to 2026-12-28; accepted 2026-12-28. Its design, in the detail the work is written from, is `docs/design/multiband.md`, over the sketch `docs/sketches/multiband/` (the four stages over the public headers, a model of their mathematics, and their counts on five keys); what the maintainer settled is its section 1, MB1 to MB87, the last eight of them the answers of 2026-12-30 on the crossover's fixed point and of 2026-12-31 on the bank's and the meter's and on order 10, with two answers to catedyn's design that bind this library too, MC40 and MC44. It was audited on 2026-12-25 (`docs/audits/2026-12-25-multiband-design.md`, 48 findings, 2 major), the design revised by the maintainer's answers and by every finding (`docs/audits/2026-12-25-multiband-design-response.md`). Numbered when it lands, after D75. Each row it amends keeps its words until the pull request that changes what it describes.* It amends D66 and the breakout plan's E12, by which no band split was asked of catenae: the crossover, the holder of bands, the band-pass filter bank and the analyzer's meter are catenae's, and the multiband compressor is catedyn's, a chain it ships on catenae's holder. A list of band centres is a value in hertz, its unit in its type, made by a count and two of the standard's nominal labels, which gives the exact base-10 centres, or by any count and any two numbers, log-evenly; it says "N bands from A to B" to the crossover, the bank and the meter alike, and a crossover divides at the geometric means of neighbouring centres. `crossover<S, Ch, Bands, Order, Redesign>` splits its input into 2 to 16 bands side by side, band b's channel c its output channel `b * Ch + c`, on `svf`'s sections, by a tree whose branches are compensated, so the bands sum to the input through an all-pass; its order is from 1 to 16, an odd one a Butterworth pair and an even one Linkwitz-Riley, 4 and 8 first. It has two forms, chosen in its type by `redesign`: `ramps`, its default, whose `g` moves linearly over a length that is always written, and `steps`, the static form, which holds nothing of a ramp; with contraction off the moving form at rest is the static form bit for bit. `band_sum` adds the bands, and leaving it off leaves them side by side. `each_band<Stages...>` runs a stage of any kind in each band, the bands aligned by their types (`each_band_by_caller`: as they arrive), carries a band's backing, and refuses a control or a key in one; `multiband<Crossover, Stages...>` is an alias for the crossover, the holder and the sum in a chain. `filter_bank<S, Ch, Bands, Sections, Redesign>` puts a Butterworth band-pass of one to four sections at each centre, each peak at 0 dB, in the same two forms, `steps` its default, its design held by value to 512 bytes and by view beyond; `band_meter` is an analyzer over it, a mean square a band under an exponential time weighting, F or S. No class of a standard is claimed. A count of bands set at run time is refused. What holds stages is held to the 512 bytes by its members, by the public trait `is_size_exempt<T>` (D54). `float` and `double` come first; Q4.27 is a later part, for the crossover and the sum after a model and the maintainer's reading of it (`docs/sketches/crossover_fixed/reading.md`, answered on 2026-12-30), where q15 and q31 are not built and the message says to convert to Q4.27; the bank and the meter are in `float` and `double` alone, his choice of 2026-12-31 after a model of theirs (`docs/sketches/bank_fixed/reading.md`), and their message says to convert to one of the two. Its pull requests are the design's section 15, in CQ's row, in two runs. It amends D54, D66, the breakout plan's E12 and E34, the charter's list of what is out, sections 3.3, 4, 6.3 and 7.1, C9's row, section 13, the glossary and the stage, chain, control, mailbox and analyzer contract pages, in the words of the design's section 13. |
| D77 | **Companion libraries, and equalizers in one.** *The maintainer's choices of 2026-12-31.* A library that anyone builds on catenae's public contracts, using nothing private to it, is *a library built on catenae*; one that catenae's own maintainer keeps beside it, one subject to each, is a *companion library*, always both words. They are catedyn (D66), cat-af (D71), catinuum (D73) and cateq, and the guide's About page lists them. CatTools, TapTools' objects, is a library built on catenae and not a companion. Equalizers are cateq's (`tap/Cateq`, its name in prose lowercase), so the graphic equaliser that D76's design left for later is designed there, and what its patent asks goes with it. No code moves: the filters, the lists of band centres and the FIR stages serve every subject and stay (`docs/design/breakout.md`, section 2, rule 1). That section's rule 7 is worded *catenae needs no library built on it* where it read *catenae names no outside library*, since the guide names four, and its other rules take the term; what they ask is the same. The rows above keep the words they were made in, as do the records; new text uses these. |
| D78 | **The reading of a design, a caller's rows, and cuts of any order.** *The maintainer's choices of 2026-12-31, on three of the five pieces of work by which a library built on catenae writes equalizers on its public surface (CE's row; issue 170 for the cuts); decided 2026-12-31. Its design, in the detail the work is written from, is `docs/design/filter_surface.md`, over the sketch `docs/sketches/filter-surface/` (the reader and the mend of the designers' latency over it, a designer over a caller's rows, and the cuts in both families, each a patch over the library, measured on the host and counted on the M4F); what the maintainer settled is its section 1, FD1 to FD6, and its section 6, his answers to its 32 questions, Q1 to Q32: thirty as recommended, Q22 moot by Q29, and Q28 his own choice over the recommendation. It was audited the same day (`docs/audits/2026-12-31-filter-surface-design.md`, 37 findings, 4 major) and revised by every finding (`docs/audits/2026-12-31-filter-surface-design-response.md`). Numbered when it lands, after D77. Each row and section it amends keeps its words until the pull request that changes the header each describes. All six of its pull requests are written.* A *reading* is the response of the words a design holds, taken as exact numbers: it is not the spec's curve, and not the stage's output, which rounds every product. `response_at(design, f)` and `group_delay_at(design, f)` are free functions of `catenae/response.h`, constant expressions in `float` or `double`, the frequency's type, returning a `catenae::complex<R>` and a delay in frames; decibels are the caller's; the sums are compensated; a finite frequency outside 0 to 1/2 is folded, and one that is not finite returns a response that is not a number. They read a `biquad_design`, so a Butterworth's and the K-weighting's, an `svf_design`, a `ramped_biquad_design` at its goal, a `gain_design`, a `fir_design`, its delay from its taps, the centre's at every frequency where they mirror bit for bit, and a controlled svf through `at_control(c)`; an `fft_fir_design` is read at any frequency, the response alone, in a header of its own, since what reads it holds a transform; and a design not listed does not compile. First comes a mend: the biquad's and the svf's designers take their latency and its deviation from one private scan over the reader's kernel, so a design states the delay of the words it holds, bit for bit the reading, a biquad's read in `double` and an svf's in its own type, and its deviation by one band rule for every family, where a biquad's was read on 1,025 uniform points; the `float` and `double` biquad's residue becomes the larger of its constant and a bound from the held rows, once that bound is proved or run over far more designs, and CAT-BIQUAD-015 is then withdrawn; a `float` biquad at a very low corner is still made, and CAT-BIQUAD-DESIGN-011 is amended with the measured numbers and a test that measures the stage. A designer takes a caller's own rows by a named factory, `from_rows(rows)`, so every `from_spec()` still takes a spec: `biquad_rows<Sections>`, in `double` alone in this work, and `svf_rows<S, Sections>`, in the designer's type, each made into a design, its latency, tails and residue worked out, or answered with a status, and never by stopping the program, nor by making a design whose tail stops a chain that asks for it, an exact tail of 2^31 frames or more being refused. The latency's band defaults to everywhere, which over fixed-point words has a floor of a millionth of the largest gain, its number measured on biquad and svf rows, and right (CE's row); a nominal asked where the filter passes nothing is the words' delay there; biquad rows are guarded by the lenient pole test, the card stating the worst cases it lets through and that the reader lets an author check; and `double`'s exact tail is the larger of the search and the slowest pole's decay. No entry takes an FIR's taps: they wait for the later designer. Low and high cuts of 6 to 48 dB an octave come in both `biquad` and `svf`, the choice between the two the application's, so no page, card or default steers it: each family's card states what it costs and where it is accurate, and recommends neither. `butterworth<S, Ch, Order>` takes every order from 1 to 16, an odd order's first-order section a plain row, and `svf` 1, 2, 3 or 4 sections; `butterworth_spec` and `svf_spec`, two specs in the same words, each gain an `order`, 0 for the type's own, by which a type makes a Butterworth of any order up to its own, the sections it does not need passing their input, and its output is the same values as that order's own type with contraction off, the sign of a flushed tail's zero excepted and pinned by a test; `q` with an order is not read; and a fixed-point svf's idle sections, a last bit apart at stated rates, are a Limit. The `float` and `double` `ramped_biquad` ramps by the form the design calls *ahead*, each state's update reading the rows of the frame the state is read in, in a pull request of its own ahead of the cuts; the card gives the cross-fade for a tone, and `biquad` stepped across parity is a Limit. Its six pull requests are in CE's row, all of them before C9. It amends D56 (the `float` and `double` ramp, and the requirements that state it), D58 (an `svf` of 1, 2, 3 or 4 sections; a `float` svf's stated delay read in its own type, which leaves the closed form by up to 0.33 %), section 3.3's passage on reading a response (`response_at` and `group_delay_at` where it has `group_delay(f)`), and, by FD3, the guide and the two families' cards written before it, reread with the cuts' page: a measured sentence stays, and one that says which to take goes. D64 stands as worded. `PLAN.md`'s dated records keep their words. |

### Numbers

| # | Decision |
|---|---|
| D24 | `float` is the default profile and `double` the golden model. A stage is one template, `<name><S, ...>`, the sample type its first argument in every case and always written: `gain<float, 2>`, `gain<double, 2>`, `gain<q31, 2>`. No name stands for a format. *(The maintainer's choice, 2026-12-03, after the review of ergonomics. Until then a stage was `basic_<name><S, ...>` with an unsuffixed `float` alias and `_f64`, `_q15`, `_q31` and `_q4_27` beside it, after the standard library's `basic_string`; in use the aliases put the sample type in a name's suffix and five names where one serves.)* |
| D36 | The `float` profile accumulates in `float`, so it never leaves a single-precision FPU. The order of summation is part of the numeric design and is fixed before a floor is recorded. Floors are measured and stated per stage; a `float` FIR carries a floor and a tolerance, not a bit pin across targets. A link-stage gate rejects a software-double routine in a named probe image whose designs are all tables or are made by a designer that works in `float` (`svf`'s, D58). Comparison with SampleRateTap is to an absolute tolerance for `float` and bit for bit where the arithmetic is unchanged (`double`, Q15, Q31). |
| D29 | A fixed-point port names its Q format in its type: `fixed<Storage, F>`, a tag over raw `int16_t` or `int32_t`, never a wrapper class. `convert` moves between formats. A stage accepts only the formats its battery pins. First set: `q15`, `q31`, Q4.27. Wire formats unpack to `q15` (16-bit) or `q31` (24-bit left-justified, 32-bit). |
| D47 | Fixed point arrives with a stage's first version where the carried code has it (FIR kernels, decimators, L/M stages), where the stage exists only because of it (`convert`, `unpack`, `pack`, written new), and where it is a copy or one saturating helper (`delay`, the layout converters, `mix`, dither, the meters, correlation). It arrives at C6 where it is new design (recursive, nonlinear, ramped and spectral stages, and the FFT FIR). Q4.27 arrives at C1 in `convert` and is pinned per stage with that stage's fixed-point profile. From C1 every stage is a template on its sample format and CI instantiates its contract, not its arithmetic, for `q31`. |
| D25 | A spectrum frame is, per channel, N/2 + 1 bins of `complex<S>`, DC to Nyquist, all stored, channels end to end (section 5.2). Frozen at C4 as it stands, on the split-complex measurement (`bench/README.md`). |
| D38 | Q15 spectra are for analysis only. The forward transform is fixed scaling, so a spectrum's format is its type. Q31 resynthesis uses the own engine's block-floating inverse, whose exponent `istft` consumes itself, so none travels; its floor is stated in dBFS per length. A block-floating forward transform, whose exponent would travel with every frame, waits for a design of its own. |
| D60 | **FFT lengths beyond powers of two.** *Proposed 2026-12-07 on the maintainer's wish for STFT segments of 480 and 960 frames, 10 and 20 ms at 48 kHz, which no power of two is, and of 160 and 320, the same at 16 kHz; its design is `docs/design/fft_lengths.md`, over the sketch `docs/sketches/fft_lengths/`. Audited the same day (`docs/audits/2026-12-07-fft-lengths-design.md`) and reworded by the eight choices of that record, which the maintainer made then. Accepted 2026-12-08, its two pull requests on `main`.* The own floating engines (`float`, `double`) take every length N = 2^k f with f one of 1, 3, 5 and 15 and N a multiple of 8, by `make()` to 2^20 and as constants to 16384, beside the powers of two, whose path, tables and pinned bits do not move. A length with a factor 3 or 5 is transformed in place: a radix-f pass, the split-radix kernel on each of its f blocks, a transpose by the cycles whose leaders its table holds, and the real post-pass, its twiddles from the same integer trigonometry with the angle divided by f, so its bits are a function of the length alone on every target; it takes no scratch (CAT-FFT-010). D48's signatures hold and its predicates' answers widen: `fft_accepts<S>` and `fft_accepts_constant<S>` take the new lengths in `float` and `double`, every template a format can refuse asserts them, and `fft_supports` and `fft_has_tables` keep the powers of two. The windows, whose gate is the format's and not the engine's, with constants at the 24 new lengths to 8192, and the STFT follow in `float` and `double`. Fixed point and the back ends keep powers of two and refuse the new lengths through their own predicates, and D25's frame does not change. 44.1 kHz's lengths, multiples of 441, are another engine and not in it. |

### Build and tools

| # | Decision |
|---|---|
| D4 | Not header-only. Templates whose compile-time numbers matter are headers; everything else is compiled once into a static library, `catenae` (section 7). |
| D28 | FFT back ends: catenae's own engines are the default and the only ones in the repository. CMSIS-DSP and vDSP are opt-in, chosen per sample type when the library is built, never vendored. |
| D48 | The floating FFT engine arrives at C4 and the fixed-point one at C6; the interface for all four types is fixed at C4. |
| D26 | CMake first; waf built in CI from C0a; a Zephyr module when a consumer needs it; one amalgamated source for anything else. |
| D45 | The C ABI is a manifest: a list, fixed when the library is built, of named instantiations (a chain or a junction with its sample format, channel count, design types and capacities), each exported as C functions over storage the caller supplies, with its size and alignment as constants for the target. An instantiation's init is `reset` (D49). A design value that is a number enters through an exported `make()` that returns a status. Nothing is chosen at run time behind a handle. |

### Schroeder section and buffered analysis

The maintainer's decisions of 2026-12-22 are scoped to the
[Schroeder design](docs/design/schroeder.md), after its
[audit and response](docs/audits/2026-12-22-schroeder-design-response.md).
They leave the streaming analyzer contract intact.

| # | Decision |
|---|---|
| SA1 | Fix the positive integer delay in the type first. A separate caller-backed delay chosen at reset follows only with an independent use case and evidence. Preserve room for reverberation and diffusion. |
| SA2 | Keep the section's coefficient fixed between resets. Plan a distinct normalized, energy-preserving modulated section at fixed delay. |
| SA3 | Float and double first, with concurrent fixed-point feasibility. Target all five formats. Default to +0.5. Derive limits from numerical, latency and tail proofs. Preserve floating headroom and require explicit fixed saturation and eventual silence. |
| SA4 | Investigate a separate finite-window operation now, including dense and selected compile-time lags. Investigate a shared correlation vocabulary and buffered operations as a first-class concept. Public adoption depends on evidence and architecture review. |

### Documentation

| # | Decision |
|---|---|
| D32 | Five kinds of document with one job each (README, Getting started, guide, reference, record; Getting started the fifth by D70, from its pages' pull request), executed notebooks and generated tables, under rules that keep them short (section 11). The requirements are documents of their own: one StrictDoc document per header in `requirements/`, and one per contract page, each requirement a WHEN and a THEN with its reason in words, cited by the tests that pin it and linked from its header or page (section 11.2, rules 2 and 3; the maintainer's choice of 2026-12-04, piloted on `handoff` and `gain`, then carried to every header and page). |
| D41 | The guide is a tutorial for one reader: an experienced software engineer who has not worked on embedded hardware. |
| D46 | mdBook for the guide, Doxygen for the reference, StrictDoc for the requirements (D32), one site. A print edition of the guide, a PDF on US Letter, is built by each run of the site's workflow (the maintainer's choice of 2026-12-11; until then there was none, and until 2026-12-23 it was the run's artifact alone, not published). *By his choice of 2026-12-23:* there are two print editions, the guide's and Getting started's (D70), each a PDF on US Letter by the one template and build; the site's build makes both and puts them at the site's root, published with the site from main, where the About page and Getting started's first page link to them. Each run still keeps both as its artifact, a pull request's site not being published. Notebooks arrive with the C ABI. |
| D53 | The guide's chapters are written by a spawned Fable-model agent, whatever model is doing the implementation work. The reference comments and the cards stay with the code's author. |
| D70 | **Getting started.** *The maintainer's choices of 2026-12-17, in six rounds of questions on a spike of the day before (`docs/sketches/getting-started/`, throwaway evidence: three programs from a clone to sound, whose bassline he listened to and said sounds great, and what stood in a newcomer's way, its findings G1 to G11): three rounds on what the spike left open, three on what those answers did, and his word the same day on a level as a control. Numbered when it lands, by the maintainer's rule of 2026-12-06: it was first written as D69, which the MIDI queue took by reaching main first. D41 stands as it reads; D32's four kinds of document become five when the pages land, and each row and section this amends keeps its words until the pull request that changes what it describes.* The guide argues for the library's shape, and nothing took a newcomer from a clone to sound. So there is a document of its own for that, Getting started: a row of section 11.1, ahead of the guide on the same site, and not held to section 11.3's three steps. It has five pages of at most 600 words each, a budget `scripts/check_budgets.py` holds, written by D53's rule from the compiled programs and landing with them. Three are the spike's programs, each ending in sound: a saw through a resonant low-pass, written to a WAV file; a bassline, a tune setting the saw's pitch and each note opening the filter; and the same bassline a callback at a time, through the sound card, its chain and its memory at file scope beside a function that renders, with no class (G8, G10). The fourth adds the library's echo, `feedback_delay` (D68), to the bassline, and no stage is written there: he had first chosen a stage of the reader's own for it, an echo, on a description that did not know D68. The fifth has the reader write a stage of their own, a VCA, an amplifier whose level is a control, so that each of the bassline's notes stops before the next (G11); why each of its lines is there stays the guide's, on its page Writing a controlled stage. The sound card is reached by RtAudio, which the tutorial's own CMake fetches with `FetchContent` at a pinned tag, so catenae gains no dependency, no submodule and no file under another's licence (D3, D33). Its code is `tutorial/`, a project of its own that adds the checkout, as `tests/consumer/` is: CTest builds the steps that write a file and runs the check that the callback's sound is the file's, bit for bit, on every leg, and the file that opens the sound card is compiled on the three hosted systems on a push to main alone. *By his choices of 2026-12-23, on the pages' pull request:* on a Cortex-M board step 1 alone is run and the rest are built, each of them asking for more memory than a board has, so the check runs on every leg with the memory for eight seconds of sound, and the programs stay as a newcomer would write them; the programs link a handler of the tutorial's own, which prints the failed check's code and stops, where `catenae::trap_handler` says nothing; step 3's program asks for 48 kHz and leaves a device that refuses to RtAudio's own message; RtAudio is fetched unless the reader leaves step 3 out; the chain and its memory at file scope stay as written, in a header each program includes in one file; and Getting started has a PDF of its own, in the guide's form and linked from the site, in a pull request after the pages'. Asked what that left of D46, which kept the guide's PDF unpublished, he chose the same day that both PDFs are published on the site (D46 as it now reads). He ran `tutorial/live.cpp` on macOS, through CoreAudio, that day, and it plays. It lands before C9, and C9 waits for all of it. The spike's findings G3 to G6 are about the public surface, and on each he chose. A control, or `stage<T>()`, that names a generator's type finds the `emit` or `overlay` that holds it (G3), by a short design of its own first, since it changes D61's rule of which stage a control names. That design is `docs/design/generator_name.md`, read by two reviewers (`docs/audits/2026-12-17-generator-name-design.md`) and decided by him the same day, its N1 to N8 and R2 to R10, and on reading the change's pull request, the same day again, R11 and R12 in place of R9: an `emit`, an `overlay` and a `tap` with no name answer to the type of what they hold; a type finds one stage or is refused, none preferred, so a lookup by a type that names one stage and is held by a holder with no name beside it does not compile (R9 had the name come first, so that no lookup that compiled was refused, and a name given later could then take a holder's lookups unseen), nor does one that would find a holder where a call's control of that type reaches another stage; one type or name finds one stage with a control or a key, by every type a stage answers to; and each holder takes its held thing's design, whole or not at all, made from exactly its `design_type`. `steady` answers to its configuration's type or name and takes its design since, by `docs/design/steady.md`, decided 2026-12-25, which has a backing in the rule too. The mechanism is private. Two public `constexpr` helpers take hertz and a rate, `cycles_per_sample` to what a design or a spec takes and `fraction_of_nyquist` to what a frequency control takes, named by what they return, D61's units standing (G4). Every spec's members have usable defaults, and a `status` has its words for a program to print (G5). G4 and G5 are each a pull request under this decision. A call over a buffer of dynamic extent stays `[[nodiscard]]`, the pages using its count (G6). And `gain` takes no control (G7): he had chosen that it take a level as one, by a design, an audit and a decision of its own, and withdrew that for now the same day, before its design was written. A level as a control is for a library built on catenae, a VCA there, or for an example, the guide's amplifier and the fifth page's stage. The pages wait for CD's first pull request, which brings `feedback_delay`. What is open is section 13's. |

## 2. Charter

**In:** 1:1 stages (filters, gain, delay, mixing, nonlinearities, with a key where a stage
takes one); rate-changing stages by a compile-time L/M; sample-format, layout and wire
converters; transform-domain regions; the chain and its combinators; analyzers; generators
and the test signals among them (D55); junctions; mailboxes; exchanges; queues and their frame clock, with MIDI's
input (the parser, the translation into the MIDI 2.0 protocol, and the helper that plays a chain
from queues); and the measurement harness.

**In, after CF (D16):** everything SampleRateTap does: `rational`, `bridge`, then `async`
as a junction.

**Out, at least until 1.0:**

- Stages with two audio inputs. Two signals meet only as channels of one wider port (`mix`,
  cross-correlation) or as groups of channels (`parallel`, the holder of bands), or as a stage's
  key, a second signal it reads and does not output, its output its input's (D65).
- A run-time graph: no dynamic routing, no plug-in host, no patch format.
- Run-time channel counts (D42).
- Pitch shifters and other processes with their own framing; elastic processes (time-stretch,
  varispeed). A pitch detector goes with the shifters, to catinuum, the companion library for pitch
  and time. It is still an analyzer, written there on the analyzer contract (D73).
- Fixed-point resynthesis in Q15, and a block-floating forward transform (D38).
- Anything defined by imitating a product rather than by a published method.
- The dynamics: a stage that measures a level, of its input or of a key, computes a gain from
  it and applies it. They are catedyn's, a companion library (D66).
- Equalizers: what shapes a signal's response as a whole, such as a graphic equaliser, whose gains
  are solved for how its bells overlap. They are cateq's, a companion library (D77). The filters one
  is made of are catenae's.

## 3. Ports, stages and designs

### 3.1 Ports

A port is a type, and a joint is `std::is_same` on two of them, with one pair of rows
besides: a control port and a plain port of one channel, interleaved, in its sample type join
in either direction (D61).

| Port | Carries | A frame is |
|---|---|---|
| `port<S, Ch>` (interleaved) | time-domain audio in sample format `S` | `Ch` samples |
| `port<S, Ch, layout::planar>` | the same, as `Ch` spans, one per channel | one sample from each span |
| `spectrum<S, Ch, Bins>` | transform coefficients (section 5.2) | `Ch * Bins` values of `complex<S>` |
| `wire_port<Format, Ch>` | bytes; formats are in namespace `wire` (`wire::s16le`, `wire::s24le_packed`, ...) | `Ch * bytes_per_sample` bytes |
| `control_port<Format, Unit>` | a control: one value a frame in a unit of `catenae/unit.h` (D61, `docs/contracts/control.md`) | one value |

A sample format is `float`, `double`, or `fixed<Storage, F>`: signed two's complement with
`F` fractional bits in `std::int16_t` or `std::int32_t`. `q15` is `fixed<std::int16_t, 15>`
and `q31` is `fixed<std::int32_t, 31>`. Q4.27 means one sign bit, 4 integer bits, 27
fractional bits. A raw `int16_t` is not a sample format. The tag is stripped before a kernel
is called, so Q4.27 and Q0.31 share one copy of the code. A stage accepts only the formats
its battery pins (D29): for any other, `is_stage` is false, so its traits can be
instantiated in CI (D47) while it joins no chain.

### 3.2 What a stage declares

A stage is a configuration (D34). It is read through `stage_traits<T>`, which fails with one
`static_assert` per missing or ill-typed member, and it opts in through `is_stage<T>`.

| Member | Meaning |
|---|---|
| `input_port`, `output_port` | The two port types. |
| `rate_ratio` | `ratio{up, down}`, reduced. For an analysis stage it is 1 / hop. |
| `state` | A nested type holding everything one instance remembers, or a view of the backing that holds it (D67): a plain aggregate, trivially copyable and standard-layout (asserted), with no default member initialisers, so a static one is in `.bss`. Storage that is all zero is not yet reset (D49). |
| `workspace` | A nested type holding what the stage needs only while a call runs; `no_workspace` for a stage with none (D50). A plain aggregate like the state (asserted), so nothing fills it wherever it is declared. Never reset. |
| `reset(state&) const noexcept`, or `rests_at_zero = true` | How the state comes to rest (D49): exactly one of the two, asserted; a stage with a backing has neither, and its rest is the reset below. A stage whose rest state is all zero declares `rests_at_zero` and its state is zeroed in place. One whose rest state is not zero, or depends on its configuration, writes `reset`: a gain starts at its level, an L/M stage at its design's phase, `steady` with its FIFO primed. Either way it is in place, cannot fail, and builds no temporary. |
| `is_in_place` | Whether `in.data() == out.data()` is allowed. Declarable only when the two ports are the same type, `input_group` is 1 and `max_outputs_for(n)` is n (asserted): a stage that writes in bursts is not in place. |
| `input_group` | With N frames in since reset and O(N) frames out, the smallest n for which O(k n) is exactly k n L/M for every k: 1 for a stage that keeps pace frame by frame, M for a decimator, the hop for a stage that works in blocks. `static constexpr`. |
| `max_shortfall` | The most output frames by which O(N) trails N L/M, over every N, as a ratio. 0 where `input_group` is 1; 0 for a decimator that writes a group's output when its first frame arrives, which the carried ones do; (M - 1) / M for one that writes it when the last arrives; hop - 1 for a block stage. `static constexpr`. |
| `max_lead` | The most by which O(N) runs ahead of N L/M, over every N, as a ratio. 0 where `input_group` is 1 and for a stage that only trails; (M - 1) / M for the carried decimators, which give one frame out for one frame in from rest. `static constexpr`. |
| `output_quantum` | The stage's output count is always a whole multiple of this: 1, unless it writes whole blocks (the hop for a block stage). `static constexpr`. |
| `is_frame_synchronous` | `input_group == 1`: every call of n frames writes exactly n L/M. Derived by `stage_traits`, never declared (D35). |
| `has_exact_latency`, `exact_latency` | Whether the stage delays every frequency alike; if so, that delay as a reduced rational in output frames, a constant of the type (D39). |
| `run(state&, workspace&, in, out) const` | The stage's work, trusted: spans of the ports' value types (for a planar port, an array of `Ch` spans), already known to be the right sizes; consumes all of `in`; returns the frames written. `noexcept`, no allocation, no failure, no boundary check. Called by a chain. |
| `outputs_for(const state&, n)` | Exactly what the next call of n frames writes. |
| `frames_needed(const state&, k)` | The smallest n with `outputs_for(n) >= k`. For an interpolating stage that n can write more than k. |
| `max_outputs_for(n)` | An upper bound from any state, `static constexpr`, non-decreasing in n. The chain sizes its scratch from it. |
| `latency()` | `{nominal, deviation}` in output frames, stored numbers from the design; deviation 0 when exact. |
| `tail_frames()`, `practical_tail_frames()`, `flush_residue()` | Zero input frames after which the stage's own output is silence within the residue (0 for FIR; for a floating-point recursion a stated bound and the range of designs it holds for), and the frames to -120 dB re full scale, which is what a caller usually flushes. |
| `controls`, `run(state&, workspace&, in, out, c...)`, `run_held(state&, workspace&, in, out)` | A stage that reads a control lists its control ports, `control_list<...>`, and has these two forms of `run` and no `run` of four arguments: the first takes each control after `out` as a span of its value type, the second holds every control at rest or at its last value, as a flush does. A stage with no `controls` member takes none. A stage that runs with one has `input_group` 1 and distinct units (D61). A stage that reads a key declares `key_port`, and its `run` takes the key after `out` and before the controls; one with no `key_port` takes none (D65). |
| `backing_value`, `backing_size()`, `reset(state&, span<backing_value>) const noexcept` | A stage whose state views storage its caller supplies, a *backing* (D67), declares the type of one of its values, the values one state needs as its design asks them, and the reset that binds the state to them and brings them to rest. A chain's reset takes each as `backing<Stage>(values)`; a holder publishes its members' as `backings` with `backing_sizes()`. A stage with no `backing_value` takes none. |
| accessors and setters | A parameter is the configuration's. A stage whose parameters can change names a `design_type` and has `design()` and `set_design()`, the one setter (section 3.3), with accessors such as `level()` beside them. A setter cannot fail and is not synchronised (section 6.3). |

The joint check is `joint<Index, OutputPort, InputPort>`: one `static_assert` with one fixed
message for each way two ports can differ (kind, sample format, channel count, layout,
bins). The chain's class definition instantiates its joints and its stages' traits itself,
so a mismatch is an error when the chain's type is formed, whether or not anything is ever
called on it. C++17 cannot print a type in the message; the compiler's note naming
`joint<...>` is where the two ports are read.

A fixed-point port's value type is its storage: a `port<q31, 2>` stage runs on spans of
`std::int32_t`, and the tag is only in the port.

**Trailing, leading, and the law.** Both numbers are counted from reset, and a stage needs
both. A stage that waits for a group's last frame only trails; one that writes on its first
only leads, and the decimators and L/M stages catenae carries are of that kind (one frame in
from rest gives one frame out). `steady<>` primes its FIFO by the shortfall and needs room
for the lead; between any two states a stage's output can swing by the two together, which
is what bounds the input a pull can need. When frames reach a stage in whole multiples of
q, it trails or leads by at most its number scaled by (group - gcd(q, group)) / (group - 1),
and by nothing when q is a whole number of groups: a block stage of 128 fed in 96s is never
more than 96 behind. A stage must honour that law, and the harness's count test checks it
for every divisor of the group.

### 3.3 Designs and failure

- **The audio path cannot fail.** `run`, `process`, `reset`, `push`, `pull`, `restart`,
  `post` and `take` return counts or flags, never errors.
- **A design is where failure lives** (D37). `T::make(args)` returns `expected<T, status>`.
  `catenae::expected` has `std::expected`'s interface (`has_value()`, `operator bool`,
  `operator*`, `operator->`, `value()`, `error()`, `value_or()`), with two differences forced
  by D21: `value()` and `operator*` on an empty one are violated preconditions, not a throw
  and not undefined; and `T` and `E` are trivially destructible (a design, a status), which
  is what lets it be `constexpr`. `expected` and `status` are `[[nodiscard]]`.
- **One surface for parameters.** A stage or a generator whose parameters can change is
  configured with one value, its `design_type`: it is made from one (together with the stage
  it holds by value, where it holds one), `design()` returns it
  and `set_design()` takes a new one, and it has no other setter. Where a designer makes the
  design, that is the type (`biquad_design`, `svf_design`); where the parameters are a
  few numbers the design is an aggregate of them (`gain_design<S>`, `mix_design<S, In, Out>`,
  `tone_design<S>`, `noise_design<S>`, `impulse_train_design<S>`), which a `mailbox` carries
  whole, and the stage keeps its short constructor (`gain<float, 2>{1.0f, 96}`). A spec and such a
  design have a `constexpr` `with_<member>()` for each member that returns a copy, so one is
  written by name, `biquad_spec{}.with_frequency(0.01).with_q(0.7071)`, and is still
  an aggregate that a table writes by position (the maintainer's choices, 2026-12-03, after
  the review of ergonomics: until then `gain`, `mix`, `tone` and `noise` each had a setter of
  their own, and a spec was a list of numbers by position alone). Unit types for a spec's
  members are not decided.
- **A design from a caller's own rows.** A design can also be made from a caller's own rows by
  `from_rows(rows)`: `biquad_design`, and so `biquad` and `ramped_biquad`, from
  `biquad_rows<K>`, and `svf_design` and `svf` from `svf_rows<S, K>`. The rows are data and the
  numbers are worked out from the words the design holds, where a table's author vouches for
  both; `from_rows(rows, latency)` takes the latency as stated. The rows are an aggregate with
  defaults and setters as a spec's are, and it is no spec, so every `from_spec()` still takes
  one.
- **Less to write, by the same contracts.** Five things a caller or a stage's author wrote
  out are shorter, none changing what a stage must declare (the maintainer's choices,
  2026-12-03, after the review of ergonomics). A frame-by-frame stage inherits its arrival
  numbers and counts from `one_to_one`, and no latency and no tail besides from
  `one_to_one_immediate` (`catenae/one_to_one.h`): the base is named, so D35 holds, nothing
  being inferred from a member that is missing; nineteen of the library's stages derive from
  one, and a wrapper whose first member is a stage does not, since it would cost the
  configuration its alignment. A chain reaches a stage by its type as well as its position,
  `strip.stage<gain<float, 2>>()` and `stage_state<T>(state)`, as `std::get<T>` reads a
  tuple: none of that type, or two, does not compile. A chain's type is `decltype(strip)`:
  `is_stage`, `is_chain`, `holds_view` and `stage_traits` read a const type as the type, so a
  `constexpr` chain needs no `std::remove_cv_t` (a mutable copy held as a member still names
  the non-const type, as C++ has it; a chain, a `parallel`, an `each_band` or a `steady` given a
  const stage's type does not compile, with a message that says what to write).
  `tap{analyzer}` deduces its channel count, as `emit{generator}` does. And a stage whose
  design a designer makes has a static `make()` with the designer's arguments that returns
  the stage or the designer's status, `biquad<float, 2>::make(spec)`, as `async` and
  `loudness_meter` already had; `butterworth` has none, being an alias of `biquad` whose
  order its sections do not determine.
- **A stage by a name, and what else the review left** (the maintainer's choices, 2026-12-03).
  `named<Name, Stage>` (`catenae/named.h`) is the stage with a name a chain finds it by,
  `strip.stage<Name>()`, the name a type of the caller's and `name<Name>(stage)` deducing the
  stage's: it adds no byte and no instruction, and is what two stages of one type want. There
  is no name at run time and none from a string. `narrow`, `round_sat` and `clamp_sat` are
  public (`catenae/narrow.h`, which `catenae/stage.h` brings), where they were `detail`'s:
  the examples and the guide are held to the public surface, and a stage's author in fixed
  point needs them; the signed shifts, kept `detail`'s then, are public since D66
  (`catenae/shift.h`). Two generators given one seed draw one
  sequence, by design: a seed reproduces, no salt is added, and the cards say so. The harness
  is built at `boundary` alone, and a configure that asks for it at `audit` stops with the
  reason. A guide page's budget is 1700 words (the maintainer's choice of 2026-12-08), where
  it was 1600 and before that 1500.
- **The layout of a file** (the maintainer's choices, 2026-12-03, from his own edit of
  `mix.h`). A function with a body is never on one line; constructor initializers stand at the
  constructor's indent; two blank lines set off each definition at the left margin and the
  inside of the namespace macros, and one stands inside a namespace's braces and above a `///`
  comment; `@brief` is written under `@file` only, the reference taking a comment's first
  sentence as its brief; and the banner is a bare `//`, the copyright line, which names the
  maintainer alone, and a blank line.
  `.clang-format` holds the first two and `scripts/check_layout.py` the rest, in the style
  job; its `--fix` makes them. The conversion is one commit, which `.git-blame-ignore-revs`
  lists. A header comment's budget of 72 lines (60 until 2026-12-10) counts lines of text, a bare `///` being
  spacing. `catenae/stage.h` also brings `namespace.h`, `sample_traits.h` and
  `table_view.h`, so a stage's header names none of them, and `detail/convert.h` is gone,
  `k_never` being `chain.h`'s.
- **A stage of a chain without `template`** (the maintainer's choice, 2026-12-04). A member
  template called on an object whose type depends on a template parameter is written with
  the keyword, `m_chain.template stage<Name>().set_design(design)`, in any class of the
  caller's that takes its chain as a parameter. Two functions of the namespace are written
  without it there, as `std::get` is: `stage<I>(chain)` and `stage<T>(chain)` give the stage
  the members give, and `apply_design<I>(chain, design)` and `apply_design<T>(chain, design)`
  are its `set_design(design)` (CAT-CHAIN-020). The members stay, and are the shorter form
  where the chain's type is known; `set_design` is still the only setter a stage has. Only
  the functions themselves spell the keyword in the library, the bench, the C ABI or the
  tests, besides `span`'s `first<N>()` and `subspan<N>()` in `fft_fir_design.h`.
- **A planar chain's channels in the caller's own containers** (the maintainer's choices,
  2026-12-04 and 2026-12-05). A host whose buffers are planar holds each channel in a
  container of its own and the channels in an array of its own type, and built
  `std::array<span<const T>, Ch>` a channel at a time before every call. A chain whose input
  and output ports are planar takes `Ch` channels in a `std::array`, or a class derived from
  one, each a container a span views, and `flush` takes a planar output's the same way
  (CAT-CHAIN-019). The entry makes the spans and calls the entry over spans, so the boundary
  checks and the count are that entry's, and it takes part only where that entry cannot take
  the arguments, so no call that compiled before is moved by it. An output that is const or a
  temporary holds views, as a host's stream handed to its callback by const reference does;
  a const container, a channel no span views and a count that is not the port's each do not
  compile, with a message. In `process` a chain planar at one port alone still takes that
  port's channels as spans.
- **A design is for one sample format.** `make()` validates for that format (a cutoff stable
  in `double` can lose a pole in `float`), stores coefficients in the kernel's type, and
  stores the latency and the tails. A stage built from a ROM design links no `double` and no
  `libm`. What a design does at a frequency is read by two free functions of `catenae/response.h`, not by members of a stage or a
  design: `response_at(design, f)`, its complex response, and `group_delay_at(design, f)`, its delay in frames, f in cycles
  per sample, constant expressions in the frequency's type, `float` or `double` (CAT-RESPONSE-001 to 023). What they give is
  a *reading*: the response of the words the design holds, taken as exact numbers, which is neither the spec's curve nor
  the stage's output. The nominal latency a designer gives a biquad or an `svf` is one, bit for bit where the caller is built
  with floating-point contraction off, as the compiled core is (CAT-RESPONSE-008).
- **Two kinds.** A small design (a biquad, a Butterworth) is returned by value. A table
  design (a long FIR, `bridge`'s and `async`'s banks, 12 to 164 KB) is a generated ROM table
  with a bit pin, or is built by `make(spec, table, workspace)` into the caller's storage,
  with `constexpr` size functions.
- **A design that fixes a size is a type.** A rate-changing stage is
  `stage<S, Ch, Ratio, Design>`: `Design` names a generated table and its tap count, one per
  profile and design divisor (SampleRateTap's chains relax their inner stages, so the two
  `up2` of a four-times oversampler are different types), or is `custom<Taps>`, filled by
  `make(spec, table, workspace)`. Named chains are alias templates that compute each stage's
  divisor. A design whose tap count is known only after a search is searched by a host tool
  and its result is a template argument; run-time profile objects and run-time search are
  not carried over from SampleRateTap.
- **A table is checked too.** `from_table()` checks what it can without `libm` (a biquad's
  poles inside the unit circle; a fixed-point format's limits) as `constexpr` arithmetic. A
  bad table that initialises a constant does not compile; one met at run time reaches the
  handler. So only `make()` and a checked table produce a design.
- **Fixed-point designs check what the kernel cannot.** The carried recursive kernel has two
  guard bits above integer full scale and wraps beyond them, and its Q2.30 coefficients
  cannot exceed 2. `make()` rejects a section whose gain or coefficients do not fit.
- **What `make()` costs is on the design's card**: its stack and its instruction count, per
  order. The carried tail computation keeps its matrices on the stack (480 bytes at order
  2, 1,432 at 4, 5,272 at 8, 20,640 at 16, Cortex-M33), so it stays a header template on the
  section count, and `make()` runs where the stack admits it, never in the audio callback.
- **A configuration is small and constant** (D54). `stage_traits` asserts that a stage is
  trivially copyable and, unless it holds stages, no larger than 512 bytes: the largest design
  held by value, an order-16 Butterworth in `double`, is 320 bytes of coefficients. Anything
  larger is a table held by view, and a view-taking constructor refuses a temporary. `|`
  takes its operands by reference and builds the chain in one construction.
- **No start-up code, by the compiler's word.** A static configuration, state, workspace,
  junction state, mailbox or exchange is declared with `CATENAE_CONSTINIT`, so one that would be built
  by start-up code does not compile; a function-scope constant is `static constexpr`. The
  macro is the compiler's own spelling at C++17 (GCC's and Clang's); on MSVC it expands to
  nothing and those two carry the check.

### 3.4 Where checks happen (D27)

| Where | What is checked | When |
|---|---|---|
| A joint between two stages | The ports are the same type; the scratch between them holds `max_outputs_for` of a block | Compile time |
| The caller's entry | `process`: the input is whole frames, each control (D61) as long as the input, and the output holds `outputs_for(n)` frames. `flush`: the output holds at least one burst, `max_outputs_for(1)` frames. `push`, `pull`: whole frames, and no more than the junction's largest push and its target. `feeding`: as `process`. `fed_by`: whole frames, and the request within its `MaxRequest` | Once per call, in every build. Compile time for fixed-size blocks, and for `fed_by`'s largest pull against its junction's target. |
| Inside the library: indices, invariants, a stage exceeding its own `max_outputs_for`, a control that overlaps the output, a state that was never reset, `steady`'s FIFO running short or over, a pull above its staging, the host's flush-to-zero setting | The library's promises, and the host's | Only at the `audit` level |

- **A stage has no checked entry.** The checked entry is the chain's `process`; a stage used
  alone is a chain of one. The boundary check is one function, written from the traits.
- **Fixed blocks.** `process` has overloads for `std::array<T, N>&`, `T(&)[N]` and a
  fixed-extent span that deduce both extents and `static_assert` whole frames, a whole
  number of the chain's input groups, and room for `max_outputs_for`. Such a block is
  written as exactly N L/M frames as long as every call on that state is one. Through a
  frame-synchronous chain that holds whatever came before, so there the fixed overloads
  return nothing (the maintainer's choice, 2026-12-02, after the review of ergonomics);
  through any other chain they return the count. Only the dynamic-extent overload checks at
  run time, and an entry that takes a control or a key, whose length is in no type, checks it
  there too (`check::control_length`, `check::key_length`, D61, D65). A reset that takes a backing
  checks at the boundary that each holds its stage's `backing_size()` values (`check::backing_length`,
  D67), and at the audit level a chain with a backing records each one's size and place, checks
  the size on every call (`check::backing_changed`) and refuses a backing that overlaps another, the
  state or a call's buffers (`check::buffers_overlap`).
- **Reset is a precondition, checked at the audit level.** A chain's state always carries a
  `ready` word that `reset` sets, so its layout does not depend on the level; `process`,
  `flush`, `feeding` and `fed_by` test it only at `audit` (the last two through the chain's
  state they hold). At `boundary` a state that was never reset is a broken precondition that
  nothing reports, and a stage whose rest state is not zero starts wrong. A junction's state
  and a mailbox carry no such word: all zero is their rest state, so a static one is ready
  as it stands, and their `reset` is for emptying them again.
- **Counts are `[[nodiscard]]`**: on a junction the count is the only sign of an overrun. A
  count the types already give is not returned at all (a fixed block through a
  frame-synchronous chain).
- **Content is not a precondition.** Any bytes are valid samples. A non-finite float poisons
  a recursive state until it is reset; a caller who cannot vouch for its input adds an
  explicit `sanitize` stage.
- **A failed check** calls one handler, `catenae::check_failed(check)`, with an enumerated
  code (no strings in ROM). It is declared inside the inline namespace below and the library
  defines none: the integrator must, and it is where their system enters its safe state. It
  must not return, and it is not declared `[[noreturn]]`: a compiler builds on that promise,
  so a handler that broke it would run on into whatever follows. Each check traps behind its
  call instead, so a handler that returns stops the program there (the maintainer's choice of
  2026-12-03, on finding 7 of the audit of 2026-12-01). A trapping default ships as a
  separate source file.
- **One level per configuration.** Checks are inline functions. `CATENAE_CHECKS` is
  `boundary` (the default) or `audit`, independent of the build type, written into
  `catenae/config.h` by each build system. One hand-written header, `catenae/namespace.h`,
  spells `config.h`'s macros into two inline namespaces: the level, `catenae::boundary` or
  `catenae::audit`, around every declaration; and the four FFT choices, `fft_own_own_own_own`
  by default, around the transforms and the classes that hold one (`fft.h`, `window.h`,
  `stft.h`, `fft_fir.h`, `fft_fir_design.h`). A library file opens and closes catenae's
  namespace with that header's two macros, `CATENAE_BEGIN_NAMESPACE` and
  `CATENAE_END_NAMESPACE`, and does not spell either namespace; a consumer writes plain
  `namespace catenae` to specialise a trait (the maintainer's choices, 2026-12-02, after the
  review of ergonomics: until then one namespace carried the level and the four choices on
  every name). No definition is shared across configurations: a file that calls the compiled
  core or contains a run-time check does not link against the other level, and one that
  calls a transform does not link against a core built with another FFT choice. A file whose
  checks are all compile-time references nothing and links anywhere: nothing in it differs
  by level. C0b has a link test of each case, including the one that links, on an embedded
  leg at `-Os` with `--gc-sections`. `catenae/fwd.h` is how a consumer forward-declares a
  catenae type.

### 3.5 Level control (D59)

The leveler D59 decided, `agc`, left the library with the dynamics by D66 on 2026-12-18, and is
catedyn's. What was decided is D59's row; the section that stood here until then is at commit
`fdbd0bb`, and the leveler's design and its models at `e35c621` (`docs/designs/agc.md`,
`docs/sketches/agc/`).

## 4. The chain

- `chain<Stages...>`, built by `a | b | c` over configurations. `|` always flattens,
  whichever side a chain is on, so the type lists the stages once and `stage<I>()` counts
  along it; a chain nested on purpose is written as a type. A non-stage operand is refused
  with catenae's own message. `chain(stage)` is a chain of one. `with_block<128>(a | b | c)`
  sets the block length (64 frames by default) and returns a class template of its own with
  a chain's members; as an operand of `|` it is one stage, not flattened, and keeps its
  block. A combinator with a workspace works in the block of what it wraps. Class templates
  meant for deduction have explicit guides.
- A chain is a stage: it has `state`, `workspace`, `reset`, `run`, the constants and the
  counts, so chains nest. Its state holds its stages' states and the `ready` word; its
  workspace holds its stages' workspaces and the scratch between them. `outputs_for`,
  `frames_needed`, latency and tail compose.
- `input_group` composes as the smallest n for which the frames arriving at every stage are
  a whole number of that stage's groups: down by 2 then up by 2 is 2; up then down is 1.
- `max_shortfall` and `max_lead` compose by carrying along the chain the quantum q in which
  frames reach each stage: 1 at the chain's input; after a stage fed whole groups, q L/M;
  after any other, its `output_quantum`. Each stage's two numbers are taken at the q that
  reaches it (the law of section 3.2), carried to the chain's output rate, and summed. The
  result is never too small (brute force over 20,870 chains of a count model, with leading
  and trailing decimators, L/M stages, interpolators and block stages, and over 30 chains of
  real stages) and is exact for two block stages: 191 frames for a 96-frame block before a
  128-frame one, 959 for 480 before 512. A nested chain is composed through, not treated as
  a leaf. `output_quantum` composes as the q that leaves the last stage.
- `process(state&, workspace&, in, out)` is the caller's entry: the one size check, then the
  work a block at a time through each stage's `run`. `memory_of<Chain>` holds a state and a
  workspace for the common case of one instance, and `process(memory, in, out)` takes it.
- A run of `is_in_place` stages shares a buffer: a stage after the first that is in place
  writes into the buffer its input is in, and a trailing run writes into the caller's `out`.
  A shared buffer is as large as the largest bound among the stages that use it. A chain's
  own `is_in_place` is true when every stage's is.
- `reset(state&)` calls each stage's reset on its own part of the state and sets `ready`. A
  chain that holds a stage with a backing has `reset(state&, backing<Stage>(values)...)`
  instead, in any order, each named by its stage's type or name, or by the name of a holder in
  which it is the one stage with a backing, and no reset without them; it gives each stage the
  first `backing_size()` values of its own, and `backing_sizes()` gives the size of each (D67).
  It is called before the first `process`, and afterwards only between calls, on the thread that
  runs the chain.
- `stage<I>()` reaches one stage's configuration by position, and `stage_state<I>(state)`
  that stage's part of a state: it is how a meter's reading is read.
- `flush(state&, workspace&, out)` is the end of a stream, and it is resumable. `out` holds
  at least one burst (`max_outputs_for(1)` frames; a boundary check, compile-time for a
  fixed block). Each call feeds zeros until `out` cannot take another burst or the tail is
  done, and returns the frames written, which may be 0 while a block stage is still
  filling. The flush is finished when `flush_remaining(state)` is 0, never by a 0 return.
  Its progress is in the state and `reset` clears it; its zeros are written into the
  workspace; `process` after a partial flush carries on from where the stream was, as after
  that many zero frames. Each stage in order is fed its tail of zeros through the stages
  after it: the practical tail by default, the exact one with `flush(state, workspace, out,
  tail::exact)`, which for a recursive stage at a low cutoff is 10^4 to 10^6 frames (an
  order-8 Butterworth: 14,736 at 0.01 of the sample rate, 149,085 at 0.001). A chain does not
  compose a residue: under flush-to-zero a recursion's residue is a standing limit cycle
  that later stages amplify by gains the contract does not carry, so flushing equals
  zero-padding the input and each stage's card states its own residue. Its `flush_residue()`
  is the largest of them, and is told without the floating-point unit, which reads a
  subnormal residue as zero where the thread flushes: in a constant expression where a
  residue is its stage's type's, by its bits where it is not (CAT-CHAIN-018, the maintainer's
  choice of 2026-12-04).
- The combinators:
  - `steady<Config>` (D35) wraps a 1:1 configuration and presents `input_group` 1. Its FIFO
    is primed with the configuration's `max_shortfall`, rounded up to a frame, and that is
    its added latency, a constant of the type. The FIFO holds that priming, the
    configuration's `max_lead` rounded up, and its largest burst. A configuration that only
    leads (down by 2 then up by 2 with the carried decimator) costs no latency, only the
    room.
  - `parallel<A, B>` (D43) runs two chains on two groups of a port's channels. It asserts
    that both are frame-synchronous, that their ratios match, and that each has an
    `exact_latency` that is a whole number of frames; the difference sizes its delay. An arm
    whose latency is not exact (a designed recursive filter) is refused there.
    `parallel<A, B, align::by_caller>` takes any two frame-synchronous arms of equal ratio,
    inserts no delay and reports no exact latency: it is where a hand-placed `delay` goes,
    beside a recursive arm. `delay<S, Ch, Frames>` is a fixed delay, and its exact latency
    is `Frames`, a constant of its type. Both forms place a delay beside an arm; a key is
    given at the call (D65).
  - `each_band<Stages...>` (D76) runs a stage a band, each on its own channels of a port, any
    count of them on one level: `parallel`'s bits, its buffers the widest band's and not
    growing with the count. It aligns by type as `parallel` does, each band ahead held back to
    the latest, and `each_band_by_caller<Stages...>` holds none. `multiband<Crossover, Stages...>`
    is an alias of the chain `crossover | each_band<...> | band_sum`, made by
    `multiband_of(crossover, stages...)`, which refuses a band that is not the crossover's width.
  - `planar_section<Stages...>` (D7) de-interleaves once per block, runs mono stages over
    contiguous channels, re-interleaves, and presents itself as an interleaved stage.
  - `oversample<Factor, Stage>` (D39) is up, the stage, down, with the delay that makes its
    latency whole: the fewest frames at an inner rate, computed from its parts' exact
    latencies. With linear-phase half-bands of 4m - 1 taps that is none at two times (it is
    already whole), and one frame at the doubled rate at four times, where the bare chain is
    k + 1/2. Its inner rate changers are the relaxed designs. A bare `up2 | ... | down2` chain beyond two times is fractionally delayed, and
    its card says so.
- Bit-identical for any chunking at contraction off. The compiled core is built that way; a
  header-template stage compiles under the consumer's flags, and its card says so.
- **Controls** (D61, `docs/contracts/control.md`). A chain publishes the controls of every
  stage it holds, and a chain that holds one has entries that take each after `out`, named
  by its stage and its unit, `process(state, workspace, in, out, control<cutoff,
  unit::frequency>(c))`, in any order, and no entry without them. One that is missing, extra
  or given twice does not compile, each refusal its own message in a fixed order; a stage
  with a control has one type or name in its whole chain. A control enters only where every
  stage ahead of its stage is frame-synchronous and of ratio 1, refused where the chain's
  type is formed elsewhere; `latency_before<T>()` is the latency ahead of a stage. A flush
  runs such a stage held, `run_held`. `named` carries a control, and `steady` one to a stage
  ahead of its block stage; `parallel`, `each_band`, `planar_section`, `oversample`,
  `feeding` and `fed_by` refuse a stage with one. An *event* is applied to a stage's state
  between calls, on the thread that runs the chain: split at frame k, it is exact for a stage
  with only frame-synchronous stages of ratio 1 ahead of it, and behind any other early by up
  to the shortfall ahead, a Limit. A key enters by the same rule, is given as
  `key<Stage>(values)` among the controls, and is silent in a flush (D65).
- One call, one thread, one clock. A workspace is used by one thread at a time.

## 5. Layout and signal kind

A port's kind is one of four: time-domain audio (5.1), a spectrum (5.2), wire bytes and, by
D61, a control, `control_port<Format, Unit>`, one channel whose layout is a plain span.

### 5.1 Time-domain audio

Interleaved with a compile-time channel count is the default for every stage with state.
`deinterleave` and `interleave` are 1:1 stages between the layouts. Each stage's row in the
layout benchmark is the evidence for the layout it prefers.

What the spike measured, as planar cost over interleaved across 2, 6 and 12 channels
(`docs/audits/layout-spike-tables.md` has the tables and their runs):

- The FFT FIR: 1.04 to 1.16, interleaved cheaper, on the cores with an FPU and on Hexagon;
  no difference on the soft-float M4.
- A stateless gain: 0.28 to 0.52 at 6 and 12 channels on the M55 and x86-64, planar cheaper
  where the vector unit is wide; 1.25 for stereo on the M55, whose pattern fits the vector's
  lanes; 1.30 to 1.40 at 6 and 12 channels on the M4F and M33; 0.88 for stereo on x86-64;
  within 5 % elsewhere.
- A compile-time channel count: worth up to 12 times for interleaved and under 2 % for
  planar.

Since the spike, DspTap has measured its Butterworth on the block kernel: the two layouts
are within 5 % of each other on the M-class cores, and interleaved is 1.28 times cheaper at
order 4 on Hexagon. A Cortex-A78, measured locally, follows x86-64's pattern, with the
asynchronous converter 3.2 times cheaper interleaved at 12 channels. Both are in the same
file. catenae measures its own recursive stage at C3.

### 5.2 A spectrum's format (D25)

For a real input of N samples per channel, one frame of `spectrum<S, Ch, N/2 + 1>`:

```
channel 0:  re[0] im[0]  re[1] im[1]  ...  re[N/2] im[N/2]
channel 1:  re[0] im[0]  re[1] im[1]  ...  re[N/2] im[N/2]
```

- Real and imaginary parts are adjacent, as `catenae::complex<S>`, a plain `{S re; S im;}`
  (`std::complex` is specified only for floating types).
- Every bin from DC to Nyquist is stored, zero imaginary parts included: N + 2 scalars per
  channel, so a coefficient stage is one uniform loop.
- Channels are not interleaved: an FFT transforms one channel's contiguous samples, so the
  analysis stage de-interleaves as it windows.
- Forward is `sum x[n] exp(-i 2 pi k n / N)`, unnormalized. An analysis and synthesis pair
  states its overall gain (1) and its reconstruction error.
- A frame is stamped by the first sample of its window; latency is stated against that.
- A fixed-point spectrum's format is its type: the forward transform's fixed scaling grows
  the output by a known number of bits for a length (log2 N for Q15, log2 N + 1 for Q31), so
  no exponent travels. Under D38 a Q15 inverse transform does not compile. The Q31 `istft`
  runs the own engine's block-floating inverse and applies its exponent as a shift before
  the overlap-add, so no spectral stage sees one; restoring unity gain is a saturating
  shift. Its floor is an absolute number per length: -154.2, -152.0, -148.8 and -142.8
  dBFS at N = 256, 512, 1024 and 4096, white noise forward and back through catenae's
  engine (`ctest -R Q31RoundTripFloorPerLength -V`). Fixed scaling both ways gave -122.3,
  -116.7, -110.2 and -98.2 on DspTap's engine, where the choice between the two was
  measured. CMSIS-DSP has no block-floating inverse, so on that back end the Q31 `istft`
  is fixed scaling both ways with its own, higher floor: the contract number is per back
  end.
- Split complex (vDSP's form) was measured against this at C4, and D25 is frozen as it stands:
  split is the cheaper for a bin times a filter's on the M4F, the M33 and the host, the
  dearer on the M55, and within a few per cent for a real gain per bin on every Cortex-M
  and the host (`bench/README.md`, the split-complex measurement).

## 6. Junctions, analyzers, mailboxes, exchanges, queues and generators

### 6.1 Junctions (D19)

A stage lives inside one call, on one thread, in one clock domain. A junction is where two
call sites meet. Like a stage it is a configuration and a state, and it is read through
`junction_traits<T>`.

| Member | Meaning |
|---|---|
| `sink_port`, `source_port` | Port types. |
| `clocking` | `clocks::shared` (two threads, one clock) or `clocks::independent`. |
| `rate_ratio` | The nominal ratio between the sides. |
| `state` | Plain storage, as a stage's (asserted): in `.bss` when static, with no start-up code at C++17, 20 or 23. The words its two sides share are plain 32-bit words, read and written through atomic operations that live in the one compiler-extension header; a `std::atomic` member would give the state a constructor from C++20 on. Two threads use it, so it is not copied while either runs. All zero is its rest state. A junction's configuration does not change while either side runs. |
| `tolerance_ppm()` | Independent clocks only: the offset and drift it absorbs. |
| `push(state&, in) const` | Exactly one thread. Returns the frames accepted; what happens to the rest is stated. `noexcept`, wait-free. |
| `pull(state&, out) const` | Exactly one other thread. Always fills `out`; what it could not supply is silence; returns how many frames were real. A junction may clock a servo or a fill policy from its pulls, so whoever pulls for a consumer makes at most one pull per consumer period (D52). |
| `serves(largest_pull, quantum)` | `static constexpr`: whether the junction, as configured, serves pulls of up to that many frames without running out, where `quantum` divides every push and every pull (1 when their sizes vary). `fed_by` asserts it. |
| `report(const state&) const` | Any thread. Each field (state, fill, underruns, overruns, a rate estimate; each junction has its own report type) is individually atomic and 32 bits wide; there is no snapshot across fields. A fill computed from two indices reads the consumer's first and the producer's second, so it can only over-estimate, and is clamped to the capacity; or the consumer publishes its fill as one word, which is `async`'s form. New design: the carried ring has no query a third thread may call. |
| `latency(const state&) const` | `{nominal, range}` in source frames: a junction's delay breathes with its fill. Callable from any thread. It takes the state because a junction that follows a clock moves its target as it runs; `handoff`'s is a constant. |
| `capacity_frames` | A template argument, a power of two (asserted). |
| `largest_push` | The most frames one push may hold, a constant. `feeding` asserts that one block of its chain writes no more, so no size of a host's block makes it push too much (the audit of 2026-12-01, finding 1). |
| `reset(state&) const` | Empties it, only while neither side is running. A static state needs none before first use. |
| `restart(state&) const` | The consumer's thread, while the producer runs: discards what is buffered and starts filling again. |

Instances: `handoff<S, Ch, Capacity, Target, Push>`, a single-producer single-consumer ring
(shared clock, two threads), which proves the contract; the asynchronous converter (D16);
later, outside the charter, a jitter buffer.

**`handoff`'s fill policy (D51).** `Push` is the producer's largest push.

- `pull` delivers silence until the ring holds `Target` frames. On the pull that finds them
  it discards the oldest frames above `Target` (the consumer owns that index) and starts
  paying out. So a pull that starts sees exactly `Target`, whichever side began first and
  however early: in the sketch, 128 with the producer 0, 1, 2 and 100 periods ahead, and
  with the consumer ahead.
- A pull the ring cannot fill is an underrun: it delivers what there is, pads with silence,
  and the ring fills to the target again, with the same discard. A producer that was held
  up and then delivers its backlog at once costs one underrun and returns to `Target`.
- A push the ring cannot hold is an overrun and drops the newest frames.
- While it runs and both sides keep time, the fill a pull sees stays within one push of
  `Target`, its nominal latency: pushes and pulls of different sizes move it by up to a push
  less their common divisor, either way.
- A consumer that stalls while the producer runs finds more than `Target` + 2 `Push` frames
  at its next pull. That pull discards the oldest frames above `Target`, pays out from there
  and counts a resync, so the fill a pull sees is within one push of `Target` again (the
  audit of 2026-12-01, finding 4; the maintainer's choice of 2026-12-03, where a high-water
  trim had been deferred). The high water is two pushes above `Target`, the maintainer's
  choice of 2026-12-04: at one push, a pull late by far less than a push was resynced where
  the sizes differ (the review of that change measured 17 frames for 48-frame pushes beside
  64-frame pulls). At two, from a start or a trim made on time, a pull late by a push or
  less never is; a stall that leaves the fill at `Target` + 2 `Push` or under is not
  trimmed, a pull late after it can be, and that is the range `latency()` reports. A start
  or a trim leaves `Target` at the pull that makes it. So one made by a late pull, a late
  first pull or a consumer late by more than a push that then makes up the time, where a
  stall skips it, leaves the pulls after it short by what the late one caught, an underrun
  at worst. After an overrun the ring holds the oldest frames it kept, so what a start or a
  resync then pays out is older than the present by what was dropped.
- For the fill never to run out, `Target` is at least the largest pull, plus `Push`, less a
  number that divides every push and every pull (1 when their sizes vary); and the capacity
  holds `Target` and one push (asserted). 64-frame pushes and pulls need 64; 480-frame
  pushes beside 64-frame pulls need 512, and at 480 the sketch underruns. `serves()` is that
  arithmetic. `fed_by` asserts it at compile time with its own largest pull and a quantum
  of 1, since its pulls vary; `pull` checks only that a request is within `Target`. A
  caller that pulls by hand in one fixed block may `static_assert(serves(block, quantum))`
  itself.

`handoff`'s configuration is its template arguments, so its object is empty.

**Cores.** A junction, a mailbox, an exchange, a queue and a frame clock need lock-free 32-bit atomic operations (asserted):
ARMv7-M, ARMv8-M, Hexagon and the hosted targets have them. ARMv6-M has no exclusive access
and is out of scope until a consumer needs it, and then through one port hook the integrator
supplies. Each shared word is a word of its own, and a counter with one writer is a load and
a store.

`feeding(junction, junction_state, chain, state, workspace, in)` runs a chain and pushes
what it wrote. `fed_by(junction, junction_state, chain, state, workspace, out)` fills `out`
exactly, pulling what the chain needs in at most one pull (D52): none when the holdover
covers the request, and otherwise a size that varies from request to request (behind a
128-frame block stage, 64-frame requests pull 128, none, 128, none; behind a chain by 4,
102-frame requests pull 26, 25, 26, 25). SampleRateTap's asynchronous converter was driven
with those patterns and behaves under each as under a regular pull of the same size,
provided its ring is sized for the largest pull (`docs/audits/2026-11-25-plan-folded.md`,
"Measured after the audit"); CF runs it again on catenae's own contracts. Each has its own memory in the same
two parts as a chain's (`feeding_state<Chain>` and `feeding_workspace<Chain>` likewise):
`fed_by_state<Chain>` holds the chain's state, the holdover (D35)
and `starved`, the count of input frames the junction supplied as silence, which is how an
underrun is seen, since `fed_by` always returns the frames asked for;
`fed_by_workspace<Chain, MaxRequest>` holds the chain's workspace and the staging for one
pull, and publishes its size as the largest pull: the largest request plus the chain's
`max_shortfall` and `max_lead`, at the chain's input rate. A request above `MaxRequest` is
a boundary failure, and a junction whose `serves()` is false for that largest pull does not
compile. There is no `|` across a junction: the thread boundary
stays visible in the caller's code. Latency across a junction composes as nominal only.

A junction is instantiated at its full channel count and is never fanned out per channel
(D42): each mono instance would have its own fill, and for `async` its own clock estimate.

### 6.2 Analyzers (D11)

Read through `analyzer_traits<T>`.

| Member | Meaning |
|---|---|
| `input_port` | What it reads; it has no output port, and takes no backing, no control and no key. |
| `hop_frames`, `window_frames` | A result every `hop_frames`, at least 1, over the last `window_frames`. |
| `state`, `reset(state&) const` | As a stage's. |
| `analyze(state&, in) const` | Trusted, as a stage's `run`. |
| `result_type`, `result(const state&)` | The latest result: a value, or a view of storage in the state. |
| `results_ready(const state&)` | How many results have completed since reset: a running 32-bit count that wraps. The reader keeps the last count it saw and takes the difference, so reading changes nothing in the state. |

A public type named as a stage's backing, `controls` or `key_port` does not compile, each with its
own message, since a tap would leave it unused. An analyzer's results are the same bits under any
split of its input, and the generic tests that hold one to that and to its count, its rest and its
reading are in the test support a library built on catenae is offered (`docs/contracts/outside.md`).

`tap<Ch, Analyzer>` is the stage that holds one and passes its input through, 1:1, in place,
with no latency. Its part of a chain's state is reached with `stage_state<I>(state)`
(section 4). Results are read on the chain's thread and leave it through a mailbox; a result
that is a view is copied into a reading that owns its data before it is posted.

### 6.3 Mailboxes (D44)

| Member | Meaning |
|---|---|
| `post(value)` | Exactly one thread. Never waits. A value never collected is replaced by the newer one. |
| `take(apply)` | Exactly one other thread. If a value has arrived since the last take, calls `apply(value)` and returns true. Never waits. |
| `reset()` | Empties it. Only while neither side is running. |
| `T` | Trivially copyable and trivially destructible (asserted): a design, a level, a reading. It owns everything it refers to: no pointer, span or view inside it. The compiler cannot check that. |

Three slots and one atomic word: each side owns a slot and swaps it with the middle one, so
a value is never read while it is written. A post constructs its value in the poster's slot
(assignment could not begin the lifetime of a type with no trivial default constructor,
which a design is). A mailbox is an object with a constant constructor, not a state: it
starts empty, and a static one is in `.bss`.

A stage's setter is not synchronised. On the thread that runs the chain it is called between
calls; from any other thread the value is posted and the audio thread applies it at the top
of a call.

A table design is held by view, so a mailbox carries no such design. It is replaced at run time in
one of two ways. A type that owns the table's words, as `filter_bank_table` does, crosses whole: the
audio thread copies what it takes into storage of its own, makes the design over that storage and
sets it, all between two calls, and nothing is acknowledged, since the control thread never writes
what the design views. Or the table stays where it was written and an *exchange* hands the design over,
where the stage answers `settled(state)`, as `fft_fir` does.

An *exchange* (`exchange<T>`, `catenae/exchange.h`, `docs/contracts/exchange.md`, D74) carries a
design that holds a view, the one kind a mailbox refuses, from a control thread to the audio thread,
and says when a table may be written again: once a design posted after the one that views it has been
taken and every state that runs through the stage has settled on that one. It is two of the
mailbox's triple buffers, a design with its 64-bit generation one way and a generation the other, so
it is an object with a constant constructor as a mailbox is, and no call waits.

| Member | Meaning |
|---|---|
| `post(design)`, `retired(g)` | Exactly one thread, the control thread. Hands a design over and returns its generation; whether the table of generation `g` may be written, where no later design views it. |
| `take_into(stage, states...)` | Exactly one other thread, the audio thread, between runs: sets the design that waits, and retires the older ones where every state named answers `settled(state)`, which is asked of the stage and is no part of its contract (section 3). |
| `exchange_slots<N>` | The control thread's record of its N tables: `writable_slot()`, or `none`; `post()`, through which every design of one goes; and `reset()` of both. Two are enough. |

**Assumptions of use.** A junction, a mailbox, an exchange and a queue each assume one thread per side,
where an interrupt handler counts as a thread, and a frame clock one writer and any number of
readers. A violation is a data race no check can see, so each is verified under the thread
sanitizer, on real weakly ordered hardware, and on a bare-metal leg where a timer interrupt is
the poster and the producer, a UART's receive interrupt a queue's producer, and a timer interrupt
an exchange's audio side and a frame clock's (section 7.3).

### 6.4 Generators (D55)

Read through `generator_traits<T>`.

| Member | Meaning |
|---|---|
| `output_port` | What it writes; it has no input port, and a control port is not one. |
| `state`, `reset(state&) const` or `rests_at_zero` | As a stage's. |
| `generate(state&, out) const` | Fills all of `out` with the next frames. Trusted, as a stage's `run`. A generator with controls has none of this form. |
| `controls` | Its control ports (D61), each of a unit of its own, in the order `generate` takes their views; none where it has no such member. |
| `generate(state&, out, c...) const`, `generate_held(state&, out) const` | With controls: the frames with each control's view after `out`, and with every control held at its last value or its rest, which the design says. The held form is what a flush runs. |

A generator has no count members: it writes what it is asked for, so `outputs_for` is the
request. `emit<Ch, Generator>` is the stage that holds one and discards its input, 1:1, in
place, with no latency and no tail; `inject<Ch, Generator, Block>` adds the generator's
frames to its input, a block at a time through its workspace. Each carries its generator's
controls as its own, its `run` taking each view after `out` and its `run_held` calling
`generate_held`; with a generator that has none, neither has a `controls` member. A chain
headed by an `emit` and in place is run as `process(memory, buffer, buffer)`.

The test signals, each stated as numbers on its card:

| Generator | Signal | Its numbers |
|---|---|---|
| `tone` | a sine on every channel | a 32-bit phase that wraps, so no drift; the frequency a multiple of 2^-32 of the rate; no sample above the amplitude; what is not the tone 140 dB below it in `float` |
| `noise` | uniform white noise, a generator a channel | every sample inside the amplitude, mean 0, RMS amplitude / sqrt(3), crest factor 4.77 dB |
| `pink_noise` | 3.01 dB an octave from `low_edge` to Nyquist, at a design's RMS and crest factor | within 0.07 dB of the slope; the crest factor 3 to 12 dB by a clip at the Gaussian's level, held to 0.1 dB; what the clip costs the spectrum stated per crest factor |
| `impulse_train` | one sample every `period` frames, or one only | exact |

The pink noise's sections are a ladder of first-order sections a factor of 4 apart (Keshner,
"1/f Noise", Proc. IEEE 70(3), 1982; Plaszczynski, "Generating long streams of 1/f^alpha
noise", Fluct. Noise Lett. 7, R1-R13, 2007) under two sections fitted so the slope holds to the
Nyquist frequency; `Sections`, a template argument, sets how low the slope reaches. A low
crest factor is what a loudspeaker or amplifier test asks of a noise: clipped pink noise at 6
to 12 dB is the usual stimulus. The standards that name a figure were not read for this, so
none is cited and the generator takes the number. The clip is last because a filter after it
raises the crest factor again.

### 6.5 Queues (D69)

A *queue* carries every item, in order, from one thread to one other (`docs/contracts/queue.md`):
MIDI's packets from a receive interrupt to the audio thread, a control thread's events. Where a
mailbox carries a state and the newest value wins, a queue keeps each item until it is taken.
It joins no chain, so it is not a junction.

| Member | Meaning |
|---|---|
| `queue<T, Capacity>` | The configuration, empty. `Capacity` is a power of two, at least 1 and at most 2^31. |
| `state` | The ring and three 32-bit words, the producer's count of items kept and of items dropped and the consumer's of items taken. A plain aggregate, empty when all zero. |
| `push(state, item)` | Exactly one thread, the producer. Keeps the item and returns true, or, when the queue is full, writes nothing, counts a drop and returns false. Never waits. |
| `front(state)`, `pop(state)` | Exactly one other thread, the consumer. The oldest item or null, then that item taken. Never waits. A `pop` follows a `front` that gave an item, once for that item; nothing checks it (CAT-QUEUE-007). |
| `dropped(state)` | Either thread: the drops so far, modulo 2^32, never cleared. |
| `T` | Trivially copyable and trivially default constructible (each asserted by a message of its own), owning everything it refers to; a `T` that says it holds a view does not compile. |

It is Lamport's queue of one producer and one consumer (*ACM TOPLAS* 5(2), 1983, section 3.4):
a ring and two counts that wrap, the producer publishing its count with release after it writes
a slot and the consumer its own with release after it reads one, each loading the other's with
acquire. Where Lamport's producer waits for room, a push drops its item, and the branch that
drops writes no slot. Its words are plain 32-bit words through the library's atomic operations,
as a junction's are. One thread per side is its assumption of use, as a mailbox's is.

A *frame clock* (`catenae/frame_clock.h`, the same page) stamps an item with the frame it arrived
in. The audio side alone writes it: `begin(ticks)` as a buffer begins publishes the buffer's first
frame with the reading of a counter the caller names, and `end(frames)` counts its frames. Any
number of producers read it: `stamp(ticks)` turns a reading into its frame by the ratio of ticks to
frames its spec states as two integers, floor(since d / n) after the latest buffer's start, exact
over the counter's 2^32 ticks with no division, and a reading taken before that start is a frame of
the buffer before. Its state is 24 bytes, two slots and a count of buffers published that names the
latest, read as a seqlock by release and acquire on the words themselves: a producer reads the
count, the slot and the count again, and reads again only while a buffer is published under it, so
it is lock-free and not wait-free. A packet is applied `latency_frames` after its stamp, a latency
of 1 to 2^31 - 1 frames. One writer and a reading less than 2^31 ticks after the latest buffer's
start or at most 2^31 before it are its assumptions of use. MIDI's packets come from
`catenae/midi.h`: `byte_parser` turns MIDI 1.0's bytes into Universal MIDI Packets and
`translator` the MIDI 1.0 protocol's channel voice into the MIDI 2.0 protocol's, each compiled
once and run where the bytes arrive.

## 7. The build

### 7.1 What is a header and what is compiled (D4)

| Parameterized on | Where | Examples |
|---|---|---|
| A compile-time number measured to matter (channel count, section count, ratio, block length), or a loop that must inline into a per-sample loop | Header template | Stages, the chain and its combinators, `feeding` / `fed_by`, the FIR dot kernels, the biquad block kernel, `span`, `mailbox`, the traits |
| Only the storage type (`float`, `double`, `int16_t`, `int32_t`) and sizes passed at run time | Compiled, explicitly instantiated for the four | The FFT engines, bulk `pack` / `unpack`, the analysis instruments |
| Nothing | Compiled | The designers (Kaiser, Nyquist, Butterworth, biquad), which are design-time arithmetic in `double`; the scan of a group delay that the recursive designers share, in `float` where `svf`'s designer works in it (what it scans, the response of held words, is a header's, `catenae/response.h` over a private kernel, so a constant expression can read a design), and the scan of a caller's own rows over it, `src/rows_scan.h`, with what those rows are guarded by, `src/biquad_rows.cpp`; `svf`'s designer, the crossover's and the filter bank's, compiled for `float` and for `double` and working in each (D58, D76); the asynchronous converter's servo, which does not depend on the storage type (section 12) |

- **One definition per image.** A compiled FFT has one back end per library build, and a
  class that embeds one needs no tag written on it: the headers that hold a transform declare
  in the FFT inline namespace of section 3.4, which carries the choice.
- **The numeric contract is the library's.** The compiled core is built with catenae's own
  contraction policy, so its bit pins hold whatever the consumer passes.
- **ROM.** Compiled code is one copy, built with `-ffunction-sections -fdata-sections`, and
  dropped when unused. Design code need not link at all when a design is a table. Each
  component that could go either way gets a size probe in both forms on the embedded
  targets, and this table is corrected where a probe disagrees.
- **Template code is kept flat** by putting storage in the template and arithmetic in a
  kernel that takes spans, so two sizes of one stage share their code. The tail computation
  is the exception that stays a header template: it is sized by the section count
  (section 3.3).

### 7.2 FFT back ends (D28, D48)

| Back end | Sample types | Where | How it arrives |
|---|---|---|---|
| catenae's own floating engine (DspTap's srdif engine, ported), at C4; at CM (D60) also the lengths 2^k times 3, 5 or 15, a multiple of 8, from 24 to 2^20 (constant tables to 16384), by a radix-3, 5 or 15 pass ahead of the same kernel | `float`, `double` | everywhere; the default | source here |
| catenae's own fixed-point engine (DspTap's, ported: the fixed-scaling forward and inverse, and the block-floating inverse for Q31), at C6 | Q15, Q31 | everywhere; the default | source here |
| CMSIS-DSP | `float` for Helium first; Q15 and Q31 at C6; a Neon adapter is separate and waits for a consumer | Arm, opt-in | the consumer's copy, as a CMake target that carries its include directories and compile definitions; CI fetches one pinned release |
| vDSP | `float` first | Apple, opt-in | the system framework |

- **Own engines are the reference**: the only FFT code in the repository and the ones whose
  output bits are pinned. A back end re-presents the same contract within a stated tolerance
  of the `double` engine, proven by a parity battery on the leg that has the hardware.
- **The interface is fixed at C4 for all four types**: `fft_plan<S>`, `fft_tables<S, N>`,
  the build options, the spectrum's format as a function of the length, and the inverse's
  exponent as a value `istft` receives and nothing else does, with the fixed-point types
  declared and unimplemented until C6.
- **Tables are constant.** `fft_tables<S, N>` is in ROM and shared by every transform of
  that length (generated where C++17 cannot evaluate it); the workspace handed to a
  transform is scratch only.
- **One back end per sample type**, each option a choice from a validated list, all
  defaulting to `own`: `CATENAE_FFT_F32` (`own`, `cmsis`, `vdsp`, `none`), `CATENAE_FFT_F64`
  (`own`, `vdsp`, `none`), `CATENAE_FFT_Q15` and `CATENAE_FFT_Q31` (`own`, `cmsis`, `none`).
  `none` leaves that type's FFT out of the build, and a stage that needs it fails to compile
  with a message naming the option. The choices are in `catenae/config.h` and the
  transforms' inline namespace of section 3.4.
- **No silent fallback.** A length outside a back end's range fails to compile where it is a
  template argument and is a `status` from `make()` where it is not.
- **Not vendored**, because an embedded consumer nearly always has CMSIS-DSP already and a
  second copy would define the same symbols. The adapter is compiled with the consumer's
  CMSIS-DSP configuration macros (its structures change layout with them), `static_assert`s
  the size of the instance structures, and states a tested version window: v1.18.0, with
  CMSIS_6 v6.4.0 (`scripts/fetch_cmsis.sh`). CMSIS-DSP declares no version to assert (its
  header says V1.10.0 and its repository's pack 0.0.0), so the sizes stand for it (C6).
- **What each produces, and so what its adapter does:**

  | Back end | Output | Lengths | To be handled |
  |---|---|---|---|
  | CMSIS-DSP `float` | N floats, the Nyquist bin's real part in bin 0's imaginary slot; exp(-i) | 32 to 4096 | Overwrites its input. Fix up bins 0 and N/2. |
  | CMSIS-DSP Q15, Q31 | Halved at every stage, so the output's Q format depends on the length (Q15: 6.10 at 32 to 14.2 at 8192). No block-floating mode. | 32 to 8192 | Scalar builds write 2N values. Q15's format equals catenae's fixed policy; Q31's differs by one bit, taken from the input, since its DC and Nyquist wrap at full scale. Built for Helium, its Q15 forward overflows past half scale where N/2 is a power of 4 and its Q31 inverse ends in a saturating shift: there the Q15 input is halved and its output doubled, and the Q31 spectrum halved, e = log2 N + 1 (C6). Its Q31 round trip is fixed scaling both ways, measured at C6 and stated as that back end's floor (section 5.2). |
  | vDSP | Split complex, exp(-i), forward scaled by 2, DC and Nyquist packed together | powers of two; 4 to 65536 here | Its setup allocates (a recorded exception to D22, on Apple hosts): one per format, of the longest length, made at load and shared read-only (C6). Its workspace has an alignment requirement: each half 32 bytes past a 64-byte boundary, where it picks its accurate kernel. Its double floors are its own (section 5.2), measured at C6 on Apple Silicon: the FFT FIR's 1.11e-15 of full scale and the STFT pair's 1.44e-15, where the own engine's are 3.2e-16 and 8.9e-16. |

- **Not planned:** FFTW (GPL); HVX, until a consumer needs it.

### 7.3 Warnings, errors and sanitizers (D31)

Each set is `-Werror` (`/WX`) on every CI leg.

| Compiler | Flags |
|---|---|
| GCC (hosted and `arm-none-eabi`) | `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Warith-conversion -Wdouble-promotion -Wfloat-equal -Wold-style-cast -Wuseless-cast -Wcast-align=strict -Wcast-qual -Wundef -Wnull-dereference -Wformat=2 -Wimplicit-fallthrough -Wswitch-enum -Wduplicated-cond -Wduplicated-branches -Wlogical-op -Wmissing-declarations -Wredundant-decls -Wzero-as-null-pointer-constant -Wextra-semi -Wvla`, and `-Wstack-usage=` at each target's stack ceiling |
| Clang (hosted, Apple, Hexagon) | `-Weverything` less a written list with a reason per entry, starting as: the C++98 compatibility groups; `-Wpadded`; `-Wunsafe-buffer-usage` (it fires inside `span` and on every indexed kernel loop); `-Wswitch-default` (it contradicts `-Wswitch-enum`, which is kept); `-Wglobal-constructors` and `-Wexit-time-destructors` where a test framework needs them off |
| MSVC | `/W4 /permissive-`, with the conversion and shadowing warnings raised to errors |

- **Shadowing.** A local, a parameter or a capture never hides a member, an enclosing local
  or a global. Public value types have unprefixed fields (`ratio{up, down}`), so parameters
  take a different word, and the warning enforces it. A member cannot have its type's name:
  hence `rate_ratio`, `wire_port` with formats in `wire`, and `report()` beside `status`.
- **Double promotion** catches a stray `double` at compile time. It cannot see an explicit
  cast, so a link-stage gate does (D36). It runs on named probe images, one per `float`
  stage family, each an audio path built from table designs only, or with a designer that
  works in `float` (`svf_design`'s, D58, the one such): the linked, garbage-collected image
  may contain none of a listed set of software-double and `double` `libm` symbols. An image
  that links a designer in `double` is outside the gate by definition, and since the
  designers are in the compiled core, linking one is itself visible as a symbol.
  The first probe is C1's.
- **Conversions.** `-Warith-conversion` is what reports `int16_t = int16_t + int16_t`; Clang
  has no equivalent, so that case rests on the GCC legs and the sanitizer. Conversions
  between fixed-width types and `int`, `long`, `size_t` go through one named helper.
- **Float equality** goes through one named helper, so each exact comparison is deliberate.
- **A consumer's view.** Each public header is compiled alone under each compiler's set.
  MSVC compiles them all once more with no option of catenae's but the policy on exceptions, as a
  project of a reader's does by default: `/permissive-` is catenae's set's and not the compiler's.
  The promise is: clean under those sets, with Clang's exclusion list published. catenae's
  headers are never marked as system headers; third-party ones are.
- **Warnings as errors is the default where catenae is the project being built and off where
  it is consumed**, so a newer compiler cannot break a consumer on a released version.
- **A suppression is a deviation**: a diagnostic pragma or a `NOLINT` cites an entry in the
  deviation log, and CI counts them against it.
- **Sanitizers.** One hosted leg runs the battery under the address and undefined-behaviour
  sanitizers at `-std=c++17` (a later standard defines shifts that C++17 does not). Every
  junction, the mailbox, the exchange, the queue and the frame clock run under the thread sanitizer, and under stress on real weakly
  ordered hardware (an arm64 runner): x86 cannot reorder as Arm does and QEMU does not help
  with ordering. One bare-metal QEMU test makes a timer interrupt the poster and the
  producer against the main loop, another the exchange's audio side, another a UART's receive interrupt a queue's producer, and a
  fourth a timer interrupt the frame clock's audio side over a reader on the main loop, run with
  every instruction a translation block of its own (`-accel tcg,one-insn-per-tb=on`), since QEMU
  takes an interrupt only between two blocks; these are the single-core deployments the
  assumption of use describes. A third hosted leg runs the battery under Clang's realtime sanitizer (Clang 20,
  `-DCATENAE_REALTIME_SANITIZER=ON`): the generic harness makes each stage's `run`, each analyzer's
  `analyze` and the junctions', the mailbox's, the exchange's and the queue's tests their audio-side calls through a test function marked
  nonblocking, and the sanitizer stops at any allocation, lock or blocking system call they
  reach, inside the library or below it. It sees only the paths the battery runs, and only on a
  hosted target. Its compile-time counterpart, `-Wfunction-effects`, is off in that build alone,
  since the compiled core's entry points carry no attribute. The lifetime rule of the triple buffer a mailbox and an exchange hold (a post constructs with placement new; a take
  reads through `std::launder`) is seen by no sanitizer and cannot be evaluated in a
  constant expression at any standard D2 allows, so it is a stated requirement with an
  identifier, a deviation-log entry, and a script that rejects an assignment into a slot.
- **`clang-tidy`** findings are errors, with a per-function complexity ceiling among them. It
  checks the case of names; scripts in the same job check D30's prefix rule and D40's guards.
  The Tap rule that requires `k_` on every constant is switched off: `clang-tidy` cannot
  tell a public constant from a private one, and D30's script replaces it.
- **Stack.** `-Wstack-usage=` is a per-function frame limit, with a written list of the
  functions it admits above it (a design's `make()`); the whole-path ceilings are the size
  probes' (section 8).
- **Shifts.** A right shift of a negative value is implementation-defined in C++17, a left
  shift of one is undefined, and an out-of-range unsigned-to-signed conversion is
  implementation-defined. Every shift of a signed value goes through one helper, a script
  rejects a raw one elsewhere, and a compile-time test evaluates the helpers with negative
  operands.
- **Constructs to avoid**, valid in C++17 and different later: an aggregate with a
  user-declared constructor, `[=]` capturing `this`, a default-initialised `std::atomic`
  (which is why a junction's state holds plain words, section 6.1, and the triple buffer's atomic
  has an initialiser),
  compound assignment to a `volatile`, arithmetic between different enumerations, an
  unqualified call with explicit template arguments.

### 7.4 Build systems (D26)

The library is always built from source in the consumer's build, with the consumer's target
flags, and never shipped prebuilt.

- **CMake**: the reference. `add_subdirectory`, one target.
- **waf**: a maintained `wscript`, built and tested in CI from C0a.
- **Zephyr**: a module file and Kconfig over the CMake build, when a consumer needs it; it
  uses Zephyr's CMSIS-DSP module.
- **Anything else**: one amalgamated `catenae.cpp` generated in CI, with a default
  `catenae/config.h` beside it. One CI leg builds and runs the battery against it, bit pins
  included. No compiler honours a contraction pragma reliably, so the amalgamation cannot
  carry the library's contraction policy: the flag is an assumption of use there.

### 7.5 The C ABI's manifest (D45)

The principle is D45's; the form below is tried at CF and fixed at C6.

- **One list, expanded twice.** The manifest is an X-macro header that both the C header and
  the C++ definitions expand, so no generator and no step that reads a built object is
  needed in any of the three build systems. The capacities it declares are checked by
  `static_assert` where the definitions are compiled.
- **Sizes are per target.** A state's size and alignment differ between targets (the
  overdrive state's are not the same on x86-64 and on a Cortex-M33), so each entry exports
  both, and the C header's storage macro carries the alignment, not a bare size.
- **An entry's storage is a state and a workspace** (D50), each exported with its size and
  alignment. Entries of one chain type that run on one thread may share a workspace, and
  the manifest says which do.
- **`init` is `reset`, and it checks.** Each entry exports
  `init(configuration, configuration_size, state, state_size)`, which returns a status: C
  names do not carry the inline namespaces of section 3.4, so this is where a header built
  for another target, level or back end is caught, at run time.
- **Wrappers return a status.** A wrong size from a C or Python caller is a status, not the
  handler: a notebook kernel must survive it.
- **What an entry fixes.** Type-level choices only: the stage or junction type, the format,
  the channel count, the design types, the capacities. A parameter is an exported setter; a
  design that is a number is an exported `make()`.
- **One shared target**, `catenae_c`, in CMake only, for tests and notebooks; waf and the
  amalgamation build the same file statically. The manifest is written per notebook, not for
  parity with SampleRateTap's handle-based C ABIs, and CF states its count and build time.
- **Fixed at C6** (`capi/`, its reference `docs/contracts/c_abi.md`): six kinds of row, a
  chain, a junction (its push, pull and report), a maker, a design made into the caller's
  table (with the table's and its scratch's capacities), a setter, and a reader of values in
  the state; a section of rows per notebook, fourteen of them; each capacity this target's size
  in whole 64-byte lines, alignment 16; a configuration given at exactly its size, other storage
  at least its own; `catenae_c_manifest()` describing the rows to a binding, which the
  notebooks' bridge (`notebooks/catenae_py.py`) reads; and the shared target's exports pinned
  by `capi/exports.txt`, 343 functions for 60 entries at C6, with a C11 consumer beside the
  battery (`tests/capi/`). A seventh kind came with `svf`'s cutoff at signal rate (D61): a
  chain whose stage takes a control, its `process` taking each control's values and count after
  the output, a count that is not the call's frames the status `CATENAE_C_CONTROL_LENGTH` (10).
  An eighth came with the key (D65): a chain whose stage takes a key, its values and their count
  after the output, a count that is not the call's frames times the key's channels the status
  `CATENAE_C_KEY_LENGTH` (11). A ninth came with the backing (D67): a chain that holds one, its
  `init` taking each backing's values and their count after the state, a count short of the
  configuration's the status `CATENAE_C_BACKING_LENGTH` (12), and `backing_sizes` writing each
  size for a configuration, so a caller allocates after it makes one. A tenth came with the
  feedback delay (D68): a chain that holds a backing and whose stage takes a control, its `init`
  the ninth's and its `process` the seventh's. An eleventh came with the MIDI queue (D69): a
  chain driven by a queue and a handler given as a C function, the helper reached from C, a call
  longer than the frame clock's latency the status `CATENAE_C_CALL_ABOVE_LATENCY` (13). A twelfth
  came with the cancellers' library (D71): an entry's event, `E(name, event)`, which takes the
  configuration and the state, checked as `init` checks them, and calls the entry's event on the
  state between calls; catenae's own manifest has none, and the consumer's project pins it.

## 8. MISRA C++:2023 and ASIL B (D23)

MISRA C++:2023 is written for C++17. ISO 26262 does not certify a library on its own: a
component is developed as a safety element out of context and the integrator's safety case
takes it from there. catenae is built so that this is possible and cheap.

**Designed in from the first code:**

- No exceptions, no RTTI, no heap, no recursion; every loop bounded by a number the contract
  states.
- No undefined or implementation-defined behaviour relied on: fixed-width types, no signed
  overflow, spans in place of pointer arithmetic in every interface, the shift helper.
- Every contract point is a requirement with an identifier (`CAT-STAGE-007`), and the test
  that pins it cites the identifier.
- Cost is measured and gated: the ratchet's largest single call and the stack ceilings are
  per-stage numbers. They are the largest observed over stated workloads, not a proven worst
  case, and the contract calls them that.
- An assumptions-of-use register (`docs/assumptions.md`, each with an identifier): what the
  library requires of its integrator and cannot check, or checks only at the `audit` level.
  One thread per side of a junction, a mailbox, an exchange or a queue, and one writer of a frame clock; a
  state is reset before its first
  `process`, and afterwards only between calls on the thread that runs the chain; a
  workspace is used by one thread at a time; a value posted to a mailbox or a queue owns what it refers to; a
  junction's configuration does not change while either side runs; a caller that pushes
  and pulls a `handoff` by hand in fixed blocks has checked `serves()` for them (the library
  asserts it where it makes the pull); no aliasing of `in` and `out` unless
  `is_in_place`; the host's flush-to-zero setting; the handler does not return; a setter is
  called between calls; the amalgamation is built with contraction off.
- A deviation log. Its opening entries, from public summaries of the guidelines and
  unverified against the text: compiler extensions (`restrict`, inlining control, reading
  the floating-point control register, `CATENAE_CONSTINIT`, the atomic operations on a
  junction's plain words), which go in one header so that each is one deviation; `memcpy`-based
  bit casts, the compiler's bit cast where a constant expression reads a float's bits (DEV-022),
  and the `memset` behind `rests_at_zero`; the
  signed right shift; guard-clause early returns against a single exit point;
  `-Wunsafe-buffer-usage` off; vDSP's allocation; static storage for states, configurations,
  workspaces, mailboxes and exchanges, with a caller's arena as the alternative the guide shows; the
  implicit conversions that `span` and `expected` need to have the standard's interface;
  the placement new and `std::launder` in the triple buffer of a mailbox and an exchange; the two members `stage_traits` looks
  for in order to insist that a stage declares exactly one way to rest.
- Each junction, the mailbox, the exchange, the queue and the frame clock carries a requirement that states its memory orders and the
  argument for them, since the guidelines say nothing a reviewer could check them against.
- A complexity ceiling per function, kernels included; each requirement states its equivalence
  classes and boundary values; a change to a contract header or a kernel is reviewed with a
  retained record.
- **What `main` holds has passed, and its evidence is kept** (the maintainer's choices of
  2026-12-08). `ci.yml`, `style.yml` and `docs.yml` each end with a gate job that passes only
  when every other job of its workflow passed or was skipped by its own condition: the one check
  of each that a protected `main` would require. `main` is not protected for now (the
  maintainer's choice the same day), so a change reaching it through a pull request whose three
  gates passed is a convention, not a setting. The protection, when it is applied, takes a
  change through a pull request alone, requires the three gates, and refuses a force-push and
  the branch's deletion; GitHub does not let a pull request's author approve it, so it requires
  no approval count, and the record of review is the merge and the audits. A baseline is a dated tag, `baseline-YYYY-MM-DD`,
  on a commit of `main` whose gates passed, with a release carrying that commit's test results
  (JUnit), the bench record and the site's build, which outlive the 90 days GitHub keeps an
  artifact; the version stays 0.0.0 until the maintainer releases. An audit's finding not yet
  done is an issue that links to its record: the audit stays the finding's home, the issue its
  status.
- **What is tested is what ships.** The battery runs at both check levels. Coverage is
  measured on the configuration that ships (`boundary`, optimised). The configuration space
  is finite and written down, and CI names the combinations it runs. Every leg runs `boundary`
  on every pull request and push to `main`, and `audit` too on five (Linux GCC and Clang, MSVC,
  the address and undefined-behaviour sanitizers, the Cortex-M55); every other leg runs `audit`
  nightly, as are C++20 and 23 built; a pull request runs waf on Linux GCC alone, a push on every
  hosted leg (the maintainer's choices of 2026-12-10 and, for the audit level, 2026-12-18;
  `CLAUDE.md` lists the combinations).

**In CI from C0a:** statement and branch coverage of the compiled core and of each
instantiation the battery makes; `clang-tidy` and warnings as errors. These approximate a
MISRA checker; they are not one.

**Deferred until a requirement arrives:** a checker for the 2023 edition, the
guideline-by-guideline matrix, a safety plan, a safety manual, an assessment.

The MISRA document is licensed and was not to hand when this was written. No rule is quoted
or numbered here; this section is checked against the text when a copy is available.

## 9. What the code looks like

Sections 9.1 to 9.4, the bare and steady forms of 9.5 on a stand-in block stage, the pull of
9.6 and the junction are in `docs/sketches/config-state/`, which compiles without a warning
on GCC 13 and Clang 18 at C++17, 20 and 23 and runs; every Cortex-M33 number in a table's
last column here is printed by its `measure.sh` (`-Os`), and every behaviour quoted by its
`verify.sh`. Its README lists what it does not cover: the traits
headers, latency and `parallel`, `flush`, in-place buffer sharing, `with_block`,
`oversample`, `feeding`, analyzers, and every port but interleaved `float`. Those are shown
here as they will be written and are first compiled at the milestone that delivers them.
The sketch has one sample type, so its `gain<2>` is the library's `gain<float, 2>`: a library
stage names its sample type first (D24). The sketch's `gain` has a
setter of its own, `set_level()`, as the listings below show it; the library's is configured
with a `gain_design<S>` through `set_design()`, the one setter every stage has (section 3.3),
and the store is the same.

### 9.1 A stage: configuration, state, and a parameter that changes

A fixed gain needs no class: it is `map<>` with a multiplication.

```cpp
struct times {
    float factor;
    constexpr float operator()(float x) const noexcept { return x * factor; }
};

constexpr auto trim = chain(map<2, times>{times{0.5f}});
```

A gain worth a class changes level without a click. The level and the ramp length are
configuration; where the ramp has got to is state. At rest it is at its level, not at zero,
so it is one of the stages that writes its own `reset`.

```cpp
template <std::size_t Ch>
class gain {
  public:
    using input_port  = port<float, Ch>;
    using output_port = port<float, Ch>;
    static constexpr ratio       rate_ratio{1, 1};
    static constexpr std::size_t input_group = 1;        // it keeps pace frame by frame:
    static constexpr ratio       max_shortfall{0, 1};    // never behind,
    static constexpr ratio       max_lead{0, 1};         // never ahead,
    static constexpr std::size_t output_quantum = 1;     // a frame at a time

    struct state {
        float         current;    // the level being applied now
        float         goal;       // the level the ramp is heading for
        float         step;       // per frame, while a ramp runs
        std::uint32_t remaining;  // frames of ramp left
    };
    using workspace = no_workspace;

    constexpr gain(float level, std::uint32_t ramp_frames) noexcept;

    constexpr float level() const noexcept { return m_level; }
    constexpr void  set_level(float level) noexcept { m_level = level; }   // a ramp, from the next run()

    void reset(state& st) const noexcept {    // at the level, with no ramp running
        st.current   = m_level;
        st.goal      = m_level;
        st.step      = 0.0f;
        st.remaining = 0;
    }

    std::size_t run(state& st, workspace&, span<const float> in, span<float> out) const noexcept;

    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept { return n; }
    static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept { return n; }
    static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept { return k; }

  private:
    float         m_level;
    std::uint32_t m_ramp_frames;
};
```

`gain`'s requirements, the ramp's formula, its chunking, its fixed point and the jump from a
level that is not finite among them, are CAT-GAIN-001 to CAT-GAIN-009 (`requirements/gain.sdoc`).

This listing and the next are excerpts. A whole stage also declares `is_in_place`,
`has_exact_latency` with `exact_latency`, `latency()` and its tails (section 3.2), which the
sketch does not have; `stage_traits` reports each one that is missing.

**Algorithms or loops.** A stage that maps each sample on its own (`map`, `convert`, a fill)
uses a standard algorithm: no index to get wrong, and `std::transform` may write over its
input. A kernel with state carried between samples or a pattern across channels (a biquad,
an FIR dot product, the ramp above) is a plain indexed loop in a kernel function, which is
also the seam for a vector back end. The ratchet confirms on every target that the algorithm
form counts the same as the loop, and nothing meant for compile-time evaluation uses one
(the standard algorithms are not `constexpr` before C++20).

### 9.2 A design: a low-pass filter

```cpp
template <typename S>
class lowpass_design {
  public:
    static expected<lowpass_design, status> make(double cutoff) noexcept;   // may fail; double, tan
    static constexpr lowpass_design from_table(const std::array<S, 5>& coefficients,
                                               float latency_frames) noexcept;   // checked: poles inside the unit circle

    constexpr const std::array<S, 5>& coefficients() const noexcept;        // already in S
    constexpr float                   nominal_latency() const noexcept;     // a stored number
};

template <std::size_t Ch>
class lowpass {
  public:
    static constexpr bool rests_at_zero = true;   // an empty history: no reset to write

    struct state {
        std::array<std::array<float, 2>, Ch> z;   // the filter's history, per channel
    };

    explicit constexpr lowpass(const lowpass_design<float>& design) noexcept;
    constexpr void set_design(const lowpass_design<float>& design) noexcept;   // cannot fail

    std::size_t run(state& st, workspace&, span<const float> in, span<float> out) const noexcept;
};
```

```cpp
// A configuration whose parameters will change is a variable. It starts from a design that is
// a table in ROM: no designer has run and none need be linked. There is one strip, so its
// state and its workspace are kept together.
CATENAE_CONSTINIT static auto                         s_strip = lowpass<2>{k_lowpass_at_0_1} | gain<2>{1.0f, 96};
CATENAE_CONSTINIT static memory_of<decltype(s_strip)> s_strip_memory;

s_strip.reset(s_strip_memory.state);                          // once, before the first callback
static_cast<void>(s_strip.process(s_strip_memory, in, out));  // the audio callback

// A new cutoff, off the audio path: design it (this can fail), then hand it over (this cannot).
const auto retuned = lowpass_design<float>::make(0.02);
if (retuned) {
    s_strip.stage<0>().set_design(*retuned);
}
s_strip.stage<1>().set_level(0.25f);                          // ramps over 96 frames
```

| The strip | |
|---|---:|
| Its configuration (`.data`) | 32 bytes |
| Its state (`.bss`) | 36 bytes |
| Its workspace (`.bss`; the sketch does not share a buffer along in-place stages, the library does) | 516 bytes |
| `reset` | 48 bytes of code, 8 bytes of stack |
| Start-up code for any of it, at C++17, 20 and 23 | none |
| The callback's own frame; the static worst case down its call path | 40 bytes; 96 bytes |
| A linked image with table designs only | 3,080 bytes of text, no software-double symbol |
| The same with `make()` reachable | 11,400 bytes of text, 21 software-double and `double`-`libm` symbols |

The audio path's file calls no software floating point; the designer's calls `tan` and
seven software-double routines and costs 8,320 bytes of flash, which an image whose designs
are all tables does not pay. A filter's redesign is a step under a live history, a
transient; smoothing it would be that stage's matter, as ramping is `gain`'s. `ramped_biquad`
is that stage (D56): the same sections, their coefficients ramped to a new design's, in every
format. `svf` (D58) is a filter of another form whose design moves, ramping its own
coefficients in every format; `biquad` steps.

### 9.3 The same changes from another thread

```cpp
static mailbox<lowpass_design<float>> s_new_design;
static mailbox<float>                 s_new_level;

// Control thread: design, then post. It never touches the chain.
const auto wider = lowpass_design<float>::make(0.2);
if (wider) {
    s_new_design.post(*wider);
}
s_new_level.post(0.9f);

// Audio thread, at the top of its callback: collect, apply, process.
s_new_design.take([](const lowpass_design<float>& d) noexcept { s_strip.stage<0>().set_design(d); });
s_new_level.take([](const float& level) noexcept { s_strip.stage<1>().set_level(level); });
static_cast<void>(s_strip.process(s_strip_memory, in, out));
```

Two threads put two million 64-byte values through a mailbox with none torn and none out of
order, clean under GCC's thread sanitizer. Cortex-M33: these two mailboxes are 84 and 24
bytes of `.bss`, and the callback's frame with both collected is 56 bytes (112 down its call
path).

### 9.4 A chain: four-times oversampling around a tanh overdrive

```cpp
struct soft_clip {
    float drive;
    float operator()(float x) const noexcept { return std::tanh(drive * x); }
};

// The configuration: a constant. The type is the topology; the object is 16 bytes (the drive,
// and a byte for each stage that has no data of its own).
constexpr auto overdrive = up2<2>{} | up2<2>{} | map<2, soft_clip>{soft_clip{4.0f}} | down2<2>{} | down2<2>{};

static_assert(decltype(overdrive)::rate_ratio == (ratio{1, 1}));
static_assert(decltype(overdrive)::is_frame_synchronous);   // up before down: n frames come back as n

// The memory. A voice is its state; the workspace is the thread's and both voices use it.
static state_of<decltype(overdrive)>     s_voice_a;
static state_of<decltype(overdrive)>     s_voice_b;
static workspace_of<decltype(overdrive)> s_overdrive_work;

void reset_voices() noexcept {                               // once, before the first callback
    overdrive.reset(s_voice_a);
    overdrive.reset(s_voice_b);
}

// Both arguments are arrays, so every size is checked by the compiler.
void audio_callback(const std::array<float, 64 * 2>& in, std::array<float, 64 * 2>& out) noexcept {
    static_cast<void>(overdrive.process(s_voice_a, s_overdrive_work, in, out));
}
```

| Cortex-M33, `-Os` | One object per chain (the first audit's mock) | Configuration, state and workspace |
|---|---:|---:|
| Flash for the chain's data | 8,180 bytes | 0 |
| The configuration (`.rodata`) | | 16 bytes |
| RAM a voice: its state (`.bss`) | 8,180 bytes | 48 bytes |
| RAM a thread: the workspace (`.bss`) | | 6,152 bytes |
| Sixteen voices | | 6,920 bytes |
| Start-up code or stack to construct it | none, or a 12 KB frame | none |
| `reset` of two voices | | 44 bytes of code, 8 bytes of stack |
| The callback's own frame; the static worst case down its call path | not measured | 40 bytes; 184 bytes, plus `tanhf` |

The first column is from different mock stages, measured in the first audit; the flash row
and the shape of the RAM rows are the comparison. With the scratch inside each state, as
the sketch was before D50, a voice was 6,184 bytes and sixteen were 98,944. The sketch's
`up2` and `down2` are toys. With linear-phase half-bands, relaxed on the inner pair as
SampleRateTap's chains are, the latency is k + 1/2 frames (18.5 and 23.5 on its chains,
from the second audit), which `oversample<4, ...>` makes whole (D39).

### 9.5 A transform-domain region, bare and steady

```cpp
// Mono. Segments of 512 frames under the Hann window, one every 128: 257 bins of
// complex<float> per frame of the spectrum.
constexpr auto gate = stft<float, 512, 128, 1>{window::hann}
                    | spectral_gate<257, 1>{k_gate_design}
                    | istft<float, 512, 128, 1>{window::hann};

//   stft:          port<float, 1>           ->  spectrum<float, 1, 257>
//   spectral_gate: spectrum<float, 1, 257>  ->  spectrum<float, 1, 257>
//   istft:         spectrum<float, 1, 257>  ->  port<float, 1>

static_assert(decltype(gate)::rate_ratio == (ratio{1, 1}));   // 1/128 then 128/1
static_assert(decltype(gate)::input_group == 128);            // exact in whole hops
static_assert(!decltype(gate)::is_frame_synchronous);         // 64 frames in give 0 or 128 out

// For an audio callback, which must return n frames for n: the same region inside steady<>.
constexpr auto denoise = chain(steady{gate});                 // 127 frames later, and it says so
static_assert(decltype(denoise)::is_frame_synchronous);

// What does not compile:
//   stft<float, 512, 128, 1>{window::hann} | gain<float, 1>{0.5f, 96}
//     error: catenae: a spectrum cannot feed a time-domain port
//     note:  in instantiation of joint<0, spectrum<float, 1, 257>, port<float, 1>>
//   gate.process(s_gate, block_in, block_out)        with two std::array<float, 64>
//     error: catenae: a fixed block must be a whole number of the chain's input groups;
//            wrap the chain in steady<>
// What does: the same call with two std::array<float, 128>, for a host whose block is the hop.
```

What `steady<>` does, call by call, drawn by `figure.py` from the output of `trace.cpp` (a
block stage of 128 frames standing in for the region):

![A bursting region and its steady form, call by call](docs/sketches/config-state/steady.svg)

Its reset primes the FIFO with the region's `max_shortfall` as silence: that is the added
latency (127 here; 511 in all for a 512/128 region, whose own latency is 384). It evens out
the frame counts, not the work: the transform still runs on every second call. A host whose
callback is a whole number of hops, aligned to them, needs no `steady<>` and gets the
compile-time entry.

Three cases the sketch runs, since `rate_ratio` alone hides them all.

- Down by 2 then up by 2 is 1:1 with an input group of 2. With a decimator that writes on a
  pair's first frame, as the carried ones do, three-frame calls return 4, 2, 4, 2: the chain
  never trails what it is owed and can be a frame ahead. Inside `steady<>` they return 3
  each time with no added latency, and the FIFO has room for that frame.
- The same with a decimator that writes on a pair's last frame trails by a frame and never
  leads: `steady<>` adds one frame of latency.
- Two block stages whose sizes do not nest need more than the largest burst: a 480-frame
  block before a 512-frame one is primed with 959 frames, 96 before 128 with 191.

Each reproduces one straight run exactly at its stated delay, in every call pattern tried,
"one odd call, then full blocks" among them: that pattern is what finds a FIFO one frame
short.

### 9.6 Edges and a junction

```cpp
// Audio callback thread: 24-bit packed little-endian stereo off the wire, into float.
constexpr auto input = unpack<wire::s24le_packed, 2>{}   // wire_port<wire::s24le_packed, 2> -> port<q31, 2>
                     | convert<q31, float, 2>{}          // port<q31, 2>                     -> port<float, 2>
                     | lowpass<2>{k_lowpass_at_0_1};

// The junction: a configuration with no data, and a state. It is fed 64 frames at a time and
// serves pulls of up to 256, so its target is 320 (256 + 64 - 1, rounded up): it fills to 320
// frames before it pays out, and 320 frames is its latency.
constexpr handoff<float, 2, 1024, 320, 64> link{};
static state_of<decltype(link)>            s_link;

static feeding_state<decltype(input)>     s_into_link;        // the chain's state
static feeding_workspace<decltype(input)> s_into_link_work;   // its workspace and the frames in transit

const std::size_t pushed = feeding(link, s_link, input, s_into_link, s_into_link_work, wire_bytes_in);

// Worker thread, same clock: mix to mono and meter it. Requests of up to 256 frames.
constexpr auto metering = mix<2, 1>{k_mono_mix} | tap<1, rms_meter>{};
static fed_by_state<decltype(metering)>          s_from_link;        // chain state, the holdover, `starved`
static fed_by_workspace<decltype(metering), 256> s_from_link_work;   // chain workspace, staging for one pull

const std::size_t got = fed_by(link, s_link, metering, s_from_link, s_from_link_work, span<float>(mono_out));

// The meter's reading, on the worker thread: the tap is the second stage of `metering`.
const auto& meter = decltype(metering)::stage_state<1>(s_from_link.chain);
```

Before either thread starts: `input.reset(...)` and `reset(metering, s_from_link)`. The
junction's state is static, so it is at rest as it stands. With a target of 128 here the
pull side would not compile: 128 is below 256 + 64 - 1.

The junction and the pull side are compiled in the sketch, the pull with a chain that raises
the rate by 4. Asked for 102 frames it pulls 26, which make 104, delivers 102 and holds 2;
asked for 2 more it makes no pull; asked for 700 it pulls 175 in one pull, though the
chain's block is 64. A `handoff` with a target of 128 and 64-frame pushes and pulls shows a
starting pull exactly 128 frames with the producer 0, 1, 2 and 100 periods ahead and with
the consumer ahead, stays at 128, and returns to 128 after a producer held up for five
periods delivers them at once (one underrun). Two threads put three million frames through
it under the thread sanitizer with none torn or out of order. Cortex-M33: this junction's
state is 8,212 bytes of `.bss`, with no start-up code at C++17, 20 or 23; its `push` and
`pull` are 96 and 168 bytes of code.

### 9.7 Where the memory is, without a heap (D22)

| Pattern | For | Example |
|---|---|---|
| A state sized by template arguments | Histories, FIFOs, holdovers: what one instance remembers | `struct state { std::array<S, Frames * Ch> line; std::size_t write; };` in `delay<S, Ch, Frames>`, a fixed delay of exactly `Frames`: plain storage, in `.bss` |
| A workspace sized by template arguments | Scratch between stages, staging, a transform's buffer: what one call needs | `workspace_of<Chain>`, one per thread |
| A constant viewed, not copied | Taps, tables, designs | `constexpr std::array<float, 63> k_taps = {...};` in `.rodata`, and `fir<63, 2>{k_taps}` holds a view |
| Storage the caller supplies | A size known only at run time: in the compiled core, or a state's backing whose size its design gives (D67) | `fft_plan<float>::make(1024, s_workspace)`, with `fft_workspace_size<float>(1024)` a `constexpr`; a chain's `reset(state, backing<Stage>(s_line))`, with `backing_sizes()` |

What it costs: a size chosen at run time needs a maximum chosen at compile time or a
caller's storage; a state or a workspace is as large as its buffers, so it belongs in static
storage or a caller's arena, never on a small thread's stack; every chain has three names
(its configuration, its state, its workspace; two, with `memory_of`, when there is one
instance); and a state is reset before it is used, a backing with it, its values brought to rest
at a cost of its length, once and off the audio path (D67).

## 10. Milestones

Each ends with its battery green on every CI leg and its numbers recorded.

| | Milestone | Contents |
|---|---|---|
| C0a | Ground | Repository layout, `NOTICE.md`, style files. The CMake and waf builds, both in CI: hosted GCC, Clang, MSVC and Apple at C++17, 20 and 23; the Cortex-M and Hexagon QEMU legs; the sanitizer legs; the warning sets, `clang-tidy`, and the scripts the plan relies on (naming, guards, raw shifts, the suppression count, the `@req` trace, the length budgets). The harness: the instruction-count ratchet, the size probes (`.text`, `.rodata`, `.data`, `.bss` apart, the start-up stack, each call's static worst-case stack down its path), the link-stage gate as a script, coverage. The amalgamation. A smoke test of Doxygen and mdBook on one header and one page before their conventions are fixed. `CLAUDE.md`, which exists from the plan, extended with the build and test commands. No library code beyond a first compiled unit. |
| C0b | Contracts | `span`, `status` / `expected`, the checks and the handler, `catenae/config.h` with its inline namespace, `fwd.h` and the link tests (each case of section 3.4), `CATENAE_CONSTINIT`, `sample_traits` and the `fixed<>` tags, the ports, `stage_traits` (with `is_stage`, `joint`, the check that a stage declares exactly one way to rest, and the assertions on a state, a workspace and a configuration), `junction_traits` (with `serves`), `analyzer_traits`, the compiler-extension header with the atomic operations on a plain word. The contract documents with requirement identifiers, the assumptions-of-use register, the deviation log. The compile-fail battery for what exists: a missing or ill-typed contract member, a stage that declares neither way to rest or both, a state that is not plain storage, an ignored `expected`. The harness's generic tests, which every stage and chain runs from C1: reset (storage filled with garbage then reset, and zeroed then reset, give bit-equal output), the counts (`outputs_for` exact, `frames_needed` smallest, `max_outputs_for` never exceeded), the arrival numbers by counting (`input_group`, `max_shortfall`, `max_lead`, `output_quantum`, and the law of section 3.2 for every divisor of the group), and bit-identity under any chunking. |
| C1 | The chain on trivial stages | `chain` with `process` (dynamic and fixed), `reset`, the workspace and `memory_of`, the resumable `flush`, `stage<I>()` and `stage_state<I>()`, `with_block`, in-place buffer sharing; the composition of `input_group`, `max_shortfall`, `max_lead` and `output_quantum`, with the brute-force count model as its test, and of latency and the tails. The compile-fail tests: one per way two ports can differ; a junction in a chain; a non-stage operand of `\|`; a fixed block that is not a whole number of input groups (down then up at an odd block, by 3 at 64 frames, a block stage at half its hop); a pull side behind a junction whose target is too small. `map`, `gain`, the fixed `delay`, `interleave` / `deinterleave`, and `convert` among `float`, `q15`, `q31` and Q4.27 with its numeric contract (scale, one rounding point, saturation at +1.0) written and pinned. Test fixtures as named deliverables: a block stage, a toy 1:2, and a toy 2:1 in both conventions (writing on a group's first frame, as the carried decimators do, and on its last). `steady` (its battery includes block sizes that do not nest: 96 before 128, 480 before 512, 7 before 5; chains that lead and chains that trail; and one odd call followed by full blocks) and `parallel` in both forms with their assertions. `handoff` with its fill policy (pinned: the fill a starting pull sees with the producer 0, 2 and 100 periods early and with the consumer early; after a late producer delivers its backlog; with unequal blocks at the bound and below it), `restart` and `report`; `feeding` and `fed_by` (at most one pull per request, and the target assertion); `mailbox`: under the thread sanitizer, on arm64 hardware, and with a timer interrupt as one side on a bare-metal leg. Every stage a template on its sample format, with a CI target that instantiates each stage's traits for `q31`. The link-stage gate's first probe image. The layout benchmark. The example chain's `.data`, `.bss`, start-up stack, callback stack, and `reset`'s code and stack as pinned numbers. |
| CF | Fit (D16) | Throwaway skeletons against C0b's and C1's headers: one `rational` chain with its pull and its flush, its stages taking their designs as types; one `bridge` stage with its table design; and the `async` junction. The signal processing has no quality bar, with one exception: the `async` skeleton carries the real servo and must lock, with no underrun, behind `fed_by` at a request larger than the chain's block and at one that leaves a holdover, so that the servo sees pulls of varying size and requests with none. A table of every public member of SampleRateTap's three engines and where it lands here or why it is dropped (run-time profile objects, a run-time design search, a stage created at an unpinned divisor, a ring sized at run time). A first C ABI manifest (section 7.5) written against them, with its count and build time. Passing CF is what "shown that they fit" means; what it forces on the contracts is changed here, before anything from C2 to C6 that rests on them is frozen. |
| C2 | The edges | `unpack` / `pack` (16, 24-packed, 24-in-32, 32; either byte order), TPDF dither, the mix matrix, `sanitize`. |
| C3 | Filters | The biquad block kernel, the biquad family and the Butterworth with their designs (each design's card states `make()`'s stack and instruction count), a direct-form FIR, the L/M stage machine as `stage<S, Ch, Ratio, Design>` with `up2` / `down2` and one pinned design per divisor, the table generator as a host tool, `oversample`. The compile-fail test of an unstable constant table. Each filter family's probe image for the link-stage gate. One dynamics stage without a side chain. The overdrive chain as a tested example. The recursive stage's layout measured. By D66 the dynamics left the library on 2026-12-18 (CB's removal): what this row decided of them, and built here, is catedyn's, and its words are the record of what happened. |
| C4 | Blocks | The floating FFT behind its compiled interface, with the interface fixed for all four types (D48), the inverse's exponent included; the overlap-save FFT FIR; `planar_section`. The split-complex measurement, and D25 frozen. |
| C5 | Analysis and the transform domain | Meters, auto- and cross-correlation over `tap`. The meters are peak and RMS; true peak and loudness (momentary, short-term and gated integrated) after ITU-R BS.1770-4, its K-weighting carried to any rate from the standard's 48 kHz coefficients. True peak is Annex 2's published 4-phase filter at every rate, 4x of it, in every format (its taps are 13-bit fractions, so the fixed-point sums are exact); loudness is float and double, its q31 contract declared, its recursion C6's (D47); the gating step of 100 ms is a whole number of hops, which `make(rate)` checks; the integrated value is read from counts in 1,000 bins of 0.1 LU; and a peak programme meter whose integration and return times are the caller's, the EBU's Type IIb as a named design. Correlation reports raw lagged sums, normalized by the reader off the audio path. `stft` / `istft` in `float` and `double`, with the periodic and square-root Hann, the cosine sums (Hamming, Blackman, Blackman-Harris) and a Kaiser window made by `make()`, synthesis scaled by Griffin and Lim's least-squares rule; and a spectral gain: the gate of 9.5, its gain smoothed across frames, bare at its hop and inside `steady`, as a tested example. The named windows are constants of the core at every power of two from 16 to 8192, and `make()` builds them at any FFT length; a hop divides the frame and is at most half of it; the gate is an example, not a library stage, its threshold fixed in its design. |
| C6 | Profiles | The fixed-point profiles that are new design (D47), with the section-scaling design a fixed-point biquad needs. The fixed-point FFT engine with its block-floating inverse, fixed-point spectra and the Q31 `istft` with its floor per back end (D38). The back ends: vDSP, CMSIS-DSP for Helium, the fixed-point CMSIS-DSP adapters. The C ABI from its manifest with its shared target and exported-symbol pin, and the executed notebooks. In five pull requests: the FFT and the transform domain; the recursive stages; gain, mix and dynamics; the back ends; the C ABI, the notebooks and their pages. The q15 forward widens its block into a scratch of N/2 `complex<int32_t>` that the caller gives it (`fft_scratch_size`), so plans stay shared constants, and from the fourth part every format's scratch is its engine's: none on the own float, double and q31 engines, a transform's buffers on a back end, the frame-only form compiling only where there is none, and `stft`, `istft` and the FFT FIR carrying it in their workspace; a fixed-point window holds 1.0 at the largest value; `stft` analyses in q15 and has no q15 inverse; the FFT FIR runs in q31 and Q4.27 on the Q31 engine, its spectrum in Q2.29 and each block's product block floating; the recursive stages scale their sections by their L-infinity gains in `make()`, run in q15, q31 and Q4.27 on the carried integer kernel, refuse a peak gain of 4 or more, factor the last numerator's excess out as a gain shift of 0 to 3 (K-weighting's shelf does not fit Q2.30 without one), and are made from 1e-4 of the rate in q31 and Q4.27 and 1e-3 in q15; the PPM holds a Q0.31 level, truncated to the floor, and q15's loudness meter filters as q31; gain, mix and the dynamics run in q15, q31 and Q4.27, gain's level in Q4.27 and mix's coefficients its FIR datapath's, both ramping linearly in amplitude as the float stages do; the dynamics work in an integer log domain, bits as Q7.24, log2 by leading zeros and a polynomial and exp2 by a polynomial, their make-up below the +24.08 dB that Q4.27 applies; vDSP's setup is made once per format at load, of length 65536, and shared read-only; CMSIS-DSP's q31 forward takes its one bit from the input, since its DC and Nyquist wrap at full scale, and built for Helium its q15 forward halves its input and doubles its output and its q31 inverse halves its spectrum (exponent log2 N + 1), each the cheaper floor that holds full scale; three CI jobs run the battery over the back ends (the M55 with CMSIS-DSP for float, q15 and q31, the M33 for q15 and q31, macOS with vDSP for float and double), and the ratchet counts CMSIS-DSP's FFT workloads on the M55 and the M33, gating nothing; and there is a notebook beside each guide page whose numbers it measures. The fifth part, as the maintainer chose: the C ABI fixed as section 7.5 states it; a notebook beside each of the thirteen pages that quote measured numbers and beside the fixed-point page, under `notebooks/` and linked from each page's end; and CI executing every notebook again in a pinned Python environment, failing on an assertion or on any text that differs from what is committed, a figure compared by a digest of its arrays. By D66 the dynamics left the library on 2026-12-18 (CB's removal): what this row decided of them, and built here, is catedyn's, and its words are the record of what happened. |
| C7 | The synchronous converters | `rational`'s stages, named chains and profiles; `bridge`. Checked against vectors committed from SampleRateTap (bit for bit in `double`, Q15 and Q31; for `float`, to an absolute tolerance against the block's peak, fixed here from measurement) and against a reference independent of both libraries. In five pull requests: `rational`'s FIR stages, its four profiles and their generated tables; its named chains, the chains named by intent and the coverage matrix within a family; the recursive half-bands, their cascades and the guard band filter; `bridge` in both directions at the four profiles; the converters' C ABI rows, notebooks, ratchet and ceilings rows and guide pages. The profiles are types (`super_economy`, `economy`, `balanced`, `transparent`, in `profile.h`), and a design is named profile before divisor, `nyquist_at<Profile, Band, Divisor>`: `rational<S, Ch, Ratio, Profile = economy, Divisor = 1>` is any stage, and `up2` to `down8` the integer ratios (`up2<float, Ch, economy, 2>`). The vectors are fingerprints, FNV-1a-64 of SampleRateTap's output in `double`, Q15 and Q31, made by an out-of-tree C++20 generator (under `tools/reference/` then, since removed with the library) against SampleRateTap at 4496888 on the hosted Linux leg's toolchain; Q4.27 is held to Q31's words, and `float` to catenae's `double`. `bridge`'s `double` is pinned against SampleRateTap's own `basic_converter<double>`. The independent reference is SampleRateTap's scipy legs, ported, with scipy and mpmath pinned in `notebooks/requirements.txt`. SampleRateTap's 64 spare frames a history line are the stage's last template argument, `Slack` (F14). A chain's general form names its profile before its ratios, `rational_chain<S, Ch, Profile, Ratios...>`, each stage at the design divisor SampleRateTap's rule computes when the type is formed; the 25 named chains are families as the stages are (`up2_up3<S, Ch, Profile = economy>`); the chains by 4, 8 and 16 keep SampleRateTap's eight names by intent, a `_transparent` one at `transparent` unless named; the coverage matrix's 92 rows within a family are carried from SampleRateTap as data and pinned with catenae's own types, the 90 through `bridge` arriving with it. The recursive half-bands are families named phase last, `iir_up2` and `iir_down2<S, Ch, Profile = economy, Divisor = 1, Phase = iir_phase::nonlinear>`, and their cascades `iir_up_by` and `iir_down_by<S, Ch, Factor, Profile = economy, Phase = iir_phase::nonlinear>`; their designs are SampleRateTap's sixteen per variant, the four profiles at the divisors 1, 2, 4 and 8, another divisor not compiling and no custom design: the nonlinear ones written by the table generator from DspTap's closed form and bit-pinned, the near-linear ones carried from DspTap's committed tables. The guard band filter is a stage of its own, `guard_band<S, Ch, Kind, Profile = economy, Form = guard_phase::nonlinear, Slack = 64>`, the half-band kind it serves named and choosing SampleRateTap's order, over the carried kernels, SampleRateTap's bits in `double`, Q15 and Q31. Q4.27 runs as Q31's words. A recursive stage's tail is SampleRateTap's window; its practical tail is catenae's rule, the Chebyshev II's by `recursive_tail.h`'s search and a half-band's the path frames after which any drive within full scale leaves 120 dB below, from its paths' impulse responses (the maintainer's choice of 2026-12-06, where this part had counted 120 dB through the largest pole radius and a frame a section, which a drive at a section's resonance outlasts). `bridge` is `bridge<S, Ch, Ratio, Profile = economy, Slack = 64>`, its ratio `ratio_t<160, 147>` or `ratio_t<147, 160>` and nothing else (`bridge_to_48k<S, Ch, Profile>` and `bridge_to_44k1<S, Ch, Profile>` name the two); the ratio is the type, so there are no rate-scaled aliases (88.2 ↔ 96 and 176.4 ↔ 192 kHz run the same type, and the coverage rows keep SampleRateTap's rate scale as data); its designs are the four profiles' generated tables and nothing else, no custom design. A chain across the families is `bridge_chain<S, Ch, Profile, Ratios...>`, one ratio bridge's, each rational stage at SampleRateTap's coverage divisor (its lower rate over the lower of the chain's ends: the largest 2^a 3^b at or below it from 1 up, the fraction 147/160 below, pinned in `rational_pins.h`), and `rational`'s integer divisor unchanged. SampleRateTap's cross-validation of `bridge` against `async`'s fractional resampler (its R4) is ported with `bridge`, over catenae's own bank and resampler (C8's first part), at its tolerances. The fifth part, as the maintainer chose: two guide pages, changing the rate within a family (rational's stages and chains, the recursive half-bands and the guard band filter) and between 44.1 and 48 kHz (`bridge` and its chains), each with its executed notebook and its section of the C ABI, and the page for someone moving from SampleRateTap, written here for `rational` and `bridge`, linking for `async` to the section of Two clocks that C8's third part wrote before this page existed; the notebooks measure `float` at the four profiles, `double` as the model and Q15 and Q31 at economy; the ratchet counts catenae's own scenarios, seven converters at economy in `float`, Q15 and Q31, 64 stereo frames a call (the 2/3 stage, the chain by 4, the recursive half-band up and down, the guard band filter, `bridge` each way), and four `float` stages' worst call, beside the `up2` and `down2` counted since C3; and the ceilings measure three probe sets, `rational`, `iir` and `bridge`. |
| C8 | The asynchronous converter | `async`, as a junction. Its servo and phase arithmetic are new numeric design (section 12). In three pull requests, as the maintainer chose: the banks and the resampler; the servo and the junction with their batteries and numbers; the C ABI's row, the notebook, the guide's chapter and the example, and `fit/async` removed. SampleRateTap's four profiles are four banks in ROM, `async_fast`, `async_balanced`, `async_program` and `async_transparent` (so as not to share `balanced` and `transparent` with C7's profiles), generated in double, float, Q1.14 and Q1.30 and SampleRateTap's tables bit for bit, their band edges exact fractions of the rate; any other bank is made by `make()` into the caller's storage; the image-zero designs are kept. The resampler keeps the Q0.64 phase and its slips over one frame-major history at every channel count, the blended row in the state, the float sum in four partial sums; float, double, q15, q31 and Q4.27, its fixed-point output SampleRateTap's bit for bit. The target is a template argument with no raise at run time; the servo's constants are given in Hz and seconds and `make(rate)` turns them into per-frame poles in double, the audio path float, a pull of n frames the pole to the nth power, the phase step Q0.64; the three-stage lock machine, the high-water resync (counted in the report) and the 64-frame fade-in are kept; all zero is filling, the servo seeded on the pull that pays out. The servo must lock with 32-frame pushes at pulls of 24, 25, 26 and 48 frames and at the 26/25 and 43/42 patterns; a pull that varies by a whole block still wants `steady<>` (F1). References: fingerprints recorded from SampleRateTap (by a program built out of tree, since removed: D15), and each bank's SNR measured and pinned as a floor. The two small banks' battery is `catenae_tests_async`, the two large ones' `catenae_tests_async_banks`. What the second part found and settled: a target serves pulls of up to `Target` - `Push` - 8 frames (SampleRateTap's rule, pull plus half a pull, underruns with block pushes, its own converter included); the start discards the oldest frames above the target and a window, as a handoff's does; the loop keeps SampleRateTap's single-pole smoothers, and both promotions are judged on the quiet cascade, whose three poles remove the push pattern's ripple, the hold's plain mean handed on; the step is made from the float estimate's bits, so the float image links no software double. It locks at every pattern above in 0.5 to 4 s; where pulls and pushes repeat only every few thousand frames, or at 500 ppm and more with block pushes, it stays in acquisition, served, as SampleRateTap's does. What the third part found and settled: the C ABI's section is the example's (`capi/two_clocks.cpp`: a ring and the converter at a target of 128, pushes of 48, in float and q15, their reports read as words and numbers), its notebook `notebooks/two_clocks.ipynb` and the guide's Two clocks around `examples/two_clocks.cpp`; where a push and a pull are whole blocks that beat slowly, the backlog a pull sees steps by the largest block that divides both once a beat, and the estimate follows the step, as SampleRateTap's servo describes its own ("phase-tracking the block beat as benign latency breathing"): 48 beside 64 at 200 ppm swings it from 180 to 216 ppm once quiet, the output's timing within 8 µs, and 32 beside 32 by over a hundred ppm, pinned on the card as a limit (SampleRateTap's converter, 48 beside 64, stays in acquisition at its clamps: measured by `tools/reference/srt_async_blocks.cpp`, since removed with the library); a better loop for slow block beats is a decision for the maintainer, not taken here. |
| CG | Generators, and the TapTools trial | After the audit of 2026-12-01 (findings 39 and 41). The generator contract (D55, accepted with D61 on 2026-12-09): `generator_traits`, `emit` and `inject` with their compile-fail cases, the contract page, and the test signals `tone`, `noise`, `pink_noise` and `impulse_train` in `float` and `double`, their numbers measured and pinned. Then two of TapTools' kernels end to end on catenae's contracts as throwaway skeletons in `trial/`, as CF's were in `fit/` (removed on 2026-12-03, their findings kept in `docs/fit.md`): `delay`, `vco` until D62's oscillator replaced it, and `svf` until CS's first pull request replaced it, checked against TapTools' own kernels, with what they force on the contracts recorded as findings for the maintainer. Then the generators' C ABI section (`capi/test_signals.cpp`), their notebook (`notebooks/test_signals.ipynb`, which draws Test signals' figure) and their ratchet rows and probe (`tone_f32`, `noise_f32`, `pink_noise_f32`, `pilot_f32`, `callmax_design_pink_noise` and the probe set `generators`, Bench run 47980779055's). After the maintainer's review of ergonomics on 2026-12-02: a prelude for a stage's author, `catenae/stage.h`, which the library's own stage headers include, and an umbrella of every public header, `catenae/catenae.h`, kept whole by a check; a private default seed of its own for each of `dither`, `noise` and `pink_noise`; and nothing returned by a fixed block through a frame-synchronous chain (section 3.4). |
| CS | The state-variable filter | Beside CG, after the trial (T4, T8, T11, T14) and D58; nothing of it gates C9. In four pull requests. Its design, in the detail it is written from (the formulas, the types, the requirements, the battery, each pull request file by file, and what is open), is `docs/design/svf.md`, over the model `docs/sketches/svf/model.py`. It was audited on 2026-12-06 (`docs/audits/2026-12-06-svf-design.md`: 53 findings, 18 major, the filter's shape holding and its treatment of the rounded numbers, its latency deviation and its q15 column not), the maintainer agreed to that record's ten choices the same day, and the document is revised by them (`docs/audits/2026-12-06-svf-design-response.md` says what was done for each finding). The first pull request is done: the design and the stage in `float` and `double`, `svf_design.h` (`svf_response`, `svf_spec` with a setter for each member, `svf_design<S, Sections>` by `make()` in the stage's type and by a checked `from_table()`), its designer compiled for both (`src/svf_design.cpp`), and `svf.h` (`svf<S, Ch, Sections>` with its own `make()`), both in the umbrella, their requirements StrictDoc documents and their cards the moved form, the words they bring in the glossary, and what is carried from TapTools at `a2b2260` (how a resonance is spread over the sections, the morph) recorded in `NOTICE.md`. Its battery: the generic harness; each response against its transfer function and against the cookbook `biquad` at the same frequency and Q; -3.0103 dB at the cutoff at each section count; a `float` design against the `double` one across the frequencies, and the `float` stage against the `double` one down to the lowest, which also measures whether this form holds its gain below 1e-3 of the rate (section 13); the latency against a numeric derivative and a dense search, and the tails and the residue against the stage's own kernel run from its largest states, the thread's flush-to-zero on and off; the words' damping, computed exactly, for every design `make()` accepts; an image that links the `float` designer, gated to no software double, before anything is built on that designer; `make()`'s instruction count and stack on its card; the ramp by its formula frame by frame, its last frame the new design's, the same bits in any chunking; a redesign's transient measured beside `biquad`'s step; the limits (a non-finite input, the dead band beneath a `float` stage's DC, the largest change a ramp of 0 takes, the states under the hardest sequences of designs, measured and not bounded); its ratchet rows in `float` and the designer's; and at compile time an undamped constant table refused and, until the second pull request, a fixed-point `run`, whose `make()` returns `unsupported` until then. It flushes nothing a frame: subnormals are the host's flush-to-zero, as `biquad`'s are. The trial's `svf.h` and its comparison scenarios are removed in this change, `trial/README.md` keeping what they found. The second is fixed point, q15, q31 and Q4.27 (D47), each choice measured before it is made and stated on the card: the states' words (int64 in q31 and Q4.27, its sums exact in limbs of its own, `svf_sum`, where `detail/iir_fixed.h`'s were the wrong shape; in q15 int32, 6 bits above full scale and 10 below the sample, its sums exact in an int64, the maintainer's choice of P1 after its cost in q15 on the soft-float M4 and a sketch of 32-bit states were measured) and the lowest frequency each holds without a stalled integrator; `g`, `k` and the mixes in Q5.26, which admit a shelf of +24 dB, and the highest frequency they admit; how the reciprocal follows a ramp without a divide a frame, with its error bounded and pinned; the limit the two states saturate at, the sums `make()` counts and what it refuses by them, and that a saturated stage comes back; and its floors against a `double` model of the design's own rounded words, its output from zero input after its tail, the same bits in any chunking, and its counts on the soft-float M4. It is done, in one pull request for the three formats (P6, pull request 59), with their requirements and their battery: `svf.md` 10.9 and 10.10 have what was measured, the maintainer's answers of 2026-12-07 are its section 15, P1 to P7, and 10.11 is what was built of P1 and P5, q15's lowest corner by response, below which `make()` still accepts a design and the requirements state what a step misses and where the output rests (CAT-SVF-030), its exact tail and its residue a bound of the output from the kernel's roundings, in all three formats; the sketch of 32-bit states is gone, commit 4bdf6f0 holding it. The third is done too, the harness and the pages under the one name `filter_sweep` (`svf.md` 14.3): the probe set `svf`, the guide's low-pass from its table with a design posted through a mailbox, and `link_gate.SvfImageHasNoSoftwareDouble`, their figures Bench run 47857373010's and `hexagon`'s, with clang 22.1.8, Bench run 47960778983's (the ratchet's rows came with each format's pull request); `examples/filter_sweep.cpp`, a control thread sweeping the cutoff by posting designs through a mailbox while the audio thread ramps to each, jumping to each design landing -41.1 dB from ramping to it; the C ABI's section `filter_sweep`; its executed notebook (the ten responses against scipy's `freqz` of 2.1's biquad, the sweep with a ramp and without against a filter designed every frame, the low-frequency gain and dead-band tables in `float`); and the guide's chapter, A filter that moves (D53). The fourth is a cutoff at signal rate, which waited on the control input, since decided as D61, and is that work's third pull request (CC): what its channel carries (`g`, or a frequency through `tan` in the sample's type or through a fit `tools/tablegen` writes) is measured by the ratchet before it is chosen. It was, in Bench run 48633116468: on every key `g` by `tan` in `float` costs more than by the fit, 2.5 to 2.6 times alone on the M4F, the M33 and the M55 and 1.12 to 1.13 times in a filter of eight channels, so the fit stands (`docs/design/control.md` 6.3). It is done too, with CC's third pull request, as that row states. |
| CT | Recursive stages by 3 | D57, after CG and before C9. In six pull requests: the designer in `tools/tablegen` and the sixteen nonlinear designs in `iir_tables.h`, with their delay at DC, its deviation and their windows, and their fingerprints; the stage in `float` and `double` (`iir_thirdband.h`, what it shares with the half-band moved to a header both include), its battery in an image of its own; fixed point (the guard-bit count a parameter of `detail/iir_allpass.h`, the mean of three, q15, q31 and Q4.27); the near-linear form (its generator in `tools/reference` and the committed rows, second-order sections at three guard bits, with its instructions and the guard band filter's orders behind it measured there, the pull request stopping to report if one fails); the cascades by 3, 6, 12 and 24 in a header of their own, in both phases; and the ratchet's rows, a probe of the stage's own, the C ABI's rows, and a section of the guide's page on rates within a family with its notebook. |
| CM | FFT lengths beyond powers of two | D60, accepted 2026-12-08; beside CS and the leveler, and before C9, so that the predicates' answers widen before C9 freezes them (the maintainer's choice of 2026-12-07). Its design, in the detail it is written from, is `docs/design/fft_lengths.md`, over the sketch `docs/sketches/fft_lengths/`. It was audited on 2026-12-07 (`docs/audits/2026-12-07-fft-lengths-design.md`: 45 findings, 9 major, the mathematics holding; the lead's checks are `docs/sketches/fft_lengths/audit_checks.sh`) and revised the same day by the maintainer's eight choices of that record and by every finding (`docs/audits/2026-12-07-fft-lengths-design-response.md`); the design's section 14 lists the choices, and one result, a tone's error at a new length up to 1.15 times the powers of two's worst in `float` and 1.18 in `double`, the maintainer confirmed on 2026-12-08 as CAT-FFT-011 states it. In two pull requests: the engine (the trigonometry with its factor, the transform in place and its tables in the fixed-point tables' form, the predicates per format, the windows and the STFT held at powers of two, the requirements, pins and compile-fail cases in a test image of their own, the ratchet's forward at 960, the `fft` probe's ceilings recorded again and a probe at 960); then the windows and the STFT at the new lengths in `float` and `double`, their requirements and battery, the STFT's notebook and its C ABI row at 960, and the guide's pages (D53). Both are done. The first, pull request 62: the engine in `src/fft_mixed.h` beside the kernel, compiled in `src/fft_mixed.cpp`, a unit apart from the powers of two's (Bench run 47961073548 counted those a third higher on the M55 while the two shared one), its tables after the post-pass's (the module's four constants, the kernel's table of length 2L, the transpose's count and its cycle leaders), its battery in an image of its own, `catenae_tests_fft_lengths`, with the set's pins (`tests/support/fft_fingerprints.h`, the "[ fingerprint ]" lines) and the tones limit measured at 1.032 in float and 1.158 in double (CAT-FFT-011), and two link-gate tests that hold the mixed path out of a power-of-two image and in a plan made at run time (CAT-FFT-012); the ratchet's rows at 960 and 1024 and the `fft_set` probe are Bench run 47986160689's, 960 at 1.13 to 1.49 times 1024 per N log2 N against 1.6. The second, pull request 64: the windows take the set in `float` and `double` (`window_accepts<S>` and `window_accepts_constant<S>`, which ask the format and not the engine), their constants at its 24 lengths from 24 to 7680 in the core beside the powers of two's, whose bits did not move, and Kaiser's argument computed from integers, exact at a power of two (CAT-WINDOW-001, 003 and 004, with every window's pins in `tests/support/window_fingerprints.h`); the STFT takes any segment its format's engine takes as a constant with a window of it, its hold removed, so a hop of a third is legal at 960, and its pair holds the powers of two's floors at 960, 480, 320 and 1920 (5.36e-7 in float and 1.11e-15 in double at worst, CAT-STFT-003 and 004), in the same image; the ratchet's `stft_f32_960`, Bench run 48054125781's; the C ABI's pairs at 960 by 480 and 320, the notebook's section at 960, and the guide's page. |
| CC | Controls and events | D61, accepted 2026-12-09. Its first pull request changes contract headers, and where the work stands to C9's freeze of them the maintainer has not yet said. Its design, in the detail it is written from (the port, the call, the rule of where a control may enter, each holder, the units' stages, the controlled filter and its measurements, each pull request, and what would stop the work), is `docs/design/control.md`, over the sketch `docs/sketches/control/`, audited twice and revised by the maintainer's choices of each record. Its pull requests are the design's section 10: the contract (`catenae/unit.h`, `control_port`, what a stage declares and a holder publishes, the chain's entries with controls, the rule of where one may enter, the event convention, the generic harness's checks with a broken fixture for each, the contract page `docs/contracts/control.md`, in an image of its own, `catenae_tests_control`); the units' stages (`q7_24`, `octaves_to_frequency`, `offset`, and `gain` and `convert` in `q7_24`, with the tables `tools/tablegen` writes from rows a Python generator commits); `svf`'s cutoff at signal rate, which is CS's fourth and opens with the fit counted against `tan` by `bench.yml` on its six keys in a run on demand, and brings the C ABI's kind of row, an example of a filter swept by an LFO, its notebook and its guide page (D53); and the generators' amendment with an oscillator's FM and sync (D55), whose design is `docs/design/oscillator.md`, decided on 2026-12-10 as D62, in the three pull requests of its section 9. By the maintainer's word of 2026-12-10 that oscillator's work has two more milestones, each by a design document and a decision of its own (the design's section 9): fixed point, every generator in q15 and q31 (`oscillator`, `phasor`, `tone`, `noise`, `pink_noise` and `impulse_train`), delivered and no longer among section 13's deferrals; and phase modulation, a phase offset as a control of the oscillator, included and supported. A pulse's width at signal rate and a second kernel follow them, by the same rule. Then the key (D65) and the UART's MIDI queue (D69); and last, by a design document of its own, a chain that holds the chain that makes its control. The key's design is written: `docs/design/key.md`, the maintainer's K1 to K30 of 2026-12-11 over the sketch `docs/sketches/key/`, audited the same day (`docs/audits/2026-12-11-key-design.md`, 60 findings, 6 major) and revised by his seven choices of that record, K31 to K37, and by every finding (`docs/audits/2026-12-11-key-design-response.md`); he decided it the same day, as D65, and its four pull requests are its section 11, after the oscillator's parts, the detector first. The key's first part is written: the detector, `catenae/detect.h`, `compressor<S, Ch, Detect, Chunk>` and `expander<S, Ch, Detect, Chunk>` taking their level of the input (`detect::input<>`, the default, the stage it was) or of a copy of it a filter they hold has filtered (`detect::input<F>`), in every format, the filter over a Q4.27 copy in q15 and q31, its refusals each with its own message, `holds_view` and `is_chain` following it, and `agc`'s weighting written in the same form as a second type with the same bits; its battery in an image of its own, `catenae_tests_detect`, CAT-DETECT-001 to 006, CAT-COMPRESSOR-008 to 012, CAT-EXPANDER-009 to 012 and CAT-AGC-067 with eleven compile-fail cases; and the ratchet's de-esser in `float` and q31 (`deesser_f32`, `deesser_q31`, over `examples/dynamics_tables.h`'s tables). Its second part is written too: the key's port. A stage declares `key_port`, `port<S, K>` interleaved in its input's storage, which the traits fold first into its published list as `control_at<Stage, keyed<port<S, K>>>` (`port.h`), with `has_key` beside `has_controls`, now a control besides the key; the shared refusals in both words and the key's own; the chain's `key<Stage>(values)`, its refusals in a key's words after the controls', its length at the boundary (`check::key_length`, code 11), its slicing a chunk at a time and through `steady`, and a flush that runs a keyed stage held, its key silent; `parallel`, `planar_section`, `agc`'s weighting, `feeding`, `fed_by`, a detector's filter and a generator refusing one; the generic harness giving a key's every channel its value and its held comparison a silent key. Its battery is `tests/test_key.cpp` in `catenae_tests_control`, over `tests/fixtures/catenae_fixtures/keyed.h`, with 26 compile-fail cases (`key_*`, over `cf_key.h`); its requirements CAT-CONTROL-012 to 016 and CAT-PORT-005, with CAT-STAGE-020 and 021, CAT-CONTROL-004, 005 and 009, CAT-CHAIN-022 and 024 reworded; `docs/contracts/control.md` has a section on the key, and the glossary a row. Its third part is written too: the keyed stages. `detect::key<K>` and `detect::key<K, F>` in `compressor`, `expander` and `agc`, in every format each has: the stage declares `key_port`, `port<S, K>`, takes its level of the key or a filter's copy of it, and given its input as its key is the stage it was, bit for bit; a mono key of each frame's sample of the greater magnitude is a stereo key; held, in a flush, the key is silence and a filter is fed zeros, from a chunk of the stage's own where the filter does not run in place; a keyed leveler's design is `agc_design<S, K>`, the key's channels weighed; and the expander copies its input open and at rest (K34), the same bits. Its battery is `tests/test_keyed_dynamics.cpp` in `catenae_tests_detect` (the limits measured as the design measured them: a key 16 frames late lets a transient 4.26 dB through and 64 frames 11.33 dB, a flush behind a matched latency detects silence, a mono key of a stereo programme reads a leveler 3.01 dB low), with four compile-fail cases; its requirements CAT-DETECT-007 and 008, CAT-COMPRESSOR-013 to 016, CAT-EXPANDER-013 to 016 and CAT-AGC-068 to 070; and the ratchet's rows a compressor keyed by one channel and by two, an expander keyed and not, in `float` and q31, a keyed compressor in q15, the strip with its compressor keyed, and a stereo leveler keyed by a mono key in `float` and q31 (`dynamics_main.cpp`, `agc_main.cpp`), their baselines Bench run 49009343411's. Its fourth part is written too: the harness and the pages. `examples/ducking.h` and `.cpp`, a voice-over ducking music, the voice's de-essed chain the mono key of a compressor on the stereo music, the music delayed by the voice's 48 frames of look-ahead, which `latency_before<T>()` states (the latency matched being the voice's limiter's, where the design spoke of a high-pass, whose delay is a fraction of a frame), its duck's design a table checked against `from_spec()`; `examples/leveling.h`'s programme leveler and the Leveling page in the `detect` form (K37); the C ABI's eighth kind of row (section 7.5) and its section `ducking`; the notebook `notebooks/ducking.ipynb`, the duck against the voice and the de-esser with its filter and without; the guide's page, A key, after A filter an LFO sweeps (K29); the probe set `key` and `link_gate.KeyImageHasNoSoftwareDouble`, its ceilings Bench run 49667298123's; and the rest of the design's section 8, the charter, D43, D61 and sections 4, 7.5 and 13. By CB3 (D66, E35) the keyed example is a ring modulator of the reader's own, `examples/ring_modulator.h`: the page A key, the C ABI's eighth kind of row (its section `key`) and the probe set `key` are its, and the voice-over is the page Ducking and de-essing, with its notebook and its section, until it leaves with the dynamics. The generic harness's checks of a key were the second part's. The MIDI queue's design is written: `docs/design/midi.md`, the maintainer's M1 to M21 of 2026-12-16 over the sketch `docs/sketches/midi/`, audited the same day (`docs/audits/2026-12-16-midi-design.md`, 50 findings, 12 major) and revised by his eight choices of that record, M22 to M29, and by every finding (`docs/audits/2026-12-16-midi-design-response.md`); he decided it the same day, as D69, and its four pull requests are its section 11, after the key's, the queue first. Its first part is written: the queue, `queue<T, Capacity>` (`catenae/queue.h`), a configuration and a state empty when all zero, any trivially copyable and trivially default constructible item that holds no view, a capacity a power of two at most 2^31, a push into a full queue dropping its item and counting it; its contract page `docs/contracts/queue.md`, section 6.5, and CAT-QUEUE-001 to 008 (`requirements/queue.sdoc`) with its memory orders' argument, Lamport's; its battery in an image of its own, `catenae_tests_midi` (`tests/test_queue.cpp`: a million items between two threads, which the thread sanitizer's leg and the arm64 leg run, a weakened order caught by the sanitizer), the timer interrupt's bare-metal test pushing into a queue too, and six compile-fail cases (`queue_*`); the ratchet's row `queue_push_take` (`bench/icount/queue_main.cpp`); and section 8's passages the queue makes false, D19, D44, sections 6.1, 6.3, 7.3 and 8, AOU-001 and the rule in `CLAUDE.md`. Its second part is written too: the frame clock (`catenae/frame_clock.h`), `byte_parser` and `translator` (`catenae/midi.h`), compiled in `src/frame_clock.cpp` and `src/midi.cpp`; the clock's section of `docs/contracts/queue.md`, CAT-FRAME-CLOCK-001 to 008 (004 its memory orders) and CAT-MIDI-001 to 013, AOU-021, AOU-022 and AOU-025; their batteries in `catenae_tests_midi` with the torn read's test; the UART's receive interrupt under QEMU on the Cortex-M legs, drained without the helper (`tests/bare_metal/uart.cpp`); the ratchet's five producer rows (`bench/icount/midi_main.cpp`); and the clock in the rule's words, D19, D44 and sections 6.1, 6.3, 6.5, 7.3 and 8. Its third part is written too: the helper, `play` (`catenae/play.h`), over `sources_of` and `sources`, its call split at each due item and the caller's handler between the pieces, its checks at its entry, `check::call_above_latency` code 13 (D67's backing took 12 first); CAT-PLAY-001 to 010, with the chain's `check_call` and `run_call` (CAT-CHAIN-033 and 034), AOU-010 reworded and AOU-023; its battery in `catenae_tests_midi` and seven compile-fail cases (`play_*`); the UART's test playing a voice by `play`; and the ratchet's six rows (`bench/icount/midi_play_main.cpp`). Its fourth part is written too: the harness and the pages. `examples/midi_voice.h` and `.cpp`, a voice played from a phrase of MIDI 1.0 bytes, each message applied 64 frames after its last byte; the C ABI's eleventh kind of row, `Q`, a chain played from a MIDI queue (CAT-CAPI-011, status 13), and its section `capi/midi_voice.cpp`; the notebook `notebooks/midi_voice.ipynb`; the guide's page A voice from MIDI, after A voice (7.4 put it after A key, before A voice had landed), and Threads and clocks naming the queue; the probe set `midi` with `link_gate.MidiImageHasNoSoftwareDouble`, its ceilings Bench run 50293038462's; and section 8's passages that remained, the charter, the opening line, section 7.5, 11.2's rule 6, 11.3's table, D61's sentence and section 13. This row stays open until that, the MIDI queue and the oscillator's two milestones have landed. The first is written: `catenae/unit.h` and `control_port` (the fourth signal kind, its joints with a plain port of one channel), a stage's `controls` with its `run` and `run_held` and the traits that read them, what a holder publishes, the chain's entries with controls and their eight refusals in order, `check::control_length` at the boundary and the overlap at audit, the rule of where a control may enter, `latency_before`, each holder carrying or refusing, the event convention with its Limit behind a block stage, the generic harness's five control checks and its event check with a broken fixture for each, 28 compile-fail cases, the contract page `docs/contracts/control.md` with `stage.md`, `chain.md`, the glossary and AOU-007 and AOU-017, and the battery in an image of its own, `catenae_tests_control`; the ratchet's rows are a level set by a control, its `run` bare against a chain of one, and the call split at frames 1, 16 and 48 (`bench/icount/control_main.cpp`), their baselines Bench run 48463408036's, every other count equal on every key to `main`'s: on the M4F, the M33, the M55 and the host the chain counts what the bare `run` does within 8 instructions a call, and on Hexagon 246.3 packets a call more, Clang keeping the chain's entry for a call with a control out of line, left as measured (the maintainer's choice of 2026-12-10). The second is written: `q7_24`, the named format of a control of octaves; `octaves_to_frequency<S>` in `float`, `double` and `q7_24` (its frequency in q31 by the log domain's `exp2_q31`, within 16 of q31's last bit and never falling as o rises; `float` by the log domain's quotient within 2 of its last bit and no `exp2f`; `double` by a quotient of degree 10 within 2 of its last bit; the ends of S50, S56 and S66); `offset<S, Ch>` in every fixed format and `q7_24`, saturating; `gain` and `convert` in `q7_24`; the tables, the committed rows `tools/tablegen/control_rows.h` that `tools/reference/make_control_tables.py` writes (CI's `--check`), carried by `tools/tablegen/control_tables.cpp` into `catenae/detail/control_tables.h` (`tablegen.ControlTablesAreTheGeneratorsOutput`); the battery in an image of its own, `catenae_tests_units`; the probe set `octaves`, a tone made a control of octaves and taken to a frequency in `float`, and `link_gate.OctavesImageHasNoSoftwareDouble`; and the ratchet's rows `octaves_f32`, `octaves_q7_24` and `offset_q7_24` (`bench/icount/octaves_main.cpp`), their baselines and the probe's ceilings Bench run 48581606621's, every other count equal on every key to `main`'s. The third is written: `svf`'s cutoff at signal rate, `svf<S, Ch, Sections, svf_control::frequency>` in `float`, `double`, q15, q31 and Q4.27, `g` the fit of the control every frame over the tangent's quotients that `tools/tablegen` writes from committed rows, `k`, the mixes and a shelf's factor ramping as the designed filter's do, a control clamped to its range and one not a number taken as its lowest end; its design `svf_controlled_design<S, Sections>` (`catenae/svf_controlled_design.h`), an `svf_design`, a range in cycles per sample, the rest corner and a shelf's factor, by `make(spec, range)` or `from_table()`, `make()` in fixed point counting the sums over the range and refusing one wider than a word whose largest sum raised by 1/16 passes a limit, its numbers the largest over stated points; its battery in an image of its own, `catenae_tests_svf_control` (`tests/test_svf_control.cpp`), its requirements `svf_controlled_design.sdoc` and rows in `svf.sdoc`, `control_tables.sdoc` and `c_abi.sdoc`; a header comment's budget of 72 lines (section 11.2); the C ABI's seventh kind of row (section 7.5) and its section `lfo_sweep`; `examples/lfo_sweep.h` and `.cpp`, an LFO's chain making a frequency and the filter swept by it, with its notebook and the guide's page, A filter an LFO sweeps; the probe set `svf_control` and `link_gate.SvfControlImageHasNoSoftwareDouble`, and the ratchet's six rows of a ranged `make()`, Bench run 48650692988's; and its 33 rows of the controlled filter at one, two and eight channels (`bench/icount/svf_control_main.cpp`), Bench run 48659255941's, every other count within the tolerance of its record. In `float` a frame costs the same wherever the control is, 78.9 instructions on the M4F at one channel where the designed filter inside a ramp is 101.3; in q31 645.7 at rest and 840.9 with the control moving every frame; and a ranged q31 `make()` costs up to 5.28 G instructions on the M33, which its card states. The fourth's first part, the generators' amendment, is written: a generator's `controls`, its `generate` taking their views after `out` and its `generate_held`, the traits refusing five mistakes each with its own message; `emit` and `inject` carrying the list as their own, each the type it was with none, `inject` giving each block its part; the stage traits refusing an empty list with no `run`; the battery `tests/test_generator_controls.cpp` in `catenae_tests_control` with eight compile-fail cases, and CAT-GENERATOR-004 to 006, CAT-EMIT-004 and CAT-INJECT-004. T14's change, ahead of its second part, is done too: `with.h` and `made.h` are public (`catenae::with`, `catenae::made`, CAT-WITH-001 and CAT-MADE-001), `catenae/stage.h` brings them, and the example's `gate_spec` writes its setters through `with`; since, `with` takes its value's type from the member alone, so it takes what the setter it backs takes (the maintainer's choice of 2026-12-11, CAT-WITH-002). The fourth's second part is written: `oscillator` and `phasor` in `float` and `double`, with their kernel; the battery in an image of its own, `catenae_tests_oscillator`, every sample against the shape's path through the triangle in long double, its pins the same under GCC 13 and Clang 18, and the limits measured on the output (the droop, a saw's lines, a synced sine's closed form, the chain at twice the rate, following a phasor), CAT-OSCILLATOR-001 to 019 and CAT-PHASOR-001 to 006 with three compile-fail cases; the probe set `oscillator` with `link_gate.OscillatorImageHasNoSoftwareDouble`, and `link_gate.AnOscillatorRetunedAtRunTimeLinksSoftwareDouble` on a fixture; the ratchet's 25 rows (`bench/icount/oscillator_main.cpp`), their baselines and the probe's ceilings Bench run 48702973388's; the umbrella's entries and the glossary's rows. T14's change having reached `main`, the trial's `vco` is removed, its findings kept in `trial/README.md`. The fourth's third part, the pages, is written: `examples/voice.h` and `.cpp`, a voice under FM from a modulator's chain, a synced pair, and the saw at twice the rate into `down2` and `iir_down2`, its constants in the header; the C ABI's section `voice` (`capi/voice.cpp`), two of its rows of the seventh kind; the executed notebook `notebooks/voice.ipynb`, which measures each shape's lines on the shipping stage equal to the design's tables, draws section 7's spectra and reads what an edge costs and where each shape passes `tone` from the ratchet's record; and the guide's page, A voice, after A filter an LFO sweeps. The guide's page on writing a controlled stage, which the oscillator's design promised once `svf`'s cutoff existed to compile, is written too: `examples/amplifier.h`, a reader's own amplifier whose level is a control of `unit::level`, clamped to [0, 1], 0 for not a number, resting at 1 by `reset`; its battery `examples/amplifier_battery.cpp`, run in the main image beside the first difference's (the four generic tests driven with a signal, the three control checks, a steady control against the library's `gain` bit for bit, and the card's tests); `examples/tremolo.h` and `examples/writing_a_controlled_stage.cpp`, the amplifier behind a gain, its level made by a tone; the C ABI's section `writing_a_controlled_stage`, the executed notebook beside it, the glossary's row for the held form, and the guide's page, Writing a controlled stage, after Writing a stage. The design's section 11 lists what stops the work and returns a choice to the maintainer. By D66 the dynamics left the library on 2026-12-18 (CB's removal): what this row decided of them, and built here, is catedyn's, and its words are the record of what happened. |
| CB | The dynamics' breakout | D66, the maintainer's choices of 2026-12-16. Its plan is `docs/design/breakout.md`, over two spikes (`docs/sketches/breakout/`, throwaway evidence), audited the same day (`docs/audits/2026-12-16-breakout-plan.md`, 17 major findings among 46; the lead's checks are `docs/sketches/breakout/audit/`) and revised by his thirteen choices of that record, twelve as recommended (`docs/audits/2026-12-16-breakout-plan-response.md`). The spikes held: the dynamics build, pass and print the same bits outside catenae on its public surface. Its pull requests are the plan's section 5. The proof: the seam here (written: the two check functions, the shifts, the integer log domain, `held_t` and `ieee_fields` public, each with its requirement and its test, no bit of any output moving, and after the audit the checks' condition said to be evaluated at either level and the log domain's accuracy and edges stated, CAT-LOG-DOMAIN-006 to 008); what the build offers an author, with `CATENAE_CHECKS_NAMESPACE` and a consumer's project that CTest builds (written: the level's word public, CAT-ABI-003; the test support, the check trap and the functions that make a test image, compile-fail cases and link cases in `cmake/catenae_testing.cmake`, public and provisional on their page, `docs/contracts/outside.md`, CAT-OUTSIDE-001 to 003; and `tests/consumer/`, a project of its own that CTest configures, builds and tests); the key's last part, catenae's half, its keyed example a ring modulator (E35, his choice of 2026-12-16: the ducking example D65's fourth part wrote is built on `compressor` and leaves with the stages, and a cross-synthesis of transforms waits for a design that hands a key to a segmented stage; written: `examples/ring_modulator.h`, a stereo input times a mono key behind a low-pass whose 31 frames the key's own chain matches by `latency_before<T>()`, with its program and its battery in the main image through the generic harness's checks of a key; the C ABI's section `key`, two rows of the eighth kind and the key's delay, over which the key-length status is now tested; `notebooks/key.ipynb`; the guide's page A key rewritten around it, and the voice-over a page of its own, Ducking and de-essing, until it leaves; and the probe set `key` over its chains, its ceilings Bench run 49879716563's); the workshop taught a second tree, and the dynamics made ready to carry (written: `workshop.toml` at the root names a tree's guard prefix, include directory, umbrella, namespace macros, the code held to catenae's public surface and its requirements' prefix, with each other prefix its tests cite and the checkout that declares it, and the five source checks it names read it (`check_fft_namespace.py --root` reads it too, a sixth, since CE's first pull request), a tree without one read as catenae's; `icount.py` gates the prefix it is given; the dynamics' tests name no `catenae::detail` and include no fixture of catenae's, `short_writer` moved into `test_agc.cpp`); then in catedyn the seed, a script's output from catenae at the pin with a compressor of two bands composed as a test (written on catedyn's branch: `scripts/carry.py` and its `--check`, 63 files carried from catenae at `7e224fb`, the 34 compile-fail cases among them; the build over a checkout at `catenae.pin` with `scripts/fetch_catenae.sh`; the requirements as `CDY-` and their trace; four link cases; `tests/test_multiband.cpp`; and CI on every leg at both levels with a nightly against catenae's `main`), its rows counted exactly beside catenae's (written on catedyn's branch: the three workloads carried, 66 files in all, their 29 rows built by catedyn's `bench/CMakeLists.txt` and gated by its Bench job against catenae's of the same names at the pin on each of the six keys, the host's 21 equal), and the gate by a design of its own. Then his decision, a way out if the proof fails, made on 2026-12-17 once the gate's first pull request had reached catedyn's `main`: the stages leave, and the two things the gate found in the carried code, F14 and F15, are catedyn's, mended there once its copy is the source (the plan's E36 and E37). Then the removal: the workshop's second part, catedyn's pages and probes, and last the stages, and what cites them, leave catenae, with D66's amended rows changing their words. The workshop's second part is written: the probe sets are `workshop.toml`'s, and `scripts/ceilings.py` measures a second tree's by its own; the C ABI's names are pasted under a prefix, so a second library's manifest makes its own shared target; and the notebooks' bridge, `scripts/notebooks.py` and `scripts/build_site.sh` take a second library or root, each proved by the consumer's project (the plan's F16 to F19). The plan's own questions he answered the same day (its E23 to E34), and none is open: catedyn takes catenae as a checkout at a pin, its `main` is seeded, and the proof comes before C9's freeze. The removal is written: the stages and everything of theirs leave catenae (the plan's 3.1), `fdbd0bb` the last commit of `main` that holds them; what stayed and named them is reworded (3.3), the Fixed point example's codec path a high-pass and a trim between the unpack and the pack, with corners taken from octaves to frequencies in integers, counted by the ratchet's `codec_path_q31` and `codec_path_f32`; the probe set `dynamics_fixed` is `gain_fixed`, and it and the designers' probes are measured again (Bench run 50377860390); D66's amended rows say what happened; and what the names still match is listed with its reasons in `docs/design/breakout_names.md` (the plan's section 6, test 6). |
| CL | Storage the caller supplies | D67, accepted 2026-12-16, answering the trial's T5. Its first pull request changes contract headers, and where the work stands to C9's freeze of them the maintainer has not yet said. Its design, in the detail it is written from, is `docs/design/caller_storage.md`, over the sketch `docs/sketches/caller_storage/`, audited and revised by the maintainer's choices of its record. Its pull requests are the design's section 10: the contract (`backing_value`, `backing_size()` and the reset that takes one in the stage traits, `backing<Stage>(values)` and the chain's reset with its refusals, `check::backing_length` and the audit level's record and overlap checks, `named`, `steady` and `parallel` carrying a backing with `backing_sizes()` and the others refusing, the generic harness's driver, fixtures, compile-fail cases, requirements and the contract pages' sections); `delay_line` in `float` and `double`, its battery in an image of its own, its requirements, ratchet rows and probe; the pages (the example, a slapback in a dry and wet pair, the C ABI's section and its ninth kind of row, the notebook and the guide's page, D53); and fixed point, by a design of the design's section 5. The trial's delay stays until the echo lands, and `trial/` goes with it then. The first is written: the contract, its battery `tests/test_backing.cpp` in `catenae_tests_control` with 25 compile-fail cases, CAT-STAGE-025 and 026 and CAT-CHAIN-025 to 031. The second is written: `delay_line` in `float` and `double`, its battery in an image of its own, `catenae_tests_delay_line`, CAT-DELAY-LINE-001 to 023, its ratchet rows and the probe set `delay_line`. The third is written: `examples/slapback.h` and `.cpp`, a slapback in a dry and wet pair at a rate the host gives at run time, its line sized from `backing_sizes()`; the C ABI's ninth kind of row (section 7.5) and its section `slapback` with the delay in each read made from frames, CAT-CAPI-009; the executed notebook `notebooks/slapback.ipynb`, the reads' responses and the fade's comb; and the guide's page, A line the caller owns, after Ducking and de-essing. The fourth is written: fixed point, by the design's section 5 and the maintainer's choices of 2026-12-17 (its M26 to M29): q15, q31 and Q4.27, a fraction and a fade's gain Q0.32 words, the gain `floor(k 2^32 / L)` exactly, weights Q1.30 made in integers, a read's products summed exactly in 64 bits, faded there and rounded once; its battery `tests/test_delay_line_fixed.cpp` in `catenae_tests_delay_line`, bit for bit against a model written again from the requirements, CAT-DELAY-LINE-024 to 028; its ratchet rows in q31 and q15, their baselines to be copied from the first Bench run that measures them. |
| CD | A feedback delay | D68, accepted 2026-12-16, after CL's contract and `delay_line`, on which it stands. Its design, in the detail it is written from, is `docs/design/feedback_delay.md`, over the sketch `docs/sketches/echo/`, audited and revised by the maintainer's choices of its record. Its pull requests are the design's section 11: the stage in `float` and `double` (`unit::frames` and `q23_8` with their rows, `feedback_delay`, its designer, `dc_blocker` and the controlled form, the mix's rows from a generator in mpmath carried by `tools/tablegen` and checked by CTest, its battery in an image of its own with the trial's delay carried in as a model, its requirements, ratchet rows and probe, and `trial/` removed whole with `docs/trial.md`); the pages (the example, a tape-loop echo with a chorus and a flanger beside it, the C ABI's section and its kind of row with a backing and a control, the notebook and the guide's page, D53); and fixed point, by a design of the design's section 8.2. The first is written: `unit::frames` and `q23_8` (CAT-UNIT-001, CAT-FORMAT-004); `catenae/dc_blocker.h` (CAT-DC-BLOCKER-001 to 005) and `catenae/feedback_delay.h` with its designer in `src/feedback_delay_design.cpp` (CAT-FEEDBACK-DELAY-001 to 024, its limits 017 to 024); the mix's rows, `tools/reference/make_feedback_delay_rows.py` (mpmath, CI's `--check`) into `tools/tablegen/feedback_delay_rows.h`, carried by `tools/tablegen/feedback_delay_tables.cpp` into `detail/feedback_delay_tables.h` (`tablegen.FeedbackDelayTablesAreTheGeneratorsOutput`, CAT-FEEDBACK-DELAY-TABLES-001); its battery in an image of its own, `catenae_tests_feedback_delay`, with TapTools' delay as a model in `double` (`tests/feedback_delay_support.h`, CAT-FEEDBACK-DELAY-016) and eleven compile-fail cases; its ratchet rows (`bench/icount/feedback_delay_main.cpp`) and the probe set `feedback_delay` with `link_gate.FeedbackDelayImageHasNoSoftwareDouble`, their baselines and ceilings Bench run 50179671259's; and `trial/` removed, its findings in `docs/trial.md`. The second is written: `examples/tape_echo.h` and `.cpp`, a tape-loop echo whose time a host turns as a knob, a state-variable low-pass in its loop, and beside it a chorus and a flanger of chunk 8, each time a control an LFO's chain makes; the C ABI's tenth kind of row, a chain that holds a backing and whose stage takes a control (section 8.3), and its section `tape_echo` with the delay alone made from frames and its controlled form in each read, CAT-CAPI-010; the executed notebook `notebooks/tape_echo.ipynb`, the repeats, the mix, the glide, a moving read and its fold, and the flanger's comb; and the guide's page, A tape-loop echo, after A line the caller owns. The third is written: fixed point, by the design's section 8.2 and the maintainer's choices of 2026-12-17 (E25, the repeats rounded toward zero; E26, the feedback and the mix in Q1.30; E27, the glide's speed one `int64` at 32 + sigma bits): `feedback_delay` and `dc_blocker` in q15, q31 and Q4.27, the blocker one section of the fixed biquad kernel (CAT-DC-BLOCKER-006 and 007), the read `delay_line`'s weights (`detail::delay_fixed_weights`, factored out with no bit moving), the designer in integers alone, the mix's five rows in Q0.31 from the generator (CAT-FEEDBACK-DELAY-TABLES-002) and the ramps by quotient and remainder; its battery `tests/test_feedback_delay_fixed.cpp` in `catenae_tests_feedback_delay`, bit for bit against a model written again from the requirements (`tests/feedback_delay_fixed_support.h`), its floor, its rest and its glide against `double` as Limits (CAT-FEEDBACK-DELAY-025 to 035, its limits 033 to 035; 036, the step held to its words, and 037, a Limit on a long glide against `double`, came on 2026-12-23 with CH's reading of its fixed point); the ratchet's rows `feedback_delay_*_q31`, `_q15` and `callmax_design_feedback_delay_q31` and the probe set `feedback_delay_fixed` with `link_gate.FeedbackDelayFixedImageHasNoSoftwareDouble`, their baselines Bench run 50288154457's and the probe's ceilings, recorded again with the speed's rescale where a design is taken up, Bench run 50335598205's. |
| CH | Several reads of one line | D72, the maintainer's choices of 2026-12-18 and 2026-12-19, on issue 130; before C9, since the line is public surface its freeze takes in (H8). Its design, in the detail it is written from, is `docs/design/taps.md`, over the sketch `docs/sketches/taps/`, audited and revised by the maintainer's choices of its record. Before its first pull request, and not its own: the read point's saturation in `feedback_delay`, in `float` and `double` (H12, pull request 152). Its pull requests are the design's section 10: the line (`catenae/line.h`, both stages over it with no pin moving, its requirements and battery, the outside project's second stage, the contract page's section, the assumption and the glossary's row); the multitap in `float` and `double` (the glide shared in `detail`, the stage, its designer, its battery in an image of its own, its requirements, ratchet rows, probe and link gate); the pages (the line's example and the multitap's, the C ABI's sections, the notebooks and the guide's pages, D53); and fixed point, after its model and the maintainer's reading of it (H17). The first is written: `catenae/line.h` (CAT-LINE-001 to 011, its limits 010 and 011), `delay_line` and `feedback_delay` over it, every pin of both batteries the same bits; its battery `tests/test_line.cpp` in `catenae_tests_delay_line`, every read the line holds against a model over the whole input in every format; AOU-024; and the outside project's `scrub`, a stage over the line that reads back through its own frames, frozen or not. Its rows and ceilings are recorded again from its Bench run (the design's section 9, item 14). The second is written too: the glide in `detail/glide.h` and `src/glide_design.cpp`, `feedback_delay` over it with no bit moving; `multitap<S, Ch, Taps, Read, Chunk>` (`catenae/multitap.h`), its design `multitap_design<S, Taps, Read>` the spec and the glide's two words, at most 62 taps in `float` and 30 in `double`; its battery an image of its own, `catenae_tests_multitap` (`tests/test_multitap.cpp` and `test_multitap_limits.cpp`, over `tests/multitap_support.h`), with four compile-fail cases (`multitap_*`); its requirements `requirements/multitap.sdoc` (CAT-MULTITAP-001 to 018, its limits 012 to 018); its ratchet rows `bench/icount/multitap_main.cpp`'s, the probe set `multitap` with `link_gate.MultitapImageHasNoSoftwareDouble`, their baselines and ceilings from its Bench run. `steady` holds a multitap of one tap alone, since it runs its stage in place (CAT-MULTITAP-011), until `docs/design/steady.md`, by which a `steady` is in place only where its ports are one type and holds several. The third is written too: the pages. `examples/freeze.h` and `.cpp`, a stage of the reader's own over the line that passes its input until a host freezes it and then plays the frames before the newest round as a loop, at any speed either way, each time held to the line where it enters, its battery `examples/freeze_battery.cpp` in `catenae_tests_delay_line`; `examples/multitap_pattern.h` and `.cpp`, `multitap | mix`, four taps at a pattern's beats whose times a host moves between calls and whose place it moves along the equal-power path, a new matrix every 64 frames; the C ABI's sections `capi/freeze.cpp` (`freeze`, `freeze_mono`) and `capi/multitap.cpp` (`pattern` and `taps`, rows of the ninth kind, and `pan`), each chain run against the C ABI bit for bit; the notebooks `notebooks/freeze.ipynb` and `notebooks/multitap.ipynb`, the second measuring each tap against its time, a glide's pitch beside a linear ramp's and `mix`'s dip of 3.01 dB in one ramp against 0.012 dB by the host's steps; and the guide's pages, A line of your own after Writing a controlled stage, and Several reads of one line after A tape-loop echo. The fourth, fixed point, follows its model (`docs/sketches/multitap_fixed/`, which commit `5d14a8e` is the last to hold) and the maintainer's reading of it on 2026-12-23 (the design's H19 to H25 and section 5.1). Ahead of it, and not CH's, the library's fixed-point glide step, which the model found leaving int64 for designs the designers accept, is held in a pull request of its own: the point to its word, its error to int64 and the new speed to 2^61 (CAT-FEEDBACK-DELAY-036), no bit moving where the step was defined. With the hold, by H26, the glide that never ended is mended in the same step: a speed of 0 that would stay 0 short of the time, which a time 2^-20 frames or more away, to 1.42e-3 frames at the longest glide, gave at a glide of 13,593 to 16,383 frames or of 19,222 and more, is one unit toward it, and the point crawls there (CAT-FEEDBACK-DELAY-027); and the frame a long glide rests on, 2.8 % sooner than `double`'s at 480,000 frames over one frame and 53 % later at 48,000 frames over 6.7e-6 frames, is a Limit (CAT-FEEDBACK-DELAY-037). It is written: `multitap` in q15, q31 and Q4.27 (the design's 5.2), its designer and its glide in integers alone, at most 61 taps, each tap keeping its own glide's word and its speed's scale, read frame by frame in every read; its battery `tests/test_multitap_fixed.cpp` in `catenae_tests_multitap`, bit for bit against a model written again from the requirements; its requirements CAT-MULTITAP-019 to 024, the last three limits against `double`; its ratchet rows `multitap_*_q31`, `_q15` and `callmax_design_multitap_q31`, and the probe set `multitap_fixed` with `link_gate.MultitapFixedImageHasNoSoftwareDouble`, their baselines and ceilings from its Bench run; the model's sketch removed. |
| CN | Getting started | D70, the maintainer's choices of 2026-12-17, over the spike `docs/sketches/getting-started/`; before C9, which waits for all of it. It is in five pull requests, the fourth ordered when the first three had landed and the fifth, its PDF, by the maintainer's choice of 2026-12-23. Its first is written: a generator's type answering for the `emit`, `overlay` or `tap` that holds it, by its design note (`docs/design/generator_name.md`), with the holders' design. Its second is written too: the two frequency helpers, `cycles_per_sample` and `fraction_of_nyquist` (`catenae/frequency.h`, CAT-FREQUENCY-001 to 003), each one division in the type its hertz is written in, `float` or `double`, the rate any number, an integer hertz refused, and no range checked. Its third is written too: a spec's defaults and a status in words (G5). Fifteen specs' members have defaults in their headers, as `async_servo_spec`'s had (`svf_spec`, `biquad_spec`, `butterworth_spec`, the four FIR specs, `async_bank_spec`, `delay_line_spec`, `feedback_delay_spec`, `fft_spec`, `frame_clock_spec`, `loudness_spec`, `pink_noise_spec`, `ppm_spec`): a spec with no member given is made by its designer in every format the stage has and is what its name says, a frequency, a time or a rate among its values a conventional one at 48 kHz (the maintainer's choice of 2026-12-18) and a member whose zero means none still zero (CAT-STAGE-027); `status_words(status)` (`expected.h`, CAT-EXPECTED-007) is a status's name and meaning as a string constant. The values are the change's author's, read by the maintainer on 2026-12-18, who set the echo's repeats at 0.8; the dynamics' four specs left for catedyn while it was open, and their defaults, `agc_spec{}` as a leveler among them, are catedyn's to take (section 13); the `designers` probe's `svf` figures, where `from_spec` is no longer inlined, are Bench run 50440547929's. Its fourth is written too: `tutorial/` and the five pages. `tutorial/` is a project of its own that adds the checkout (its `CMakeLists.txt`, `CATENAE_ROOT` the checkout above it by default): `first_sound.cpp`, `bassline.cpp`, `bassline.h` with `live.cpp`, `echo.cpp` (the bassline into `feedback_delay`, a dotted eighth of 18,000 frames at a feedback of 0.4, its line a `std::vector` of `backing_sizes()[0]` floats) and `vca.h` with `bassline_vca.cpp`, each step writing a WAV file through `wav.h` (a file stream, which MSVC's warnings take where `std::fopen` would be refused), each linking the tutorial's own handler, `check_failed.cpp`, which prints the failed check's code and stops (`short_output.cpp`, which no page shows, passes an output too small, and `tutorial.a_failed_check_says_which` reads check 2 from what it prints, by `expect_check.cmake`, on every leg, the boards among them), and each setting its thread to flush subnormal results to zero by `flush_to_zero.h`, as the build states its host does (AOU-008; the audit level stops a program that does not), and `same_sound.cpp`, the check that step 3's `render()`, called for buffers of 256, 1, 480, 63, 512, 1024 and 7 frames, writes `bassline.wav`'s samples bit for bit. Step 3's program fetches RtAudio 6.0.1 at its commit (`b4f0490`) with `FetchContent`, and `-DTUTORIAL_LIVE=OFF` leaves it out. The steps link `catenae::contraction`: step 2 and the check are two programs, and where GCC fuses a multiply and an add (its default, on any target with the instruction, AArch64 among them) each program's inlined stages round differently and the bits differ. CTest builds the project with the build's toolchain and choices, its standard among them, under catenae's test warnings as errors (`-DTUTORIAL_CHECKED=ON`), and runs each step and the check (`tutorial.BuildsAndSoundsTheSame`, `-L tutorial`); on the Cortex-M boards step 1 is run and the others built, a board's 4 MB of data, or the M55's 2, holding step 1's 1.5 MB and no other step's 6, which stands (the maintainer's choice of 2026-12-23). `ci.yml`'s hosted job compiles `live.cpp` on a push to main on Linux GCC, macOS and MSVC (`scripts/ci_scope.py`'s `live`), on Linux with ALSA's headers. `scripts/check_detail.py`, `check_guards.py` and `check_layout.py` read `tutorial/` as catenae's own code. The pages are `guide/src/getting_started/` (A first sound, A bassline, Through the sound card, An echo, A stage of your own), the first part of the guide's book ahead of its chapters, written by D53's rule; `scripts/check_budgets.py` holds each to 600 words, and the guide's About page points a reader to them first. As the pages landed the print edition was the guide's and left them out; a PDF of their own came in a pull request after the pages' (the maintainer's choice of 2026-12-23). Its fifth is written too: `guide/print/backend.py` writes two Markdown files from the one book, the guide's chapters and Getting started's pages, and `guide/print/build.sh` sets each (`catenae-guide.pdf`, `catenae-getting-started.pdf`); `scripts/build_site.sh` runs it where a tree has it and copies both PDFs to the site's root before the links are checked, so a page's link to a PDF that was not built fails the build; `docs.yml` installs the print tools ahead of the site's build and keeps both PDFs as the run's artifact; and the guide's About page and Getting started's first page link to them (D46 as it now reads). The chapter that uses catenae with a library built on it is catedyn's, in a Getting started of its own (catedyn's Y16), and not one of these five. Each change to the public surface changes a contract header and brings its requirements and its tests. What is open is section 13's. |
| CV | A response of any length | D74, accepted 2026-12-25, on issue 131; before C9, since the stage, the view and the exchange are public surface its freeze takes in. Its design, in the detail it is written from, is `docs/design/partitioned_fir.md`, over the sketches `docs/sketches/partitioned_fir/`, audited and revised by the maintainer's answers. Its pull requests are the design's section 15. The first is a change to `steady` and to a holder's name, by a note of its own, `docs/design/steady.md` (its W1 to W13 accepted and its four questions answered on 2026-12-25), over the sketch `docs/sketches/steady/`; it does not wait for the others and is written: `steady` in place only where its configuration has one port type, found by the type or the name of the stage it holds and given its design, a holder's name binding the backing inside it, and a lookup refused where a backing of its type or name reaches another stage. Then: the stage in `float` and `double`, stepping (`sized_table_view` and D37's clause, the design and its designer, the scalar kernel, the battery in an image of its own, the requirements, ratchet rows and first probe set); the exchange (the triple buffer factored out of `mailbox.h`, `exchange<T>` and `exchange_slots<N>`, `settled(state)` in `fft_fir` and passed on by `steady`, the contract page, the battery, and the rewording of D19 and D44); the fade, and the stage through the exchange between threads, with the second probe set; the pages (the example, a stereo room, the C ABI's thirteenth kind of row, the notebook and the guide's page, D53); and fixed point, after its model and the maintainer's reading of it. The exchange is written, ahead of the stage by the maintainer's word of 2026-12-30: it serves `fft_fir` and any stage that answers `settled(state)`. None of the others is written until the maintainer says that a reading by someone qualified is done. |
| CP | The analyzer contract's mend | D73's choice of 2026-12-26, done, pull request 176: CAT-ANALYZER-004 to 007, CAT-TAP-007 and CAT-OUTSIDE-004. It was the first of four pull requests of a pitch detector, D75's, accepted 2026-12-27 on issue 132, whose design is catinuum's `docs/design/yin.md`, over the sketch `docs/sketches/yin/` there (both written here, and here until 2026-12-31; `528ee164` holds them). On 2026-12-30 the maintainer moved the detector to catinuum, the library for pitch and time (D73 as it now reads), so the other three (the detector in `float` and `double`; its pages; fixed point, after its model and the maintainer's reading of it) are that library's, by the design's section 12, and C9 does not wait for them. The three waited for the maintainer's word that a reading by someone qualified was done, and on 2026-12-30 he said that the detector is cleared. |
| CQ | Bands | D76, accepted 2026-12-28; before C9, all of it. Its design, in the detail it is written from, is `docs/design/multiband.md`, over the sketch `docs/sketches/multiband/`, audited and revised by the maintainer's answers. Its pull requests are the design's section 15, in two runs. The crossover and the holder: the seam (`svf`'s kernel with its advance apart from its mix, no bit moving, and the designer's tangent and Butterworth Qs shared; `bands.h` and `redesign.h`; the size rule; and this row); the crossover, at orders 4 and 8, and the band sum, in `float` and `double`, in both forms, with the table generator; the holder of bands and the multiband, with a chain's state that names its chain, on which catedyn's multiband compressor can be built; the pages (the example, the C ABI's section, the notebook and the guide's page, D53); fixed point, after its model and the maintainer's reading of it; and the remaining orders, 1 to 16. The bank and the meter: the filter bank in `float` and `double`, in both forms; the band meter, with the analyzer's example and its pages; and their fixed point, after its model, which is not built. The nine are done. The first pull request is written. `catenae/bands.h` has the lists and their makers, `standard_bands<N>`, `spaced_bands<N>` and `explicit_bands`, with `at_rate<S>()`, `crossover_frequencies()` and `band_edges()`, each a constant expression in the list's own type with no maths library (CAT-BANDS-001 to 013, 006 a limit: a spaced list's centres drift between its ends), and `catenae/redesign.h` the two forms' argument (CAT-REDESIGN-001); their battery is an image of its own, `catenae_tests_crossover`, with twelve compile-fail cases (`bands_*`) and `link_gate.BandsImageHasNoSoftwareDouble`. The labels were read against ISO 266:1997's table 1 and are its preferred frequencies; IEC 61260-1:2014's own table of them, its Annex E, was not read, and the maintainer accepted the one in the other's place on 2026-12-28. `is_size_exempt<T>` (`stage_traits.h`) is what the 512 bytes ask (CAT-STAGE-007, AOU-026): a chain's by default, `parallel`'s too, and in `steady`, `named` and `feedback_delay` that of the stage they hold. The seam is the kernel's: `svf_advance` moves a section's states on and returns its two nodes, in `float` and `double` and in the two fixed forms, and `svf_frame` mixes them, no bit of `svf` moving, the fixed kernel's now pinned (CAT-SVF-041), and no `svf` row past the ratchet's tolerance on the five keys counted locally, `hexagon`'s waiting for its Bench run; `catenae/detail/band_nodes.h` has a section's low, band and high nodes, the first-order section and each order's lists from 1 to 16 (CAT-BAND-NODES-001 to 008, 003, 007 and 008 limits), and `src/svf_design_parts.h` the tangent and the Butterworth Qs the designers share. The second pull request is written: the crossover and the band sum, in `float` and `double`. `crossover<S, Ch, Bands, Order, Redesign>` (`catenae/crossover.h`) is of order 4 or 8, every other order and every fixed format refused in words that say what there is, and has its two forms, the static one the moving one's oracle. Its designs (`catenae/crossover_design.h`) are `crossover_design`, each crossover's words and the numbers its stage reports, and `ramped_crossover_design`, that and the ramp's length, which is always written; the designer, `src/crossover_design.cpp`, is compiled for each of the two types and works in it, and `from_table()` is a constant expression. `band_sum` (`catenae/band_sum.h`) adds the bands from the lowest up, and `splits_into_bands<T>` (`catenae/splits_into_bands.h`) is the count of bands a stage writes side by side. Their requirements are `crossover_design.sdoc`, `crossover.sdoc`, `band_sum.sdoc` and `splits_into_bands.sdoc`, and their battery joins the lists' in `catenae_tests_crossover`. `tools/tablegen/band_tables.cpp` writes a table design's words and numbers, `examples/three_bands_tables.h` its first output (`tablegen.ThreeBandsTablesAreTheGeneratorsOutput`); the ratchet's rows are `bench/icount/crossover_main.cpp`'s and `callmax_design_crossover`, and the probe set is `crossover`, with `link_gate.CrossoverImageHasNoSoftwareDouble`, their baselines and ceilings Bench run 52453364036's. The breakout plan's E12 and E34, and what repeats them, are reworded. The third pull request is written: the holder of bands and the multiband. `each_band<Stages...>` (`catenae/each_band.h`) runs a stage a band side by side, nested `parallel`'s output bit for bit from one level, its buffers the widest band's and not growing with the count; it holds each band back to the latest by its type, `each_band_by_caller<Stages...>` holds none, and either finds a band as a chain finds a stage, carries a band's backing and refuses a control or a key in one. `multiband<Crossover, Stages...>` (`catenae/multiband.h`) is an alias of the chain of the crossover, the holder and the band sum, made by `multiband_of(crossover, stages...)`, and `multiband_by_caller<...>` the same over the other holder; the alias and the maker refuse what a chain written out does not, a band that is not the crossover's width among it, one message a refusal. Its first part is any stage of `splits_into_bands<T>` bands. A chain's state names its chain, `state::chain_type` (CAT-CHAIN-035). Their requirements are `each_band.sdoc` (CAT-EACH-BAND-001 to 013, its limits from 012) and `multiband.sdoc` (CAT-MULTIBAND-001 to 010, its limits from 008), their battery is an image of its own, `catenae_tests_each_band`, with 43 compile-fail cases (`each_band_*`, `multiband_*`), and the consumer's project runs a stage of its own in a band of a multiband (CAT-OUTSIDE-005). The ratchet's rows are `bench/icount/multiband_main.cpp`'s, and the probe set is `multiband`, with `link_gate.MultibandImageHasNoSoftwareDouble`, their baselines and ceilings Bench run 52512098913's. The fourth pull request is written: the pages. The example is `examples/three_bands.h` and `.cpp`, a stereo bus in three bands with a level and a dry signal inside each, its crossovers moved by a host between calls; the C ABI's section `capi/three_bands.cpp`, the bus, and the crossover alone at five orders, in `double` and in the static form; the notebook `notebooks/three_bands.ipynb` with its four figures; and the guide's page, Splitting into bands, after A filter an LFO sweeps. The fifth pull request is written: Q4.27, by the maintainer's six answers of 2026-12-30 on the model `docs/sketches/crossover_fixed/` (the design's 1.5). The crossover in both forms, at orders 4 and 8, its spec and designs, the band sum and the multiband take `q4_27`; q15 and q31 are refused in words that say to convert. The tree is over `svf`'s fixed kernel, every node exact, rounded once and held; the designer works in `float` and derives the other words in integers; a ramp's frame is the static form of its words, and the band sum is exact and saturates once. What a step passes, a band's port and then the kernel's limits, is Limits (CAT-CROSSOVER-051 to 056, and 048 to 050 its promises; CAT-CROSSOVER-DESIGN-027 to 031, CAT-BAND-SUM-007 and CAT-BAND-NODES-009). Its battery is an image of its own, `catenae_tests_crossover_fixed`, bit for bit against a model written again from the requirements, and the typed batteries run in Q4.27 too. The example, its C ABI section, notebook and page have a q31 programme's bus; the ratchet's rows are `crossover_*_q4_27`, `multiband_3_q4_27` and `callmax_design_crossover_q4_27`, and the probe set is `crossover_fixed`, with `link_gate.CrossoverFixedImageHasNoSoftwareDouble`, their baselines and ceilings Bench run 52806836737's. The sixth pull request is written: the remaining orders. The crossover takes every order from 1 to 16 in `float` and `double`, and 4, 8, 12 and 16 in Q4.27, wherever its design holds in 512 bytes (CAT-CROSSOVER-060); an odd order is a Butterworth pair, for two bands, since past two its bands are not a quarter turn apart and gains on them leave their range (CAT-CROSSOVER-061 and 062), and at orders 2, 6, 10 and 14 the high side is inverted. No code of orders 4 and 8 moved, and an image of theirs links nothing of the designer of the orders with a real pole (`src/crossover_design_pole.cpp`). In Q4.27 at rest a band can pass its port from 12 bands of order 12 and 9 of 16, and the sum from 7 and 6 (CAT-CROSSOVER-063 and 064). Their requirements are CAT-CROSSOVER-057 to 064 and CAT-CROSSOVER-DESIGN-032, their battery an image of its own, `catenae_tests_crossover_orders`, and a second source of `catenae_tests_crossover_fixed`; the C ABI's section has the splits of orders 2, 3 and 16, and the notebook and the page say how an order is chosen. The ratchet's 15 rows are `crossover_*_lr2_4_f32`, `_bw3_4_f32`, `_lr16_4_f32` and `_lr16_4_q4_27`, `crossover_steps_lr8_4_f32`, `callmax_design_crossover_pole` and `callmax_design_crossover_lr16`, their baselines Bench run 52916046627's. The seventh pull request is written: the filter bank, in `float` and `double`. `filter_bank<S, Ch, Bands, Sections, Redesign>` (`catenae/filter_bank.h`) is a Butterworth band-pass of one to four sections at each band of a list, its peak 0 dB, band b's channel c the output's channel `b * Ch + c`; its two forms are the crossover's, `steps` the default and the moving one's oracle, and every fixed format and a Q under 1/16 are refused. Its designs (`catenae/filter_bank_design.h`) are made from a `filter_bank_spec`, a list and `band_fit`, by a band's edges, the upper one held at 0.49 of the rate, or by its centre; a design holds its sections to 512 bytes and views a table past them, and `filter_bank_table` owns the words, for a constant or a mailbox. The designer, `src/filter_bank_design.cpp`, is compiled for each type and works in it. Their requirements are `filter_bank_design.sdoc` (CAT-FILTER-BANK-DESIGN-001 to 031, its limits from 023) and `filter_bank.sdoc` (CAT-FILTER-BANK-001 to 035, its limits from 027), their battery is an image of its own, `catenae_tests_filter_bank`, with 26 compile-fail cases (`filter_bank_*`), and AOU-027 says when a table a design views is written. `tools/tablegen/band_tables.cpp`'s second output is `examples/third_octaves_tables.h` (`tablegen.ThirdOctavesTablesAreTheGeneratorsOutput`); the ratchet's rows are `bench/icount/filter_bank_main.cpp`'s and `callmax_design_filter_bank`, and the probe set is `filter_bank`, with `link_gate.FilterBankImageHasNoSoftwareDouble`, their baselines and ceilings Bench run 52677943089's. CAT-MAILBOX-004 and the mailbox's page say the second way a table design is replaced. The eighth pull request is written: the band meter, in `float` and `double`, with the analyzer's example and its pages. `band_meter<S, Ch, Bands, Sections, Hop, Channels>` (`catenae/band_meter.h`) is an analyzer that runs the static bank's own bands over the bank's own memory and holds a mean square a band a channel, or a band's summed over the channels, under an exponential time weighting, a result every `Hop` frames; its design is the bank's and a coefficient made from a time constant in frames, so F and S are designs set between calls that design no band, and every fixed format is refused. `holds_view` of a `tap` is its analyzer's (CAT-TAP-008). Its requirements are `band_meter.sdoc` (CAT-BAND-METER-001 to 018, its limits from 014), and its battery joins the bank's in `catenae_tests_filter_bank`, with ten compile-fail cases (`band_meter_*`). The example is `examples/third_octaves.h` and `.cpp`, a stereo analyzer of the 31 third-octave bands from its table at 48 kHz or made at a rate learnt at run time, its levels and its weighting carried by two mailboxes; the C ABI's section `capi/third_octaves.cpp`, the analyzer and the bank it runs, each with three sections a band and with one; the notebook `notebooks/third_octaves.ipynb` with its six figures; and the guide's page, A real-time analyzer, after Loudness and true peak. The ratchet's rows are the four `band_meter_*` of `bench/icount/filter_bank_main.cpp`, the probe set `filter_bank` holds the analyzer too, and the link gate's `FilterBankAudioPathLinksNoMathsLibrary` and `FilterBankDoublePathLinksNoMathsLibrary` hold the bank's and the meter's audio path in each format, the second by `scripts/link_gate.py --maths`; their baselines and the set's ceilings are Bench run 52704125502's. The ninth is a record: the bank and the meter were modelled in fixed point (`docs/sketches/bank_fixed/`, `reading.md` what it found) and by the maintainer's choice of 2026-12-31 are not built in it, since a chain that converts to `float` around a bank costs about a tenth of one in Q4.27 on a core with an FPU, and without one Q4.27 still asks some 745 million instructions a second for 31 bands at 48 kHz (the design's MB86); and the ramp of order 10, 2.76 times its rest on the host, stays as it is (MB87). |
| CE | What equalizers built on catenae ask of the filters | The maintainer's choices of 2026-12-31, on what a library that writes equalizers on catenae's public surface would find missing; before C9, which waits for all six pull requests of its design, the maintainer's own choice over the recommendation, which for those six was the mend and the ramp alone. Five pieces of work, in eight pull requests. The first two are a pull request each, merged, 195 and 196. One: a call of catenae's that a type of a caller's could send to a function of the caller's own namespace is qualified (issue 166, CAT-OUTSIDE-006), `scripts/check_fft_namespace.py` reads a second tree by its `workshop.toml`, and the check of the thread's flush-to-zero setting is public, `flush_to_zero_as_stated<S>()` (CAT-COMPILER-005). Two: an FIR of any phase may state a negative nominal latency, a causal filter's group delay at its reference being below 0 where it boosts (CAT-FIR-DESIGN-004, CAT-FFT-FIR-DESIGN-002). The other three share one design, D78, decided the same day (`docs/design/filter_surface.md`, audited and revised by every finding; his answers are its section 6): a design's response and delay read at any frequency; a designer over a caller's own rows, which works out their latency, tails and residue and returns a status; and low and high cuts of 6 to 48 dB an octave in both `svf` and `biquad`, the choice between them the application's (issue 170). They are six pull requests, in the maintainer's order, the design's section 7, and all six are written. The mend: the reader's kernel, private, and one scan over it by which the biquad's and the svf's designers state the delay of the words they hold and its deviation, the scan tuned so that the svf's `float` designer does not double; the `float` and `double` biquad's residue the larger of its constant and a bound from the rows, once that bound is proved or run over far more designs; CAT-BIQUAD-DESIGN-011 amended; and the tests' pins, the tables, the notebooks, the design rows and the probe sets that state such a number recorded again. As built: the scan is `src/latency_scan.h` over `catenae/detail/response_kernel.h`, the nominal latency the kernel's reading bit for bit and the deviation the largest over points the sections place, in a band of power gain at least 0.4921875 of its largest (3.08 dB), one rule for every family, `biquad`'s designers reading in `double` and `svf`'s in its own type; the residue's bound is an argument and no proof, run against the stage over 39,842 designs with none past it (`tools/residue/biquad_residue.cpp`, CAT-BIQUAD-DESIGN-015), so the limit that some `float` Butterworths passed their residue, CAT-BIQUAD-015, is withdrawn, its number not used again; a `float` biquad at a very low corner is still made, and CAT-BIQUAD-DESIGN-011 states the case measured, a peaking section of +12 dB and Q 10 at 20 Hz of 192 kHz whose rows give 4.22 dB and whose stage gives 9.56 or 5.42 dB by its input's level; and a `float` `svf`'s latency stands from the `double` design's by up to 3.64 % at 1e-4 of the rate (CAT-SVF-DESIGN-034, a Limit), a high-pass's, a notch's and a peak's read with no middle term in the numerator (CAT-RESPONSE-KERNEL-007, a Limit). No output moved. The ramp: the `float` and `double` `ramped_biquad` in the form the design calls *ahead*, D56's requirements reworded, the card's cross-fade for a tone. As built: each coefficient is read in the frame its product is used, so that a frame is direct form I by its own rows and a cut whose order changes between odd and even under a constant no longer passes its level, 87.1 full scales at a step and 33.2 over 1,024 frames before and less than 8e-4 over any length to 48,000 now; a short ramp to a low corner is louder than it was under a tone above it (CAT-RAMPED-BIQUAD-023); a length below 3 frames is 3; at rest the stage is `biquad` bit for bit as it was, and no bit of fixed point moved. The reader: `catenae/response.h` and `catenae/fft_fir_response.h`, `response_at`, `group_delay_at`, `in_series` and `at_control`, their requirements and a battery image, and the outside project reading a design through them. As built: `catenae/response.h` (`response_at`, `group_delay_at`, `in_series`, `at_control`) and `catenae/fft_fir_response.h`, apart because it holds a transform, over the private kernel the designers' scan reads (`catenae/detail/response_kernel.h`), so a design's nominal is the public reading at its reference bit for bit, in `double` for a biquad and in its own type for an `svf`. A numerator's zero on the unit circle takes the delay's limit, and one beside it the delay its words have: a notch whose b2 is one `float` step under b0 reads a delay of -30,198,978 frames at its corner where the sketch read 9.53. Read in `float`, a level is within 5e-4 dB of the words' own to a Q of 10 and 4e-3 dB to 90, from -20 dB up, and a delay within 5e-5 and 1.5e-4 of the delays it is the difference of (CAT-RESPONSE-017, a Limit). An FIR's taps are summed in two words of the reader's type, so a reading in `float` does not lose digits with their number. The response and delay of a `float` biquad section cost 154 and 181 instructions a point on the Cortex-M4F, and of an FIR of 63 taps that do not mirror 7,776 and 19,860. Its battery is the image `catenae_tests_response`, the probe set `response` holds no software `double` and no function of the maths library on any Arm key, and no output and no design's stated number moved. The rows: `catenae/latency_band.h`, `biquad_rows`, `svf_rows` and `from_rows()`, with a battery image, and the outside project making a design from its own rows. As built: a millionth of the largest gain is the floor of `everywhere` in every format, measured over 2,653 q31 biquads, 68 q31 Butterworths and 6,712 `svf` rows (`catenae_rows_survey floor`): without one a q31 biquad's deviation reads up to 5.5e8 times its `double` design's, and with it three of them read over 1.05 times and none over 2; at 1e-10 of the power it begins to cut what passes. One scan reads a caller's rows (`src/rows_scan.h`): at the designers' points, and for a cascade between them too, since rows no designer here makes, a bell beside a far broader one, could state 0.83 of a dense search's deviation; over 300,000 drawn cascades it is within a 32nd of a dense search's apart from five ties at the band's edge, and a pole under 1e-6 from the circle reads shorter, one section more than a cascade (CAT-ROWS-SCAN-003 and 004, Limits). In fixed point a caller's cascade is scaled to the peaks of that walk where they pass the designers' scan's, which misses a peak of two real poles far under the rate, and refused where its words, which Q2.30 moves, peak at 4 or more at a joint all the same (CAT-BIQUAD-ROWS-001 and 005); a fixed-point numerator that rounds to zeros is refused, where its stage would be silent; and numerators that multiply to 1e50 or more are refused, past which a tail's search could run for minutes (CAT-BIQUAD-ROWS-005). The guard of a biquad's rows lets through words that are another filter at a low corner, which the card states as Q19 asks; an exact tail of 2^31 frames or more is refused. The round trip gives back every design of `from_spec()` bit for bit, 65,464 of 65,772 drawn cookbook designs and 102,083 of 102,151 `svf` ones, the rest the shelves the guard refuses and the `double` designs whose own tail is past that limit (CAT-BIQUAD-ROWS-012, CAT-SVF-ROWS-011, Limits); a biquad whose response stands under a millionth of its largest gain somewhere, a bell of -122.5 dB, comes back with another deviation (CAT-BIQUAD-ROWS-012). A `float` `svf` from rows links no software `double`. No output moved and no designer's number but two exact tails: in `double` a few designs whose poles are within about 1e-6 of the circle, and on a 32-bit target a count between 2^30 and 2^31 frames, which was stated as the largest value. The cuts in `biquad`: every order from 1 to 16 in the type, `butterworth_response`, the spec's `order`, the plain idle and first-order rows, and the Limits, `biquad` stepped across parity among them; issue 170 stays open for band-pass and band-stop. As built: `butterworth_spec`'s `response` and `order` stand after its `cutoff`, so a cutoff by position means what it did; the real pole of an odd order is the first row, {b0, b1, 0, a1, 0}, and the rows an order does not need are at the end, {1, 0, 0, 0, 0}, in no tail and no fixed-point scaling, by the path a caller's trailing rows take. No design made before moved a bit: 275,000 drawn over the five formats print the same lines before and after (`tools/cuts/design_bits.cpp`). An order in the spec has its own type's rows and numbers in every format, and its output is its own type's in every finite value with contraction off, but for a -0 that is +0. A cut's words are within 1e-6 of the formula in `double`, 3e-4 in q15 and 0.04 in q31 and Q4.27, and in `float` within 0.02 from 1e-3 of the rate, each bound one and a half to three times the largest of 100,000 corners an order (`tools/cuts/design_distance.cpp`, CAT-BIQUAD-DESIGN-016). Limits: `biquad` stepped from an odd order to an even one passes the settled level by up to 87.1 full scales on a constant of 0.5 at 20 Hz of 48 kHz, twice that an octave lower, and by 32.3 on a 50 Hz tone in `float` and `double`, where a step from even to odd passes it by 0.5 and 0.55; in fixed point, whose histories are the signal's own, either passes it by under 1e-4 and by 0.244 (CAT-BIQUAD-023); under `ramped_biquad` the constant passes in every format and the tone by up to 0.295 at any length, where two stages faded pass it by 0.012 (CAT-RAMPED-BIQUAD-025); and in `float` at 1e-4 of the rate a cut of order 16 holds its corner at -9.83 dB and a tone a decade under a high-pass at -58.7 dB and no lower, and one of order 15 at 1.1058e-4 passes a tone 9.9 dB too loud, where q31 is within 0.35 dB of the `double` design at any corner and within 0.0615 at 1e-4 itself (CAT-BIQUAD-024, CAT-BIQUAD-DESIGN-006). The cuts in `svf`, with the page: three sections, the spec's `order`, the controlled design with it, the fixed-point idle sections' Limit; and an example of both families' cuts with its C ABI section, its notebook and the guide's page, which recommends neither family, the guide and the two families' cards written before reread by the same rule. As built: `svf_spec`'s `order` is its last member, so a spec by position with the seven before it means what it did; the real pole of an odd order is the first section, {g, 2, 0, 1, 1} or {g, 2, 1, -1, -1}, and the sections an order does not need are at the end, {g, 2, 1, 0, 0}, in no latency, tail or residue. No design made before moved a bit, the controlled ones and the refusals with them: 19,200 draws over the five formats print the same lines before and after (`tools/cuts/svf_design_bits.cpp`). An order in the spec has its own type's numbers in every format; its output is its own type's in value in `float` and `double`, at rest, ramping and under a control, for an input of at most 2^100 and 2^900 (near the largest value the larger type can overflow alone, CAT-SVF-048), and in fixed point within one of the last bit: 64,947 of 402,653,184 frames in q15, every one in a high-pass of order 2, 4, 5 or 6, 3 in q31 and 7 in Q4.27 (CAT-SVF-044). Every section a stage runs is in the count of sums, so near a resonance of 1 an order can be refused that its own type takes, from 0.931 in q15 and 0.984 in q31 (CAT-SVF-DESIGN-039). The controlled design holds with an order: each corner reads as the formula's within 9.5e-4 in `float` at a resonance of 0, as the designed one does, and no accepted range was found to hold a corner refused alone, of 1,569 tried and 401 accepted, at resonances where the section that passes the cut is what passes its limit (CAT-SVF-CONTROLLED-DESIGN-014). A change of order between calls passes a constant at any ramp, and a 50 Hz tone of half scale by 0.434 of full scale at a step, 0.088 over 1,024 frames and 0.005 over 48,000 (CAT-SVF-047). In q15 orders 6, 7 and 8 stop under 0.49 of the rate, at 0.4896, 0.4888 and 0.4881 for a low-pass and 0.4895, 0.4889 and 0.4884 for a high-pass (CAT-SVF-DESIGN-038). The page's example is `examples/cuts.h` and `.cpp`: a channel's low cut and high cut at a rate learnt at run time, each of a slope from 6 to 48 dB an octave by the spec's `order` in one type of eight, written once over a structure that names a family, `in_biquad` or `in_svf`, and the response a panel draws from the designs' readings. Its C ABI section is `capi/cuts.cpp`, fifteen rows of the first kind: the channel in each family (`cuts_in_biquad`, `cuts_in_svf`), a cut alone in each in `float`, `double`, q31 and q15, of any order its type runs, and in q31 and q15 types of two sections, and a stepped `biquad`; the cuts alone in types of their longest write their design's reading at 225 frequencies. The notebook `notebooks/cuts.ipynb` sets each stage's output beside its reading and the formula, measures every change of order among 1 to 8 stepped and ramped, the low corners, the corners each designer makes and a lower order in a longer type, and prints section 5.3's table, its costs read from `bench/baselines.json`. Its ratchet rows count one q31 low cut's design at 100 and 20 Hz in each family, since `svf`'s count of its sums grows as the corner falls. Beside the design the maintainer chose the same day two small pull requests of their own, each as recommended; whether C9 waits for these two he has not said. One, written: every table that states a latency's deviation refuses one below 0 and states none (CAT-BIQUAD-DESIGN-005, CAT-SVF-DESIGN-021, CAT-CROSSOVER-DESIGN-011, CAT-SVF-CONTROLLED-DESIGN-008, CAT-FILTER-BANK-DESIGN-017), as an FIR's table did; and the deviation, the filter bank's residue, an FIR table's symmetry and an FFT FIR's DC and Nyquist bins are read by their bits, in a constant and at run time by one path, the compiler's `__builtin_bit_cast` (DEV-022, named in `catenae/detail/float_bits.h` alone), so whether one of them is refused is the same whether or not the thread flushes subnormals to zero. The builtin was his own choice over the recommendation, which was not to, if every compiler of CI's has it; no audio output changes. The other: `check_detail.py`, `check_layout.py` and `check_umbrella.py` read includes and macros as `check_fft_namespace.py` now does, with tests. |
| C9 | Freeze | The 1.0 contract freeze, once C7 and C8 have shown the architecture holds all of it. It waited for CQ, and for catedyn's first pull request on the holder of bands, its multiband compressor in `float` and `double` (D76), and both are done. It waits for CE, all six pull requests of its design (D78, the maintainer's choice of 2026-12-31). |

### 10.1 What can run in parallel

Three things are strictly serial: C0a, then C0b, then C1. CF follows C1 at once. The stage
work may start beside it, but nothing from C2 to C6 that rests on a contract CF is testing
is frozen until CF has passed.

```mermaid
graph LR
    C0a[C0a ground: builds, CI, harness] --> C0b[C0b contract headers]
    C0b --> C1[C1 chain, handoff, mailbox on trivial stages]
    C0a --> H[Harness rows, per stage]
    C0b --> F[C4 floating FFT engine, compiled]
    C0b --> K[Kernels and designs: FIR, biquad, Kaiser, Butterworth]
    C1 --> CF[CF fit: skeletons of rational, bridge, async]
    C1 --> E[C2 edges: pack, unpack, dither, mix]
    C1 --> S[C3 filter stages, up2 and down2]
    K --> S
    C1 --> A[C5 meters, direct correlation]
    F --> B[C4 FFT FIR, planar_section]
    C1 --> B
    F --> T[C5 stft, istft, spectral gain]
    C1 --> T
    S --> Q[C6 fixed-point profiles, per stage]
    C1 --> Q
    T --> Q
    F --> X[C6 fixed-point engine; back-end adapters, per back end]
    X --> XS[C6 fixed-point spectra, Q31 istft]
    T --> XS
    CF --> CA[C6 C ABI from its manifest, notebooks]
    Q --> CA
    CF --> R[C7 rational]
    S --> R
    CF --> BR[C7 bridge]
    K --> BR
    CF --> AS[C8 async]
    K --> AS
    S --> SV[CS svf: the stage, then its rows and pages]
    SV --> CC[CC controls: the contract, the units, then svf's cutoff]
```

| Workstream | Needs | Can start |
|---|---|---|
| Harness rows (a stage's counts, sizes and layout row, and its family's probe image for the link-stage gate) | C0a's harness | With each stage |
| The floating FFT engine | C0b | With C1: nothing in it depends on the chain |
| Kernels and designs | C0b | With C1: a kernel takes spans and knows nothing of stages |
| Fit (CF) | C1 | At once after C1 |
| Edges (C2), filter stages (C3), analysis (C5: meters, direct correlation) | C1; C3 also the kernels | After C1, beside each other |
| Block stages (C4) and the transform domain (C5: `stft`, `istft`) | C1 and the FFT engine | When both are in |
| Fixed-point profiles and back-end adapters (C6) | The stage, or the FFT interface | Per stage and per back end, independently |
| The C ABI and the notebooks (C6) | CF's manifest; the stages a notebook measures | Per notebook |
| `rational`, `bridge`, `async` (C7, C8) | CF; then `rational` the L/M stages, `bridge` and `async` the FIR kernels, `async` also `handoff` | The three in parallel |
| The state-variable filter (CS) | The stage contract's tails and residue, which its battery holds against its own kernel; the trial's findings | Now; its fixed point after its floating stage, its pages after both, its signal-rate cutoff in CC's third pull request |
| Controls and events (CC) | D61; the chain's entries and the traits, which its first pull request changes; `svf`'s kernel, for its third | Now: the contract first, then the units' stages, then the filter's cutoff, each after the one before |

Inside C1, `handoff` and `mailbox` are independent of `chain`; only `feeding` and `fed_by`
need both.

What keeps parallel work from colliding:

- **The contract headers have one owner** and change only by a decision in section 1. A
  workstream that finds the contract wrong raises it; it does not patch it in passing.
- **A workstream adds files; it does not edit shared ones.** Each stage is its own header,
  test file and benchmark row. Build lists are per directory.
- **Every workstream merges through the same gates**: the warnings, the compile-fail
  battery, the ratchet and the size ceilings.

Optional, after C1: an hour or two modelling port, stage, junction and chain in SysML v2's
textual notation, kept only if it exposes something the code and the compile-fail battery
missed.

## 11. Documentation

### 11.1 Who reads what (D32, D46)

| Document | Answers | Reader | Made with |
|---|---|---|---|
| `README.md` | What is this, and how do I build my first chain? | Someone deciding whether to use it | Hand-written, short |
| Getting started | How do I get from a clone to a sound? | A newcomer who knows C++ and wants to hear something first | Five pages of at most 600 words, the first part of the guide's book (`guide/src/getting_started/`), their code included from the programs of `tutorial/`, which the battery builds and runs (D70) |
| The guide | Why is the library shaped this way, and how do I use it and write a stage for it? | An experienced software engineer new to embedded hardware | mdBook, its code included from compiled examples |
| The reference | What exactly does this stage promise? | An integrator with the header open | Doxygen, from the headers |
| The record | Why is it this way, what changed, what knowingly departs from the rules? | The maintainer; a reviewer or assessor | `PLAN.md`, `CHANGELOG.md`, the deviation log, `docs/audits/` |

**Notebooks** are for what has to be seen: responses, group delay, the layout comparison.
They are committed executed and drive the shipping code through its C ABI, so they arrive
with it. A notebook has two jobs, the maintainer's choice of 2026-12-07 (the audit of
2026-12-01, finding 36): it is its page's measurement record, asserting the numbers the page
quotes, and it is where the page's figures are drawn. It is not a document read on its own:
the reader reads the guide, and goes to the notebook to check it. **Measurements** are
tables generated from the benchmark's output, with their provenance in the data.

**Figures.** Each chapter shows at least one figure, its key one, and as many more as
teach. One that shows behaviour (frames per call, a ramp, a response) is drawn from the
shipping code: by the page's notebook, which exports it as SVG into
`guide/src/figures/<notebook>/` (`notebooks/figures.py`'s `export()`, which
`scripts/notebooks.py check` compares byte for byte), or by a script from the output of the
example it illustrates (`guide/src/figures/steady.svg`, which a CTest check compares). One
that shows structure (a chain's stages and ports, where a configuration and a state live) is
drawn by hand as SVG. One style, `notebooks/figures.py`'s, the same in a notebook as in the
guide: Santa Fe's colours (the maintainer's choice of 2026-12-07), the icon's turquoise first,
then terracotta, plum, ochre and sky, on adobe's cream with its brown for ink, `steady.svg`'s
too, a palette checked for colour-blind readers in both schemes (by a validator outside the
repository, whose result `figures.py` records: the first three colours pass on every pair, the
fourth and fifth only as neighbours, so those two take a dashed and a dotted line), values
labelled where they first appear, a label in a shade of its series colour that reaches 4.5:1 in
either scheme, edges and tolerances drawn, light and dark, and for a reader who cannot see it a
title and a text description in each SVG, which the site gives the image as its description
beside the alt text where a page places it.

One published site carries the guide and the reference, cross-linked. The icon and favicon
are in `assets/icon/`.

### 11.2 Keeping it short

1. **One home for each fact.** A number lives in one place that a machine checks: a test's
   pin or a generated table. Everywhere else links to it.
2. **A contract is a card, not an essay.** Every stage's header opens with what it does in a
   paragraph of words, its method cited there and what it assumes of its caller said there,
   then the same fixed fields as a table, then where its requirements are. Each row of the
   table stands on one line, within the column limit: Doxygen renders a line that continues a
   cell as a row of its own, with an empty label. The contract's own members are documented
   once, on the stage contract's page, and excluded by name from the undocumented-member
   check. `include/catenae/gain.h` and `requirements/gain.sdoc` are the pattern:

   ```cpp
   /// @file gain.h
   /// @brief `gain`: a level that ramps when it changes, so a change does not click.
   ///
   /// A `gain_design<S>` holds a level and a ramp of R frames. A design set between calls starts a
   /// linear ramp from the level applied now to the new one, each frame's level computed from the
   /// goal rather than accumulated, so the ramp's last frame applies the goal exactly; R = 0 jumps,
   /// and so does a change from a level that is not finite, from which no ramp would be.
   /// ...
   ///
   /// | Contract    |                                                                                                    |
   /// |-------------|----------------------------------------------------------------------------------------------------|
   /// | Ports       | `port<S, Ch>` in and out                                                                           |
   /// | ...         |                                                                                                    |
   /// | Limits      | a level that is not finite                                                                         |
   ///
   /// Its requirements, @reqref{CAT-GAIN-001} to @reqref{CAT-GAIN-009}, are in
   /// `requirements/gain.sdoc`, its limit @reqref{CAT-GAIN-007}.
   ```

   ```
   [REQUIREMENT]
   UID: CAT-GAIN-002
   TITLE: A new level
   KIND: Promise
   WHEN: A level is set between calls (``set_design()``) with a ramp of R frames.
   THEN: >>>
   The k-th frame of the ramp (k from 1) applies goal - step x (R - k), with step = (goal - start) /
   R, so the R-th applies the goal exactly and the levels move monotonically; R = 0 jumps to the
   goal.
   <<<
   RATIONALE: >>>
   A level that jumps puts a step into the signal, which is heard as a click; ...
   <<<
   ```

   A requirement is one promise, or one limit (a known failure mode), with its identifier, a
   title, a WHEN and a THEN, and a RATIONALE where the reason is not plain. A test cites the
   requirements it pins with a marker StrictDoc reads, `// @relation(CAT-GAIN-002,
   scope=function)`; StrictDoc lists each requirement with those tests and, on the site, their
   results, and a script checks that every identifier is cited by a test and every test cites
   one. A contract page's requirements are a document of the same kind, which the page links
   where it makes each point.
3. **A header describes the present, in words.** What the code used to do is the changelog's;
   why is the requirement's RATIONALE, and a decision of section 1 names the requirements it
   led to, not the other way round, so a header names no decision, section of this plan or
   assumption by number. A deviation's number (`DEV-<nnn>`) stays beside the construct it
   excuses, where the suppression check counts it. How a number was measured is the generated
   table's.
4. **Budgets, enforced like the size ceilings.** A header comment, the README and a guide
   page each have a length ceiling checked in CI.
5. **A guide page answers one question**, starts with the answer, and every listing is
   included from an example the build compiles and the battery runs.
6. **One glossary** (`docs/contracts/glossary.md`, whose rows the guide prints as a page of its
   own): the words of a signal (sample, frame, block, port, format, level), of a stage (stage,
   configuration, state, workspace, reset, design, spec, designer, profile, kernel, latency,
   input group, shortfall, lead, tail, residue), of a chain and what stands beside one (chain,
   strip, generator, analyzer, tap, junction, mailbox, exchange, queue, frame clock), of the transform
   domain (bin, segment, hop, window) and the check level. A word has the one sense its row
   gives, or the two the row names and tells apart; a length or a time is counted in frames, and
   the N frames a transform reads are its segment (the maintainer's choices, 2026-12-03).
7. **Built as strictly as code**: Doxygen's warnings are errors, links are checked, the
   README's quick start is compiled.

`CLAUDE.md` follows the same rule: a short map of where things are and which rules bind. It
exists already, written from this plan; C0a adds the build and test commands and every
later milestone keeps it current.

Untried: Doxygen and mdBook were not installed where the plan was audited. Whether `@req`
is an alias or a built-in command, and how a Markdown table survives in a `///` comment and
the formatter, is settled by C0a's smoke test.

### 11.3 The guide's reader and shape (D41)

The reader is an experienced software engineer who has not worked on embedded hardware.
catenae's shape is strange to that reader and obvious to an embedded one, because each part
of it answers a constraint the desktop never shows. So every chapter has three steps and
nothing else: what you would naturally write; what it costs on the target, measured, with
the command that reproduces the number; what catenae does instead, as code that compiles.

| Chapter | The constraint it shows | What it leads to |
|---|---|---|
| Where memory lives | Flash, RAM, `.data` and `.bss`, the stack; why there is no heap | Configuration, state and workspace; reset |
| The audio callback | A deadline every block; nothing in it may fail, wait or allocate | Checks at the edge, designs, `expected` |
| What arithmetic costs | An FPU that has no `double`; fixed point and where the binary point is | The `float` profile, Q formats, the golden model |
| Stages and chains | A mistake that should not survive compilation | Ports, joints, the compile-time proofs |
| Rate and latency | A stream that changes rate; a dry path that must line up with a wet one | Ratios, exact latency, `oversample`, `parallel` |
| Bursts and buffering | A callback that must return n frames for n, around a stage that works in blocks | Input groups, shortfall and lead, `steady`, the exact pull; the figure of 9.5 |
| Threads and clocks | Two call sites that cannot share a lock | Junctions, mailboxes, exchanges and queues |
| Measuring | A cost that is not measured is not known | The ratchet, size probes, the layout benchmark |
| Writing a stage | | The contract, a card, a battery |

The guide assumes C++ and what a filter is. It does not teach signal processing, and it does
not re-explain to an embedded reader what they know: that reader has the reference.

### 11.4 When each part is written

| Milestone | Documentation it ships |
|---|---|
| C0a | The README; `CLAUDE.md` extended with the build and test commands (it carries the standing rules already, D53 among them); Doxygen, mdBook and the budgets tried on one header and one page, then in CI; the site published |
| C0b | The glossary, the card and `@req` conventions, the stage, junction and analyzer contract pages |
| C1 | The mailbox contract page. The guide's chapters on where memory lives, stages and chains, bursts and buffering, threads and clocks, and measuring; "Writing a stage" |
| C3 | The chapters on the audio callback (which needs a real design), what arithmetic costs, and rate and latency |
| C2 to C5 | A page as its code lands, each around a tested example; every stage's card |
| C6 | The notebooks; the fixed-point and back-end pages; the C ABI reference |
| C7, C8 | The converters' pages |
| CT | A section of the page on rates within a family, and the stage's card |
| CQ | The pages on splitting into bands and on a real-time analyzer, with their stages' cards |
| C9 | The guide read end to end and trimmed |

A page is written with its code, in the same change, by the workstream that writes the code.
The guide's chapters are the exception in who writes them, not in when (D53): the workstream
spawns a Fable-model agent for the chapter, hands it the compiled examples and the contract
pages the chapter rests on, and the chapter lands in the same change. The repository's
`CLAUDE.md` carries this as a standing instruction, since a session follows the instruction
file and not the plan.

## 12. What is carried in

**From DspTap** (ported, each with its tests): `sample_traits.h`, `subnormals.h`, `math.h`;
`fir_kernels.h`, `kaiser.h`, `nyquist.h`, `quantize.h`, `decimate.h`; `iir_design.h`,
`iir_tables.h`, `iir_kernels.h` (the biquad cascade, per sample and per block) and
`detail/cx_math.h` under them; `butterworth.h`; `chain.h` as a model; the FFT (`fft.h`, the
srdif engine at C4, the fixed-point engine with `fft/fft_arith.h` at C6); `analysis/` for
the test instruments; the bench harness with the layout benchmark and the QEMU counting
plugin; the style files. From its spike branch only: `fft_fir.h`.

**From SampleRateTap:** `async`'s `spsc_ring.h` for `handoff`; `rational`'s `basic_stage`
as the model for rate-changing stages; the ratchet and ceilings scripts. Its engines come at
C7 and C8, with their plans' settled decisions read first.

**Written new, not carried:** `convert`, `unpack` and `pack` (neither library has them),
with `convert`'s rounding and saturation; the lookup from a `fixed<>` tag to its traits; a
saturating multiply for a fixed-point gain and a saturating sum for a fixed-point mix;
`handoff`'s fill policy, its discard at a start, `serves` and `report`; the atomic
operations on a plain word; the mailbox.

**The carried fixed-point arithmetic** is three sets of traits over raw integers, with no
wrapper types, on purpose:

| Traits | For | What they fix |
|---|---|---|
| `sample_traits` | FIR datapaths | Q1.14 and Q1.30 coefficients, a 64-bit accumulator, one rounding point, a saturating output |
| `iir_traits` | recursive kernels | Q2.29 and Q2.60 states with two guard bits, Q2.30 coefficients, exact wide products, truncation chosen so no limit cycle survives, saturation at the output only |
| `fft_arith` | FFT butterflies | Q1.30 twiddles, saturating add and subtract, a rounding shift, block headroom |

A linear kernel does not know where the binary point is: the same integer arithmetic filters
Q4.27 and Q0.31 alike, bit for bit. So for a linear stage a headroom format costs no new
kernel; its floor in LSBs is the one already pinned and its signal-to-noise against nominal
full scale is that less the headroom (24 dB in Q4.27). What the binary point does change is
a nonlinearity, dither's amplitude, a threshold, a meter in dBFS: those take `F` from the
format.

**The port is not mechanical in nine places:**

- **Allocation.** The designers, `decimate.h`, `chain.h`, the FFT's tables and
  SampleRateTap's engines size `std::vector`s at construction. Each becomes a state sized by
  template arguments, a ROM table, or a caller's span.
- **Rejection.** `butterworth.h` and SampleRateTap's engines throw through
  `tap::dsp::raise`. Each becomes a design with `make()`.
- **Compile-time designs.** DspTap's rest on `detail/cx_math.h`, built on `std::bit_cast`,
  which C++17 `constexpr` cannot evaluate. Each becomes a generated, committed table with a
  bit pin, and the generator is a host tool in the build.
- **The float accumulator** (D36): a new numeric design with new floors, and with its order
  of summation chosen first. The carried kernels' strict ascending order is the noisiest in
  `float`: at 773 taps it measured -131.4 dBFS, against -142.7 for four interleaved partial
  sums and -151.6 summing from both ends toward the largest tap (-156.3 accumulating in
  `double`). The order is one that Helium and Neon can meet, so a vector back end does not
  move a floor. GCC fuses a `float` multiply-add by default on every FPU that has one and
  ignores the contraction pragma, so a `float` FIR's bits differ between targets unless its
  kernel is in the compiled core.
- **Shifts** (section 7.3): what C++20 defines and C++17 does not goes through one helper.
- **The FFT's conventions.** DspTap's engines use exp(+i) and pack the Nyquist bin's real
  part at index 1; D25 is exp(-i) with every bin stored. The port conjugates and unpacks,
  and the engines get new bit pins: DspTap's fingerprints do not carry.
- **Reset values.** Where a carried class's `reset()` sets something other than zero, that
  becomes the stage's `reset` (D49): `rational`'s stage starts each channel at its design's
  row length with one pre-advance pending; the guard band filter and the decimator start at
  their tap count less one; `async` starts from its configured targets.
- **Which frame of a group writes.** The carried decimators and L/M stages write a group's
  output when its first frame arrives (one frame in from rest gives one frame out, which is
  what the pre-advance above is). That convention is kept, since their latency and the
  vectors C7 compares against depend on it, and it is what `max_lead` publishes: such a
  stage never trails and leads by up to (M - 1) / M of an output frame.
- **The asynchronous converter's servo and phase arithmetic.** The carried servo is one
  class in `double` that calls `exp` on every pull (about fifty software-double calls on a
  Cortex-M33), whatever the sample type. Under D36 it is rewritten for the `float` image,
  with its own measured numbers at C8, and `async`'s comparison with SampleRateTap is then
  to a tolerance in every format.

A carried file is a port, not a copy, and since 2026-12-03 its fixes are made here alone:
both libraries are retired (D15). The versions the plan was written against, and the last:
DspTap 0.7.0, SampleRateTap 0.9.0.

## 13. Open questions

None gates a milestone. Deferred designs, each named where it is deferred: a block-floating
forward transform and Q15 resynthesis (D38); a `parallel` that re-aligns at run time (D43); a
two-step pull (D52); ARMv6-M (section 6.1); a Neon adapter and an HVX back end (section
7.2); a jitter buffer (section 6.1); a stage with two audio inputs (section 2); sending MIDI, a
timeout on a held CC 6, and a stage that reads MIDI (D69); a MISRA checker and a safety case
(section 8); a fader's
taper as a ramp law for `gain`, linear in the fader's position rather than in amplitude, Jamoma's
MIDI gain ((p / 100)^4.817, 100 at 0 dB and 127 at +10 dB) the model (C6); a swept sine, and a
pull entry for a chain that changes the rate after an `emit` (D55); and, beside the bands (D76), a
linear-phase crossover in the crossover's place, which a mastering mode will want, a multirate
analyzer, a vocoder, designed after the bank and with it where its home is, and a key into a band, in
the bands' own layout, designed with catedyn's ducker. The graphic equaliser that stood here is
cateq's (D77).

**Spatial audio and arrays of microphones** (the maintainer's choice of 2026-12-30, on what the
bands of D76 can serve). Two items are on the roadmap. Neither is designed, has a milestone, or is
asked of C9.

- *An ambisonic decoder*, an example first. A decoder whose matrix differs below and above a
  crossover needs its two bands in phase, which `crossover` promises at an even order, and a matrix
  a band, which `each_band` runs, a band's channels out not being held to its channels in:
  `crossover<float, 4, 2> | each_band<mix<float, 4, 8>, mix<float, 4, 8>> | band_sum<float, 8, 2>`
  compiles, first order to eight loudspeakers. What is to be designed is the matrices, for a layout
  of loudspeakers and from published literature. A sound field's rotation and the near field's
  correction come after it, and whether any of it is a stage of this library's, or of a library
  built on it, is that design's question.
- *A complex filter bank at a reduced rate.* `filter_bank`'s bands are real and at the full rate, so
  each costs what a filter of the whole signal does, and has no phase to weigh one microphone against
  another by. A bank of complex bands, each at a fraction of the rate, with a synthesis bank to match
  and its aliasing stated, is what an adaptive beamformer needs, and a canceller that works in bands.
  Its design weighs it first against `stft` and `istft`, which give complex bins already: the
  cancellers' sketch over them held 15.0 to 18.3 dB of suppression at a segment of 512 frames, 39.3
  to 40.4 at 1,024 and 42.0 to 42.5 at 2,048, where the canceller itself holds 41.7 to 42.7, its
  output 256, 768 and 1,792 frames late (section 10.2's record in `docs/design/cancellers.md`, on
  the branch `AEC`, D71). So what such a bank has to bring is that depth at less delay.

**Getting started** (D70) leaves these open. The sound card: he ran `tutorial/live.cpp` on macOS, through CoreAudio, on
2026-12-23, and it plays; on Windows and Linux it is compiled, on a push to main, and its
callback has run on neither. The change by which a generator's
type names its `emit` (`docs/design/generator_name.md`, decided 2026-12-17) has run under GCC 13
and Clang 18 alone before its pull request: MSVC has compiled none of it, where a chain of
single bases staying empty and a constructor template inherited through two `using`s are
reasoned and not shown. Its second revision had no reader but its author, save for R9, which
the pull request's review read and R11 replaced; R11 and R12 have had none. By R11 a lookup
that compiles on `main` is refused, one by a type that names one stage beside a holder of that
type with no name; none is in the tree, and a library outside that has one names the holder.
The specs' defaults (G5) were chosen by the change's author, by one rule (what the spec's name
says, at conventional values at 48 kHz, zero where zero means none). The maintainer read them
on 2026-12-18 and set the echo's repeats at 0.8, where the author had 0.5.
`svf_control_range`, whose zero is the spec's own corner, is not a spec and was left. The
dynamics left for catedyn while the change was open, so four specs' defaults are not in it and
were catedyn's to take, which it did (its Y15, with `gate_spec{}`'s), by the same rule: a compressor 4:1 above -18 dB with a hard knee and no
make-up, its attack 480 frames and its release 4,800; a limiter at -1 dB, its release 2,400
frames; an expander 2:1 below -50 dB, at most 40 dB, with no hold, its attack 48 frames and its
release 4,800; and, the maintainer's choice of the same day, `agc_spec{}` a microphone's leveler
(toward -20 dB, raised by 24 dB at most and lowered by 12, its gate at -50 dB, its times 9,600,
480, 12,000 and 150,000 frames) where he had kept it the stage that does nothing on 2026-12-06
(`docs/audits/2026-12-06-agc-design-second-response.md`, D-I), a spec of zeros then written by
position.

**Pitch** (D73, D75) leaves these open, each catinuum's, the companion library for pitch and time. The
detector is designed (catinuum's `docs/design/yin.md`, with its sketch and its audit, which its
first pull request took from here), and its code, which waited for the reading its row names, was
cleared, the maintainer's word of 2026-12-30, and is written there, in `float` and `double`. It
has been measured on synthetic signals alone: no speech, no instrument and no measured room. A ready-made chain ahead of it, a detector for
rates under 22.05 kHz, and anything that follows a pitch from result to result are not begun.
What a reading of DspTap's three primitives (`yin.h`, `psola.h` and `pvoc.h` at `b26a7db`) found
a library of shifters to meet on the public surface: a transposition has no unit, so a ratio of
rates cannot be a control (issue 133), where a period can, in `unit::frames`; an analyzer's
result reaches a stage through the caller alone, read between calls on the chain's thread and
given as a control or a design (section 6.2); no control reaches a stage at or after a segmented
one, so a phase vocoder between `stft` and `istft` takes its ratio as a design, from the next
frame of the spectrum; and an LPC envelope by the autocorrelation method reads the windowed
segment in time, which a stage between the two does not see, so that stage frames its own input
or the library writes its own pair over `fft_plan`. Each is that library's to raise as an issue
where it meets it (`docs/design/breakout.md` section 2, rule 3).

**A response of any length** (D74) leaves these open. Its code waits for the reading its row names.
A `fir_design` that views a table it would hold by value (the design's R2 and 8.2): a direct FIR
short enough for its taps to be in the configuration cannot be made over the caller's table, so
`fir<double, 1, 63, fir_phase::any>` is by itself the 512 bytes a configuration may be (D54; `lead
sizes` of `docs/sketches/partitioned_fir/audit/`), and the composition that runs a response with no
latency, that FIR beside a `steady` over the partitioned one, does not form in `double` at a hop of
64. It is a stated limit, and a design of its own if a use asks.

**A control or a key by its holder's name** (`docs/design/steady.md`, Q2; the maintainer's answer of
2026-12-25) is to be built, as an item of its own and not with that note's change. A holder's name
binds the one backing inside it, and `control<Name>` and `key<Name>` over a named holder are refused
today. They are to drive the one control or the one key inside it, and a name over a holder of two
is refused, as a backing's is. It rewords D61, CAT-CONTROL-004 and CAT-NAMED-004. No sketch has
built it.

**The control input** this section held until 2026-12-09 is decided, as D61: a port of its own
for a control at signal rate, given at the chain's call and allowed only where every stage
ahead of its stage is frame-synchronous and of ratio 1. A key is not one of its uses, being
audio (the design's S4); it is D65.

**A float filter that holds its gain below 1e-3 of the rate** (the audit of 2026-12-01, finding 3)
is answered by `svf`'s form, measured in CS's first pull request: its low-pass settles on a step
at unity whatever `g` rounds to, where the direct form's gain at DC is a sum of nearly cancelling
coefficients, whose error `biquad_design.h`'s card states and a test pins. What the form does not
hold is a small signal far under a large one: an integrator's step
below half the last bit of a state near the large one's level is lost, a dead band `svf`'s card
states (CAT-SVF-005 and CAT-SVF-006). The settled gain in dB of an order-2 Butterworth low-pass
in `float`, from a step, and of `svf` at four sections:

| Corner | Step | `svf` | `butterworth` | `svf`, four sections |
|---|--:|--:|--:|--:|
| 1e-4 | 0 dBFS | +0.00000 | +1.15888 | +0.00294 |
| 1e-4 | -40 | +0.00042 | -0.98457 | +0.00140 |
| 1e-4 | -80 | +0.00051 | -3.12877 | +0.00093 |
| 2e-4 | 0 | +0.00060 | +0.00363 | +0.00062 |
| 2e-4 | -40 | +0.00062 | -0.66072 | +0.00008 |
| 2e-4 | -80 | +0.00065 | -0.90320 | -0.00025 |
| 1e-3 | 0 | +0.00004 | +0.00056 | -0.00006 |
| 1e-3 | -40 | +0.00002 | +0.03245 | -0.00019 |
| 1e-3 | -80 | +0.00000 | -0.01108 | -0.00010 |
| 1e-2 | 0 | -0.00000 | -0.00019 | +0.00001 |
| 1e-2 | -40 | -0.00001 | +0.00041 | -0.00001 |
| 1e-2 | -80 | -0.00001 | +0.00016 | -0.00001 |

And how far below the `double` stage's a tone at a quarter of the corner comes out of a `float`
low-pass, riding on a DC of 0.5 (gone: more than 390 dB down):

| Corner | 40 dB under | 60 dB | 80 dB | 100 dB |
|---|--:|--:|--:|--:|
| 1e-3 | 0.000 | 0.002 | 0.858 | gone |
| 1e-4 | 0.002 | 0.810 | gone | gone |

```sh
build/tests/catenae_tests_svf --gtest_filter='svf.ALowPass*:svf.AFloatStageHasADeadBand*'
```
