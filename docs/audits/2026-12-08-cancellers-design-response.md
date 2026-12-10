<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the cancellers' design

The audit is `2026-12-08-cancellers-design.md`: 58 findings on `docs/design/cancellers.md` at
`36a11b5`. This file records what was done about them. It is a record: it is not kept up to date
with the design, and where the two differ the design is right, and `PLAN.md` over both.

The design was revised the same day, before the maintainer read either. Where a finding was an
error of fact or of contract with one correct answer, the revision makes it. Where it leaves a
choice, the revision writes the design as the recommendation below and marks it so, and the choice
is the maintainer's.

The design proposed its decision as D60, which went to the FFT's lengths on 2026-12-08, and named
its milestone CC, which went to the control input on 2026-12-09 with D61; the milestone is CX, the
maintainer's choice of 2026-12-10. Below, *CX's decision* is that one, numbered when it lands, and
where this record was written with CC it now reads CX; the audit record keeps the names it read.

## The choices

Fourteen, each with a recommendation. The maintainer agreed to all fourteen, as recommended, on
2026-12-09, and asked that C be read first against the control input's design, which is about to
be decided. Read against it, C is narrowed the same day (the last section), and he confirmed the
narrowing.
"Design" is `docs/design/cancellers.md` at the commit that adds this file, where each is also
listed (section 14).

| Choice | The problem | Recommended | Where |
|---|---|---|---|
| A (findings 1 to 4) | The loop was registered as a chain, sat in a `steady` that a `double` design overflows, claimed `Forward`'s exact latency, and stated no tail while closed. | The loop is frame-synchronous itself, as `steady` makes a block stage (it gathers a block and emits one), `B - 1` frames late plus `Forward`'s nominal latency, with no exact latency. Its 512 bytes follow `Forward`'s, as `agc`'s follow its weighting's: when `Forward` is not a chain, the loop's own fields and the canceller's design count within them. A closed loop has no tail: CX's decision exempts it from CAT-STAGE-019 while closed; `tail_frames()` reports the open loop's, which the battery checks with the loop open. | CX's decision; design 7.1, 7.4 |
| B (5) | The howl detector's design is 1,144 bytes in `double` and 640 in `float`, its resonators' coefficients most of it: it fits no configuration, and by view it would take the canceller off the mailbox. | The design holds the bands' count, edges and Q (a few numbers); the coefficients are computed into the state by `reset()`, in the compiled core, by a routine that calls no maths library, so they are the same bits on every target. `tap{howl_detector{...}}` then fits. | design 5.8, 8.2 |
| C (7) | The suppressor's receive guard and the loop's bus gain are gains keyed by a second signal, which `PLAN.md` 3.5 leaves undecided. | CX's decision decides both as gains keyed by channels of the stage's own port, as section 2 allows: the receive guard by the suppressor's reference channels, the bus gain inside the loop, which holds the canceller that computes it. Neither crosses between stages. *Narrowed on 2026-12-09 (the last section).* | CX's decision; design 4.1, 6.3, 7.5 |
| D (8) | The detector and the guard have no published source; the detector was derived from faust-icc's code. | Written from the literature where it reaches (a two-pole resonator bank, Steiglitz, and catenae's own `biquad` sources), read before 12.6; the growth, ceiling and level decisions and the guard's state machine stand as the stages' own and are named so on their cards, as the leveler's gate is (D59). Their rows are re-measured. | design 1, 5.8, 8.2 |
| E (9) | The battery's reverb, on which the bus gain's 19.40 dB and every reverb row rest, is vendored FAUST material under its own licences. | The battery writes its plate from the paper (J. Dattorro, "Effect Design, Part 1", JAES 45(9), 1997), a test fixture; faust-icc's baseline comparisons are dropped. Every row the plate carries is re-measured and recorded as moved. Carrying the FAUST material would be a licence decision, D33's. | design 11.2 |
| F (10) | `spectral_reverb` is MuTap's own measured negative result, and C16 was chosen without that. | Not carried. MuTap's negative result stays in its frozen tree; the reverb mixes of C16 stay, around any reverb a caller brings. | design 1, 8 |
| G (14) | A guard and a rescue in one canceller re-arm the guard, which ducks 30 dB, after every lift. MuTap never composed them. | `make()` refuses a guard together with a rescue, as MuTap's two classes never had both. | design 5.7, 5.9 |
| H (15) | The draft's bus gain ducked the backing track. | The aux channels do not pass through `Forward`: the loop adds them to the feeds after the bus gain, through a `mix_design<S, Aux, R>` of its own design, as MuTap adds aux after its chain. | design 7.1, 7.2 |
| I (16, 17) | One row of bits on every target fails for a designer that calls the target's maths library, for the guard's and detector's `log10` and `pow` every block, and for MuTap's `cosf` and `powf` constants in the oracle's lines. | Pins are taken over designs given as tables (`from_table()`), so no target's library moves a pin; `make()` is held to MuTap's presets bit for bit in `double` and within a stated bound in `float`. The suppressor's window and MuTap's other constants are generated tables, checked whole on x86-64 Linux as the third-band tables are. The guard and detector compare in the linear domain or through catenae's own `log2` and `exp2`, with no maths library on the audio path, and their decisions are re-measured. | design 5.9, 9.2 |
| J (18) | A transform's tolerance does not bound an adaptive recursion; MuTap measured vDSP failing two `float` rows. | On the CMSIS-DSP and vDSP legs, the canceller's and the suppressor's batteries check the claim groups' limits as measurements, not bits or a tolerance; a limit that fails there is a stop condition, reported, not loosened. | design 9.2, 15 |
| K (19 to 22, 44) | The claims had no estimated time, no job of their own, no exclusion elsewhere; the bare-metal cost was unknown; some headlines are sweeps no CI can run. | Before 12.1, two measurements: MuTap's default battery timed on the hosted runner, and its M33 selection run as M4 soft float under QEMU. The claims images run in a job of their own, on demand and nightly, Linux GCC at `boundary`; every other leg, the audit pass, the C++20 and 23 builds, waf's `--alltests` and `docs.yml` exclude the label. Every number is classed: gated in the default battery; a sweep, run once off CI and recorded with its command and host; or printed by nothing, so given a test or dropped. CX's decision says so. | CX's decision; design 11.3, 11.5 |
| L (23, 24) | The rescue is built first and tested last; 12.4 held several pull requests' work. | Keep C8 (feedback before echo), and measure the rescue in 12.1 on the bare canceller's open-loop path change (MuTap's own test, and G.168's path change without the suppressor), its stop condition decided there. Split the loop's work into three: the loop and the guard; the detector and the shifter; several feeds. Nine pull requests in all. | design 12 |
| M (25) | Moved rows would be set against MuTap's printed figures from other hosts, with no criteria. | Every moved row is compared paired, on one runner in one job: MuTap against catenae before MuTap retires, through the oracle sketch extended. The explorations that move rows (10.1, 10.3) land before the retirement. Each states its criteria before it runs; 10.1's are MuTap's own (lag within one, at least 99 % the same voicing, at most 0.5 % false voicing, at least five times cheaper). | design 10, 12, 13 |
| N (53) | MuTap's wake-word work has no home. | Not in CX: it stays in MuTap's frozen tree as a record, until a milestone takes it up. | design 1 |

## Every finding, and where the revision answers it

The design's sections at the commit that adds this file.

| Findings | Done | Where |
|---|---|---|
| 1 to 4 | choice A, written as recommended | 7.1, 7.4, 14 (CX's decision) |
| 5 | choice B; the stop condition now names the detector and the counts | 5.8, 5.9, 8.2, 15 |
| 6 | `canceller_design` is a class made by `make()` or a checked `from_table()`; `canceller_spec` the aggregate with setters | 5.9 |
| 7 | choice C, narrowed on 2026-12-09 (the last section) | 4.1, 6.3, 7.5, 14 |
| 8, 9, 10 | choices D, E, F | 1, 3, 8, 11.2 |
| 11 | the decay prior and the narrowband guard are the Kalman core's; tests that trip the guard, which no fingerprint line does | 5.3, 9.3, 12.1 |
| 12 | the suppressor adds B frames; `steady{canceller | residual_suppressor}` is `2 Block - 1` late; 4.2's comparison redone | 4.2, 6.1, 6.2 |
| 13 | both shadows, as MuTap has them, chosen by what reads them | 5.7 |
| 14 | choice G | 5.7, 5.9 |
| 15 | choice H | 7.1, 7.2, 7.5 |
| 16, 17 | choice I; the list of maths-library calls completed | 5.9, 9.2 |
| 18 | choice J | 9.2, 15 |
| 19 to 22, 44 | choice K | 11.3, 11.5, 14 |
| 23, 24 | choice L | 12 |
| 25 | choice M | 10, 12, 13 |
| 26, 27 | the statistic, the hold in blocks, the leaky counters, the drop ratio, the arming and the watchdog's reset stated; the latch's time constant measured | 5.7 |
| 28 | the order rules for bit equality | 9.3 |
| 29 | the decrement corrected | 5.3 |
| 30 | the three statistics' rules for several references, to be designed with 7.7's measurement | 5.5 |
| 31 | `reset()` copies the design's counts; a soundcheck is one phase value with its count; on 2026-12-09 O1's counts gave way to events (the last section) | 5.8 |
| 32 | no exact latency; nominal 0 | 5.2 |
| 33 | "whatever finite filter", and a limit | 5.2 |
| 34 | the suppressor's tail to a stated level, its residue and its seed | 6.4 |
| 35 | the sketch rewritten; 8.4's forms with a fan-out `mix` and `steady` | 4.3, 8.3 |
| 36 | moot under choice F | 8 |
| 37 | `path()` takes a span of the caller's for its scratch and is named in CX's decision as a boundary entry; readings carry a count | 5.11 |
| 38 | the FFT namespace | 5.13 |
| 39 | D47: each stage's contract compiles at q31; its arithmetic is refused there until it is designed | 9.1 |
| 40 | the glossary's rows, and *guard* and *reference* qualified | 11.4 |
| 41 | CX's decision decides the loop's delay | 7.2, 14 |
| 42 | 7.3's assertions | 7.3 |
| 43 | notebooks named for their pages | 12.9 |
| 45 | 5.12 rewritten | 5.12 |
| 46 | 10.1's dependents and its error | 10.1 |
| 47, 48 | the four rooms, the two support headers, the four tests, the generator's pin, the register's classes and its drift rows | 3, 11.1, 11.2 |
| 49 | each detail corrected; numbers given their commands | throughout |
| 50 | a stop condition on the embedded cost, and 10.1's target | 10.1, 15 |
| 51 | what each oracle line exercises, and lines added for what none does | 9.3 |
| 52 | the loop period is the loop's to give the guard | 5.8, 7.2 |
| 53 | choice N | 1 |
| 54 | the oracle carries MuTap's committed lines as they are; `docs/sketches/cancellers/oracle/` | 9.3 |
| 55 | a stop condition on the soft-double legs, bisected first | 15 |
| 56 | the battery holds states static | 5.10 |
| 57 | O5 notes counsel | 14 |
| 58 | measured by 12.9's first run | 12.9 |

## Choice C, read against the control input's design

The maintainer asked, when he agreed to the fourteen, that C be read against the control input's
design: `docs/design/control.md` on branch `ccr-8b95b4d0-qn12ro`, read at `2f10df8`, written out,
audited and revised, its questions all answered and the decision about to be made. Its rows are
S1 to S63; "control 3.6" is its section 3.6. What it changes here, the design's sections in
brackets:

- **C is narrowed** (4.1, 6.3, 7.5, 14). That design makes a key audio, not a control, with a
  design and a decision of its own, which takes up the compressor and the leveler keyed by it, the
  question D59 left to `PLAN.md` 3.5 (S4, S42, control 8.1). Had CX's decision decided the two
  gains as keyed gains, that question would have two homes. Neither gain would be a key: each is
  latched on its own stage's state (the suppressor's `echo_explained`, the guard's ducks in the
  canceller's state), which no signal at the call carries; the suppressor's references arrive
  delayed beside the residual and estimate they belong to, where a signal at the call lines up
  with the call's frames (control 3.8) and enters only after stages frame-synchronous at a ratio
  of 1 (control 3.6); and in the loop the references are the loop's own feeds. So each gain is
  computed and applied inside its own stage, CX's decision says it is neither a key nor a control,
  and 3.5's question is left to the key. What the gains do does not change.
- **The guard stays a policy** (4.1). C2 said it might move out once control inputs were decided.
  That design opens no way: the guard reads the canceller's statistics, which are state, and writes
  a gain for each microphone, where a control is mono (S4).
- **O1's proposal changes** (5.8, 5.9, 12.4, 14). The guard's `clear()` and soundcheck become the
  control design's events (control 4.1), member functions of the canceller's configuration on its
  state between calls, with that design's promise for a split call (control 4.2). The draft's
  counts in the design go, since that design keeps a design and an event apart. The C ABI has no
  kind of row for an event, so one is added in 12.9 if a notebook drives the commands. O1 stays
  the maintainer's.
- **The loop refuses a `Forward` with a control** (7.3), since `Forward` runs on blocks of the
  canceller's output and not on the call's frames, with a message of its own, as `feeding` and
  `fed_by` refuse (control 3.10). From outside, the loop is one leaf for the rule of where a control
  may enter (7.4). An event reaches a stage inside it through `loop.canceller()` and
  `loop.forward()` with their states (7.6).
- **The frequency shifter takes no control in CX** (8.1). A shift moved by a signal would be that
  design's frequency, negative for a shift down (S7).
- **The bus gain** is a level made inside a holder and applied to another member's output, which
  is the shape of that design's last part, a chain that holds the chain that makes its control
  (S34). CX does not wait on it; that part's document may say whether the loop becomes a case of
  it, which bears on O4.

O9's decision text assumes the control input's decision is made first, as read here. If it is not,
the text's sentence on events and controls goes and O1 is asked again.

The maintainer confirmed the narrowing the same day, and then decided the design's own questions,
O1 to O9, each as proposed, O1 as revised above. The design's section 14 lists them, and what still
waits on something else: O5 on counsel, O6 and O7 on the several-feeds measurement, and the
decision's sentence on events and controls on the control input's decision.

## Based on D61

The control input's design was decided on 2026-12-09 as D61, after a second audit added S64 to S82,
and its milestone took the name CC. On 2026-12-10 the maintainer asked that this work be based on
D61's pull request, 79: the branch merges it, at `0dc4eff`, and the design is read against it as
decided. None of S64 to S82 moves what the last section read, and the rows and sections the design
cites are unchanged. What it changes here:

- **The milestone is CX** (the opening, and every row and section that named it).
- **The events act from the next block** (5.8). An event after frame k acts from the first block the
  canceller runs that ends after frame k, which depends on k and not on how calls divide the frames,
  so control 4.2's promise holds. It acts up to B - 1 frames early, as that design's Limit has it
  behind a stage that holds frames back (S72).
- **The loop's refusal waits on D61's first pull request** (7.3, 12.4). Until it lands, the loop
  calls `Forward`'s `run` of four arguments, which a stage with a control does not have (S35), so a
  call of the loop around one does not compile (control 3.2); the message and its compile-fail case
  come once it has.
- **The C ABI's kind for an event** (5.8, 12.9) is a function of an entry's configuration and state,
  and changes what the control design's kind for a control changes (control 3.12's list).
- **The loop's rows are added to the control design** (7.6): to its 3.10 table of holders and its
  4.1 table of where an event reaches a stage, and its 8.5 no longer names this branch. Both designs
  said the second to land adds them, and this one is second.
- **The decision's sentence on events and controls stands** (14). O9's text assumed the control
  input's decision made first, and it was, so the sentence stays and O1 is not asked again.
