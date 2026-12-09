<!-- Copyright 2026 Timothy Place -->

# Controls and events: their design

**Status: written out, audited, and revised by the maintainer's answers to the audit; not yet
decided.** This is the design of a *control*, a signal a stage reads beside its audio, and of
*events*, the things a design cannot say happened. `PLAN.md` section 13 leaves the control input
open, and the trial found the need for both (`trial/README.md`, T1 and T2). The first stage to
use them is `svf`, whose cutoff at signal rate waits on them (`docs/design/svf.md` 14.4).

Section 1 is what the maintainer settled with the author: on 2026-12-08, before anything was
written, S1 to S11 in discussion and S12 to S24 in answer to the questions the outline of this
document put to him (commit 7bb83ba); on 2026-12-09, S25 to S34 in answer to the ten questions
writing it out raised (commit 5d4b1df); and the same day, S35 to S51 in answer to the seventeen
choices of its audit. The audit is `docs/audits/2026-12-09-control-design.md`, of this document
at b30334f: 64 findings, 16 of them major. What was done for each is in
`docs/audits/2026-12-09-control-design-response.md`. Of one of them, Q36, he first gave a lean
and asked for the recommendation's reasons; he then confirmed it, and it is S50. Revising the
document left twelve smaller things decided by the author that no answer covered; the
maintainer went through them the same day and kept each, and they are S52 to S63.

Sections 2 to 8 are the design in the detail the work is written from. The maintainer decides it
as one decision of `PLAN.md` section 1, numbered when it lands; section 2 lists what that
decision changes. Where this document and `PLAN.md` disagree, `PLAN.md` is right. Nothing here
is built, and no contract header has changed.

Each number comes from a throwaway sketch, `docs/sketches/control/`, whose `README.md` gives
every command in full. In this document a name in parentheses is the command that prints the
number beside it:

| Written | The command |
|---|---|
| (`units`), or any other section of the model | `python3 docs/sketches/control/model.py units` |
| (`host_check`), (`limit`), (`report_range`) | `build-control/host_check`, and so on, built as the sketch's `README.md` says |
| (`exhaust`), with a section's name | `build-control/exhaust fit_float`: every word or every float of a range, four threads, about two minutes for all seven sections |
| (`table`) | `python3 docs/sketches/control/table.py`, over `counts_<key>.json`, which `count.py` wrote under QEMU |
| (*audit*, with a section's name) | `python3 docs/sketches/control/audit_checks.py lookup`: the audit's checks, over the sketch as it was audited |

A count is of instructions (of packets on Hexagon) in a call of 64 frames, the mean of 200, on
the M4 without an FPU, the M4F, the M33, the M55 and Hexagon. The counts are the sketch's, of a
skeleton and not of the library's stage, and none of its workloads goes through a chain: no
baseline is made from them, and section 7 says what each leaves out.


## 1. What was settled, on 2026-12-08 and 2026-12-09

A row is kept as it was settled. Where a later row changes it, it says which.

| | Settled |
|---|---|
| S1 | The motivating case is signals: an oscillator's FM and sync, a filter's frequency moved by a signal, a compressor's side chain. Events are in scope too: a design is a value, so it cannot say that something happened (T1). |
| S2 | A discrete event (a MIDI message, an envelope's trigger) is applied between calls, on the thread that runs the chain. A host that wants an event at frame k of a call splits the call at k. Every stage gives the same bits however its input is divided into calls (CAT-STAGE-012), so the split is exact, and a call carries no events. |
| S3 | MIDI from a UART is part of the plan, as a later milestone of this work (section 8). |
| S4 | A control is mono: one value a frame drives every channel of its stage. Nothing modulates a stage's channels differently. A key is audio, not a control, and is a later part of this work (section 8). |
| S5 | A control is a real number in a stated unit, and means the same in every format. The format sets only its range and its step. |
| S6 | A control is absolute: it is the parameter itself, not a modulation around the design's value. A base, a depth and a law are built upstream, in the chain that makes the control, from what catenae has. |
| S7 | A frequency is a fraction of Nyquist, c = 2f/fs, on [-1, 1). A negative one is through-zero FM. In every fixed-point stage it is q31, whatever the audio's format: q15's step is fs/65536, which is 23 cents at 55 Hz at 48 kHz. Its q31 word is a 32-bit phase increment, f/fs · 2^32, bit for bit. *By S50 a `float` or `double` frequency may also be exactly 1.* |
| S8 | A gain is linear. In fixed point it is Q4.27, as `gain`'s level is: ±16, up to +24.08 dB, signed for ring modulation. In `float` and `double` it is any value. |
| S9 | An exponential law is in octaves below Nyquist, o = log2 c, converted to a frequency by one stage, so every stage that takes a frequency takes one unit. In fixed point octaves are Q7.24, the log domain's word, ±128 octaves. The conversion rounds its result to q31. Q4.27's ±16 octaves were refused: 0.1 Hz at 48 kHz is log2(24000 / 0.1) = 17.9 octaves below Nyquist. |
| S10 | The log domain's word, called Q8.24, is a sign, 7 integer and 24 fraction bits: Q7.24 by the count `q4_27` uses. It is renamed (commit b6fdf25), and no bit moved. |
| S11 | The MIDI queue carries Universal MIDI Packets, MIDI 2.0's format (M2-104-UM). A UART carries MIDI 1.0's byte stream (M2-104-UM defines no transport of its own, and names 5-pin DIN only as a MIDI 1.0 byte-stream port), so its parser turns those bytes into packets; USB MIDI 2.0, a network session or a host's own packets enter the same queue. A packet is 32 to 128 bits, so a queue of fixed capacity holds any message, SysEx in 64-bit pieces. |
| S12 | A control's unit is a tag in its port's type (Q1). When a chain's type is formed it proves that a frequency goes only where a frequency is taken, as it proves an audio joint's format. The octave stage's input is tagged octaves and its output a frequency. |
| S13 | The chain's call names each control by the stage it drives, `named<Name, Stage>` (Q2): `process(state, workspace, in, out, control<cutoff>(span), ...)`, in any order. A control that is missing, extra or given twice does not compile. *S25 adds the unit to the call's form.* |
| S14 | A stage that takes a control computes what the control determines once a frame, for all its channels, as `svf<S, Ch, Sections>` computes a ramp's rows today. Its cost a frame grows with its channel count only by the filtering. The ratchet measures `svf` with a control at 1, 2 and 8 channels. *By S51 a test pins it, and the ratchet's rows are its record.* |
| S15 | Which combinators carry a control (Q3). `named` does: it is how a control is addressed. `emit` and `inject` carry a generator's (S24). `planar_section` and `parallel` refuse a stage with a control when the chain's type is formed, the message pointing to the stage's own channel count: inside them its coefficients would be computed once a channel, or its groups of channels given different controls (S4, S14). `steady` carries one to a stage ahead of its block stage, which sees the call's own frames undelayed, so the control is sliced with the audio; a stage after `steady` is reached by section 3's rule. A stage after the block stage inside `steady`, or inside an STFT region, is refused: a control there would need a FIFO of its own and a rule reducing it to one value a block or a hop, which nothing yet asks for. *S38 adds three holders that refuse.* |
| S16 | A phase is in half-cycles on [-1, 1) (Q4): π radians, one cycle the whole range, which wraps. It matches a frequency's unit, a fraction of Nyquist being π radians a frame, and its q31 word is a 32-bit phase accumulator's, bit for bit, as a frequency's word is its increment. |
| S17 | A delay's time takes its unit when section 13's delay whose length is set at run time is designed (Q4), since the unit depends on whether its longest delay is a constant of its type. |
| S18 | The stage from octaves to a frequency is `octaves_to_frequency` (Q5), so a chain reads as what it does: `lfo \| gain \| offset \| octaves_to_frequency \| filter`. *Its last pipe is a joint only in S34's part (3.4).* |
| S19 | A frequency control sets a shelf's corner, as it sets every other response's (Q6). The stage applies √A from the design's gain (`svf.md` 3.1), a multiply a frame. *By S45 the factor narrows a shelf's range, and is ramped.* |
| S20 | In fixed point a spec names the lowest and highest frequency its control will reach (Q7). `make()` counts its sums over that range and accepts or refuses it, the design carries it, and the stage clamps the control to it. *S29 made the range every format's, S40 moves it out of the spec into an aggregate of its own, and S44 says what the count is.* |
| S21 | `k` and the mixes ramp to a new design over its `ramp_frames` while a control sets `g` every frame (Q8), so a change of Q or of response under modulation does not click. |
| S22 | A MIDI packet from the UART is applied one block after its stamp (Q9): no jitter, and a block's latency, 64 frames being 1.33 ms at 48 kHz. *S43: at its stamp and a block exactly, which splits the call.* |
| S23 | A MIDI 1.0 message from the UART is translated into the MIDI 2.0 protocol on arrival, by M2-104-UM's rules (Q10), so every stage reads one protocol, its controllers and pitch bend 32-bit values that a q31 control takes without loss. |
| S24 | D55, the generators' contract, is still proposed. This design proposes its amendment, a generator that declares a control port, and the maintainer decides D55's shape and the amendment together when he decides this design. |
| S25 | A control's unit is stated at the call (Q11): `control<cutoff, unit::frequency>(c)`, which amends S13's form. It does not compile if the stage has no port of that unit, and it tells two controls of one stage apart. It proves that the call and the stage agree, not what the caller's buffer holds; S34 is where that proof becomes whole. |
| S26 | A plain signal of one channel joins a control input of its sample type (Q12): it becomes a control where a stage takes it as one. A port that states a unit joins only its own unit, or a plain input. So S18's chain compiles as written. *S39: these two rows amend D6 and CAT-PORT-003. It is S18's chain up to `octaves_to_frequency` that compiles as written (3.4).* |
| S27 | During a flush a control is held at its last value, and before any frame where the stage's design rests (Q13). `flush` takes no control, and a tail means what it means today. |
| S28 | A controlled `svf` is `svf<S, Ch, Sections, svf_control::frequency>`, a value template parameter as `biquad_overflow` is, `svf_control::none` the default (Q14). Today's stage keeps its type, bits and cost, and one design type serves both. *S40: it has a design type of its own, which holds an `svf_design`.* |
| S29 | The spec names the control's range in its own unit, cycles per sample, as `lowest_frequency` and `highest_frequency` beside `frequency` (Q15), in every format. A control is a fraction of Nyquist, twice that, and the card and the guide's page say so once, where a reader meets both. *S40: an aggregate of its own names it, in the same unit, and `svf_spec` gains nothing.* |
| S30 | A controlled design reports its tails and its residue as the largest over its range, and its latency nominal at its own `frequency` with the deviation widened to cover the range (Q16). *S48 says over what.* |
| S31 | `g` follows a control by the fit. A control that does not move is then not the designed filter bit for bit, which the card states as a Limit that a test pins (Q17). D58's designer and its pins do not move. *S46 says how the Limit is stated.* |
| S32 | A control outside its range is clamped to it, and one that is not a number is taken as the range's lowest (Q18). *S49: during a ramp the range is the two designs' intersection.* |
| S33 | The library gives a chain that makes a control what S18's needs (Q19): `offset<S, Ch>`, a stage that adds its design's value, saturating in fixed point, and `gain` and `convert` in `q7_24`, in a pull request of their own. |
| S34 | A chain may hold the chain that makes its control (Q20): a combinator that runs a control chain a block at a time and hands its output to the stage it drives, so that the joint between them is in a type and no buffer passes through the caller's hands. It is part of this work and its last part, after everything section 10 lists before it. It is designed in a document of its own, audited and decided as this one is, and this work is not done until it has landed (8.5, and section 10's last step). |
| S35 | A controlled stage's two forms have two names (Q21): `run`, which takes each control after the output, and `run_held`, which takes none and holds every control. It has no `run` of four arguments, so a holder that knows nothing of controls does not compile around it. `controls` stays optional, a stage without the member taking none: an exception to D10's rule that nothing is inferred from a missing member, stated as one. With the held form renamed, a missing list cannot hide a control. |
| S36 | A holder publishes the controls inside it, each with the stage it belongs to, composed from its members' as arrival numbers are (Q22). `control<T, Unit>(c)` is found through that list. `stage<T>()` and CAT-CHAIN-016 do not change: an event, like a design's setter, is spelled through each holder, as it is today. "At most one control of each unit" is a rule for a stage that runs, not for a holder. |
| S37 | The rule of where a control may enter (3.6) stands as worded, and is said to be sufficient and not exact (Q23). Its walk over a chain's leaves reads through `named`, so a spelling does not change the answer. `up2 \| down2 \| stage` is refused. `steady` and `oversample` are each one leaf, by their own contract. |
| S38 | `agc`'s weighting, `feeding` and `fed_by` each refuse a stage or a chain with a control, with a message of its own (Q24). A junction that carries a control waits for S34's document. |
| S39 | The port is `control_port<Format, Unit>`, its first argument the format it carries, with an alias from a stage's sample type (Q25). A joint of two control ports is `is_same`, as every joint is. S26's two rows with a plain port are an amendment of D6 and of CAT-PORT-003, and the decision says so. |
| S40 | A controlled `svf` has a design type of its own, which holds an `svf_design` and what the control needs (the range, the corner it rests at, a shelf's factor), as `ramped_biquad_design` holds a `biquad_design` (Q26). It is made from an `svf_spec` and a range, an aggregate of its own. `svf_design`, its pin, the C ABI's sizes, `from_table()` and `svf_spec` do not move. |
| S41 | In the C ABI a chain with controls is a row of its own kind, which carries each control's value type (Q27). Each control's pointer comes with its count, and a null pointer or a wrong count is a status. The kind lands with the first section that uses it, in step 3, and the decision names `PLAN.md` 7.5, CAT-CAPI-003 and the notebooks' bridge. |
| S42 | S4 stands (Q28). The key and the MIDI queue each get a design document and a decision of their own, which reword the charter's two lines with D43, and D19 with D44; this decision amends neither, and says so. The generators' amendment stays in this decision (S24), with the sentences it replaces listed, and `generate` gets the held form. |
| S43 | S22 stands as settled, no jitter (Q29): a packet is applied at its stamp and a block, which splits the call, and the MIDI part carries the split's price. |
| S44 | A fixed-point `make()` counts a range at its two ends, at two points to the octave and at the rate's fractions to 24ths with a 64th of an octave either side (Q30). A range of one point is counted as today; a wider one's count is raised by 1/32. Acceptance promises that nothing saturates at any steady corner of the range. Under a moving control the card states a Limit: a state can pass the steady worst case, by 7.5 % in what was found and by no known bound, where the kernel saturates and returns, the witness its test. |
| S45 | `make()` refuses a range either of whose ends, times a shelf's factor, leaves the makers' bounds of `g`, and the card says a shelf's widest range is narrower by √A (Q31). The factor is a ramped word. |
| S46 | S31 stands (Q32). The fit's quotient is rounded, and a frame keeps the frame before's `a1` where the divisor did not move, so that the same `g` is the same filter. The Limit is stated as the corner's error, with the output's consequence at stated designs, the worst Q the test runs among them; the harness's check takes its bound from the design. |
| S47 | The tangent's three tables come from one Python generator over mpmath, in the notebooks' pinned environment, with `--check` in CI, as the near-linear third-bands' rows do (Q33). `double`'s degree is 10 unless the exhaustive measure separates it from 11. The octave stage in `double` gets a polynomial of `double`'s worth from the same generator, since `double` is the golden model. |
| S48 | A controlled design's latency has its deviation widened over every point the design reports at, and over a quarter of the rate where the range holds it (Q34). |
| S49 | While a ramp to a new design runs, the stage clamps the control to the intersection of the old range and the new (Q35). |
| S50 | `octaves_to_frequency` in `float` and `double` gives exactly 1 at and above 0 octaves (Q36), so there a frequency is on [-1, 1], and on [-1, 1) in fixed point alone. An o that is not a number gives one that is not. The table of ends has rows for `float` and `double`, and each stage that takes a frequency says on its card what it does at 1. The author had recommended the largest value below 1; asked why, he found his reasons thin, and the maintainer chose this (section 9). |
| S51 | "Once a frame" is a requirement pinned by a test, a fixture that counts what it derives (Q37). The ratchet's rows are its record, not its proof. Step 3 opens with the ratchet's measurement of the fit against `tan`, so the CS row in `PLAN.md` stands as it reads. |
| S52 | The rule of where a control may enter reads through `named` (S37) by a walk of its own. `leaves_of`, which the arrival numbers are composed over, is left as it is, so no chain's published numbers move (3.6). |
| S53 | A control does not overlap `out`: an assumption of use beside AOU-007, checked at the audit level with `check::buffers_overlap`, and not a boundary check (3.5). |
| S54 | `oversample`, and `steady` at or after its block stage, refuse a stage with a control by 3.6's rule and with its message; neither has a message of its own (3.10). |
| S55 | An event applied between two calls of a `flush` is not covered by the events' promise (4.1, 4.2). |
| S56 | `octaves_to_frequency` in `float` and `double` gives 0 where 2^o would be below the type's smallest normal number, so no result is subnormal and none depends on the host's flush-to-zero (5.3). |
| S57 | Where a ramp's old range and its new one do not meet, S49's intersection being empty, the control is held at the end of the new range nearest the old until the ramp lands (6.4). |
| S58 | S44's count takes a fraction's side point that is inside the range whether or not the fraction is (6.6). |
| S59 | The points a controlled design reports at are its range's two ends, two to the octave and a quarter of the rate where the range holds it, in every format. The rate's fractions are for the fixed-point sums alone (6.8). |
| S60 | S48's deviation, which the denser search finds short by up to 0.13 %, is reported as the largest over its points and the shortfall is a Limit on the card. It is not raised by 1/32 (6.8). |
| S61 | After a control has moved and come back, `a1` is within one last bit of the designer's quotient and is not made exact: S46's "the same `g` is the same filter" is exact for a control at rest since the reset (6.9). |
| S62 | The controlled design is in a header of its own, `catenae/svf_controlled_design.h`, with a card of its own (6.1). |
| S63 | The count is fixed as S44 words it, to 24ths, its cost in the model having been read first: up to 118 times a high range's longest point, and fewer frames than the one point at 1e-4 of the rate that `make()` counts today (6.6). What it costs on a target is measured in step 3. |

T2 names four costs of a control carried as one more channel. This design answers three of
them, less half of one. A control has its own format (S5, S7, S8), but T2's first cost is "a
control beside fixed-point audio, or at another rate", and a control at another rate than its
stage's input stays out of scope. A control is a port of its own, so the audio stays in place.
And it carries no hertz, so a design holds no rate. T2's fourth, interleaving a host's control
with the audio, goes with the extra channel. A mono control on a stage of many channels computes
its coefficients once a frame (S14), which is T12.


## 2. Scope, sources, and what the decision changes

### 2.1 Scope

**In.** The control port: what a stage declares, what a holder publishes, what the chain's call
takes, and where a control may enter a chain. The convention for an event between calls. `q7_24`
as a public format beside `q4_27`. The stage that turns octaves into a frequency. `svf`'s cutoff
at signal rate, the first stage to take a control. And the harness's rows, an example, the C
ABI's section, a notebook and a guide page, as for every milestone.

**Later, each by a design and a decision of its own** (S42, section 8). The key, as a side port
of audio. The UART's MIDI queue.

**Later in this decision's work.** An oscillator's FM and sync, with D55 (S24). A delay's time
at signal rate, once section 13's delay whose length is set at run time is designed (S17): it
has no step in section 10, since it waits on a design this work does not make.

**Last in this work, by a design of its own** (S34, 8.5). A chain that holds the chain that
makes its control.

**Out.** A run-time graph (`PLAN.md` section 2). A control at a rate other than its stage's
input. A control of more than one channel. Events inside a call. An event from another thread
(8.2's).

### 2.2 Sources

Each was read before it is cited here, and each is cited only for what it says. The copies read
are named, since two are not the editions the outline named.

- M. Puckette, *The Theory and Technique of Electronic Music*, chapter 3, the online edition
  dated 2006-12-30 (its HTML has no page or section numbers, so sections are named by title).
  "Control": audio is computed in blocks, the control computations for a block are done ahead of
  it, and there is "a delay of B samples between logical time and the appearance of audio
  output". "Control streams": a control's time is a real number and is not quantized; what
  quantizes it is the conversion to audio, of which he gives three: the most recent value at
  each block, which he calls fast-as-possible and of which he says the result may not be a good
  likeness when updates are fast; the nearest sample; and a fraction of a sample. "Audio signals
  as control": audio signals used "to control the production of other audio signals", by analog
  sequencing and sample-and-hold. It is cited for those three things. An event taken at the
  block's edge is his first conversion, and costs nothing. A call split at an event (S2) is his
  second, and S22 as settled is his second too, delayed by a block (S43). S1's signals are his
  third section. He names no technique of smaller blocks, and this document claims none from
  him.
- E. Brandt, "Hard sync without aliasing", ICMC 2001 (the author's PDF, four pages). Section 1:
  in hard sync "whenever the master cycles around, it resets the phase of the slave
  oscillator". Section 4.2 places an impulse where the slave's phase resets, at a fraction of a
  frame given as an offset into an oversampled table; section 6.1 integrates it to a
  band-limited step, and 6.3 is the minimum-phase one. It is cited for those. It does not say
  how the fraction is found from the master's phase; that is section 8's to design, and S16's
  reason for carrying the phase.
- MIDI Association and AMEI, M2-104-UM, *Universal MIDI Packet (UMP) Format and MIDI 2.0
  Protocol*, version 1.1.1 (2023-07-19), the version read; the outline named 1.1.2, which was
  not. Section 2.1 and its Table 4 (in 2.1.4): a packet is one to four 32-bit words, its size
  fixed by its message type. Section 7.7: SysEx in 64-bit packets of up to six bytes each.
  Section 7.2.2: a jitter-reduction timestamp is 16 bits in ticks of 1/31250 s. Section 4: the
  timestamps are negotiated. Section 4.1.1: they "cannot be translated to Non-UMP MIDI 1.0
  Systems", and a translator from a byte stream "may generate JR Timestamps based on the time of
  reception". Appendix D.3: the translation from MIDI 1.0's messages, which a compliant device
  follows by default. Section 1.3: the format is "transport-independent", and each transport has
  a specification of its own; 5-pin DIN appears only as a MIDI 1.0 byte-stream port (section
  6.2).
- `svf.md`'s sources (Simper 2013; Zavalishin 2020, chapters 3 and 4) are cited there for the
  filter while `g` moves. This document leans on what that document established, by its section
  or requirement.
- The tangent's fit and the octave stage's polynomials interpolate at the Chebyshev points of
  [0, 1]. That is the method of the log domain's tables, and the source is that generator's own
  citation (`tools/tablegen/log_domain_tables.cpp`: Trefethen, *Approximation Theory and
  Approximation Practice*, SIAM, 2013, chapters 2 to 4). The book was not read again for this
  document, which takes no further claim from it: the rate the fit's error falls at is quoted as
  measured (6.3), and the estimate beside it, 17 + √288, is the usual one for a function whose
  nearest singularity is at u = 9, given without a source.

**Not yet read, so not cited.** The MIDI 1.0 Detailed Specification, whose byte stream section
8's parser reads: it is read when that part is designed.

### 2.3 What the decision changes

The decision is one row of `PLAN.md` section 1. It changes contracts, so it lists them. The
audit found that the document it read named one of these (finding 8).

**Contract headers.** `sample_format.h` (`q7_24`, 5.2). `port.h` (`signal_kind::control`,
`control_port`, `is_port` and the joint's two new rows, 3.1 and 3.4). `stage_traits.h` (the
`controls` list, the two forms of `run`, what the traits refuse, 3.2). `chain.h` (the entries
with controls, the list a holder publishes, the lookup through it, the rule of where a control
may enter, `latency_before`, 3.3 and 3.5 to 3.8). `check.h` (`check::control_length`, 3.5).
`generator_traits.h` (a generator's control ports and its two forms, 8.3). `stage.h`, which
brings the new `catenae/unit.h`.

**Decisions.**

| | What changes |
|---|---|
| D6 | "Two stages join when one's output port and the next one's input port are the same type." Two joints are added that are not one type: a plain port of one channel into a control port, and a control port into a plain port of one channel (S26, S39, 3.4). CAT-PORT-003 says what D6 says and is amended with it. |
| D10, with D35 | "Nothing is inferred from a member that is missing." A stage with no `controls` member takes none: an exception, stated as one (S35). D35's numbers are not touched; a holder composes its published controls as it composes them. |
| D17 | "A port has a signal kind, each its own template." A fourth kind, a control, with its own template. |
| D29 | "A fixed-point port names its Q format in its type." It does: `control_port<Format, Unit>` (S39). The accepted formats gain `q7_24`. |
| D50 | "The entry is `process(state&, workspace&, in, out)`." A chain that holds a control has entries that take each control after `out`, and no entry without them (3.5). |
| D55 | Proposed, and decided with this (S24). The sentences the amendment replaces are in 8.3. |
| D58 | Its row lists `svf`'s template arguments and its design; it gains the fourth argument and the controlled design's type (S28, S40). `svf_spec` and `svf_design` are not touched. |

**`PLAN.md`'s sections.** 2, the charter: nothing, by this decision (S42); the key and the MIDI
queue reword it in theirs. 3.1, ports: the fourth kind and the two joints. 3.2, what a stage
declares. 3.4, where checks happen: one boundary code. 4, the chain: its entries with controls.
5, signal kind. 6.4, generators. 7.5, the C ABI's kinds of row (S41). 10, a row for this work.
13: the entry for the control input then points at the decision. Section 13 has no entry for
events (`grep -n -i event PLAN.md` finds none), so there is nothing to repoint; the decision's
row is where events are first named.

**The plan's words this design departs from, and says so.**

- Section 13 allows a control "only where every stage before it is frame-synchronous". 3.6
  narrows that to frame-synchronous *and of ratio 1*: `up2` is frame-synchronous at 2:1, and a
  stage after it sees twice the call's frames.
- The CS row says of the cutoff that what its control carries "is measured by the ratchet before
  it is chosen". S31 chose the fit from this sketch, whose counts make no baseline. S51 keeps the
  row as it reads: step 3 opens with the ratchet's measurement of the fit against `tan`, and the
  fit stands or falls by it (section 11).
- `PLAN.md` 3.3 says "Unit types for a spec's members are not decided". They still are not.
  `unit::frequency` is a control's unit, a fraction of Nyquist, where every spec's `frequency`
  is cycles per sample (S29), so this tag cannot type a spec's member later; a spec's unit, if
  one is decided, is another tag.


## 3. The control port

### 3.1 A unit, and a port that carries one

A control is one channel of numbers, one a frame, in a stated unit (S4, S5). Its unit is a type
(S12), in a new public header, `catenae/unit.h`, which `catenae/stage.h` brings. Its port is in
`port.h`, beside the other three kinds:

```cpp
namespace unit {
struct frequency; // a fraction of Nyquist, c = 2 f / fs                    q31 in fixed point
struct octaves;   // octaves about Nyquist, o = log2 c, 0 at Nyquist        Q7.24
struct level;     // a linear factor                                        Q4.27
struct phase;     // half-cycles, on [-1, 1), wrapping                      q31
} // namespace unit

template <typename Format, typename Unit>
struct control_port {
    using format     = Format;            // float, double, or the unit's fixed-point format
    using value_type = storage_t<Format>; // what its spans hold
    using unit_type  = Unit;
    static constexpr signal_kind kind             = signal_kind::control;
    static constexpr std::size_t channels         = 1;
    static constexpr std::size_t values_per_frame = 1;
    using input_view  = span<const value_type>;
    using output_view = span<value_type>;
};

template <typename S, typename Unit>
using control_port_for = control_port<control_format_t<S, Unit>, Unit>; // from a stage's sample type
```

The port's first argument is the format it carries (S39), as D29 asks of a fixed-point port, and
it has what `chain.h` and `stage_traits.h` read of any port. It refuses a format that is not
`float`, `double` or its unit's own, so each unit has three ports and no more:
`control_port<q31, unit::frequency>` is the frequency of every fixed-point stage, whatever its
audio's format (S7). `control_port_for<S, Unit>` is how a stage names its control from its own
sample type: `S` itself in `float` and `double`, the unit's format otherwise, so
`svf<q15, 2, 2, svf_control::frequency>` takes its frequency in q31. The channel count is not an
argument: a control of two channels cannot be written.

A unit is never made, only named, as a `named` stage's name is. The tag for S8's unit is `level`
and not `gain`: `gain` is the stage. The glossary's *level* is a magnitude and this unit is
signed (S8), so the glossary's row for the unit says so. A delay's time has no tag yet (S17).

`signal_kind` gains `control`, `is_port` and the joint's facts gain the port, and a port with no
unit, `port<S, Ch, L>`, is what it is today. This document calls that one a *plain* port.

### 3.2 What a stage declares

A stage that takes no control declares nothing new, and no stage that runs changes. The holders
change: each learns to publish and pass the controls inside it, or to refuse them (3.3, 3.10).

A stage that takes one declares its control ports, in the order `run` takes them, and two forms
under two names (S35):

```cpp
using controls = control_list<control_port_for<S, unit::frequency>>;

std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                span<const control_value> frequency) const noexcept; // one value a frame of in
std::size_t run_held(state& st, workspace& ws, span<const value_type> in,
                     span<value_type> out) const noexcept;           // every control held (3.7)
```

It has no `run` of four arguments. That is the whole of S35's protection: a holder calls a
stage's `run` with four arguments, so a holder that was never taught about controls, the
library's or a reader's own, does not compile around a controlled stage. As the document was
audited the held form was that four-argument `run`, and four holders compiled around a
controlled stage and ran it with its control silently held (*audit* `holders`).

`controls` is optional: `stage_traits<T>` reads a stage without the member as taking none. That
is an inference from a missing member, which D10 forbids, and it is made here as a stated
exception (S35): requiring `using controls = control_list<>;` of every stage would touch every
stage in the library and every reader's, and with the held form renamed a missing list hides
nothing.

The traits refuse, each with its message, a stage that declares a list and:

- has no `run` taking its controls, or no `run_held`, or has a `run` of four arguments;
- is not frame-synchronous (`input_group` 1), so that a call's controls are used up with its
  input;
- has two controls of one unit. Two controls of one stage are told apart by their units (an
  oscillator's FM is a frequency and its sync a phase), and nothing needs a second name. A
  stage that wants two of one unit needs a name on the port, which this design does not give;
  none is asked for.

A control is read, never written: the span is of `const`, and the stage keeps nothing of it but
what its own state holds.

A stage that *makes* a control declares the port as its output: `octaves_to_frequency`'s input is
`control_port_for<S, unit::octaves>` and its output `control_port_for<S, unit::frequency>`
(5.3). Its two ports are two types, so it is not in place.

### 3.3 What a holder publishes

A holder is what holds stages and runs them: a chain, a chain of a set block, `named`, `steady`
and the rest of 3.10's table. To the holder around it, a holder is a stage. So it must say what
controls are inside it, and the audit found that nothing did (findings 1 and 2).

`stage_traits<T>::controls` is, for every stage `T`, a list of entries, each a stage and one of
its ports:

```cpp
template <typename Stage, typename Port>
struct control_at; // Stage's control of Port's unit

// svf<float, 2, 2, svf_control::frequency>, a stage that runs:
//     control_list<control_at<that svf, control_port<float, unit::frequency>>>
// gain | cutoff | with_block<16>(resonance | gain), where cutoff and resonance name two such filters:
//     control_list<control_at<cutoff, ...>, control_at<resonance, ...>>
```

For a stage that runs, the traits make the list from the ports it declares. A holder that
carries controls declares the list itself, composed from its members' in their order, as it
composes its arrival numbers (S36): a chain's is its stages' lists end to end, a `named` chain's
is its chain's, `steady`'s is its configuration's. `named<Name, Stage>` over a stage that runs
is that stage, and its entry carries the `named` type, so the name finds it.

A holder's two forms follow from its list. Its `run` takes one span for each entry, in the
list's order, and hands each member the spans of that member's entries; its `run_held` takes
none and calls `run_held` of each member that has a list and `run` of each that has not. So a
holder of two swept filters is, to the holder around it, a stage with two controls. "At most one
control of each unit" is a rule for a stage that runs, and is not asked of a holder (S36).

**The lookup.** `control<T, Unit>(c)` at the chain's call (3.5) is looked for in the outermost
chain's list: the one entry whose stage is `T`, or is `named<T, ...>`, and whose port's unit is
`Unit`. The list reaches every stage of every holder that carries, so a stage inside a
`with_block<16>(...)`, a named chain or a `steady` is found from the outer call. That is a new
lookup, not `stage<T>()`'s, which looks among a chain's direct members alone and does not change
(CAT-CHAIN-016; *audit* `lookup`). Two stages of one type anywhere in the list are told apart by
a name each, as two direct members are today.

### 3.4 A joint between units

A joint is proven when a chain's type is formed, as an audio joint's format is (S12):

| Output | Input | The joint |
|---|---|---|
| a control port | a control port | compiles when the two are one type: one unit, one format |
| `port<S, 1, layout::interleaved>` | `control_port<S, Unit>` | compiles (S26): a plain signal becomes a control where a stage takes it as one |
| `control_port<S, Unit>` | `port<S, 1, layout::interleaved>` | compiles (S26): a control is a signal, and a meter or a `tap` may read it |
| anything else | a control port, or the reverse | does not compile: `catenae: a control joins its own unit, or a plain port of one channel in its format` |

The first row is `is_same`, as every joint is today (`port.h`'s `joint`). The second and third
are not: they join two ports that are two types. That is an amendment of D6 and of
CAT-PORT-003, which both say that two stages join when the two ports are the same type, and the
decision makes it in those words (S39, 2.3).

So `tone | gain | offset | octaves_to_frequency` compiles, a plain signal becoming octaves
where a stage takes it as octaves; `octaves_to_frequency | octaves_to_frequency` does not; and
a stage that does not know units, a `gain` after `octaves_to_frequency`, gives a plain signal
again. The proof this buys is of the joints where both sides state a unit. It does not cross a
caller's buffer (S25), and a plain signal states none (S26).

**S18's last pipe.** S18 writes `lfo | gain | offset | octaves_to_frequency | filter`. In this
design that last pipe is not how the control reaches the filter. The chain that makes the
control ends at `octaves_to_frequency`, and its output is a buffer the caller gives the filter's
chain as `control<cutoff, unit::frequency>(buffer)`. Written as S18 has it, the last pipe joins
a control port to the filter's *audio* input by the table's third row: with a mono `float`
filter it compiles and filters the frequency signal as audio, and with a stereo one it does not
compile. The third row is S26's and stays; the card of `octaves_to_frequency` and the guide's
page say what the pipe does. S18's chain becomes one chain, its last joint proven, in S34's
part.

### 3.5 The chain's call

The chain's entries take each control after the output, in any order (S13, S25):

```cpp
using cutoff = named<struct cutoff_name, svf<float, 2, 2, svf_control::frequency>>;
auto strip   = gain<float, 2>{0.5f, 0} | cutoff{design} | gain<float, 2>{2.0f, 0};

std::array<float, 64> sweep; // one frequency for each frame of the call
count = strip.process(memory, in, out, control<cutoff, unit::frequency>(sweep));
```

`control<T, Unit>(c)` is a view of `c`, which is any container a span views, with the stage it
drives and its unit in its type. It is found by 3.3's lookup. Each of these is refused when the
call is compiled:

| The call | Its message |
|---|---|
| gives no control for an entry of the chain's list | `catenae: a stage of this chain takes a control the call does not give` |
| gives a control that is no entry of the list, or matches two | `catenae: a control names a stage this chain does not have once` |
| gives a control whose unit the stage has no port of | `catenae: a control's unit is not one its stage takes` |
| gives one control twice | `catenae: a control is given twice` |
| gives a container of another value type | `catenae: a control's values are its port's sample type` |
| at a fixed block, gives a control whose length is in its type and is not the block's | `catenae: a control's length is the block's frames` |

A wrong call prints one of them and not a cascade: each is an assertion of a trait the entry
forms first, and the entry's body is behind an `if constexpr` on it.

A chain with no control keeps today's entries and nothing else; a chain with one has no entry
without controls, so forgetting one does not compile. Every entry that exists takes the
controls: over spans, over `memory`, over the caller's containers (CAT-CHAIN-019), and the fixed
block (CAT-CHAIN-015). The audit's prototype of these entries built in C++17 with GCC 13 and
Clang 18, left today's calls as they are and cost a chain without a control no byte and no
instruction (the record's "What held"); MSVC was not tried, and step 1 tries it first.

**The boundary check.** A control whose length is in no type is checked where the caller's
buffers enter, in every build: it holds exactly one value for each frame of the input, or
`check_failed(check::control_length)`, a new boundary code, 10. Exactly, and not at least: a
longer control is as likely a mistake as a shorter one. It is checked after
`input_not_whole_frames`, whose count it needs, and before `output_too_small`. A fixed-block
entry makes no run-time check today; with a control whose length is in no type it makes this
one.

**Overlap.** A control does not overlap `out`. A chain may run in place, and a stage ahead of
the one a control drives may then write `out` before that control is read. It is an assumption
of use beside AOU-007, which gains the sentence, and at the audit level the entry checks it with
`check::buffers_overlap`. A control may be the buffer `in` is where `in` is not `out`: both are
only read.

**How it runs.** `chain_body::run` works a block at a time (64 frames, or `with_block<N>`), and
hands each stage's step the same frames of each of its entries' controls,
`control.subspan(done, piece)`. Nothing is copied, and the chain's state and workspace gain
nothing. A stage's controls are found by its position, a constant of the chain's type. What
finding and slicing them cost a chain with a control is not measured here: the sketch's
workloads call a stage's `run` with pointers and go through no chain (7.2). Step 1's ratchet
rows are a chain with a control and the same stage's `run` called bare.

### 3.6 Where a control may enter

A control is given frame for frame with the call's input. So the frames a stage sees in one step
must be the call's own. That holds whenever every stage before it is frame-synchronous and has a
ratio of 1, and the rule is that, checked when the chain's type is formed:

```
catenae: a stage that takes a control follows only frame-synchronous stages of ratio 1
```

The rule is sufficient, not exact (S37). After `up2 | down2` a stage is handed the call's own
frames (*audit* `entry`), and the rule refuses it all the same: it is simple to state and to
check, and no chain is known to need the exact condition. The walk it makes is over the chain's
leaves, read through a chain inside a chain and through `named`, so the answer does not depend
on a spelling: `name<pair>(up2 | down2) | stage` is refused as `up2 | down2 | stage` is. The
walk is the rule's own. `leaves_of`, which the arrival numbers are composed over, reads through
chains alone and is left as it is, so no chain's published numbers move.

`steady`, `oversample`, `parallel` and `planar_section` are each one leaf: each is
frame-synchronous at a ratio of 1 from outside, by its own contract, and hands the next stage
the call's frames. A `delay` is frame-synchronous at 1:1 and is allowed before a control; its
latency is 3.8's matter. Nothing is asked of the stages after.

The same rule runs inside each holder that carries, over its own members, which is what places
a control inside `steady` (3.10).

### 3.7 A control during a flush

`flush` takes no control. It feeds the chain zeros to push its tails out, and it runs a stage
with a control by `run_held`: every control held where the last frame left it, or, before any
frame, at the value the stage's design rests at (for `svf`, 6.1's rest corner). The tail a
controlled stage reports is then a steady stage's, which is what a tail has always meant (S27).

`run_held` is defined by `run`: it gives the bits `run` gives with every control repeating its
last value, or its rest value before any frame. The generic harness checks exactly that (3.11),
so a stage's held form cannot take a shorter road to its coefficients than its controlled one.
It is a second body of the stage's loop, and a chain with a control pays for it in code wherever
it flushes; step 3's probe records what.

### 3.8 Alignment

A control lines up with the call's frames, not with the audio as the stages before it delayed
it. A `fir` of latency 31 ahead of a filter means the filter's control at frame n meets the
audio the chain took in at frame n - 31. The chain does not delay a control to make up for it:
it has no state for that, and a caller who makes the control knows what it should line up with.

The chain gives the number a caller needs: `strip.latency_before<cutoff>()`, the latency of the
stages ahead of that stage, a `stage_latency` of a nominal and a deviation, summed as the
chain's own `latency()` is. It is a sum made at run time, as that is. It is a constant of the
chain's type only where every stage ahead has an exact latency, which `fir` and `delay` have and
`biquad` and `svf` have not (*audit* `facts`).

An event (section 4) is aligned the same way. It acts from the next frame its stage runs, and
that frame is audio the chain took in `latency_before` frames earlier.

### 3.9 Once a frame

What a control determines is computed once a frame, for every channel (S14). It is a
requirement of the stage contract, a Promise: *WHEN a stage of more than one channel runs a
frame THEN what its controls determine is computed once, and every channel is run with it*.

A test pins it, not the ratchet (S51). The count of a computation is not in a stage's output,
so the test is of a fixture: a stage with a control (`tests/fixtures/`) that counts, in its
state, each time it derives a frame's numbers, run at 1, 2 and 8 channels, where n frames give n
derivations. For `svf` what a test can see is the other half: each channel of an 8-channel
stage is the one-channel stage's bits under the same control. The ratchet's rows at 1, 2 and 8
channels are the record of what it costs, and prove nothing of the count: in `float` on the M4F
the skeleton's work a channel is 13.0 instructions a frame above the steady filter's (42.8
against 29.8, `table`, 7) and a fit is 28.2 (`table`, 3), so a row cannot tell a fit computed
once from one computed twice in eight channels.

The skeleton computes it once, by construction: by `tan`, the most expensive way to `g`, a
control adds 85.3 instructions a frame to the steady filter at one channel, 81.1 at two and
170.8 at eight on the M4F (`table`, 5). The 170.8 is not a second tangent. It is the filtering,
which costs more a channel when it runs a frame at a time across the channels than when it runs
a channel at a time, as today's ramp does (7.4).

### 3.10 The holders

S15, S36 and S38, with what pins each. `tests/compile_fail/` gains a case for each refusal, and
each case's control (the case without its defect) compiles in the ordinary build.

| | A stage with a control inside it | The message, or the test |
|---|---|---|
| `named`, of a stage | carried: it is the stage, and its entry carries the name | the chain's battery |
| a chain inside a chain, `with_block<N>(...)`, `named` of a chain | carried: it publishes its members' entries (3.3) | the chain's battery |
| `emit`, `inject` | carry a generator's (8.3, with D55) | with the generators' part |
| `steady` | carried to a stage ahead of its block stage: it publishes its configuration's entries and slices each control with the frames it hands that configuration | `steady`'s battery |
| `steady`, at or after its block stage | refused when the inner chain's type is formed, by 3.6's rule and with 3.6's message; `steady` has no message of its own for it, since the inner chain is formed first | a compile-fail case that expects 3.6's message |
| `oversample` | refused by 3.6's rule: inside it the stage follows an `up2`, and runs at a rate that is not the call's | 3.6's message |
| an STFT region | refused by 3.6's rule: `stft` is not frame-synchronous | 3.6's message |
| `parallel` | refused | `catenae: parallel<> carries no control: give the stage the branches' channels` |
| `planar_section` | refused | `catenae: planar_section<> carries no control: give the stage the port's channels` |
| `agc`'s weighting | refused: a weighting runs over a copy of the audio, in blocks of the `agc`'s own | `catenae: agc<>'s weighting takes no control` |
| `feeding` | refused, until S34's document | `catenae: feeding<> carries no control` |
| `fed_by` | refused: a pull has no frames of the caller's for a control to line up with | `catenae: fed_by<> carries no control` |
| a wrapper of the reader's own | does not compile until it is written for controls: there is no `run` of four arguments to call (S35) | a compile-fail case |

`chain_body::run` is public, and takes the controls as the entries pass them; the harness's own
driver is taught with the harness (3.11).

### 3.11 The generic harness

`tests/support/catenae_test/harness.h` gains what it checks of any stage with a control, run
for each such stage as the stage contract's checks are. Its driver calls `run` with controls.
Three of the checks need to know what the stage's control means, and take that from the stage's
test:

1. **Any chunking** (CAT-STAGE-012, extended): an input and controls that move every frame,
   divided into calls of any sizes, 0 included, give the same bits.
2. **A control that does not move**: against a stage the test makes for that value, within a
   bound the test takes from the design. The bound is zero for a stage that promises the same
   bits; `svf`'s is 6.9's.
3. **The held form**: `run_held` gives the bits of `run` with every control repeating its last
   value, and before any frame its rest value, which the test names.
4. **A control outside its range, or not a number**: the output is finite, and is the output for
   the control clamped by a function the test gives, bit for bit.
5. **A reset** ignores the storage's contents with a control as without (the stage contract's
   own check, run with controls).

### 3.12 The C ABI

The manifest (`PLAN.md` 7.5, `capi/catenae_manifest.h`) gains a seventh kind of row, a chain
with controls (S41):

```
K(name, in type, in values a frame, out type, out values a frame, <the X row's six capacities>,
  shares workspace with, (control declarations), (control names))

K(sweep, float, 2, float, 2, 256, 16, 128, 16, 576, 16, sweep,
  (const float* cutoff, size_t cutoff_values), (cutoff, cutoff_values))
```

The row carries its own controls, as an `M` row carries its parameters, because each row of the
manifest expands alone: a separate row could not add a parameter to another row's `process`
(finding 6). The entry's `process` takes what an `X` row's takes and then the declarations, each
control a pointer with its count. A null pointer is `CATENAE_C_NULL`, and a count that is not
the call's frames is a new status, `CATENAE_C_CONTROL_LENGTH`, 10. The C++ boundary check is
never reached from C: a wrong call is a status, never the handler (CAT-CAPI-005).

What it changes, which the decision names: every section's first line, since
`CATENAE_C_<NOTEBOOK>(X, J, M, D, P, R)` gains a seventh argument, though no existing row and no
existing export moves; the texts that count six kinds (`PLAN.md` 7.5, CAT-CAPI-003);
`catenae_c_manifest()`, which gains a kind of line; and the notebooks' bridge
(`notebooks/catenae_py.py`), which reads those lines. It lands in step 3, with the first section
that has such a row and a notebook to test it by.


## 4. Events between calls

### 4.1 The convention

An event is a member function of a stage's configuration that acts on its state: `const
noexcept`, bounded, allocating nothing, called on the thread that runs the chain, between calls
of `process`. It takes effect from the next frame the stage runs (3.8).

```cpp
struct envelope {                                   // a stage of the reader's own
    void trigger(state& st) const noexcept;         // an event: what a design cannot say
};

strip.stage<env>().trigger(strip.stage_state<env>(memory.state));
```

No new mechanism is added: an event is a convention, a requirement and a check. Nothing in a
stage's type declares one. A design and an event stay apart. `set_design` keeps its meaning, a
value that is ramped to, where the same value again changes nothing. An event is what a value
cannot say: a trigger, a note that begins, a phase set back to zero (T1).

**Inside a holder.** The stage and its state are reached as they are today, through each holder
in turn (S36); 3.3's lookup is for a call's controls and is not used here.

| The stage is | Its configuration | Its state |
|---|---|---|
| a member of the chain | `strip.stage<T>()` | `strip.stage_state<T>(memory.state)`, a static member of the chain's type |
| inside a chain inside it | `strip.stage<Inner>().stage<T>()` | `Inner::stage_state<T>(strip.stage_state<Inner>(memory.state))` |
| inside `steady` | `.inner()`, then as above | the `steady` state's `inner` |
| inside `parallel` | `.arm<0>()` or `.arm<1>()`, then as above | the `parallel` state's `a` or `b` |
| inside `planar_section` | `.mono()`, then as above | `channels[i]`, one state a channel: the event is applied to each, a loop of the caller's |

`catenae::stage<T>(chain)` is in the namespace for code where the chain's type depends on a
template parameter (CAT-CHAIN-020); `stage_state` has no such form, and this design adds none.

**During a flush.** An event is applied between calls of `process`. One applied between two
calls of a `flush` is not covered: the tail's length was stated before it, and what the event
starts may be cut.

### 4.2 The promise

The stage contract gains a Promise: *WHEN an event is applied after frame k of an input, the
call split there, THEN the output is the same bits however the frames before k and the frames
after it are divided into calls.* With CAT-STAGE-012 it makes S2 exact: a host that wants an
event at frame k splits its call at k, and the result does not depend on the host's block size.
The generic harness checks it for a stage whose test gives it the stage's events, a list of
functions of the configuration and the state; an event with arguments is one function for each
set of arguments the test tries.

### 4.3 The price of exactness

Each split is one more call of the chain. Measured on two chains of `float` stereo stages, 64
frames in one call against the same frames in two calls of 17 and 47 (`table`, 1 and 8):

| The split adds | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|
| `gain \| svf \| gain`, instructions | 381 | 374 | 441 | 1,406 |
| as a share of the whole call | 8.3 % | 8.1 % | 9.4 % | 39.2 % |
| six stages (two `svf`, four `gain`), instructions | 1,287 | 1,265 | 1,471 | 2,606 |
| as a share of the whole call | 14.1 % | 13.8 % | 15.7 % | 36.4 % |

On the M4 without an FPU the same splits add 66 and 542 instructions, where a call is 152,000
and 303,000 of software `float`.

That is one split point of each chain. The audit counted others and found that what a split
adds depends on where it falls, and that the second three stages add more than the first
(finding 46), so no figure a stage is given here. The ratchet's rows for step 1 are a call
split at each of several frames. What the table shows is the size of the thing: an event at an
exact frame costs a call's fixed work, some hundreds of instructions on the Cortex-M cores, and
a larger share of 64 frames on Hexagon.

A host that takes its events at the block's edge pays nothing, and has up to a block of jitter.
MIDI from the UART does not do that: by S22 and S43 it has no jitter, so each packet splits a
call and pays this price (8.2).

### 4.4 Not here

An event from another thread. It needs a queue that keeps every event in order until it is
full, which the mailbox is not: it keeps only the newest value (D44). That is 8.2's, and by S42
a design and a decision of its own.


## 5. Units, and octaves to a frequency

### 5.1 The units and their steps

| Unit | Its number | In fixed point | Its step (`units`) |
|---|---|---|---|
| `frequency` | c = 2f/fs, on [-1, 1); in `float` and `double` 1 too (S50) | q31 | fs/2^32: 1.118e-05 Hz at 48 kHz |
| `octaves` | o = log2 c, 0 at Nyquist | Q7.24, ±128 octaves | 2^-24 octave, 7.15e-05 cents |
| `level` | a linear factor, signed | Q4.27, ±16, to +24.08 dB | 2^-27: 6.5e-08 dB at unity, 6.5e-05 dB at -60 dB |
| `phase` | half-cycles, on [-1, 1) | q31, wrapping | a cycle is 2^32 steps, 8.4e-08 degrees each |

Why a frequency is q31 in every fixed-point stage (S7), at 48 kHz (`units`):

| | q15's step, fs/65536 = 0.7324 Hz | q31's step |
|---|--:|--:|
| 10 kHz | 0.1 cents | 1.93e-06 cents |
| 440 Hz | 2.9 cents | 4.40e-05 cents |
| 55 Hz | 22.9 cents | 3.52e-04 cents |
| 20 Hz | 62.3 cents | 9.67e-04 cents |
| 0.1 Hz | none | 0.193 cents |

0.1 Hz is 17.87 octaves below Nyquist, and the filter's lowest corner, 1e-4 of the rate, 12.29
(`units`). In `float` a frequency near Nyquist has a step of 2^-24, 1.4e-03 Hz at 48 kHz, and
far below it a step of 2^-24 of itself.

### 5.2 `q7_24`

`using q7_24 = fixed<std::int32_t, 24>;` in `sample_format.h`, beside `q4_27`: a sign, 7 integer
and 24 fraction bits, the log domain's word (S10). It is an addition to a contract header, one
of those 2.3 lists. `fixed<std::int32_t, 24>` is a sample format already, by the template; what
is new is its name, and the stages that take it (S33).

### 5.3 `octaves_to_frequency`

`octaves_to_frequency<S>` (S18), `S` its input's type: `float`, `double` or `q7_24`. One
channel, one frame out for each frame in, no latency and no tail (`one_to_one_immediate`). Its
input is `control_port_for<S, unit::octaves>` and its output `control_port_for<S,
unit::frequency>`, which in fixed point is q31. It is not in place: its two ports are two types.

**In fixed point** it is a new function of `detail/log_domain.h`, over the polynomial that
header's exp2 has, its result rounded to q31. It is not that header's `exp2_q4_27`, which rounds
to Q4.27 and is 0 below 2^-28, where this stage gives a word down to 31 octaves below Nyquist;
the header's card and its requirements gain the function. Over every word of the 34 octaves
below Nyquist, 570,425,344 of them (`exhaust octaves_fixed`): within 15.64 of q31's last bit of
2^o, which as a pitch is within 1.032e-04 cents over the top 8 octaves and 0.1056 cents over the
top 18, where the error is q31's own step. It never falls as o rises, at any word. Its ends:

| o | The word | |
|---|--:|---|
| 0 and above | 2,147,483,647 | the largest frequency, one step below Nyquist |
| one word below 0 | 2,147,483,546 | |
| -1 | 1,073,741,824 | a quarter of the rate, exactly |
| -31 | 1 | q31's one step |
| -32 | 1 | half a step, rounded up |
| every word below -32 | 0 | |

The C++ skeleton gives the model's words at each of six octaves tried (`host_check`, `check`).

**In `float`** it is the log domain's polynomial by Horner in the type, with no call into the
maths library. Over every `float` from -18 up to -2^-30, 286,261,249 of them (`exhaust
octaves_float`): within 1.809 of 2^-24 of 2^o, 1.867e-04 cents, never falling as o rises.

**In `double`** it has a polynomial of `double`'s worth (S47). The log domain's, of degree 5, is
its own error in `double`, 5.653e-09 of 2^o, and would sit ahead of a tangent held to a few
parts in 2^53 (6.3): a `double` chain would then be the golden model for a `float` one by a
factor of nineteen only, the `float` stage's 1.809 of 2^-24 over that (finding 37). A quotient
of degree 10, r in 2^f = 1 + f r(f), made by 6.3's generator, is within 1.548 of 2^-53 of 2^o
over 40 million doubles (`exhaust octaves_double`). The degree is where the polynomial stops
being the error: before any rounding degree 9 is within 5.4 of 2^-53 and degree 10 within 0.08
(`octaves`).

**The ends, in `float` and `double`** (S50; `exhaust`, both sections):

| o | `float` | `double` | |
|---|--:|--:|---|
| not a number | not a number | not a number | the stage that reads the frequency decides what that means (6.4) |
| +infinity, 1, 0, -0 | 1 | 1 | Nyquist, exactly |
| the largest below 0 | 1 | 1 | 2^o rounds to 1 in the type: in `float` at each of the 868,220,927 values nearest below 0 |
| -1 | 0.5 | 0.5 | a quarter of the rate, exactly |
| -126; -1022 | 1.17549435e-38 | 2.2250738585072014e-308 | the type's smallest normal number |
| anything below that | 0 | 0 | so no result is subnormal |
| -infinity | 0 | 0 | |

So a `float` or `double` frequency is on [0, 1] here, 1 included. That is S50. The largest value
below 1 was the other choice, a clamp after the polynomial; the third row is why 1 is the
natural end, since the type rounds to it over a span of inputs whether a clamp follows or not.
What it asks of the rest of the design is that each stage that takes a frequency says what it
does at 1: `svf` clamps to its range, whose highest is below 1 (6.4), and an oscillator's
increment of half a cycle is Nyquist. A result below the smallest normal number is 0 by the
stage's own comparison (S56): a subnormal frequency would otherwise depend on the host's
flush-to-zero.

**Its cost a frame** (`table`, 3):

| | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|
| `float`, by the polynomial, with the table's ends | 38.2 | 38.2 | 38.3 | 26.6 |
| q31 from Q7.24, in integers | 63.2 | 62.2 | 73.2 | 19.6 |
| `float`, by the C library's `exp2f` | 273.1 | 277.1 | 39.1 | 138.2 |

The last row is what the polynomial is chosen over. This newlib builds `exp2f` on `powf` for the
M4F and the M33 (the disassembly shows the call), so it costs seven times there what it costs on
the M55. On the M4 without an FPU the three are 789.1, 63.2 and 3,331.1. The `double` stage was
not counted: no target here runs `double` in hardware.

**What holds "no call into the maths library".** A link-stage gate, as for every `float` stage
that makes the promise: a probe of `octaves_to_frequency<float>` and a `link_gate` test that its
image links no maths-library function and no software double (section 10, step 2).

**What it cannot say.** A negative frequency. Octaves are a logarithm, so through-zero FM (S7)
is built in frequency, by a `gain` and an `offset` of c itself.


## 6. The first stage to take a control: `svf`'s cutoff

### 6.1 Its type, and its design

```cpp
enum class svf_control : std::uint8_t { none, frequency };

template <typename S, std::size_t Ch, std::size_t Sections = 1,
          svf_control Control = svf_control::none>
class svf;

template <typename S>
struct svf_control_range {  // an aggregate, with a with_ setter for each member (CAT-STAGE-015)
    real lowest_frequency;  ///< the lowest corner a control reaches, cycles per sample; 0: the spec's own
    real highest_frequency; ///< the highest; 0: the spec's own
};

template <typename S, std::size_t Sections>
struct svf_controlled_design; // an svf_design, and what the control needs
```

A value template parameter, as `biquad_overflow` is one (S28). `svf<S, Ch, Sections>` is today's
stage, unchanged in type, bits and cost, and its design is `svf_design<S, Sections>`, unchanged
in every word.

`svf<S, Ch, Sections, svf_control::frequency>` declares
`control_list<control_port_for<S, unit::frequency>>`, and its `design_type` is a type of its
own, `svf_controlled_design<S, Sections>` (S40). As `ramped_biquad_design` holds a
`biquad_design` and a ramp's length, it holds:

| | |
|---|---|
| an `svf_design<S, Sections>` | `k`, the mixes and `ramp_frames`, as the designer makes them today |
| the range | two words in the control's format, the clamp's (6.4) |
| the rest corner | one word in the control's format: where a held control rests before any frame (3.7) |
| a shelf's factor | one word: what `g` is multiplied by, 1 for every other response (6.5) |
| its numbers | the latency, the tails and the residue over the range (6.8); the inner design's are its own corner's |

It is made by the stage's own `make(spec, range)` (CAT-STAGE-017) from an `svf_spec<S>`, which
gains nothing, and an `svf_control_range<S>`; `real` is the designer's type, as it is in the
spec. The audit found why one design type could not serve both stages (finding 7): today's stage
is exactly its design (*audit* `facts`: 72 bytes each for one `float` section, 264 for four in
`double`), so every word the control needs would have grown every uncontrolled `svf`, each
mailbox slot that carries a design and each table in ROM, and moved a pin
(CAT-SVF-DESIGN-014) and the C ABI's sizes. With a second type none of those moves, and
`svf_design::from_table()` stays as it is. The controlled design has a `from_table()` of its
own, over an `svf_design` a table made and the four rows above as the table gives them; a test
holds an example's tables to `make()`, as `tests/test_svf_design.cpp` does today.

The names `svf_controlled_design` and `svf_control_range` are this document's, and the
maintainer's to change (section 9).

**What the control replaces.** `g`, and with it `a1` and `a2`. The inner design's own `g` is not
used by the controlled stage at all: before any frame the stage computes `g` from the rest
corner by the fit (6.3), as it would from a control resting there. So `run_held` is `run` with a
repeated value in every bit (3.7), and S31's Limit is of the fit against the designer and of
nothing else.

### 6.2 The range

The range's unit is the spec's, cycles per sample, and a control's is a fraction of Nyquist,
which is twice that (S29). It is asked for in every format, not in fixed point alone: S20 needs
it where `make()` must accept over it, and a `float` design needs it too, for what it reports
(6.8) and for the clamp (6.4).

Both members left at zero, as an aggregate leaves them, mean the spec's own `frequency`: a range
of one point. A stage made so clamps every control to that corner and does not move, which is
safe and plain to hear.

`make()` refuses, with `status::out_of_range`:

- a range outside the designer's bounds (`svf_min_frequency`, `svf_max_frequency`);
- a range whose lowest is above its highest, or that does not hold the spec's own `frequency`;
- for a shelf, a range either of whose ends, times the shelf's factor, leaves the makers' bounds
  of `g` (S45, 6.5);
- in fixed point, a range over which its count finds a sum past a limit (6.6).

**The clamp's words.** In `float` and `double` the two words are twice the range's ends, which
is exact. In fixed point the lowest end is rounded up to a q31 word and the highest down, so the
clamp never leaves the range that was asked for; the rest corner is rounded to the nearest and
then clamped. The fixed-point designer's lowest corner, 1e-4 of the rate, is then the word
429,497, where the fit gives 21,083, and its highest, 0.49, the word 2,104,533,975, where it
gives 2,135,438,660, `g` = 31.82 (`exhaust fit_fixed`). Everything `make()` counts and reports
over a range it computes at the fit's word of a control's word, which is what the stage will
run, and not at the designer's own `g` for that corner, which can be another word (6.3).

### 6.3 How `g` follows c

`g` = tan(πc/2). The stage computes it from each frame's c by a fit, with no call into the maths
library, as D58 keeps the audio path:

```
g = c R(c²) / ((1 - c)(1 + c)),    R(u) = tan(π√u / 2)(1 - u) / √u
```

`R` has no pole on [0, 1]: the tangent's pole at c = 1 is the division's, and `R`'s nearest is
at u = 9. So a polynomial in u of low degree holds it, interpolated at the Chebyshev points of
[0, 1] (2.2). Its error falls by 34 a degree: 1.3e-09 of itself at degree 5, 3.3e-14 at 8,
9.8e-16 at 9, 2.9e-17 at 10 (`double`). One table serves every rate, since c is normalised. A
frame's `g` is the polynomial, one division, and for a shelf one multiply; it is computed once a
frame, not once a section or a channel.

**In `float`**, degree 5. Over every `float` c from 0.0002 to 0.9998, 103,693,263 of them
(`exhaust fit_float`): `g` within 4.608 of 2^-24 of the true tangent of the `float` c, which is
4.76e-04 cents. The host's `tan` in `float`, as the designer takes it, is within 3.416. The two
give the same word at 46.1 % of those values. By degree, over a sample of 370,303 of them
(`tangent`):

| | `g` against the true tangent of the float c | `R` against itself |
|---|---|---|
| the fit, degree 3 | within 28.3 of 2^-24 of itself | 1.5e-06 |
| the fit, degree 4 | 4.6 | 4.5e-08 |
| the fit, degree 5 | 4.6 | 1.4e-09 |
| the fit, degree 7 | 4.2 | 9.4e-11 |

In `float` degree 4 would serve by this sample: past it the rounding of the products and of the
division is all that is left. Degree 5 is kept, one multiply and one add more, because it is
where fixed point stops gaining (below), and one degree for both is one thing to explain.

The `float` fit is not monotone to the last bit: it falls from one `float` c to the next at
764,294 of the 103,693,263. At the top of the range, c = 0.9998, `g` is 3183.5 and one step of c
moves it by 3.0e-04 of itself (`tangent`), so there the control's own step is a thousand times
the method's error.

**In `double`**, degree 10 (S47). Over 40 million doubles across `double`'s own range, 2e-5 to
0.99998, half spread by the logarithm of c and half by that of 1 - c (`exhaust fit_double`): `g`
within 4.354 of 2^-53 of the true tangent, where degree 11 is within 4.394 and the host's `tan`
in `double` within 2.968. The exhaustive measure does not separate 10 from 11, so 10 it is.

**In fixed point**, c in q31 gives `g` in Q5.26 in integers: u = c² in Q0.32, `R` by Horner in
Q2.30 with each product floored, and one division of 64 bits by 32 whose quotient is rounded
(S46). Over every word of the clamp's widest range, 2,104,104,479 of them (`exhaust fit_fixed`):

| | To a quarter of the rate, `g` at most 1 | Above it |
|---|---|---|
| the quotient rounded | within 0.584 of Q5.26's last bit of the tangent, -0.006 in the mean | within 19.33, which is 9.20e-09 of `g` |
| floored, as it was audited | 1.050, and -0.506 in the mean | 20.28 |

Rounded, it never falls from one word of c to the next, at any word. The rounding is one
addition. By degree, over a sample of 299,989 words (`tangent`), the two figures are 1.74 and
58.01 at degree 4, 0.57 and 16.67 at 5, and 0.55 and 16.63 at 6: degree 5 is where the
polynomial stops being the error. The C++ skeleton gives the model's words (`host_check`,
`check`).

The function is defined only inside the clamp. Below c = 2^15 its divisor's high word is 0, and
far enough above the clamp's highest word the quotient passes 2^31. The stage clamps first, and
at the audit level the function checks both. On the Cortex-M cores the division is a call of
`__aeabi_uldivmod`, which the counts of section 7 include.

**The fit's word against the designer's.** D58's fixed-point designer takes `g` as `tan` in
`float` of the corner, rounded to Q5.26, and does not change (S31). Over every `float` corner of
each band, the control's word being twice the corner rounded to q31 (`exhaust fit_words`):

| Corners, of the rate | The same word | Floored, as audited | Furthest apart | As a pitch |
|---|--:|--:|--:|--:|
| 0.0001 to 0.001 | 98.7 % | 50.1 % | 1 of the last bit | 8.21e-02 cents |
| 0.001 to 0.01 | 96.1 % | 48.1 % | 1 | 8.21e-03 |
| 0.01 to 0.1 | 69.5 % | 32.0 % | 3 | 8.21e-04 |
| 0.1 to 0.25 | 19.2 % | 13.4 % | 9 | 3.14e-04 |
| 0.25 to 0.49 | 4.2 % | 4.5 % | 343 | 3.46e-04 |

So the two are never a tenth of a cent apart, and are most often the same word where one word
is the most pitch. 6.9 says what the difference does to the output.

**The tables, and what writes them** (S47). One Python generator,
`tools/reference/make_control_tables.py`, over mpmath in the notebooks' pinned environment
(`notebooks/requirements.txt` has mpmath 1.4.1), writes `catenae/detail/control_tables.h`: `R`
as six `float` coefficients, as six Q2.30 words and as eleven `double` coefficients, and the
octave stage's `double` quotient (5.3). CI runs it with `--check` beside the scipy references,
as it runs the near-linear third-bands' rows. It works at 50 digits: the interpolant's Chebyshev
coefficients, then the series to monomials in exact arithmetic, each coefficient rounded once.
`tools/tablegen` could not do this for `double`: its route solves the Vandermonde system in the
host's `long double`, and that solve in 53 or in 64 bits gives 1 of 12 coefficients of a
degree-11 `double` table correctly rounded, where 113 bits give 12 of 12 (*audit* `table`). The
`float` and Q2.30 tables are the same at any of those precisions, and come from the one
generator all the same, so there is one. The sketch's tables are made the same way (`tables`).

**What was tried and is not proposed.**

- *`tan` in the stage's type.* It is the designer's own word, so a `float` stage with a control
  that does not move would be the designed stage bit for bit. It costs 74.1 instructions a frame
  against the fit's 28.2 on the M4F, and 140.8 against 15.7 on Hexagon (7.3), on a control that
  keeps `tanf` to its cheaper branch; it is a call into the maths library on the audio path; and
  fixed point cannot use it. By S51 the ratchet measures the two again, on the library's stage,
  before step 3 goes further.
- *A fit over octaves*, so that a control in octaves needs no `octaves_to_frequency`. log2 `g` -
  o is flat far below Nyquist and has no bound at it. One polynomial to c = 0.98 misses by 1.7
  cents at degree 64; four pieces reach a thousandth of a cent at degrees 10, 7, 7 and 38, and
  still need an exp2 after (`tangent`). The octave stage and the fit over c are 38.2 and 28.2
  instructions a frame in `float` on the M4F, and are two things a reader can check apart.
- *The control carrying `g` itself.* It is the cheapest (7.5), and it is not a unit: `g` is the
  tangent of a frequency, a number of this filter's form, and S7 gives every stage one unit for
  a frequency.

### 6.4 The clamp, and a control that is not a number

A frame's c is clamped to the design's range before anything is computed from it, by two
comparisons written so that a c that is not a number takes the range's lowest:
`c = !(c >= low) ? low : (c > high ? high : c)`. A negative frequency is below the range and
takes its lowest too: a filter has no through-zero. A c of exactly 1, which
`octaves_to_frequency` gives in `float` and `double` (S50), is above the range and takes its
highest. So no control makes a state that is not finite, and the card's row is one sentence
(S32). In fixed point the comparison is of words and every word is a number.

The designer's bounds are the widest range, in cycles per sample: 1e-4 to 0.4999 in `float`,
1e-5 to 0.49999 in `double`, and 1e-4 to 0.49 in fixed point, where `g` stays below 32
(`svf_design.h`'s constants; `shelf` prints the bounds of `g` they give). A `float` stage keeps
the dead band its card states (CAT-SVF-006): a tone far under a DC is lost at a low corner, and
a control that takes the corner there takes the stage into it.

**During a ramp** (S49). While a ramp to a new design runs, the clamp is the intersection of the
old design's range and the new one's, and from the ramp's last frame it is the new one's. Each
design was accepted over its own range with its own `k`, and the frames of a ramp have a `k`
between the two; the intersection keeps `g` where both were accepted. One section, a low-pass
ramping from Q 100 over a range to 0.2 of the rate to Q 0.7071 over a range to 0.49, the control
asking for 0.49 throughout, 4,800 frames (`ramp`): with the new range at once the largest state
is 303.2 full scales; with the intersection, 159.8, under the old design's own steady 160.0.

Where the two ranges do not meet there is no intersection. The stage then holds the control at
the end of the new range nearest the old one until the ramp lands, so nothing steps when it
does (S57). A ramp between such designs is outside what either `make()` counted; the card says
so.

### 6.5 A shelf

A frequency control sets a shelf's corner, as it sets every other response's (S19). A shelf's
row holds `g` times or over √A, A from the design's gain (`svf.md` 3.1), so the stage multiplies
each frame's `g` by a factor the design holds: one multiply a frame, a shelf having one section.

The factor is 0.5012 to 1.9953 over the ±24 dB the designer allows, so it takes `g` out of the
makers' bounds near the ends of the range, and in fixed point out of its word: at 0.49 of the
rate the fit is 31.82 and Q5.26 ends at 32 (*audit* `shelf`). So `make()` refuses a range either
of whose ends, times the factor, leaves the makers' bounds of `g` (S45), and a shelf's widest
range is narrower than another response's by the factor (`shelf`):

| | `float`, corners of the rate | Fixed point |
|---|---|---|
| every other response | 0.0001 to 0.4999 | 0.0001 to 0.49 |
| a high shelf of +6 dB, a low shelf of -6 | 0.0001 to 0.4998811 | 0.0001 to 0.4881166 |
| a high shelf of +12 dB, a low shelf of -12 | 0.0001 to 0.4998587 | 0.0001 to 0.4858792 |
| a high shelf of +24 dB, a low shelf of -24 | 0.0001 to 0.4998005 | 0.0001 to 0.4800669 |
| a low shelf of +6 dB, a high shelf of -6 | 0.0001188502 to its format's highest | the same lowest, to 0.49 |
| a low shelf of +12 dB, a high shelf of -12 | 0.0001412537 | |
| a low shelf of +24 dB, a high shelf of -24 | 0.0001995262 | |

**The factor is a ramped word** (S45). A new design ramps `k` and the mixes; if the factor
stepped while they ramped, a change of a shelf's gain under a control would step the corner.
From -12 to +12 dB over 4,800 frames at 0.01 of the rate, a sine at 0.002 through it, the
output's largest second difference over the steady signal's is 29.1 with the factor stepped and
1.1 with it ramped for a high shelf, 3.5 and 1.0 for a low one (*audit* `shelf_ramp`). In fixed
point the factor is Q2.30 and steps as the mixes do.

### 6.6 Fixed point

**What the sums do across a range.** `make()` counts sums of magnitudes at a design's one corner
today and refuses a design whose states or joints could pass their words (`svf.md` 10.5). It
cannot run every frame, so it runs over the range (S20). One section's larger state sum, in full
scales, against the limit of 180 (`range`):

| Q | 0.0001 | 0.01 | 0.1 | 0.2 | 0.24 | 0.25 | 0.26 | 0.3 | 0.4 | 0.49 of the rate |
|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| 0.7071 | 1.09 | 1.09 | 1.11 | 1.26 | 1.40 | 1.41 | 1.49 | 1.73 | 3.42 | 34.70 |
| 10 | 12.74 | 12.75 | 13.61 | 16.01 | 17.60 | 20.00 | 18.74 | 22.04 | 41.89 | 405.69 |
| 93 | 118.41 | 118.49 | 126.58 | 148.80 | 162.56 | 186.00 | 173.11 | 204.81 | 389.56 | 3770.40 |
| 100 | 127.32 | 127.41 | 136.10 | 160.00 | 174.79 | 200.00 | 186.13 | 220.22 | 418.89 | 4054.19 |

The sum rises with the corner, and on that rise it has narrow peaks where the corner is a small
fraction of the rate. At a quarter of the rate it is 2Q exactly. At Q 100 (`range`):

| The corner | The sum there | A 64th of an octave below and above |
|---|--:|--:|
| 1/4 of the rate | 200.00 | 178.70 and 181.76 |
| 1/3 | 266.67 | 249.80 and 259.83 |
| 1/6 | 153.96 | 146.58 and 147.55 |
| 1/8 | 141.42 | 137.59 and 138.07 |
| 1/24 | 128.79 | 128.40 and 128.45 |
| 1/40 | 127.85 | 127.71 and 127.73 |

The peaks shrink as the denominator grows: 10 % at a quarter, 0.3 % at a 24th, 0.1 % at a 40th.
The count this document proposed before its audit, at a range's two ends and two points to the
octave, stepped over them, and the model's grids did too. It accepted a design that the
library's own `make()` refuses at a corner inside the range: Q 93 over 0.2 to 0.26 of the rate
counts 173.11 at its larger end, 178.52 raised by 1/32, and is 186.00 at a quarter (*audit*
`range`).

**The count** (S44). `make()` counts a range at:

- its two ends;
- two points to the octave, counted down from the upper end;
- each fraction p/q of the rate with q up to 24 that is inside the range, of which there are 89
  below a half, and a point a 64th of an octave either side of each. A side point that is inside
  the range is counted whether or not its fraction is, so a range that stops just short of a
  fraction still meets the slope of its peak (S58).

Each is a control's word, and the sum is of the fit's `g` there (6.2). `make()` takes the
largest of each sum. For a range of one point that is today's count, at one word, and it is
compared with the limits as it is today. For a wider range the largest is raised by 1/32 first.
The 1/32 is not applied to a range of one point because it would move the edge of what is
accepted today for no reason: 176.2 full scales raised by 1/32 is 181.71, past the limit of 180
(*audit* `margin`).

What the count misses, against a search of 1,920 corners to the octave from 0.002 to 0.49 of the
rate, over 20,000 ranges of a 16th of an octave to nearly eight, for each of 32 designs
(`range`). The search finds a sum above the count's largest by at most:

| What is counted | One section, Q 0.7071 to 100 | Cascades at resonance 0 | Cascades at resonance 1 | Morph cascades |
|---|---|---|---|---|
| The two ends and two to the octave, as audited | 10.29 % | 11.48 % | 10.70 % | 20.02 % |
| With the fractions to 12ths inside the range, a 64th either side | 0.85 % | 4.16 % | 1.75 % | 7.40 % |
| To 24ths inside the range | 0.39 % | 1.75 % | 1.75 % | 2.57 % |
| To 24ths, a side point inside the range counted whether or not its fraction is: the count | 0.39 % | 1.06 % | 0.53 % | 1.97 % |
| To 32nds, the same way | 0.39 % | 0.58 % | 0.42 % | 1.97 % |

So the count's largest, raised by 1/32, 3.125 %, covers the search at every range and design
tried. Denominators to 32 lower two of the four families and not the largest. This is a
measurement over 32 designs and one grid, not a bound, and section 11 says what is done if the
battery finds a range it does not cover.

**What the count costs.** By the model's measure of a point's length, its design's tail to a
millionth (`range`):

| Range, of the rate | Points (without the fractions) | Q 0.7071: frames | Times its longest point's (without) | Q 100: frames | Times its longest point's (without) |
|---|---|---|---|---|---|
| 0.0001 to 0.49 | 293 (26) | 142,197 | 4.20 (3.87) | 18,936,600 | 4.20 (3.86) |
| 0.001 to 0.49 | 286 (19) | 23,497 | 6.93 (3.63) | 3,129,965 | 6.93 (3.63) |
| 0.01 to 0.49 | 280 (13) | 12,949 | 37.97 (5.20) | 1,727,304 | 38.24 (5.19) |
| 0.03 to 0.49 | 277 (10) | 12,024 | 35.26 (2.49) | 1,605,108 | 35.53 (2.49) |
| 0.1 to 0.4 | 168 (5) | 4,122 | 111.41 (3.84) | 569,530 | 117.96 (3.98) |
| 0.2 to 0.3 | 59 (3) | 1,192 | 56.76 (2.95) | 170,613 | 57.16 (2.98) |
| 0.02 to 0.08 | 41 (5) | 2,837 | 16.49 (2.84) | 370,950 | 16.39 (2.83) |
| 0.0001 to 0.001 | 8 (8) | 118,303 | 3.49 (3.49) | 15,753,406 | 3.49 (3.49) |
| 0.24 to 0.26 | 7 (2) | 140 | 7.00 (2.00) | 19,891 | 6.99 (2.00) |

There are 89 fractions to 24ths below a half, the lowest 1/24, so a range that holds them all
counts 267 points for them. The ratio to the longest point is large where the range is high,
because every point there is short: a range of 0.1 to 0.4 costs 118 times its longest point at
Q 100 and is 569,530 frames, an eighth of the one point at 1e-4 below. In frames the fractions
add most where the range holds all of them, about 1.5 million at Q 100 and 11,000 at Q 0.7071
(the rows from 0.01 and from 0.03, less their counts without the fractions), and a range that
reaches down to 1e-4 is 4.20 times its longest point with them and 3.87 without.

A point can be long, as it is today: a low-pass of Q 100 at 1e-4 of the rate is 4,513,930 frames
and one of Q 20 at 0.01 is 9,049. The measure is the model's; what a ranged `make()` costs on a
target is measured in step 3, where `callmax_design` rows record it, and the card states it.

**What acceptance promises** (S44). That at no steady corner of the range, for any input within
full scale, a state or a joint saturates. It is a Promise, and its test runs the kernel at a
dense set of corners of accepted ranges, each on that corner's worst input.

**What it does not promise: a moving control.** The count is of a filter at rest at each `g`,
and a control moves `g` every frame. With no input a moving `g` raises nothing in the states: a
frame changes `ic1² + ic2²` by `4g(v0 v1 - k v1²)`, an identity in `g` (CAT-SVF-013), and the
model's 200,000 frames of a new `g` every frame grow it by nothing (`states`). With an input no
bound is proven, as none is for a moving design (CAT-SVF-015), and a control can do worse than
any steady `g` of its range. The model searches every control sequence over a ladder of nine
values of `g`, by value iteration on a grid of the states, and runs the sequence it finds
forward through its own filter. One section, an input within 1, the largest state in full
scales (`states`):

| The control's range, of Nyquist | Q | Steady, at its worst `g` | The two ends by turns | Noise | A sine at fs/4 | The hardest control found |
|---|--:|--:|--:|--:|--:|--:|
| 0.0002 to 0.98 | 0.7071 | 34.70 | 11.1 | 2.9 | 2.2 | 34.70 |
| | 20 | 810.92 | 52.1 | 9.1 | 18.0 | 810.93 |
| | 100 | 4054.19 | 89.7 | 19.4 | 43.3 | 4054.19 |
| 0.01 to 0.5 | 0.7071 | 1.41 | 1.3 | 1.1 | 1.1 | 1.41 |
| | 20 | 40.00 | 9.8 | 7.1 | 8.2 | 40.00 |
| | 100 | 200.00 | 20.4 | 13.7 | 15.4 | 200.00 |
| 0.02 to 0.08 | 0.7071 | 1.09 | 0.6 | 0.5 | 0.5 | 1.09 |
| | 20 | 25.71 | 3.4 | 2.8 | 3.2 | 25.73 (+0.1 %) |
| | 100 | 128.55 | 5.9 | 4.4 | 6.0 | 128.63 (+0.1 %) |
| 0.2 to 0.8 | 0.7071 | 3.42 | 2.1 | 1.9 | 1.8 | 3.42 |
| | 20 | 83.78 | 16.7 | 11.4 | 11.7 | 83.78 |
| | 100 | 418.89 | 36.2 | 21.2 | 22.9 | 418.89 |
| 0.25 to 0.45 | 0.7071 | 1.35 | 1.2 | 1.1 | 1.1 | 1.35 (+0.1 %) |
| | 20 | 33.53 | 9.4 | 8.3 | 8.9 | 34.56 (+3.1 %) |
| | 100 | 167.62 | 21.2 | 20.3 | 17.8 | 172.79 (+3.1 %) |
| 0.42 to 0.49 | 0.7071 | 1.41 | 1.3 | 1.2 | 1.2 | 1.41 |
| | 20 | 35.67 | 9.9 | 9.4 | 10.0 | 37.60 (+5.4 %) |
| | 100 | 177.35 | 23.7 | 21.6 | 23.2 | 187.72 (+5.8 %) |
| 0.44 to 0.49 | 0.7071 | 1.41 | 1.3 | 1.3 | 1.3 | 1.41 |
| | 20 | 35.67 | 9.7 | 9.9 | 9.5 | 37.34 (+4.7 %) |
| | 100 | 177.35 | 23.8 | 21.2 | 23.2 | 186.36 (+5.1 %) |
| 0.46 to 0.498 | 0.7071 | 1.41 | 1.3 | 1.3 | 1.3 | 1.41 |
| | 20 | 38.18 | 10.6 | 10.6 | 10.5 | 39.06 (+2.3 %) |
| | 100 | 180.40 | 24.2 | 22.9 | 23.8 | 193.99 (+7.5 %) |

Where the range holds a quarter of the rate, or is far from it, the hardest control is a steady
one. Where the range lies just to one side of a quarter, a control that sits at the end nearest
it, with a few frames at the other end to re-phase, locks the resonance to the quarter the
range excludes, and passes the hardest steady `g` by up to 7.5 %. That is more than the 1/32.
It is the largest found and not a bound, and it is of one section in the `double` model:
cascades, joints and q15 were not searched. The search's own check, a ladder of one `g`, returns
the steady sum.

The card states it as a Limit (S44): *under a moving control a state can pass the largest sum
`make()` counted, by 7.5 % in what was found and by no known bound; the kernel then saturates*.
A state stops at its limit, 180 full scales in q31 and Q4.27 and 45 in q15 (CAT-SVF-026). That
it comes back is CAT-SVF-027's, for a design that does not move; under a control it is what the
Limit's test pins, the witness run through the kernel: the sequence the search found, each
state stopping at its limit and, the control then held, coming back as CAT-SVF-027 has it.

**The reciprocal** (S46). A frame's `a1` is 1/(1 + g(g + k)), a section. The rule has three
cases: where the divisor is the frame before's, the frame before's `a1` is kept; where it moved
by less than 1/256 of itself, two Newton steps from the frame before's (`svf.md` 10.4); else the
quotient and one step. The first case is new, and is what makes a control at rest the same
filter every frame: without it each frame took two more steps from a word that was already
there. Its test is a compare of two 64-bit words.

By two steps from a neighbour's word, `a1` is at most 1.250 of Q1.30's last bit below the true
quotient and never above it, over 528,264 cases of `g`, `k` and a neighbouring divisor
(`limit`). CAT-SVF-029 states 1.2 for today's ramp; the controlled stage's requirement states
1.25.

How fast a control may move for every frame to take the two steps, in octaves a second at
48 kHz (`newton`). Rising:

| Q | 0.001 | 0.01 | 0.05 | 0.1 | 0.2 | 0.3 | 0.4 | 0.49 of the rate |
|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| 0.5 | 33,537 | 4,296 | 965 | 513 | 242 | 117 | 42 | 3 |
| 0.7071 | 43,623 | 5,824 | 1,199 | 587 | 250 | 115 | 40 | 3 |
| 10 | 160,804 | 35,793 | 3,979 | 1,161 | 288 | 105 | 35 | 3 |
| 100 | 201,869 | 52,730 | 4,906 | 1,282 | 294 | 104 | 35 | 3 |

Falling:

| Q | 0.001 | 0.01 | 0.05 | 0.1 | 0.2 | 0.3 | 0.4 | 0.49 of the rate |
|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| 0.5 | 67,785 | 4,590 | 981 | 519 | 244 | 118 | 42 | 3 |
| 0.7071 | 147,365 | 6,386 | 1,226 | 594 | 252 | 116 | 40 | 3 |
| 10 | any | 189,454 | 4,445 | 1,204 | 292 | 106 | 36 | 3 |
| 100 | any | any | 5,734 | 1,337 | 298 | 105 | 35 | 3 |

"Any" is a corner so low that no fall moves the divisor by 1/256. A sine of 5 Hz over two
octaves each way about 0.02 of the rate, a vibrato or a slow sweep, takes the two steps at every
frame, and so does one of 100 Hz over an octave each way. One of 1 kHz over an octave each way
takes them at 37.5 % of frames about 0.02 and at 4.2 % about 0.2. So a control at audio rate
costs a division a section a frame, and near Nyquist any control does. What the division costs
over the two steps is not measured apart on any target here (7.4).

**q15.** The control is q31 and `g` is the same Q5.26 word; the kernel is q15's, on its 32-bit
states. Its lowest corners keep the limit its card states (CAT-SVF-030).

### 6.7 A ramp and a control at once

`set_design` on a controlled stage ramps `k`, the mixes and a shelf's factor to the new design's
over its `ramp_frames`, by today's law, while the control sets `g` every frame (S21, S45). The
clamp is the two ranges' intersection until the ramp lands (S49, 6.4). The new design's rest
corner moves nothing while a control runs; it is where a held control would rest after a reset.

In fixed point each design was accepted over its own range with its own `k`, and the frames of a
ramp have words between the two designs', which no `make()` counted (CAT-SVF-015 states that of
today's ramp).

The ramp beside the control adds 23.1 instructions a frame in `float` and 56.7 in q31 on the M4F
at two channels and two sections (`table`, 6): it is the stepping of `k` and three mixes a
section, the reciprocal being computed every frame already. The skeleton does not ramp a factor.

### 6.8 What a controlled design reports

A design reports a latency, its deviation, two tails and a residue. A controlled design reports
each over its range (S30), at these points, in every format: the range's two ends, two points to
the octave counted down from the upper end, and a quarter of the rate where the range holds it.
These are fewer than the points fixed point counts its sums at (6.6): the fractions are there
for the sums' peaks, which these numbers do not have, and each point is a design's worth of
work. That is what a `float` or `double` `make()` over a range costs: one design for each point,
26 of them over fixed point's widest range and a quarter of the rate (6.6's table), and one for
a range of one point, as today.

- **The tails and the residue**: the largest at any of those points. A flush holds the control
  (3.7), so the stage is steady through its tail, somewhere in the range. Against 4,001 corners
  of each of 35 `float` designs' ranges the reported tails and residue are the largest found in
  every row (`report_range`). The quarter of the rate is among the points for the residue's
  sake: in `float` the residue at the deadbeat row, Q 0.5 at exactly a quarter, is 4.6e-31 where
  the rest of a range from 0.2 to 0.3 has at most 1.62e-32, and the design reports the larger.
- **The latency**: nominal at the rest corner, its deviation widened to cover every one of the
  points (S48). To the range's two ends alone it does not cover a band-pass, whose delay at its
  corner is least near a quarter of the rate: a band-pass of Q 10 over 0.1 to 0.4 needs 24.170
  frames of deviation where the ends give 17.925, and one over 0.05 to 0.45 needs 1.60 times
  what the ends give (`report_range`; *audit* `latency`). Over the points the same designs
  report 24.157 and 54.852 where 4,001 corners need 24.170 and 54.865.

So the deviation as S48 has it is still short, by what lies between two points: 0.013 of a frame
in those rows, and 0.13 % in the worst of the 35 (1.547 against 1.549). The card states it as a
Limit, with that figure, and it is not raised to a bound (S60).

A low-pass's delay at DC grows as its corner falls, so over a wide range the deviation is wide,
and says so: 3,181.5 frames for a low-pass of Q 10 over 0.001 to 0.1 of the rate.

**After a control has moved.** The exact tail is of a steady stage and is not affected. The
practical tail is 120 dB below where the states were, and after a control has moved they were
made at other corners, not at the one it is held at (finding 63). And what is bounded with no
input is `ic1² + ic2²` (CAT-SVF-013), not the output: the output is a mix of the filter's nodes
whose weights move with `g`, and with a control still moving after the input has stopped it can
rise while the states fall (finding 32). A control that is still moving when its input stops is
covered by no tail.

### 6.9 A control that does not move

S31 and S46. The controlled stage takes `g` by the fit and the designed stage by the designer's
`tan`, so a control held at a design's corner is the designed filter bit for bit only where the
two give one word. The Limit is the corner's error, which is 6.3's: in fixed point never more
than 8.21e-02 cents between the two words; in `float`, each within its own distance of the true
tangent, 4.608 of 2^-24 for the fit, which is 4.76e-04 cents, and 3.416 for `tan`.

What that does to the output depends on the design: at a resonance the phase moves by 2Q times
the corner's error. One low-pass section against the stage designed at the same corner, a sine
at the corner whose output peaks near 0.9 of full scale, twelve time constants and the last two
compared (`limit`):

| | The corner, of the rate | The two words of `g` | Q 0.7071 | Q 10 | Q 100 |
|---|---|---|--:|--:|--:|
| q31 | 0.0001, 0.01, 0.1 | the same | the same output | | the same output |
| q31 | 0.000100002973 | 1 apart, 8.21e-02 cents | 81.7 dB under the peak | 60.5 | 40.5 |
| q31 | 0.00100000517 | 1 apart | 101.6 | 80.4 | 60.5 |
| q31 | 0.0100000072 | 1 apart | 121.6 | 100.4 | 80.4 |
| q31 | 0.100000024 | 3 apart, 2.23e-04 cents | 132.9 | 111.5 | 91.6 |
| q31 | 0.400000006 | 3 apart | 153.8 | 129.7 | refused by `make()` |
| q15, Q 30 | 0.000100002973 | 1 apart | | 50.8 | |
| `float` | 0.0001, 0.01, 0.4998 | the same | the same output | the same | the same |
| `float` | 0.1 | 1.49e-04 cents | 125.0 | 110.7 | 93.3 |
| `float` | 0.4 | 6.27e-05 cents | 119.0 | 103.4 | 87.8 |

Each differing corner is the first `float` above a round one at which the two words differ. So
the worst of the Limit is at the lowest corners and the highest Q: one last bit of `g` at 1e-4
of the rate is 4.74e-05 of the corner, and at Q 100 the two outputs are 40.5 dB apart. They are
two filters 0.08 cents apart, each right for its own `g`. The requirement states the corner's
error as its bound, and its test runs these designs, Q 100 at 1e-4 of the rate among them. The
harness's second check (3.11) takes its bound from the design the same way.

**The same `g`, the same filter** (S46). With the frame before's `a1` kept where the divisor did
not move, a control that has never moved is the designer's quotient for its divisor in every
frame. After a control has moved and come back, `a1` is what two Newton steps left, which is
another word than the quotient's in 23,358 of 528,264 cases tried, by one last bit of Q1.30
(`limit`); in four runs with a control an octave away for 64 frames and back, the output forty
time constants later is the designed stage's in every bit. So "the same filter" is exact for a
control at rest since the reset, and within one last bit of `a1` after any excursion.

### 6.10 What is promised, and the limits

Candidates for requirements, each with the test that pins it. The range, what `make()` refuses
over it and what a controlled design reports are the design header's
(`requirements/svf_design.sdoc`); what the stage does with a control is `svf.sdoc`'s.

| | Kind | Where | |
|---|---|---|---|
| Any chunking | Promise | `svf` | The harness's first check (3.11), with a control that moves every frame. |
| The held form | Promise | `svf` | 3.7: `run_held` is `run` with a repeated value. |
| Out of range, or not a number | Promise | `svf` | 6.4. |
| The clamp during a ramp | Promise | `svf` | 6.4: the intersection, and the nearest end where there is none. |
| Every channel under one control | Promise | `svf` | 3.9: each channel is the one-channel stage's bits. |
| A control that does not move | Limit | `svf` | 6.9: the corner's error, at stated designs. |
| The states under a moving control | Limit | `svf` | 6.6: 7.5 % found, the witness its test. |
| The reciprocal under a control | Promise | `svf` | 6.6: at most 1.25 of the last bit below the quotient, never above. |
| What `make()` refuses over a range | Promise | `svf_design` | 6.2. |
| No saturation at a steady corner | Promise | `svf_design` | 6.6. |
| A shelf's range | Limit | `svf_design` | 6.5: narrower by the factor. |
| What a controlled design reports | Promise | `svf_design` | 6.8, with the deviation's shortfall a Limit beside it. |

Two rows the document had before its audit are not requirements and are gone from the table
(finding 27). *A control at audio rate*: the filter is then not a filter of one response, and
its output has components its input has not, at sums and differences of the two; nothing
band-limits them. That has no value a test could pin, so it is a paragraph of the card and of
the guide's page. *The dead band*: CAT-SVF-006 stands as it is, and the card of the controlled
stage points to it.

One figure waits for the battery: how far the damping of a frame's words stands from `k a2`
under a control. CAT-SVF-DESIGN-012 holds it within an eighth and quotes 1.73 % over the
battery's `float` designs. The audit found nothing refused at any frame of a control, over every
`float` c at four values of `k` (its "What held"), and a figure above 1.73 % near the top of the
range that no program of this sketch prints (finding 56). Step 3's battery measures it over
every `float` c, and the controlled stage's requirement states what it finds.

### 6.11 What `svf.md` says of it

Its 14.4 then points here, and its fourth pull request is this document's third (section 10).


## 7. What the sketch measured

The skeleton is `docs/sketches/control/control_sketch.h`: the library's own kernel
(`detail/svf_kernel.h`) under a filter whose `g` a control sets every frame, the fit in `float`,
`double` and integers, and the octave conversion. It was revised with this document: the
quotient rounded, the frame before's `a1` kept where the divisor did not move, the octave
stage's ends, and the two forms of 7.2 given the same work. The skeleton as it was audited is
kept beside it (`control_sketch_as_audited.h`), and the audit's checks run over that.

Before anything was counted it was checked on the host (`host_check`). Its words are the
model's. With `tan` and a control that does not move it is the library's designed `float`
filter, no value of 40,000 differing at either corner tried. With a control that carries `g`
itself it is the designed filter in `float`, q31 and q15 at the corner tried, 0.1 of the rate.
By the fit, at 0.1 of the rate 36,365 of 40,000 `float` values differ, by at most 2.38e-07, and
none in q31 or q15; at 0.4, 35,051 in `float` by at most 4.17e-07 and 37,001 in q31 by at most
20 of the last bit. Those two corners are mild ones, and 6.9 has the Limit's range.

The workloads are 200 calls of 64 frames, two sections, noise in. The slow control is a triangle
from 7 octaves below Nyquist to 2 and back in 19,200 frames, 25 octaves a second at 48 kHz. The
fast one is a sine of eight frames, an octave each way about 3 below. Each count below is
`table`'s. The M4 without an FPU runs `float` in software, so its `float` rows are left to
`table`'s own output, with its fixed-point rows. Every fixed-point workload prints one checksum
on all five targets.

What the counts are not. None goes through a chain: each calls the skeleton's `run` with
pointers, so nothing here is the cost of naming, finding or slicing a control (3.5). The ramp's
rows are the library's stage, and include a ramp's start in every call; the control's rows are
the skeleton's. And the slow control keeps c at or below 0.25, so `tanf` is counted on its
cheaper branch.

### 7.1 A call split in two

Section 4.3's table.

### 7.2 A control port against one more channel

T2's form carries a control as one more channel of the audio port, which the host interleaves
with the audio. Two channels of `float`, the control by the fit, instructions a call, both forms
carrying the ramp's bookkeeping (`table`, 2):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| a control port | 242,541.4 | 6,234 | 6,298 | 7,193 | 5,393 |
| an extra channel, the interleaving counted | 242,992.4 | 6,940 | 7,005 | 7,778 | 5,525 |

The port is the cheaper on every target: by 11.3 % on the M4F, 11.2 % on the M33, 8.1 % on the
M55 and 2.4 % on Hexagon. As audited the document said the two cost the same within 1.2 %; that
was the port's form carrying a ramp's bookkeeping the extra channel's did not, the two
cancelling (finding 16; *audit* `forms`). The port is not chosen for its count all the same. It
is chosen for what T2 found the extra channel costs a caller: the control in the audio's format
and at the audio's width, a port whose channel count is not the audio's, and a copy of every
block to join them.

### 7.3 `g` from c, and c from octaves, alone

Instructions a frame, the loop and the store counted (`table`, 3):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| `g` by `tanf` | 1,446.3 | 74.1 | 73.2 | 75.2 | 140.8 |
| `g` by the fit, `float` | 885.1 | 28.2 | 28.2 | 29.3 | 15.7 |
| `g` by the fit, q31 to Q5.26, the quotient rounded | 105.5 | 106.5 | 106.3 | 118.2 | 131.4 |

The octave stage's are 5.3's table.

### 7.4 `svf` with a control, by channel count

Two sections, instructions a frame (`table`, 4):

| | Channels | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| `float`, steady | 1 | 27.5 | 27.5 | 37.7 | 34.8 |
| | 2 | 61.4 | 61.5 | 73.8 | 50.4 |
| | 8 | 236.4 | 236.4 | 284.1 | 145.6 |
| `float`, ramping, as the library does today | 1 | 93.8 | 90.7 | 105.7 | 56.4 |
| | 2 | 122.9 | 124.9 | 156.3 | 73.4 |
| | 8 | 428.0 | 420.0 | 393.0 | 184.5 |
| `float`, a control by the fit | 1 | 62.8 | 61.8 | 70.9 | 69.3 |
| | 2 | 97.4 | 98.4 | 112.4 | 84.3 |
| | 8 | 362.2 | 372.3 | 367.3 | 186.3 |
| `float`, a control by `tanf` | 1 | 112.8 | 111.9 | 125.9 | 186.3 |
| | 2 | 142.4 | 142.5 | 161.4 | 201.3 |
| | 8 | 407.2 | 415.2 | 412.2 | 303.3 |
| q31, steady | 1 | 439.6 | 445.5 | 442.7 | 162.2 |
| | 2 | 840.7 | 868.6 | 896.6 | 304.5 |
| | 8 | 3,353.8 | 3,353.8 | 3,610.5 | 1,158.2 |
| q31, ramping | 1 | 858.9 | 885.0 | 892.9 | 271.9 |
| | 2 | 1,357.0 | 1,395.8 | 1,409.6 | 413.9 |
| | 8 | 4,202.9 | 4,309.9 | 4,338.7 | 1,268.9 |
| q31, the slow control | 1 | 772.3 | 772.1 | 815.1 | 381.7 |
| | 2 | 1,262.0 | 1,268.8 | 1,310.8 | 528.7 |
| | 8 | 3,954.2 | 4,002.0 | 4,062.0 | 1,381.7 |
| q31, the fast control | 1 | 830.9 | 828.4 | 853.4 | 619.3 |
| | 2 | 1,295.6 | 1,299.6 | 1,355.6 | 766.4 |
| | 8 | 3,958.6 | 4,108.6 | 4,219.6 | 1,619.3 |
| q15, steady | 1 | 220.7 | 220.7 | 243.1 | 68.3 |
| | 2 | 434.1 | 434.0 | 482.3 | 112.6 |
| | 8 | 1,733.9 | 1,734.1 | 1,947.1 | 382.0 |
| q15, the slow control | 1 | 545.7 | 544.1 | 591.5 | 286.6 |
| | 2 | 825.3 | 832.8 | 893.5 | 344.6 |
| | 8 | 2,231.7 | 2,214.7 | 2,408.9 | 646.7 |

What it says, with what 7's opening leaves out of each:

- **On the three Cortex-M cores with an FPU a control costs less than a ramp does today**, at
  every channel count, in `float` and in q31: 62.8 against 93.8 at one channel of `float` on the
  M4F, 772.3 against 858.9 in q31. The stage already does a ramp frame's work; a control
  replaces the stepping of five words a section by one fit. It is not so on the M4 without an
  FPU in `float`, where the fit's software arithmetic costs more than the stepping (2,657.4
  against 2,559.1 at one channel), nor on Hexagon, where a control is 69.3 against the ramp's
  56.4 in `float` and 381.7 against 271.9 in q31.
- **Over the steady filter** a control by the fit adds 35.4 instructions a frame in `float` at
  one channel on the M4F, 332.7 in q31 and 325.0 in q15 (`table`, 5). In fixed point that is the
  fit, 106.5, and two sections' reciprocals and products.
- **What one more channel costs** (`table`, 7), a frame, from one channel to eight on the M4F:
  29.8 for the steady `float` filter, 42.8 with a control, 47.7 ramping; in q31 416.3, 454.6 and
  477.7; in q15 216.2 and 240.9. The steady filter runs a channel at a time with its
  coefficients in registers. A filter whose coefficients move runs a frame at a time across the
  channels, and pays for it: 13.0 instructions a channel a frame in `float` (42.8 less 29.8) and
  38.3 in q31 with a control, 17.9 and 61.4 with a ramp. So S14 holds as it is worded, what the
  control determines being computed once; but the filtering a frame at a time is 44 % dearer a
  channel than the steady filter's in `float`, and the card says so. On the M55 in `float` the
  control's slope a channel is above the ramp's, 42.3 against 41.0, though its call is below it
  at all three counts.
- **The fast control** against the slow, at one channel: 58.6 instructions a frame more on the
  M4F, 56.3 on the M33 and 38.3 on the M55, and 237.6 packets on Hexagon, which has no divide
  instruction. The two controls visit different corners as well, so this is the two workloads'
  difference and not the division's alone: at eight channels on the M4F it is 4.4. No workload
  here counts the quotient against the two Newton steps on the same frames. Step 3's ratchet
  rows are a slow control and a fast one of the library's stage, and are the record.

### 7.5 Two channels: `g` itself, and a ramp beside the control

Instructions a frame (`table`, 5 and 6):

| | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|
| `float`: a control carrying `g` itself, over the steady filter | 7.6 | 6.5 | 13.1 | 12.9 |
| `float`: a control by the fit, over the steady filter | 36.0 | 37.0 | 38.5 | 33.9 |
| q31: `g` itself, over the steady filter | 311.0 | 285.1 | 308.1 | 100.8 |
| q31: by the fit, over the steady filter | 421.3 | 400.2 | 414.1 | 224.2 |
| `float`: a ramp of `k` and the mixes beside the control adds | 23.1 | 21.1 | 23.2 | 4.0 |
| q31: the same | 56.7 | 61.6 | 85.4 | 15.3 |

So the frequency as the unit, over `g` itself, costs 28.4 instructions a frame in `float` (36.0
less 7.6) and 110.3 in q31 (421.3 less 311.0) on the M4F: the fit. That is the price of S7 for
this stage, and 6.3 says why it is paid.


## 8. Later parts of the plan

Each is designed when its turn comes. What is here is what this design must leave room for.

1. **The key, a side port of audio.** By S42 it has a design document and a decision of its own,
   and this decision changes nothing for it. Its own channel count, in the stage's own format.
   The compressor and the leveler keyed by it, which D59 left to `PLAN.md` 3.5. What its
   decision has to reword, which the audit found this document passing over (finding 8): the
   charter has "dynamics without a side chain" in and "stages with two audio inputs" out, D43
   keeps such a stage out, and section 13 names a compressor's key as a use of the *control
   input*, which is what made it short of two audio inputs; S4 makes a key audio. A key needs no
   port for the compressor alone: its detector reads each frame's largest magnitude, so max(|L|,
   |R|) gives the gain a stereo key would. The leveler weights and filters each channel before
   its mean square, so it needs one. What this design leaves for it: the call's form is 3.5's, a
   `key<T>(c)` beside `control<T, Unit>(c)`, 3.3's list is where a holder would publish it, and
   3.6's rule places it.
2. **The UART's MIDI queue.** By S42 a design document and a decision of its own, which reword
   D19 with D44 (two threads meet only through a junction or a mailbox) and the charter, where
   no line has a MIDI parser. A primitive beside the mailbox: ordered, of a fixed capacity,
   never waiting. Until it is full it loses nothing; when it is full it drops the packet that
   arrives and counts it. What it carries is a Universal MIDI Packet (S11), whatever the source.
   The UART's parser reads MIDI 1.0's bytes: running status, real-time bytes inside a message,
   and SysEx, which it cuts into 64-bit packets of up to six bytes (M2-104-UM 7.7). It
   translates MIDI 1.0's messages into the MIDI 2.0 protocol (S23) by Appendix D.3: a velocity
   from 7 bits to 16, a controller from 7 to 32, pitch bend from 14 to 32, a Note On of velocity
   0 a Note Off, RPN and NRPN gathered from their four controllers into one message. Two things
   that appendix says shape the parser: the pair of controllers that make a 14-bit value in MIDI
   1.0 "should not be merged", so each arrives as a controller of its own; and bank select is
   held until a program change carries it. How a 32-bit unsigned controller becomes a q31
   control is that document's to say: onto [0, 1) a q31 word keeps 31 of its bits (finding 64).

   Each packet is stamped in the audio's frames and applied at its stamp and one block, exactly
   (S22, S43). That is no jitter and a block's latency, and it splits the call at the packet's
   frame, so each packet costs 4.3's split; the MIDI part's ratchet rows carry that price. The
   specification's own jitter-reduction timestamps (7.2.2) are a sender's clock in ticks of
   1/31250 s, negotiated on a UMP transport (section 4), and a byte stream has none; 4.1.1
   allows a translator from a byte stream to "generate JR Timestamps based on the time of
   reception", which is what the UART's stamp is, in the receiver's own frames. Its battery runs
   on the bare-metal legs, after `tests/bare_metal/interrupt.cpp`.
3. **Generators.** D55 amended so a generator may declare control ports, which makes T3's `vco`
   and `vco_driven` one type, decided with D55 in this decision (S24, S42). The amendment
   replaces these, each named so the decision can reword it:
   - D55's "for what writes a signal and reads nothing": it reads no audio, and may read a
     control.
   - D55's last sentence, "A voice that is triggered, or an oscillator whose pitch is a signal,
     has an input and is a stage": an oscillator whose pitch is a signal is a generator with a
     control port, and a voice is triggered by an event (4.1).
   - The contract page's last paragraph (`docs/contracts/generator.md`), which says the same.
   - CAT-GENERATOR-001, "a generator that declares an input port fails too": that stays, a
     control port not being an input port, and the requirement gains what the traits check of a
     generator's `controls`.
   - The glossary's row, "What writes a signal and reads nothing".

   A generator with controls has two forms, as a stage has (S35): `generate(state&, out,
   controls...)` and `generate_held(state&, out)`. It needs the held form because an `emit`
   after a stage with a tail runs during a flush (3.7). `emit` and `inject` publish their
   generator's controls and pass them (3.3, 3.10). An oscillator's FM is a frequency, which may
   be negative (S7). Its sync is the master's phase in half-cycles (S16): from the phase at a
   frame and at the frame before, the slave finds that the master wrapped and where between the
   two frames, and resets there. Brandt gives the band-limited step that is placed at that
   fraction of a frame; how the fraction is taken from the two phases is this part's to design
   and to measure.
4. **A delay's time** at signal rate, once section 13's delay whose length is set at run time is
   designed (S17). It has no step in section 10.
5. **A chain that holds the chain that makes its control** (S34). The last part of this work,
   by a design document of its own. With the call's form a filter swept by an LFO is two chains,
   two memories and a buffer the host owns, sizes and carries between two calls a block, and
   the unit crosses that buffer unproven (S25). A combinator that holds both runs the control
   chain into its own workspace and hands the stage each block, as one object, one memory and
   one call, with the joint in a type, which is where S18's last pipe becomes a joint (3.4). It
   is built on this design's port, on 3.3's list and on the stage's own `run`, so nothing here
   waits on it and nothing here is changed by it. What its document has to decide, none of it
   decided here:
   - *What feeds the control chain.* A generator needs nothing: an `emit` counts its input and
     never reads it. A control taken from the audio, an envelope follower moving a filter, forks
     the audio to the control chain and to the stage, which is `PLAN.md` section 13's stage with
     two audio inputs by another door. The document says whether it takes that case, and if so
     how it stands to that deferred design and to the key's side port, which is built before it.
   - *What it does in a flush.* S27 holds a control given at the call. A control chain inside
     could hold or run on, and the tail the chain reports depends on which.
   - *A control from the call and one from inside*, on one stage or on two stages of one chain.
   - *Its state and workspace*, a block of control for each stage it drives; where it may sit
     (`parallel`, `planar_section`, `steady`); whether a junction carries one (S38); events to
     the control chain; its row in the C ABI; and what the generic harness checks of it.
   - *The pages it revises.* The example and the guide's page of `svf`'s cutoff are written in
     the call's form, and are written again in this one where it is the shorter.


## 9. Questions for the maintainer

**Nothing is open.** The ten questions the outline asked (commit 7bb83ba) were answered on
2026-12-08: Q1 is S12, Q2 S13, Q3 S14 and S15, Q4 S16 and S17, Q5 S18, Q6 S19, Q7 S20, Q8 S21,
Q9 S22 and Q10 S23, and when D55 is decided is S24. The ten that writing the design out raised
(commit 5d4b1df, whose section 9 has each with what else could have been done) were answered on
2026-12-09: Q11 is S25, Q12 S26, Q13 S27, Q14 S28, Q15 S29, Q16 S30, Q17 S31, Q18 S32, Q19 S33
and Q20 S34. The seventeen the audit raised (its last section has each with the lead's
recommendation) were answered the same day: Q21 to Q37 are S35 to S51, in order. All were taken
as recommended but two: Q20, where the author recommended leaving S34's combinator out of this
work and the maintainer put it in, last; and Q36.

**Q36, where the recommendation was not taken.** The author recommended that
`octaves_to_frequency` give the largest value below 1 in `float` and `double`. The maintainer
leaned to exactly 1 and asked for the recommendation's reasons. They were two: S7 words a
frequency as [-1, 1) in every format, and a stage written against fixed point's range would
then meet no value in `float` that it cannot meet in q31. They did not hold up. The type rounds
2^o to 1 over 868 million inputs below 0 unless a clamp follows the polynomial (5.3), so the
largest value below 1 is an extra step whose only purpose is the wording; a stage must say what
it does at 1 and above in any case, because a caller's buffer can hold any number (6.4 does);
and Nyquist is a frequency. With that before him the maintainer chose exactly 1, which is S50.
What it reaches is small and all in 5.3: the last clause of S7's row, the table of ends, and a
sentence on each card of a stage that takes a frequency.

**What the revision decided that no answer covered.** Twelve things, each smaller than a
question, which the author decided in revising the document and listed here for the maintainer
to overrule. He went through them on 2026-12-09, each with what else could have been done, and
kept all twelve. They are S52 to S63 in section 1:

| | Where | What else could have been done |
|---|---|---|
| S52 | 3.6 | Teach `leaves_of` itself to read through `named`: one walk, and arrival numbers that might move. |
| S53 | 3.5 | A boundary check in every build, two comparisons a control a call. |
| S54 | 3.10 | A second message from each holder, after the rule's. |
| S55 | 4.1 | An assumption of use forbidding an event during a flush, which nothing could check. |
| S56 | 5.3 | Let a subnormal result through. |
| S57 | 6.4 | Hold at the old range's nearest end and step when the ramp lands; or the new range from the ramp's first frame. |
| S58 | 6.6 | The fractions strictly inside the range: 2.57 % short of the search, where this is 1.97 %. |
| S59 | 6.8 | Report at the fractions too, about ten times the work of a wide range's `make()`. |
| S60 | 6.8 | Raise the deviation by 1/32, a bound and no longer a largest. |
| S61 | 6.9 | Take the quotient on the first frame a control stops: a flag in the state and a division at each stop. |
| S62 | 6.1, 10 | In `svf_design.h`, whose card is at 57 of its 60 lines. |
| S63 | 6.6 | The fractions to 12ths with a margin of 1/8; or the count left open until step 3 measures it on a target. |

**Names that are the maintainer's to change without a question.** `unit::level` for S8's linear
gain (3.1); `check::control_length` (3.5); `run_held` and `generate_held` (S35 gives the held
form a name, not this one); `control_port_for` and `control_at` (3.1, 3.3); `latency_before`
(3.8); `svf_controlled_design` and `svf_control_range` (6.1); the manifest's kind `K` and
`CATENAE_C_CONTROL_LENGTH` (3.12).


## 10. Pull requests, as a candidate

1. **The contract.** `catenae/unit.h` and `control_port`; what a stage declares and the traits
   that read it; what a holder publishes, and the lookup through it; the joint's rows; the
   chain's entries, `control<T, Unit>`, the boundary check, the overlap's assumption and the
   rule of where a control may enter; each holder carrying or refusing (3.10); `latency_before`;
   the event convention; the generic harness's checks; a fixture stage with a control that
   counts what it derives and one with an event (`tests/fixtures/`); the compile-fail cases.
   The entries are tried on MSVC first.
   - *Requirements.* New: `requirements/unit.sdoc`, and `control.sdoc` for the contract page
     `docs/contracts/control.md`. Gaining: `port.sdoc` (CAT-PORT-003 amended), `stage.sdoc`,
     `chain.sdoc`, `check.sdoc`, `named.sdoc`, `steady.sdoc`, `oversample.sdoc`,
     `parallel.sdoc`, `planar_section.sdoc`, `agc.sdoc`, `feeding.sdoc` and `fed_by.sdoc`.
     AOU-007 gains its sentence.
   - *The glossary.* Rows for *control*, *event*, *unit*, *holder* and *plain port*; the rows
     for *port*, *joint* and *format* gain. The row for *control* tells its sense here from the
     two the repository has already: a compile-fail case's control, which 3.10 uses, and a
     control thread, as `filter_sweep`'s.
   - *The harness.* The umbrella, which gains `unit.h`. An image of its own for this battery,
     `catenae_tests_control`: the main image is at the M55's 2 MB of code at the audit level.
     Ratchet rows: a chain with a control against the same stage's `run` called bare, and a call
     split at each of several frames.
2. **The units' stages.** `q7_24` (`sample_format.sdoc`); `octaves_to_frequency`
   (`octaves_to_frequency.sdoc`), with its function in `detail/log_domain.h`
   (`log_domain.sdoc` and that header's card); and, by S33, `offset` (`offset.sdoc`), with
   `gain` and `convert` in `q7_24` (`gain.sdoc`, `convert.sdoc`). The generator
   `tools/reference/make_control_tables.py`, its header `catenae/detail/control_tables.h` with
   the `double` octave quotient, and CI's `--check`. A probe and a link gate for
   `octaves_to_frequency<float>`. Their ratchet rows, their battery in an image of its own, the
   umbrella.
3. **`svf`'s cutoff at signal rate**, which is CS's fourth. It opens with the ratchet's
   measurement of the fit against `tan` on the library's kernel, recorded from CI, so that the
   CS row's "measured by the ratchet before it is chosen" is met (S51); section 11 says what
   happens if it does not bear the fit out. Then the tangent's three tables from step 2's
   generator; `catenae/svf_controlled_design.h` (the design, the range, `make()` over a range,
   `from_table()`) and the stage; their battery in `catenae_tests_svf`; `svf.sdoc` and
   `svf_design.sdoc`, and a requirements document for the tables; the ratchet's rows at 1, 2 and
   8 channels in `float`, q31 and q15, a slow control and a fast one, and `callmax_design` rows
   for a ranged `make()`; the probe and its link gate. The C ABI's kind of row (3.12), with
   `c_abi.sdoc`, `PLAN.md` 7.5 and the bridge. An example of a filter swept by an LFO, its
   notebook and its guide page.
4. **The generators' amendment** and an oscillator with FM and sync, D55 decided with this
   design (S24); the glossary's row for *generator*.
5. **The key.** Its own design document and decision first (S42); the glossary's row for *key*.
6. **The UART's MIDI queue.** Its own design document and decision first (S42).
7. **A chain that holds the chain that makes its control** (S34, 8.5). Not optional, and not a
   pull request yet: its first step is its own design document, `docs/design/`, written when
   the six above have landed, over what their examples show the call's form costs a reader. It
   is audited and decided as this document is, and its pull requests are that document's. This
   work's row in `PLAN.md` stays open until they have landed.

A delay's time at signal rate (8.4) is not among the seven: it waits on a design this work does
not make, and S34's "everything section 10 lists" does not wait for it.

Each has its harness rows, example, C ABI section, notebook and guide page where a reader would
look for one, as every milestone has. `PLAN.md` section 10 gains this work's row when the
maintainer decides it, and section 13's entry for the control input then points at the decision.


## 11. What would stop the work

Any of these is reported to the maintainer, not worked around:

- A stage before a control that is frame-synchronous at ratio 1 and still does not hand the
  next stage the call's own frames in each step, so that 3.6's rule is not sufficient.
- The chain's entries with controls costing an existing chain anything: a byte of its state or
  workspace, or an instruction of a call that has no control, by the ratchet.
- MSVC unable to build the entries in C++17.
- The generator of 6.3 unable to write its tables as the same text on two hosts in the pinned
  environment.
- The ratchet's measurement at step 3's opening not bearing out the fit: `tan` in the stage's
  type costing no more than the fit on the M4F, the M33 or the M55. S31 chose the fit on the
  sketch's counts, and the maintainer chooses again on the ratchet's.
- A control held at a steady corner inside a range a fixed-point `make()` accepted, and a state
  or a joint saturating there: the Promise of 6.6 broken, which a dense search in the battery
  would show as a sum above the count's largest raised by 1/32.
- A moving control under which the kernel does not saturate and return: a state that wraps, or
  that does not come back once the control is held. That a moving control reaches the limit is
  the Limit of 6.6 and stops nothing.
- The library's stage, measured by CI, costing more a call than a ramp does today at 1, 2 or 8
  channels on the M4F, the M33 or the M55, in `float` or in q31. The skeleton's does not (7.4),
  with what its counts leave out.
