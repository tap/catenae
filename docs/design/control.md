<!-- Copyright 2026 Timothy Place -->

# Controls and events: their design

**Status: decided on 2026-12-09, as D61 of `PLAN.md` section 1 (numbered when it lands), after
two audits and the maintainer's answers to each. Nothing of it is built.** This is the design of
a *control*, a signal a stage reads beside its audio, and of *events*, the things a design
cannot say happened. `PLAN.md` section 13 left the control input open, and the trial found the
need for both (`trial/README.md`, T1 and T2). The first stage to use them is `svf`, whose cutoff
at signal rate waits on them (`docs/design/svf.md` 14.4).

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

Much having changed, he asked for a second audit before deciding. It is
`docs/audits/2026-12-09-control-design-second.md`, of this document at 2f10df8: 51 findings, 7
of them major, and eleven choices, which he made the same day and which are S64 to S74. Ten are
as recommended; S74 is his own. What was done for each finding is in
`docs/audits/2026-12-09-control-design-second-response.md`. By S69 a search was owed before the
decision, and it found what it looked for, so the margin came back to him. He chose it again
the same day, with the number S74 had left open and six smaller things the second revision had
decided that no answer covered: S75 to S82, seven as recommended, and S76 his own.

Sections 2 to 8 are the design in the detail the work is written from. The maintainer decided it
on 2026-12-09, with no question open (section 9), as one decision of `PLAN.md` section 1: D61,
numbered when it lands. Section 2 lists what that decision changes, and by S24 D55 is accepted
with it. The work's row in `PLAN.md` section 10 is CC. Where this document and `PLAN.md`
disagree, `PLAN.md` is right. Nothing here is built, and no contract header has changed: each
changes in the pull request of section 10 that names it.

Each number comes from a throwaway sketch, `docs/sketches/control/`, whose `README.md` gives
every command in full. In this document a name in parentheses is the command that prints the
number beside it:

| Written | The command |
|---|---|
| (`units`), or any other section of the model | `python3 docs/sketches/control/model.py units` |
| (`host_check`), (`limit`), (`report_range`) | `build-control/host_check`, and so on, built as the sketch's `README.md` says |
| (`promise_witness`) | `build-control/promise_witness`: the library's `make()` and the kernel over the range the model's `promise` found |
| (`exhaust`), with a section's name | `build-control/exhaust fit_float`: every word or every float of a range, four threads, about three minutes for all nine sections |
| (`table`), with the number of its section | `python3 docs/sketches/control/table.py`, over `counts_<key>.json`, which `count.py` wrote under QEMU |
| (*audit*, with a section's name) | `python3 docs/sketches/control/audit_checks.py lookup`: the first audit's checks, over the sketch as it was audited then |
| (*audit 2*, with a section's name) | `python3 docs/sketches/control/audit2_checks.py group`: the second audit's checks, over the model and the programs of `audit2/` |

A count is of instructions (of packets on Hexagon) in a call of 64 frames, the mean of 200, on
the M4 without an FPU, the M4F, the M33, the M55 and Hexagon. The counts are the sketch's, of a
skeleton and not of the library's stage, and none of its workloads goes through a chain: no
baseline is made from them, and section 7 says what each leaves out.


## 1. What was settled, on 2026-12-08 and 2026-12-09

A row is kept as it was settled. Where a later row changes it, it says which.

| | Settled |
|---|---|
| S1 | The motivating case is signals: an oscillator's FM and sync, a filter's frequency moved by a signal, a compressor's side chain. Events are in scope too: a design is a value, so it cannot say that something happened (T1). |
| S2 | A discrete event (a MIDI message, an envelope's trigger) is applied between calls, on the thread that runs the chain. A host that wants an event at frame k of a call splits the call at k. Every stage gives the same bits however its input is divided into calls (CAT-STAGE-012), so the split is exact, and a call carries no events. *S72: exact for a stage with only frame-synchronous stages of ratio 1 ahead of it, and a Limit behind any other.* |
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
| S22 | A MIDI packet from the UART is applied one block after its stamp (Q9): no jitter, and a block's latency, 64 frames being 1.33 ms at 48 kHz. *S43: at its stamp and a block exactly, which splits the call.* *S72 bears on a voice behind a stage that bursts or changes rate.* |
| S23 | A MIDI 1.0 message from the UART is translated into the MIDI 2.0 protocol on arrival, by M2-104-UM's rules (Q10), so every stage reads one protocol, its controllers and pitch bend 32-bit values that a q31 control takes without loss. |
| S24 | D55, the generators' contract, is still proposed. This design proposes its amendment, a generator that declares a control port, and the maintainer decides D55's shape and the amendment together when he decides this design. *He decided it on 2026-12-09, and D55 is accepted with D61.* |
| S25 | A control's unit is stated at the call (Q11): `control<cutoff, unit::frequency>(c)`, which amends S13's form. It does not compile if the stage has no port of that unit, and it tells two controls of one stage apart. It proves that the call and the stage agree, not what the caller's buffer holds; S34 is where that proof becomes whole. |
| S26 | A plain signal of one channel joins a control input of its sample type (Q12): it becomes a control where a stage takes it as one. A port that states a unit joins only its own unit, or a plain input. So S18's chain compiles as written. *S39: these two rows amend D6 and CAT-PORT-003. It is S18's chain up to `octaves_to_frequency` that compiles as written (3.4).* |
| S27 | During a flush a control is held at its last value, and before any frame where the stage's design rests (Q13). `flush` takes no control, and a tail means what it means today. |
| S28 | A controlled `svf` is `svf<S, Ch, Sections, svf_control::frequency>`, a value template parameter as `biquad_overflow` is, `svf_control::none` the default (Q14). Today's stage keeps its type, bits and cost, and one design type serves both. *S40: it has a design type of its own, which holds an `svf_design`.* |
| S29 | The spec names the control's range in its own unit, cycles per sample, as `lowest_frequency` and `highest_frequency` beside `frequency` (Q15), in every format. A control is a fraction of Nyquist, twice that, and the card and the guide's page say so once, where a reader meets both. *S40: an aggregate of its own names it, in the same unit, and `svf_spec` gains nothing.* |
| S30 | A controlled design reports its tails and its residue as the largest over its range, and its latency nominal at its own `frequency` with the deviation widened to cover the range (Q16). *S48 says over what.* *S59 and S65 say at which points, and S60 with S65 what the points miss.* |
| S31 | `g` follows a control by the fit. A control that does not move is then not the designed filter bit for bit, which the card states as a Limit that a test pins (Q17). D58's designer and its pins do not move. *S46 says how the Limit is stated.* |
| S32 | A control outside its range is clamped to it, and one that is not a number is taken as the range's lowest (Q18). *S49: during a ramp the range is the two designs' intersection.* *S66: what is not a number is told by the control's bits. S68: the intersection is of every range since a ramp last landed.* |
| S33 | The library gives a chain that makes a control what S18's needs (Q19): `offset<S, Ch>`, a stage that adds its design's value, saturating in fixed point, and `gain` and `convert` in `q7_24`, in a pull request of their own. |
| S34 | A chain may hold the chain that makes its control (Q20): a combinator that runs a control chain a block at a time and hands its output to the stage it drives, so that the joint between them is in a type and no buffer passes through the caller's hands. It is part of this work and its last part, after everything section 10 lists before it. It is designed in a document of its own, audited and decided as this one is, and this work is not done until it has landed (8.5, and section 10's last step). |
| S35 | A controlled stage's two forms have two names (Q21): `run`, which takes each control after the output, and `run_held`, which takes none and holds every control. It has no `run` of four arguments, so a holder that knows nothing of controls does not compile around it. `controls` stays optional, a stage without the member taking none: an exception to D10's rule that nothing is inferred from a missing member, stated as one. With the held form renamed, a missing list cannot hide a control. |
| S36 | A holder publishes the controls inside it, each with the stage it belongs to, composed from its members' as arrival numbers are (Q22). `control<T, Unit>(c)` is found through that list. `stage<T>()` and CAT-CHAIN-016 do not change: an event, like a design's setter, is spelled through each holder, as it is today. "At most one control of each unit" is a rule for a stage that runs, not for a holder. *S73: a stage with a control has one type or name in the whole chain.* |
| S37 | The rule of where a control may enter (3.6) stands as worded, and is said to be sufficient and not exact (Q23). Its walk over a chain's leaves reads through `named`, so a spelling does not change the answer. `up2 \| down2 \| stage` is refused. `steady` and `oversample` are each one leaf, by their own contract. |
| S38 | `agc`'s weighting, `feeding` and `fed_by` each refuse a stage or a chain with a control, with a message of its own (Q24). A junction that carries a control waits for S34's document. |
| S39 | The port is `control_port<Format, Unit>`, its first argument the format it carries, with an alias from a stage's sample type (Q25). A joint of two control ports is `is_same`, as every joint is. S26's two rows with a plain port are an amendment of D6 and of CAT-PORT-003, and the decision says so. |
| S40 | A controlled `svf` has a design type of its own, which holds an `svf_design` and what the control needs (the range, the corner it rests at, a shelf's factor), as `ramped_biquad_design` holds a `biquad_design` (Q26). It is made from an `svf_spec` and a range, an aggregate of its own. `svf_design`, its pin, the C ABI's sizes, `from_table()` and `svf_spec` do not move. |
| S41 | In the C ABI a chain with controls is a row of its own kind, which carries each control's value type (Q27). Each control's pointer comes with its count, and a null pointer or a wrong count is a status. The kind lands with the first section that uses it, in step 3, and the decision names `PLAN.md` 7.5, CAT-CAPI-003 and the notebooks' bridge. |
| S42 | S4 stands (Q28). The key and the MIDI queue each get a design document and a decision of their own, which reword the charter's two lines with D43, and D19 with D44; this decision amends neither, and says so. The generators' amendment stays in this decision (S24), with the sentences it replaces listed, and `generate` gets the held form. |
| S43 | S22 stands as settled, no jitter (Q29): a packet is applied at its stamp and a block, which splits the call, and the MIDI part carries the split's price. |
| S44 | A fixed-point `make()` counts a range at its two ends, at two points to the octave and at the rate's fractions to 24ths with a 64th of an octave either side (Q30). A range of one point is counted as today; a wider one's count is raised by 1/32. Acceptance promises that nothing saturates at any steady corner of the range. Under a moving control the card states a Limit: a state can pass the steady worst case, by 7.5 % in what was found and by no known bound, where the kernel saturates and returns, the witness its test. *S58 says which side points are counted and S63 fixes the count. S64 places the fractions by the row's `g`. S69 has the margin and its search, which found a range the 1/32 does not cover, and by S75 the margin is 1/16. The moving control's figure is 10.2 % (6.6).* |
| S45 | `make()` refuses a range either of whose ends, times a shelf's factor, leaves the makers' bounds of `g`, and the card says a shelf's widest range is narrower by √A (Q31). The factor is a ramped word. *S64: the count's fractions are of the row's `g`, so of the corner times or over the factor.* |
| S46 | S31 stands (Q32). The fit's quotient is rounded, and a frame keeps the frame before's `a1` where the divisor did not move, so that the same `g` is the same filter. The Limit is stated as the corner's error, with the output's consequence at stated designs, the worst Q the test runs among them; the harness's check takes its bound from the design. *S61 says what holds after a control has moved.* |
| S47 | The tangent's three tables come from one Python generator over mpmath, in the notebooks' pinned environment, with `--check` in CI, as the near-linear third-bands' rows do (Q33). `double`'s degree is 10 unless the exhaustive measure separates it from 11. The octave stage in `double` gets a polynomial of `double`'s worth from the same generator, since `double` is the golden model. *S70: the Python generator writes committed rows, and the C++ generator the header.* |
| S48 | A controlled design's latency has its deviation widened over every point the design reports at, and over a quarter of the rate where the range holds it (Q34). *S59 and S65: the point is where the row's `g` is 1. S60 and S65: what lies between the points is a Limit.* |
| S49 | While a ramp to a new design runs, the stage clamps the control to the intersection of the old range and the new (Q35). *S57 says what is done where they do not meet, and S68 when a design is set while a ramp runs.* |
| S50 | `octaves_to_frequency` in `float` and `double` gives exactly 1 at and above 0 octaves (Q36), so there a frequency is on [-1, 1], and on [-1, 1) in fixed point alone. An o that is not a number gives one that is not. The table of ends has rows for `float` and `double`, and each stage that takes a frequency says on its card what it does at 1. The author had recommended the largest value below 1; asked why, he found his reasons thin, and the maintainer chose this (section 9). |
| S51 | "Once a frame" is a requirement pinned by a test, a fixture that counts what it derives (Q37). The ratchet's rows are its record, not its proof. Step 3 opens with the ratchet's measurement of the fit against `tan`, so the CS row in `PLAN.md` stands as it reads. *S71 says what that measurement is, and S70 who writes the tables the row names.* |
| S52 | The rule of where a control may enter reads through `named` (S37) by a walk of its own. `leaves_of`, which the arrival numbers are composed over, is left as it is, so no chain's published numbers move (3.6). |
| S53 | A control does not overlap `out`: an assumption of use beside AOU-007, checked at the audit level with `check::buffers_overlap`, and not a boundary check (3.5). |
| S54 | `oversample`, and `steady` at or after its block stage, refuse a stage with a control by 3.6's rule and with its message; neither has a message of its own (3.10). |
| S55 | An event applied between two calls of a `flush` is not covered by the events' promise (4.1, 4.2). |
| S56 | `octaves_to_frequency` in `float` and `double` gives 0 where 2^o would be below the type's smallest normal number, so no result is subnormal and none depends on the host's flush-to-zero (5.3). |
| S57 | Where a ramp's old range and its new one do not meet, S49's intersection being empty, the control is held at the end of the new range nearest the old until the ramp lands (6.4). *S67 keeps it, and says what the card states.* |
| S58 | S44's count takes a fraction's side point that is inside the range whether or not the fraction is (6.6). *By S64 the fractions are of the row's `g`.* |
| S59 | The points a controlled design reports at are its range's two ends, two to the octave and a quarter of the rate where the range holds it, in every format. The rate's fractions are for the fixed-point sums alone (6.8). *S65: the point is where the row's `g` is 1, a quarter of the rate for every response but a shelf.* |
| S60 | S48's deviation, which the denser search finds short by up to 0.13 %, is reported as the largest over its points and the shortfall is a Limit on the card. It is not raised by 1/32 (6.8). *S65: the figure is 7.00 %, and a cascade's residue and a shelf's residue and tails are Limits beside it.* |
| S61 | After a control has moved and come back, `a1` is within one last bit of the designer's quotient and is not made exact: S46's "the same `g` is the same filter" is exact for a control at rest since the reset (6.9). |
| S62 | The controlled design is in a header of its own, `catenae/svf_controlled_design.h`, with a card of its own (6.1). *S74: the stage stays in `svf.h`, whose card's budget is raised.* |
| S63 | The count is fixed as S44 words it, to 24ths, its cost in the model having been read first: up to 118 times a high range's longest point, and fewer frames than the one point at 1e-4 of the rate that `make()` counts today (6.6). What it costs on a target is measured in step 3. *The count is S44's with S58's side points, and since S64 with the fractions placed by the row's `g`.* |
| S64 | The fractions of S44's count are of the row's `g` (Q38): a design is counted where its row's `g` is the tangent of a fraction of the rate to 24ths, with a 64th of an octave either side. For every response but a shelf that is the control's corner; for a shelf it is that corner over or times √A. A ramp of a shelf's gain moves those corners and stays under the Limit of a ramp's words (6.5 to 6.7). |
| S65 | The extra point a controlled design reports at is where its row's `g` is 1, a quarter of the rate for every response but a shelf (Q39). The deviation, the residue and the tails stay the largest over the points, and each shortfall is a Limit with the figure of a search that rests at either end and holds cascades and shelves: 7.00 % of the deviation, 1.040 times a cascade's residue, 1.005 times a shelf's, one frame of a shelf's tail. More points to the octave were not taken (6.8). |
| S66 | The clamp tells a control that is not a number by its bits, as `sanitize` and `agc` do, and `octaves_to_frequency` the same, so S32 holds under a consumer's flags (Q40). What the test costs a frame is counted in step 3 (5.3, 6.4). |
| S67 | S57 stands (Q41). The card says that `g` steps where such a ramp starts and that a state can reach its limit before it lands; a ramp of 1,048,576 frames is its test (6.4). |
| S68 | While a ramp runs the clamp is the intersection of every range set since a ramp last landed, so a design set during a ramp narrows it and does not replace it: two words of state (Q42, 6.4). |
| S69 | The 1/32 stands, and section 11's stop is worded by the Promise (Q43). Before the design is decided the model's search takes morphs at more positions and resonances between 0 and 1 and looks for an accepted range with a steady corner past a limit; if it finds one, the margin is the maintainer's to choose again. *It found one, in q15 (6.6), and by S75 the margin is 1/16.* |
| S70 | The tangent's and the octave quotient's tables are made as the third-bands' rows are (Q44): the Python generator writes committed rows under `tools/tablegen/`, the C++ generator carries them into the library's header, and a `tablegen.*` CTest check holds the header on every leg. The CS row then stands as it reads (6.3, section 10). |
| S71 | Step 3 makes the tables first (Q45). Its opening measurement is of the sketch's two workloads, which may reach the kernel, counted by `bench.yml` on its six keys in a run on demand that gates nothing, and the run is named where the choice is recorded (section 10). |
| S72 | S2's exactness is stated for a stage with only frame-synchronous stages of ratio 1 ahead of it, which is 3.6's condition (Q46). Behind a stage that bursts or changes rate it is a Limit: the event is early by up to the shortfall ahead. The MIDI part's document says what that does to a voice so placed (4.2). |
| S73 | A stage with a control has one type or name in the whole chain (Q47). Two entries of one type are refused where the chain's type is formed, with a message of its own; a holder's name does not qualify an entry. A voice used twice is a template over a name (3.3). |
| S74 | The controlled stage stays in `svf.h` and its statements go on that header's card, whose budget of 60 lines is raised (Q48). The maintainer's own choice: the author had recommended a header and a card of its own for the controlled stage. *S76: to 72 lines, for every header.* |
| S75 | The margin is 1/16, for every range wider than a point. The search S69 asked for found a q15 range that 1/32 accepts with a steady corner past its limit, and no design it tried is missed by more than 5.43 % (6.6). As recommended. It rewords S44 and S69. |
| S76 | The budget of a header's comment is 72 lines where it was 60, for every header (6.10). The maintainer's own choice: the author had recommended raising it for `svf.h` alone, to the length its card has when step 3 has written it. It settles what S74 left open. |
| S77 | The call's refusals are asked in a stated order, eight rows, and the first that fails is printed; a chain that takes no control and a container given bare have rows and messages of their own (3.5). Kept as the revision had it. |
| S78 | "A ramp's words are no design's, and a state can reach its limit during one" is a Limit of the controlled stage alone; the card and requirements of today's `svf` are not changed for it (6.7, 6.10). Kept. |
| S79 | The Limit of a control that does not move is tested against the input's peak, by the design's own slope at its corner, with a stated margin, for every response (6.9). Kept. |
| S80 | Section 11's last stop, a control costing more than one long ramp by more than two images of one filter differ by, stops the work on the M4F, the M33 and the M55. The M4 without an FPU, Hexagon and q15 are recorded and stop nothing. Kept. |
| S81 | S33's pull request for `offset`, and for `gain` and `convert` in `q7_24`, is step 2, which `octaves_to_frequency` and its tables share (section 10). Kept. |
| S82 | The new files' names are kept: `tools/tablegen/control_rows.h` and `control_tables.cpp`, `catenae/detail/control_tables.h`, the check `tablegen.ControlTablesAreTheGeneratorsOutput`, and the requirements documents `control_tables.sdoc` and `svf_controlled_design.sdoc` (section 10). |

T2 names four costs of a control carried as one more channel. This design answers all four,
less half of the first. A control has its own format (S5, S7, S8), but T2's first cost is "a
control beside fixed-point audio, or at another rate", and a control at another rate than its
stage's input stays out of scope. A control is a port of its own, so the audio stays in place,
which is its second. Its third, interleaving a host's control with the audio, goes with the
extra channel. Its fourth is that "the channel carries Hz or milliseconds, so the design must
hold the rate": a control carries a fraction of Nyquist, so a design holds no rate. A mono
control on a stage of many channels computes its coefficients once a frame (S14), which is T12.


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
  third section. He names no technique of running smaller blocks, and this document claims
  none from him; the second audit's reading found a block size of 1 in the chapter once, as
  what another conversion is equivalent to, and not as a technique (its note 51).
- E. Brandt, "Hard sync without aliasing", ICMC 2001 (the author's PDF, four pages). Section 1
  defines hard sync: each time one oscillator completes a cycle, it resets the phase of a
  second. Here the first is the sync source and the second the synced oscillator. Section 4.2
  places an impulse where the synced oscillator's phase resets, at a fraction of a frame given
  as an offset into an oversampled table; section 6.1 integrates it to a band-limited step,
  and 6.3 is the minimum-phase one. It is cited for those. It does not say how the fraction is
  found from the sync source's phase; that is section 8's to design, and S16's reason for
  carrying the phase.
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
first audit found that the document it read named one of these (finding 8), and the second that
the list still left out D27, `fwd.h`, two contract pages and a sentence of section 13 (its
finding 2). They are here.

**Contract headers.** `sample_format.h` (`q7_24`, 5.2). `fwd.h`, which declares the ports and
`signal_kind` and so declares the fourth kind's port (`fwd.sdoc` with it). `port.h`
(`signal_kind::control`, `control_port`, `is_port` and the joint's two new rows, 3.1 and 3.4).
`stage_traits.h` (the `controls` list, the two forms of `run`, what the traits refuse, 3.2).
`chain.h` (the entries with controls, the list a holder publishes, the lookup through it, the
rule of where a control may enter, `latency_before`, 3.3 and 3.5 to 3.8). `check.h`
(`check::control_length`, 3.5). `generator_traits.h` (a generator's control ports and its two
forms, 8.3). `stage.h`, which brings the new `catenae/unit.h`.

**Decisions.**

| | What changes |
|---|---|
| D6 | "Two stages join when one's output port and the next one's input port are the same type." Two joints are added that are not one type: a plain port of one channel into a control port, and a control port into a plain port of one channel (S26, S39, 3.4). CAT-PORT-003 says what D6 says and is amended with it. |
| D10, with D35 | "Nothing is inferred from a member that is missing." A stage with no `controls` member takes none: an exception, stated as one (S35). D35's numbers are not touched; a holder composes its published controls as it composes them. |
| D17 | "A port has a signal kind, each its own template." A fourth kind, a control, with its own template. |
| D27 | "With fixed-size blocks it is compile-time too." A fixed block's sizes still are. A control's length is in no type, so an entry that takes a fixed block and a control makes one boundary check at run time, `check::control_length` (3.5), and CAT-CHAIN-015 gains the same sentence. The audit level gains S53's check that a control does not overlap the output. |
| D29 | "A fixed-point port names its Q format in its type." It does: `control_port<Format, Unit>` (S39). The accepted formats gain `q7_24`. |
| D50 | "The entry is `process(state&, workspace&, in, out)`." A chain that holds a control has entries that take each control after `out`, and no entry without them (3.5). |
| D55 | Proposed, and accepted with this (S24). The sentences the amendment replaces are in 8.3. |
| D58 | Its row lists `svf`'s template arguments and its design; it gains the fourth argument and the controlled design's type (S28, S40). `svf_spec` and `svf_design` are not touched. |

**`PLAN.md`'s sections.** 2, the charter: nothing, by this decision (S42); the key and the MIDI
queue reword it in theirs. 3.1, ports: the fourth kind and the two joints. 3.2, what a stage
declares. 3.4, where checks happen: its first row, "The ports are the same type", which the two
new joints change; its sentence "Only the dynamic-extent overload checks at run time", which a
fixed block with a control no longer bears out; one boundary code; and S53's audit check at the
entry. 4, the chain: its entries with controls. 5, signal kind. 6.4, generators. 7.5, the C
ABI's kinds of row (S41). 10, a row for this work. 11.2, rule 4: the budget of a header's
comment, 72 lines where it was 60 (S74, S76). 13: the entry for the control input then points at
the decision. Section 13 has no entry for events (`grep -n -i event PLAN.md` finds none), so
there is nothing to repoint; the decision's row is where events are first named.

**The contract pages.** `docs/contracts/stage.md` gives `run(state&, workspace&, in, out)` as
the stage's work, and gains the two forms of a controlled stage and the events' promise.
`docs/contracts/chain.md` gives the fixed block's check as the compiler's, and gains the entries
with controls and their one check at run time. `docs/contracts/control.md` is new (section 10).

**The plan's words this design departs from, and says so.**

- Section 13 allows a control "only where every stage before it is frame-synchronous". 3.6
  narrows that to frame-synchronous *and of ratio 1*: `up2` is frame-synchronous at 2:1, and a
  stage after it sees twice the call's frames.
- Section 13 defines the control input "for a control at signal rate or a key", and names "a
  compressor's key" among its uses. By S4 a key is audio and not a control: this decision's
  control input is for a control at signal rate alone, and the key's own decision rewords the
  rest (8.1).
- The CS row says of the cutoff that what its control carries "is measured by the ratchet before
  it is chosen". S31 chose the fit from this sketch, whose counts make no baseline. S51 keeps the
  row as it reads, and S71 says how: step 3 opens with a count of the fit against `tan` by
  `bench.yml` on its six keys, in a run on demand, and the fit stands or falls by it
  (section 11). The workloads counted are the sketch's and not `bench/`'s, which is held to the
  public surface and cannot reach the kernel; they gate nothing and make no baseline.
- The same row has the cutoff follow "through a fit `tools/tablegen` writes". It does: by S70
  the C++ generator writes the library's header, from rows a Python generator commits.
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

The protection fires where the holder's `run` is instantiated, which is at a call, and not where
its type is formed: an untaught holder around a controlled stage forms its type, and the chain
around it publishes no control. So 3.10's compile-fail case for a reader's wrapper makes a call.
A wrapper that forwards `controls` and has only a `run` of four arguments is refused by the
first bullet below, as is a stage with both forms and no list, each by the compiler's words for
the call and without the list being named. One thing gets through: a stage with a `run` that
takes a control, a `run` of four arguments and no list compiles as a plain stage, and its
control is never asked for. That is what the missing list's exception costs.

`controls` is optional: `stage_traits<T>` reads a stage without the member as taking none. That
is an inference from a missing member, which D10 forbids, and it is made here as a stated
exception (S35): requiring `using controls = control_list<>;` of every stage would touch every
stage in the library and every reader's, and with the held form renamed a missing list hides
nothing.

The traits refuse, each with its message, a stage that declares a list and:

- has no `run` taking its controls, or no `run_held`, or has a `run` of four arguments;
- is a stage that runs, and is not frame-synchronous (`input_group` 1), so that a call's
  controls are used up with its input. It is asked of a stage that runs and not of a holder. A
  holder publishes what it holds: a chain that ends in a block stage or a decimator has that
  stage's input group, with its controlled stage ahead of it, which is what 3.6 allows and what
  `steady` carries (3.10). As the document was audited a second time the clause was asked of
  both, and the refusal's compile-fail case and `steady`'s battery could not both have passed
  (*audit 2* `group`). A block stage that itself declares a control is refused here, and not by
  3.6's rule;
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
its ports. An *entry* in 3.3 and in 3.10's table is a row of this list; in 3.5 it is one of the
chain's calls, `process` or `flush`, as it is in `PLAN.md`:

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
is that stage, and its entry carries the `named` type, so the name finds it. `emit` and `inject`
declare their generator's ports as their own (8.3), so the entry's stage is the `emit` or the
`inject`, and a name on it is what a call gives.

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
(CAT-CHAIN-016; *audit* `lookup`).

**One type or name in the whole chain (S73).** The list is flat and carries no path, so a stage
with a control has one type or name in its whole chain. Two entries of one stage and one unit,
anywhere in the list, are refused where the chain's type is formed, when the holder composes
its list: `catenae: a stage with a control has one type or name in its chain`. Two such stages
are told apart by a name each, as two direct members are today. A holder's name does not
qualify an entry. Today `name<left>(voice) | name<right>(voice)` works, each inner stage reached
through its holder; with a control inside `voice` it does not compile, and a voice used twice is
a template over a name, `voice<left>` and `voice<right>`, whose controlled stages carry it. The
same holds for one name at two depths. As the document was audited a second time such a chain's
type formed, and the refusal arrived at the first call, which could not be written (finding 9).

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

So `emit(tone) | gain | offset | octaves_to_frequency` compiles, a plain signal becoming octaves
where a stage takes it as octaves (`tone` is a generator, and enters a chain through `emit`);
`octaves_to_frequency | octaves_to_frequency` does not; and
a stage that does not know units, a `gain` after `octaves_to_frequency`, gives a plain signal
again. The proof this buys is of the joints where both sides state a unit. It does not cross a
caller's buffer (S25), and a plain signal states none (S26).

**S18's chain as it compiles.** S18 writes `lfo | gain | offset | octaves_to_frequency |
filter`. Its `lfo` is `emit` of a generator, and the library has generators in `float` and
`double` alone, so a fixed-point chain of this shape has no source of the library's yet (5.2).
And in this design the last pipe is not how the control reaches the filter. The chain that makes
the control ends at `octaves_to_frequency`, and its output is a buffer the caller gives the
filter's chain as `control<cutoff, unit::frequency>(buffer)`. Written as S18 has it, the last
pipe joins a control port to the filter's *audio* input by the table's third row: with a mono
`float` filter it compiles and filters the frequency signal as audio, and with a stereo one it
does not compile. The third row is S26's and stays; the card of `octaves_to_frequency` and the
guide's page say what the pipe does. S18's chain becomes one chain, its last joint proven, in
S34's part.

### 3.5 The chain's call

The chain's entries take each control after the output, in any order (S13, S25):

```cpp
using cutoff = named<struct cutoff_name, svf<float, 2, 2, svf_control::frequency>>;
auto strip   = gain<float, 2>{0.5f, 0} | cutoff{design} | gain<float, 2>{2.0f, 0};

std::array<float, 64> sweep; // one frequency for each frame of the call
count = strip.process(memory, in, out, control<cutoff, unit::frequency>(sweep));
// in and out are spans here. Given as fixed blocks of 64 frames the call returns nothing (CAT-CHAIN-015).
```

`control<T, Unit>(c)` is a view of `c`, which is any container a span views, with the stage it
drives and its unit in its type. It is found by 3.3's lookup. Each of these is refused when the
call is compiled. The call's function asks them in the table's order and prints the first that
fails, so that a wrong unit prints the fourth row's message and not the third's too:

| | The call | Its message |
|---|---|---|
| 1 | gives a control to a chain that takes none | `catenae: this chain takes no control` |
| 2 | gives, after `out`, something that is not `control<Stage, Unit>(values)`, such as a container given bare | `catenae: a control is given as control<Stage, Unit>(values)` |
| 3 | gives a control whose stage is not exactly one controlled stage of the chain: a stage it has not, or has with no control | `catenae: a control names no one controlled stage of this chain` |
| 4 | gives a control whose stage is one, with a unit that stage has no port of | `catenae: a control's unit is not one its stage takes` |
| 5 | gives one control twice | `catenae: a control is given twice` |
| 6 | gives no control for one of the chain's controls | `catenae: a stage of this chain takes a control the call does not give` |
| 7 | gives a container no span views, or one of another value type | `catenae: a control's values are a contiguous container of its port's sample type` |
| 8 | at a fixed block, gives a control whose length is in its type and is not the block's | `catenae: a control's length is the block's frames` |

A wrong call of one of these kinds prints its row's message and not a cascade: each is an
assertion of a trait the function forms first, and its body is behind an `if constexpr` on it.
The second audit's prototype reached each of the six rows the table then had with exactly its
message; the order, the first two rows and the seventh's first half are new here, and step 1's
compile-fail cases pin all eight. One wrong call is outside the table and prints the compiler's
own words: a control given ahead of `out`, which no function of the chain takes (253 lines from
GCC 13 over the prototype).

A chain with no control keeps today's entries and nothing else; a chain with one has no entry
without controls, so forgetting one does not compile. Every entry that exists takes the
controls: over spans, over `memory`, over the caller's containers (CAT-CHAIN-019), and the fixed
block (CAT-CHAIN-015).

**What a chain without a control pays.** Nothing, on one condition: such a chain keeps today's
bodies of `run`, `enter` and `step` as they are, apart from the ones that take controls. Built
so, the second audit's prototype of these entries (C++17, GCC 13 and Clang 18) gives the
library's own object code for a chain without a control in six of seven builds, and in the
seventh, the M4F at `-Os`, the same 867 instructions and 2,364 bytes with one body reordered
(*audit 2* `nocost`). With every chain sent through the bodies that take controls, with none
given, all seven change: GCC 13 at `-O3` from 2,323 instructions and 9,123 bytes of `.text` to
3,034 and 11,864. So step 1 keeps the two apart, and the link-stage gate's ceilings for the
probes that hold no control are its record. MSVC was not tried, and step 1 tries it first.

**The boundary check.** A control whose length is in no type is checked where the caller's
buffers enter, in every build: it holds exactly one value for each frame of the input, or
`check_failed(check::control_length)`, a new boundary code, 10. Exactly, and not at least: a
longer control is as likely a mistake as a shorter one. It is checked after
`input_not_whole_frames`, whose count it needs, and before `output_too_small`. A fixed-block
entry makes no run-time check today; with a control whose length is in no type it makes this
one. That amends D27, which reads "with fixed-size blocks it is compile-time too", and with it
`PLAN.md` 3.4's "Only the dynamic-extent overload checks at run time", CAT-CHAIN-015 and the
chain's contract page, which say the same (2.3).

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

`steady` and `oversample` are each one leaf, and each is frame-synchronous at a ratio of 1 from
outside by its own contract, so it hands the next stage the call's frames. `parallel` and
`planar_section` are each one leaf too, and are not so by contract: each publishes what it
holds, `planar_section<2, block_stage<1, 16>>` an input group of 16 and `parallel<up2, up2>` a
ratio of 2. So the walk reads each leaf's own published `input_group` and ratio and asks nothing
of its kind: a `parallel` of frame-synchronous stages of ratio 1 is allowed before a control,
and one of two `up2` is refused. A `delay` is frame-synchronous at 1:1 and is allowed before a
control; its latency is 3.8's matter. Nothing is asked of the stages after.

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

`latency_before<T>()` finds a stage with a control by 3.3's lookup, through every holder that
carries, and any other stage among the chain's direct members, as `stage<T>()` does. For a
stage inside a holder it is the latency of the stages ahead of the holder and of the stages
ahead of `T` inside it: a holder that carries gives the second sum for each of its entries, as
it gives its list. The sum is in frames of the rate its stage runs at. For a stage with a
control that is the call's, by 3.6's rule.

An event (section 4) is aligned the same way where every stage ahead of its stage is
frame-synchronous and of ratio 1, which is 3.6's condition: it acts from the next frame its
stage runs, and that frame is audio the chain took in `latency_before` frames earlier. Behind a
stage that bursts or changes rate that is not so, and 4.2 states it as a Limit (S72).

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
| `feedback_loop`, the cancellers' | refused: it runs its forward chain on whole blocks of its canceller's output, behind the call | `catenae: feedback_loop<> carries no control` |
| a wrapper of the reader's own | does not compile until it is written for controls: there is no `run` of four arguments to call (S35) | a compile-fail case that makes a call, since the wrapper's type forms (3.2) |

`chain_body::run` is public, and takes the controls as the entries pass them; the harness's own
driver is taught with the harness (3.11).

The row for `feedback_loop<Canceller, Forward, MaxDelay, Aux>` is the cancellers' design's
(`docs/design/cancellers.md` 7.3), added here because that design landed second (8.5). From
outside the loop is one leaf for 3.6's rule, frame-synchronous at a ratio of 1, as `steady` is.
Its message and compile-fail case were written by whichever was built second, which was the
cancellers' fourth pull request: the loop's `static_assert` and
`tests/compile_fail/control_in_feedback_loop.cpp` (CAT-FEEDBACK-LOOP-001).

### 3.11 The generic harness

`tests/support/catenae_test/harness.h` gains what it checks of any stage with a control, run
for each such stage as the stage contract's checks are. Its driver calls `run` with controls: a
controlled stage has no `run` of four arguments, so every check the harness makes of any stage
today runs such a stage with controls its test gives, each a function from a frame's index to
that control's value. The harness asks the test for two of them. One does not move. The other
moves every frame, no two neighbouring frames alike, and stays inside the stage's range. Only
the third check below calls `run_held`. Three of the checks need to know what the stage's
control means, and take that from the stage's test:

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

Each of the five is run on a fixture broken in the one way it exists to find, as the stage
contract's page asks of every check of the harness, and so is 4.2's. The fixtures are step 1's
(section 10).

### 3.12 The C ABI

The manifest (`PLAN.md` 7.5, `capi/catenae_manifest.h`) gains a seventh kind of row, a chain
with controls (S41):

```
K(name, in type, in values a frame, out type, out values a frame, <the X row's six capacities>,
  shares workspace with, (control declarations), (control names))

K(swept, float, 2, float, 2, 256, 16, 128, 16, 576, 16, swept,
  (const float* cutoff, size_t cutoff_values), (cutoff, cutoff_values))
```

The row carries its own controls, as an `M` row carries its parameters, because each row of the
manifest expands alone: a separate row could not add a parameter to another row's `process`
(finding 6). The entry's `process` takes what an `X` row's takes and then the declarations, each
control a pointer with its count. A null pointer is `CATENAE_C_NULL`, and a count that is not
the call's frames is a new status, `CATENAE_C_CONTROL_LENGTH`, 10. The C++ boundary check is
never reached from C: a wrong call is a status, never the handler (CAT-CAPI-005).

The row's name is its own: `sweep` is taken, by `notebooks/filter_sweep.ipynb`'s section. The
second audit expanded the kind as shown in C11 and in C++17, and it moved no export.

What it changes, which the decision names:

- every section's first line, since `CATENAE_C_<NOTEBOOK>(X, J, M, D, P, R)` gains a seventh
  argument, though no existing row and no existing export moves;
- every expander of the manifest, each of which gains the kind: `capi/catenae_c.h`,
  `catenae_c.cpp`, `catenae_c_definitions.h` and `tests/capi/test_capi.cpp`; and
  `capi/exports.txt`, which gains the row's exports;
- `PLAN.md` 7.5, which counts six kinds, and CAT-CAPI-003, which counts the exports of each;
- CAT-CAPI-001, whose "5 to 9 are the C ABI's own" becomes 5 to 10;
- `catenae_c_manifest()`, which gains a kind of line;
- the notebooks' bridge (`notebooks/catenae_py.py`), which reads those lines. Today it has no
  pointer type and no `size_t`, and it skips a kind of line it does not know without an error.
  It learns the kind, and from then a line it cannot read is an error.

The row gives each control's value type and the names of its pointer and its count. It gives
neither the stage a control drives nor its unit: those are in the section's definitions file,
where the row's chain and its call are written. Whether the manifest's line carries the unit for
the bridge is step 3's to settle, with the notebook that would read it.

It lands in step 3, with the first section that has such a row and a notebook to test it by.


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
| inside a chain inside it | `strip.stage<Inner>().stage<T>()` | `Inner::stage_state<T>(strip.stage_state<Inner>(memory.state))`, where `Inner` is the inner chain's type, `decltype` of it, and not a name's tag |
| inside `steady` | `.inner()`, then as above | the `steady` state's `inner` |
| inside `parallel` | `.arm<0>()` or `.arm<1>()`, then as above | the `parallel` state's `a` or `b` |
| inside `planar_section` | `.mono()`, then as above | `channels[i]`, one state a channel: the event is applied to each, a loop of the caller's |
| inside `feedback_loop`, the cancellers' | `.canceller()` or `.forward()`, then as above | the loop's `canceller_state(state)` or `forward_state(state)` |

The second audit compiled and ran each of those five rows. The table has no row for
`oversample`, for `emit` and `inject`, or for `agc`'s weighting. Each gives what it holds by a
member (`inner()`, `generator()`, `weighting()`), and `emit`'s and `inject`'s state is their
generator's own; their rows, with the member of each one's state that holds the inner state,
were not compiled for this document. They are written and run in step 1 with the five, and a
voice triggered by an event (8.3) is the first to need `emit`'s. The row for `feedback_loop` is the
cancellers' design's (`docs/design/cancellers.md` 7.6), added as that design landed second, and was
written and run with the loop, in the cancellers' fourth pull request (`tests/test_feedback_loop.cpp`).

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
set of arguments the test tries. A reviewer's program over the library held it with the frames
either side divided into calls of 96, 1, 7 and 64.

**Where the event falls, and a Limit (S72).** The Promise says the split is exact. It does not
say the event acts at frame k of the chain's input. It does where every stage ahead of the
event's stage is frame-synchronous and of ratio 1, which is 3.6's condition: the stage has then
run exactly the frames before k. Behind any other stage it is a Limit of the chain's, stated
with the Promise and pinned by a test: the event is early by up to the shortfall ahead of its
stage. A block stage holds frames back, so the next frame the event's stage runs is the start
of a burst still held: over `block_stage<2, 16> | env`, an event split at frame 20 first acts on
input frame 16, and one split at 31 on frame 16 too (the second audit's finding 8, a reviewer's
program over the library; the test is that chain). Behind a rate change the stage's frames are
not the call's, and `latency_before` counts them at its own rate (3.8). S22 and S43's "no
jitter" is therefore a voice's whose stages ahead meet the condition, and the MIDI part's
document says what a voice placed otherwise gets (8.2).

**What it asks of the caller.** That an event is applied on the thread that runs the chain,
between its calls, and not during a `flush` (4.1). It is an assumption of use and is registered
as one, a new AOU in `docs/assumptions.md`, in step 1.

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
a larger share of 64 frames on Hexagon. The sketch does not say why the M4 without an FPU adds
66 where the M4F adds 381.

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
is new is its name, and the stages that take it (S33): `offset<S, Ch>`, and `gain` and `convert`
in `q7_24`. The library has no generator in fixed point, so in a fixed-point chain their source
is a buffer of the caller's or a `convert` from audio, and not an `emit`; this design adds no
fixed-point generator.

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

**The ends, in `float` and `double`** (S50; `exhaust`, both sections). The stage tells an o that
is not a number by its bits, as `sanitize` does, and not by a comparison (S66): the stage is a
header template compiled under its consumer's flags, and under `-ffinite-math-only` a compiler
may take a comparison with a NaN as it likes (6.4).

| o | `float` | `double` | |
|---|--:|--:|---|
| not a number | not a number | not a number | the stage that reads the frequency decides what that means (6.4) |
| +infinity, 1, 0, -0 | 1 | 1 | Nyquist, exactly |
| the largest below 0 | 1 | 1 | in `float` the stage gives 1 at each of the 868,220,927 values nearest below 0. 2^o itself rounds to 1 at 859,351,611 of them, those above log2(1 - 2^-25); at the rest the stage's 1 is inside its 1.809 |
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
own, `svf_controlled_design<S, Sections>` (S40). The design is in a header of its own with a
card of its own (S62). The stage is in `svf.h`, and what this section sends to a card of the
stage goes on that header's card, whose budget is raised (S74, S76, 6.10). As
`ramped_biquad_design` holds a `biquad_design` and a ramp's length, it holds:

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
mailbox slot that carries a design and each table in ROM, and moved the size's pin (a
`static_assert` of the design's test) and the C ABI's sizes. With a second type none of those
moves, and `svf_design::from_table()` stays as it is. The controlled design has a `from_table()`
of its own, over an `svf_design` a table made and the four rows above as the table gives them; a
test holds an example's tables to `make()`, as `tests/test_svf_design.cpp` does today.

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
is exact. In fixed point a range of one point is one word, the nearest q31 word to twice its
corner, which is the rest corner's word too. A wider range has its lowest end rounded up to a
q31 word and its highest down, so the clamp never leaves the range that was asked for, and its
rest corner is rounded to the nearest and then clamped. As the document was audited a second
time both ends were rounded so whatever the range, which for one corner that is on no word puts
the lowest one word above the highest: at 28,628,642 of the 103,361,074 `float` corners in the
designer's bounds, every one below 2^-9 of the rate, the default range among them, and at
1,405,311 of those the two words give two `g` (`exhaust one_point`). A stage "that does not
move" would have moved by a word, and S49's intersection of such a range with itself would have
been empty.

The fixed-point designer's lowest corner, 1e-4 of the rate, is the word 429,497, where the fit
gives 21,083. Its highest is the `float` nearest 0.49, which is above 0.49: the word
2,104,534,016, where the fit gives 2,135,440,703, `g` = 31.82 (`exhaust fit_fixed`). Everything
`make()` counts and reports over a range it computes at the fit's word of a control's word,
which is what the stage will run, and not at the designer's own `g` for that corner, which can
be another word (6.3). A range of one point is counted there too, so it is today's count at the
fit's word and not at the designer's.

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
give the same word at 46.1 % of those values. By degree, over every one of them (`exhaust
fit_degrees`), `g` against the true tangent of the `float` c, in 2^-24 of itself:

| Degree 3 | 4 | 5 | 6 | 7 |
|--:|--:|--:|--:|--:|
| 28.30 | 5.041 | 4.608 | 4.508 | 4.508 |

Degree 4 is 9 % the worse and degree 6 is 2 % the better: from 5 on, the rounding of the
products and of the division is nearly all that is left. Degree 5 is kept. It is also where
fixed point stops gaining (below), and one degree for both is one thing to explain. As audited
the table was of a sample, on which degrees 4 and 5 read alike, and its column of `R` against
itself was at degree 7 the model's own reference error.

These are figures of a build that does not contract, as the battery is built. With each Horner
step fused into a multiply-add, as the sketch's own M4F image has it (`vfma.f32` in its loop),
the second audit measured the fit within 4.636 and another word at 597,822 of the `float`
values, 0.6 %; no program of this sketch prints those two. So 4.608 is the battery's number, a
compiled `make()` and a contracted stage can differ by a word of `g` at that share of controls,
and the card's Limit (6.9) is stated to cover either.

The `float` fit is not monotone to the last bit: it falls from one `float` c to the next at
764,294 of the 103,693,263. At the top of the range, c = 0.9998, `g` is 3183.5 and one step of c
moves it by 3.0e-04 of itself (`tangent`), so there the control's own step is a thousand times
the method's error.

**In `double`**, degree 10 (S47). No measure of `double` is exhaustive, so these are the
largest found and not bounds. Over two samples of 40 million doubles across `double`'s own
range, 2e-5 to 0.99998, half of each spread by the logarithm of c and half by that of 1 - c
(`exhaust fit_double`): the largest error of `g` found is 4.354 of 2^-53 of the true tangent in
one sample and 4.356 in the other, where degree 11's is 4.394 and 4.561, and the host's `tan` in
`double` 2.996. A sample's largest moves with the sample and cannot separate the two degrees.
The root of the mean square does, and favours 10: 1.0274 of 2^-53 against 1.0646 over both
samples. So 10 it is, for that reason.

**In fixed point**, c in q31 gives `g` in Q5.26 in integers: u = c² in Q0.32, `R` by Horner in
Q2.30 with each product floored, and one division of 64 bits by 32 whose quotient is rounded
(S46). Over every word of the clamp's widest range, 2,104,104,520 of them (`exhaust fit_fixed`):

| | To a quarter of the rate, `g` at most 1 | Above it |
|---|---|---|
| the quotient rounded | within 0.584 of Q5.26's last bit of the tangent, -0.006 in the mean | within 19.33, which is 9.20e-09 of `g` |
| floored, as it was audited | 1.050, and -0.506 in the mean | 20.28 |

Rounded, it never falls from one word of c to the next, at any word. The rounding is one
addition. By degree, over a sample of 299,989 words (`tangent`), the two figures are 1.74 and
58.01 at degree 4, 0.57 and 16.67 at 5, and 0.55 and 16.63 at 6: degree 5 is where the
polynomial stops being the error. The C++ skeleton gives the model's words (`host_check`,
`check`).

That sentence does not fix the function to the bit, and three more choices do: u is floored
to Q0.32, the product c R is floored by three bits, and the divisor is 2^32 - u, shifted to 32
bits. The sketch's `fit_g_q26` is the definition (`control_sketch.h`); the second audit found
that a divisor made as a floored product of (1 - c) and (1 + c) gives another word at 12.1 % of
words. Step 3 writes it as a requirement, with these.

The function is defined only inside the clamp. Below c = 2^15 its divisor's 32-bit word is 0,
and far enough above the clamp's highest word the quotient passes 2^31. The stage clamps first,
and at the audit level the function checks both. On the Cortex-M cores the division is a call
of `__aeabi_uldivmod`, which the counts of section 7 include.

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

  It did, in Bench run 48633116468 (`bench.yml` on demand with `control_sketch`, at `fd18c75`,
  `control-sketch-<key>.json` among its artifacts): the sketch's filter of two sections over the
  library's kernel and `g` alone, in `float`, instructions a frame (Hexagon's in packets), and
  `tan` over the fit:

  | | m4-softfp | m4f | m33 | m55 | hexagon | host |
  |---|--:|--:|--:|--:|--:|--:|
  | `g` by `tan` | 1444.25 | 74.22 | 73.23 | 74.23 | 140.92 | 83.30 |
  | `g` by the fit | 885.11 | 28.28 | 28.28 | 29.28 | 16.03 | 30.38 |
  | the filter by `tan`, 1 channel | 3221.07 | 110.42 | 109.47 | 122.41 | 186.31 | 156.30 |
  | by the fit | 2660.92 | 63.16 | 62.19 | 69.33 | 69.31 | 91.19 |
  | by `tan`, 2 channels | 4362.62 | 143.88 | 144.94 | 167.98 | 201.31 | 220.53 |
  | by the fit | 3797.46 | 99.89 | 98.95 | 115.00 | 84.28 | 152.53 |
  | by `tan`, 8 channels | 11156.05 | 405.28 | 405.16 | 412.16 | 303.31 | 555.50 |
  | by the fit | 10576.90 | 362.33 | 362.33 | 366.31 | 186.28 | 520.34 |
  | `tan` over the fit, `g` alone | 1.632 | 2.624 | 2.590 | 2.535 | 8.790 | 2.742 |
  | at 1, 2 and 8 channels | 1.21, 1.15, 1.06 | 1.75, 1.44, 1.12 | 1.76, 1.47, 1.12 | 1.77, 1.46, 1.13 | 2.69, 2.39, 1.63 | 1.71, 1.45, 1.07 |

  `tan` costs more than the fit on every key at every channel count, so section 11's stop is not
  met and the fit stands (S31).
- *A fit over octaves*, so that a control in octaves needs no `octaves_to_frequency`. log2 `g` -
  o is flat far below Nyquist and has no bound at it. One polynomial to c = 0.98 misses by 1.7
  cents at degree 64; four pieces reach a thousandth of a cent at degrees 10, 7, 7 and 38, and
  still need an exp2 after (`tangent`). The octave stage and the fit over c are 38.2 and 28.2
  instructions a frame in `float` on the M4F, and are two things a reader can check apart.
- *The control carrying `g` itself.* It is the cheapest (7.5), and it is not a unit: `g` is the
  tangent of a frequency, a number of this filter's form, and S7 gives every stage one unit for
  a frequency.

### 6.4 The clamp, and a control that is not a number

A frame's c is clamped to the design's range before anything is computed from it. A c that is
not a number takes the range's lowest, and the test for it reads c's bits (S66): an exponent
field of all ones and a fraction that is not zero, as `sanitize` reads them (`sanitize.h`) and
`agc` does since its audit. Two comparisons then take a c below the range to its lowest and one
above it to its highest. A negative frequency is below the range and takes its lowest: a filter
has no through-zero. A c of exactly 1, which `octaves_to_frequency` gives in `float` and
`double` (S50), is above the range and takes its highest. So no control makes a state that is
not finite, and the card's row is one sentence (S32). In fixed point the comparison is of words
and every word is a number.

The test reads the bits because a stage is a header template, compiled under its consumer's
flags. Written as comparisons alone, `c = !(c >= low) ? low : (c > high ? high : c)`, the clamp
leans on a comparison with a NaN being false, and under `-ffinite-math-only` or `-ffast-math`
Clang 18 at `-O2` lets the NaN through it (*audit 2* `nan`). Read from the bits, S32 holds under
any flags. What the test costs a frame is counted in step 3. The octave stage tests its input
the same way (5.3).

The designer's bounds are the widest range, in cycles per sample: 1e-4 to 0.4999 in `float`,
1e-5 to 0.49999 in `double`, and 1e-4 to 0.49 in fixed point, where `g` stays below 32
(`svf_design.h`'s constants; `shelf` prints the bounds of `g` they give). A `float` stage keeps
the dead band its card states (CAT-SVF-006): a tone far under a DC is lost at a low corner, and
a control that takes the corner there takes the stage into it.

**During a ramp** (S49, S68). While a ramp runs, the clamp is the intersection of every range
set since a ramp last landed: the range of the design the stage rested at and of each design set
since. From the ramp's last frame it is the new design's. Each design was accepted over its own
range with its own `k`, and the frames of a ramp have a `k` between; the intersection keeps `g`
where all of them were accepted. One section, a low-pass ramping from Q 100 over a range to 0.2
of the rate to Q 0.7071 over a range to 0.49, the control asking for 0.49 throughout, 4,800
frames (`ramp`): with the new range at once the largest state is 303.2 full scales; with the
intersection, 159.8, under the old design's own steady 160.0.

It is every range since the last landing, and not the last two, because a design can be set
while a ramp runs: the ramp then starts again from the rows it had reached, whose `k` may still
be the first design's. The same low-pass, its second design given a ramp of 1,048,576 frames and
set again 64 frames into it, the control asking for 0.49 (`ramp`): clamped to the second and
third designs' ranges, both to 0.49, the largest state is 2,446.68 full scales; clamped to the
intersection of all three, it is 160.00. The stage holds the intersection as two words of its
state, its lowest and its highest corner, which `set_design` narrows and the landing sets to
the new design's.

**Where the ranges do not meet** there is no intersection. The stage then holds the control at
the end of the new range nearest the old one, from the ramp's first frame until it lands, so
nothing steps when it does (S57, S67). `g` steps where the ramp starts, to a corner the old `k`
was never counted at, and a state can reach its limit before the ramp lands. One section from
Q 100 over a range to 0.1 of the rate to Q 0.7071 over 0.3 to 0.4, held at 0.3, a square at
0.3 through it (`ramp`): the largest state is 47.64 full scales over a ramp of 4,800 frames,
115.70 over 48,000 and 198.94 over 1,048,576, past q31's limit of 180, the old Q's steady sum
at 0.3 being 220.22. Holding the old range's end until the landing gives 136.10 at every length
there, steps at the landing, and fails the other way: from Q 0.7071 over 0.3 to 0.4 to Q 100
over a range to 0.1 it reaches 214.39 over the long ramp, where S57's rule gives 136.10. No end
is safe both ways. The card says that such a ramp is outside what either `make()` counted, that
`g` steps where it starts and that a state can reach its limit before it lands; its test is the
ramp of 1,048,576 frames, through the kernel, the state stopping at its limit and coming back.

### 6.5 A shelf

A frequency control sets a shelf's corner, as it sets every other response's (S19). A shelf's
row holds `g` times or over √A, A from the design's gain (`svf.md` 3.1), so the stage multiplies
each frame's `g` by a factor the design holds: one multiply a frame, a shelf having one section.

The factor is 0.5012 to 1.9953 over the ±24 dB the designer allows, so it takes `g` out of the
makers' bounds near the ends of the range, and in fixed point out of its word: at 0.49 of the
rate the fit is 31.82 and Q5.26 ends at 32 (*audit* `shelf`). So `make()` refuses a range either
of whose ends, times the factor, leaves the makers' bounds of `g` (S45), which are 3.1415e-4 to
3184 in `float` and 3.1415e-4 to 31.9 in fixed point (`svf_design.h`). A shelf's widest range is
narrower than another response's by the factor (`shelf`):

| | `float`, corners of the rate | Fixed point |
|---|---|---|
| every other response | 0.0001 to 0.4999 | 0.0001 to 0.49 |
| a high shelf of +6 dB, a low shelf of -6 | 0.0001 to 0.4998812 | 0.0001 to 0.4881462 |
| a high shelf of +12 dB, a low shelf of -12 | 0.0001 to 0.4998588 | 0.0001 to 0.4859144 |
| a high shelf of +24 dB, a low shelf of -24 | 0.0001 to 0.4998005 | 0.0001 to 0.4801164 |
| a low shelf of +6 dB, a high shelf of -6 | 0.0001188467 to 0.4999 | 0.0001188467 to 0.49 |
| a low shelf of +12 dB, a high shelf of -12 | 0.0001412496 to 0.4999 | 0.0001412496 to 0.49 |
| a low shelf of +24 dB, a high shelf of -24 | 0.0001995203 to 0.4999 | 0.0001995203 to 0.49 |

**Where a shelf's poles stand.** They are where the row's `g` is, and not at the control's
corner: with +24 dB a high shelf's poles are at a quarter of the rate when its corner is
0.147886 of it. What `make()` counts over a range (6.6) and where a design's numbers are taken
(6.8) are placed by the row's `g` for that reason (S64, S65).

**The factor is a ramped word** (S45). A new design ramps `k` and the mixes; if the factor
stepped while they ramped, a change of a shelf's gain under a control would step the corner.
From -12 to +12 dB over 4,800 frames at 0.01 of the rate, a sine at 0.002 through it, the
output's largest second difference over the steady signal's is 29.1 with the factor stepped and
1.1 with it ramped for a high shelf, 3.5 and 1.0 for a low one (*audit* `shelf_ramp`). In fixed
point the factor is Q2.30 and steps as the mixes do.

While the factor ramps, the row's `g` at a given corner is neither design's, so the corners at
which each `make()` counted move with it. A ramp of a shelf's gain is therefore under 6.7's
Limit, as any ramp's words are, and that Limit says so (S64). The sums while a factor ramps
were not searched.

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
They do not shrink evenly: a peak's height goes by its denominator where that is odd and by
half of it where it is even, so at Q 100 the peak at 1/26 stands 0.23 % above its sides and the
one at 1/23 0.06 % (`range`). The count below holds 1/23 and not 1/26.
The count this document proposed before its first audit, at a range's two ends and two points
to the octave, stepped over them, and the model's grids did too. It accepted a design that the
library's own `make()` refuses at a corner inside the range: Q 93 over 0.2 to 0.26 of the rate
counts 173.11 at its larger end, 178.52 raised by 1/32, and is 186.00 at a quarter (*audit*
`range`).

**The count** (S44, S58, S64). `make()` counts a range at:

- its two ends;
- two points to the octave, counted down from the upper end;
- each corner inside the range at which the row's `g` is the tangent of π p/q, p/q a fraction
  of the rate with q up to 24, of which there are 89 below a half, and a point a 64th of an
  octave either side of each. A side point that is inside the range is counted whether or not
  its fraction's corner is, so a range that stops just short of one still meets the slope of
  its peak (S58).

The fractions are of the row's `g` because that is where the poles stand (S64). For every
response but a shelf the row's `g` is the corner's, and the corner is the fraction itself. A
shelf's row holds `g` times or over √A (6.5), so its corner is displaced: with +24 dB a high
shelf is counted where its corner is 0.147886 of the rate, its poles there at a quarter. As
this document was audited a second time the fractions were of the control's corner for every
response, and the count stepped over a shelf's peaks as the first count had stepped over
everyone's. A q31 high shelf of +24 dB and Q 91 over 0.1 to 0.16 of the rate counted 172.22 at
most, 177.60 raised by 1/32, and was accepted; the library's own `make()` refuses 13 of 6,001
corners inside it, where the sum is 182.00, and the kernel held at one of them on its worst
input stands at its limit in 59,590 of 120,000 frames (*audit 2* `shelf`). Counted where the
row's `g` is at the fraction, that range's largest is 182.00 and it is refused.

Each point is a control's word, and the sum is of the fit's `g` there (6.2); the model's sums
are at the exact tangent, which is at most 0.08 cents from it (6.3). `make()` takes the largest
of each sum. For a range of one point that is today's count, at the fit's word, and it is
compared with the limits as it is today. For a wider range the largest is raised by a margin
first: 1/16 (S75), where S44 had set 1/32, for what the search below found. The margin is not
applied to a range of one point because it would move the edge of what is accepted today for no
reason: 176.2 full scales raised by even 1/32 is 181.71, past the limit of 180 (*audit*
`margin`). So there is a step at a range of two words: a design accepted at 176.2 at one corner
is refused over that corner and its neighbour. The step is the margin's own. A range of any
width has corners the count did not visit, and a range of one point has none.

What the count misses, against a search of 1,920 corners to the octave from 0.002 to 0.49 of the
rate, 15,239 corners, over 20,000 ranges of a 16th of an octave to nearly eight, for each of 44
designs (`range`): four of one section, the six responses as cascades of two and of four
sections at resonance 0 and at 1, four morph cascades, and the two shelves at six gains, whose
ranges end where the row's `g` is 31.9, the makers' bound in fixed point. The search finds a sum
above the count's largest by at most:

| What is counted | One section, Q 0.7071 to 100 | Cascades at resonance 0 | Cascades at resonance 1 | Morph cascades | Shelves of 6, 12 and 24 dB either way, Q 50 |
|---|--:|--:|--:|--:|--:|
| The two ends and two to the octave, as first audited | 10.29 % | 11.48 % | 10.70 % | 20.02 % | 9.82 % |
| With the fractions to 12ths inside the range, a 64th either side | 0.85 % | 4.16 % | 1.75 % | 7.40 % | 0.80 % |
| To 24ths inside the range | 0.39 % | 1.75 % | 1.75 % | 2.57 % | 0.23 % |
| To 24ths, a side point inside the range counted whether or not its fraction is, the fractions the corner's: as audited the second time | 0.39 % | 1.06 % | 0.53 % | 1.97 % | 9.76 % |
| The same, the fractions the row's `g`'s: the count | 0.39 % | 1.06 % | 0.53 % | 1.97 % | 0.23 % |
| To 32nds, the same way | 0.39 % | 0.58 % | 0.42 % | 1.97 % | 0.14 % |

The fourth row is the count as this document was audited a second time. It missed a shelf by
9.76 %, nearly the 9.82 % of the first count, because its fractions stood where a shelf's poles
are not. With the fractions the row's `g`'s a shelf is missed by 0.23 %, and no other column
moves, since for every other response the two counts are one. Every figure of the count's row
is under 1/32, the margin as it then was, the largest a morph cascade's 1.97 %, which fractions
to 32nds do not lower. That is of these 44 designs.

**The search S69 asked for** (`promise`). The table's designs are few, and its morphs are at two
positions. The second audit found morph cascades at other positions missed by more than 1/32,
at designs that stood far under their limits (its finding 18). So before the design is decided
the model looks for what the Promise forbids: a range the count accepts, with a steady corner
inside it whose sum is past a limit. It takes 252 designs, each over 8,861 corners, 1,920 to
the octave from 0.02 to 0.49 of the rate, and 67,775 to 93,857 ranges of each: 20,000 at random
and, about each place the sums stand highest beside a counted fraction, every pair of 21
distances below and above it, from a 1,920th of an octave to an octave. How far the search's
largest sum stands above the count's, at most:

| | Designs | Past 1/32 | A state's sum | A joint's |
|---|--:|--:|--:|--:|
| Morphs of two sections, at 35 positions, resonances 0.9, 0.97 and 1 | 88 | 11 | 5.43 % | 0.54 % |
| Morphs of four sections, the same | 88 | 11 | 5.30 % | 0.55 % |
| The six responses at two sections, five resonances from 0.25 to 0.97 | 30 | none | 1.07 % | 0.54 % |
| The six responses at four sections | 30 | none | 2.00 % | 0.55 % |
| One section, a low-pass at Q 2, 10, 50 and 91 | 4 | none | 0.45 % | |
| The two shelves at six gains, Q 91, counted by the row's `g` | 12 | none | 0.24 % | |

The largest is 5.43 %: a morph of two sections at resonance 1 and position 0.33, over 0.02181 to
0.25318 of the rate, whose sum is 77.60 at 0.24982 where the count's largest is 73.60. A morph
cascade's sum peaks about a thousandth of an octave from the fraction, between the fraction and
its side point, and the count has no point there. 22 of the 252 designs are past 1/32, every
one a morph cascade, and none is past 1/16.

None of the 252 as it stands has an accepted range with a sum past a limit: the designs that
miss stand far under their limits, as the audit said. So the search then sets each such
design's resonance so that the sum that was missed stands just above a format's limit, which 11
of the 44 can reach, and searches again. In q31 it finds nothing. In q15 it finds ranges of a
morph of two sections that are accepted and should not be, of which this is one:

- resonance 0.977515, position 0.08, over 0.053785 to 0.254925 of the rate: the count's largest
  state sum is 43.284 full scales, 44.636 raised by 1/32, under q15's limit of 45, so the range
  is accepted; the search's largest is 45.459, at 0.249643 (+5.03 %).

The library says the same of it (`promise_witness`). Its q15 `make()` accepts every one of the
count's 123 points, and refuses 27 of 20,001 corners inside the range, from 0.249335 to
0.249840. Held at 0.249587, the sums of magnitudes of the kernel's four states are 1.084, 1.081,
45.070 and 45.476 full scales; on the worst input of the last, the state reaches 45.000 and is
at its limit in 12 of 120,000 frames.

So with a margin of 1/32 the Promise is not kept, in q15, for a morph cascade of two sections
near a resonance of 0.98, and section 11's stop was met on paper. By S69 the margin was then
the maintainer's to choose again, and he chose 1/16 for every range wider than a point (S75).
What the search says of it:

- A margin of 1/16, 6.25 %, covers every design searched here, set or not: the largest miss is
  5.43 %. A range that is accepted with a sum past a limit is one whose miss is past the
  margin, so among the ranges searched there is none at 1/16, and the witness above is
  refused: its 43.284 raised by 1/16 is past 45.
- What a margin costs is the designs it refuses that never saturate. One section's largest Q
  over a range that holds a quarter of the rate, where its sum is 2Q: in q31, 90.00 at the one
  point, 87.27 with 1/32, 84.71 with 1/16 and 80.00 with 1/8; in q15, 22.50, 21.82, 21.18 and
  20.00. At a third of the rate: 67.50, 65.45, 63.53 and 60.00, and 16.88, 16.36, 15.88 and
  15.00.
- The misses past 1/32 are all of morph cascades, so a larger margin for a morph cascade alone
  would have covered what was found and cost the other responses nothing. It was one of the
  four ways put to the maintainer (section 9), and one rule for every design was chosen.

This is a search and not a bound, over 252 designs and one grid, and 1/16 is a measurement's
margin: it stands 0.8 % over the largest miss found. The battery repeats the search through
the library's own `make()` at that margin (section 11). The model's `promise` is left as it
ran, testing 1/32: it is the evidence the choice was made on.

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
add most where the range holds all of them, 1,492,798 at Q 100 and 11,176 at Q 0.7071 in each
of the four rows that reach 0.49, and a range that reaches down to 1e-4 is 4.20 times its
longest point with them and 3.87 or 3.86 without.

A point can be long, as it is today: a low-pass of Q 100 at 1e-4 of the rate is 4,513,930 frames
and one of Q 20 at 0.01 is 9,049. The measure is the model's; what a ranged `make()` costs on a
target is measured in step 3, where `callmax_design` rows record it, and the card states it.

**What acceptance promises** (S44). That at no steady corner of the range, for any input within
full scale, a state or a joint saturates. It is a Promise, and its test runs the kernel at a
dense set of corners of accepted ranges, each on that corner's worst input. With a margin of
1/32 it was not kept for every design, as the search above found, and the margin is 1/16 for
that reason (S75). The Promise's words did not change with it.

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
| 0.0002 to 0.498 | 0.7071 | 1.41 | 1.3 | 1.1 | 1.1 | 1.41 |
| | 20 | 38.18 | 10.1 | 5.9 | 8.0 | 39.76 (+4.1 %) |
| | 100 | 180.40 | 22.1 | 13.2 | 19.2 | 198.76 (+10.2 %) |
| 0.05 to 0.498 | 0.7071 | 1.41 | 1.2 | 1.1 | 1.1 | 1.41 |
| | 20 | 38.18 | 10.4 | 9.0 | 8.9 | 39.73 (+4.0 %) |
| | 100 | 180.40 | 19.2 | 16.6 | 17.2 | 198.56 (+10.1 %) |
| 0.4 to 0.56 | 0.7071 | 1.61 | 1.3 | 1.4 | 1.4 | 1.61 |
| | 20 | 40.00 | 10.8 | 9.8 | 10.4 | 40.83 (+2.1 %) |
| | 100 | 200.00 | 23.1 | 23.8 | 28.6 | 204.14 (+2.1 %) |
| 0.0002 to 0.58 | 0.7071 | 1.65 | 1.6 | 1.2 | 1.2 | 1.66 (+0.4 %) |
| | 20 | 41.56 | 11.8 | 6.9 | 9.7 | 42.70 (+2.8 %) |
| | 100 | 207.77 | 23.3 | 13.9 | 21.0 | 203.40, under the steady one |
| 0.3 to 0.33 | 0.7071 | 1.16 | 1.1 | 1.1 | 1.1 | 1.16 |
| | 20 | 29.46 | 8.5 | 8.5 | 8.7 | 30.18 (+2.4 %) |
| | 100 | 146.62 | 18.0 | 17.1 | 17.3 | 150.83 (+2.9 %) |
| 0.3 to 0.34 | 0.7071 | 1.17 | 1.1 | 1.0 | 1.1 | 1.17 (+0.3 %) |
| | 20 | 30.80 | 8.1 | 8.0 | 8.0 | 30.82 (+0.1 %) |
| | 100 | 153.96 | 15.1 | 15.7 | 15.2 | 154.05 (+0.1 %) |
| 0.6 to 0.664 | 0.7071 | 2.00 | 1.7 | 1.8 | 1.8 | 2.00 |
| | 20 | 51.04 | 13.7 | 13.8 | 13.8 | 52.11 (+2.1 %) |
| | 100 | 252.92 | 32.4 | 34.4 | 31.0 | 260.12 (+2.8 %) |
| 0.0002 to 0.664 | 0.7071 | 2.00 | 1.8 | 1.5 | 1.4 | 2.00 |
| | 20 | 51.04 | 14.0 | 7.5 | 11.0 | 52.83 (+3.5 %) |
| | 100 | 252.92 | 26.3 | 14.3 | 22.5 | 264.13 (+4.4 %) |

A quarter of the rate is 0.5 of Nyquist, a sixth 0.333 and a third 0.667. Where a range holds
such a fraction well inside it, and at a low Q, the hardest control found is a steady one or
passes it by little. Where a range ends just short of one, a control that sits at the end
nearest it, with a few frames elsewhere to re-phase, locks the resonance to the fraction the
range excludes, and passes the hardest steady `g`: by 10.2 % over 0.0002 to 0.498 of Nyquist at
Q 100, the largest found, and by 2.9 % and 2.8 % short of a sixth and of a third. It is not
beside a quarter alone, nor only where the fraction is excluded: a range that holds the quarter,
0.4 to 0.56, is passed by 2.1 %. The largest is more than the margin of 1/16. It is the largest
found and not a bound, and it is of one section in the `double` model, over a ladder of nine
values of `g`: cascades, joints, shelves and q15's words were not searched, and over 0.0002 to
0.58 at Q 100 the ladder does not hold the steady worst `g`, so the search returns less than the
steady sum there. The search's own check, a ladder of one `g`, returns the steady sum.

The card states it as a Limit (S44): *under a moving control a state can pass the largest sum
`make()` counted, by 10.2 % in what was found and by no known bound; the kernel then
saturates*. A state stops at its limit, 180 full scales in q31 and Q4.27 and 45 in q15
(CAT-SVF-026). That it comes back is CAT-SVF-027's, for a design that does not move; under a
control it is what the Limit's test pins, the witness run through the kernel: the sequence the
search found over 0.0002 to 0.498 of Nyquist, each state stopping at its limit and, the control
then held, coming back as CAT-SVF-027 has it.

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
frame, and so does one of 100 Hz over an octave each way about the same corner. About 0.2 that
one would not: it moves by up to 628 octaves a second and the table allows 250 there. One of 1
kHz over an octave each way takes them at 37.5 % of frames about 0.02 and at 4.2 % about 0.2. So
a control at audio rate costs a division a section a frame, and near Nyquist any control does.
What the division costs over the two steps is not measured apart on any target here (7.4).

**q15.** The control is q31 and `g` is the same Q5.26 word; the kernel is q15's, on its 32-bit
states. Its lowest corners keep the limit its card states (CAT-SVF-030).

### 6.7 A ramp and a control at once

`set_design` on a controlled stage ramps `k`, the mixes and a shelf's factor to the new design's
over its `ramp_frames`, by today's law, while the control sets `g` every frame (S21, S45). The
clamp is the intersection of every range set since a ramp last landed (S49, S68, 6.4). The new
design's rest corner moves nothing while a control runs; it is where a held control would rest
after a reset.

In fixed point each design was accepted over its own range with its own `k`, and the frames of a
ramp have words between the two designs', which no `make()` counted. No requirement of today's
stage says so of its own ramp: CAT-SVF-015 is of a `float` stage that jumps among designs and
claims no bound, and CAT-SVF-026 and 027 say what the kernel does when a state reaches its
limit. The controlled stage states it, as a Limit (6.10): *a ramp's words are no design's, and a
state can reach its limit during one; the kernel then saturates*. Three things are under it. The
frames of any ramp between two accepted designs. A ramp of a shelf's gain, whose factor ramps
too, so the corners at which a shelf's sums peak move through the ramp (6.5, S64). And a ramp
between ranges that do not meet, where `g` steps at the ramp's first frame (6.4, S67), whose
ramp of 1,048,576 frames is the Limit's test.

The ramp beside the control adds 23.1 instructions a frame in `float` and 56.7 in q31 on the M4F
at two channels and two sections (`table`, 6): it is the stepping of `k` and three mixes a
section, the reciprocal being computed every frame already. The skeleton does not ramp a factor.

### 6.8 What a controlled design reports

A design reports a latency, its deviation, two tails and a residue. A controlled design reports
each over its range (S30), at these points, in every format: the range's two ends, two points to
the octave counted down from the upper end, and the corner at which the row's `g` is 1 where the
range holds it (S65). That corner is a quarter of the rate for every response but a shelf, and
for a shelf it is the quarter's corner over or times √A (6.5). These are fewer than the points
fixed point counts its sums at (6.6): the fractions are there for the sums' peaks, which these
numbers do not have, and each point is a design's worth of work. That is what a `float` or
`double` `make()` over a range costs: one design for each point, 27 of them over fixed point's
widest range, which holds a quarter of the rate (6.6's table counts 26 without it), and one for
a range of one point, as today.

- **The tails and the residue**: the largest at any of those points. A flush holds the control
  (3.7), so the stage is steady through its tail, somewhere in the range.
- **The latency**: nominal at the rest corner, its deviation widened to cover every one of the
  points (S48). To the range's two ends alone it does not cover a band-pass, whose delay at its
  corner is least near a quarter of the rate: a band-pass of Q 10 over 0.1 to 0.4 needs 24.170
  frames of deviation where the ends give 17.925, and one over 0.05 to 0.45 needs 1.60 times
  what the ends give (*audit* `latency`). Over the points the second of them reports 54.852
  where 4,001 corners need 54.865 (`report_range`).

**The point where `g` is 1** is there for the residue's sake. In `float` the residue at the
deadbeat row, Q 0.5 where the row's `g` is exactly 1, is 4.6e-31 where the rest of a range from
0.2 to 0.3 has at most 1.62e-32, and the design reports the larger. A shelf's deadbeat row is
not at a quarter of the rate. With the point at a quarter, as this document had it before its
second audit, a low shelf of Q 0.5 and +24 dB over 0.15 to 0.4 reported 8.21e-35 where the
corner 0.352115 has 4.64e-30, 56,518 times short. With the point where its row's `g` is 1 it
reports 7.74e-30 (`report_range`).

**What the points miss** (S65). Each number is the largest over the points, and not over the
range. Against 4,001 corners of each range, a design resting at either end of it
(`report_range`):

| `float` designs | Rows | The deviation short by more than 0.1 % | The residue short by more than 0.1 % | A tail short |
|---|--:|---|---|---|
| One section, seven responses, Q 0.5 to 50, twelve ranges | 840 | 21 rows, by at most 7.00 % | none | none |
| One section, a morph at five positions | 480 | 21, at most 1.43 % | none | none |
| Two sections, six responses at three resonances | 432 | 8, at most 1.56 % | none | none |
| Four sections, the same | 432 | 16, at most 1.78 % | 40 rows, by at most 1.040 times | none |
| The two shelves at six gains | 1,152 | none | 6, at most 1.005 times | the exact tail by one frame in 24 rows (235 for 236), the practical tail by one in 6 (159 for 160) |

The deviation's worst is a band-pass of Q 0.5 over 0.2119 to 0.42379 of the rate resting at its
upper end: the points give 1.3727 frames and the corner 0.37623 needs 1.4688. The residue's is
an all-pass of four sections over 0.2 to 0.3: 2.88e-33 reported, 3e-33 at the corner 0.229958.
Before its second audit this document quoted 0.13 % for the deviation, the worst of 35 rows, 27
of them one range resting at its lower end.

The card states each shortfall as a Limit with its figure, and none is raised to a bound (S60,
S65): of the deviation, 7.00 %; of a cascade's residue, 1.040 times; of a shelf's residue,
1.005 times; of a shelf's tails, one frame. More points to the octave were not taken. With four
in place of two the deviation's worst in the audit's rows is 1.93 %, with eight 0.32 % and with
sixteen 0.14 %, each at as many designs a `make()`, and sixteen still leave a cascade's residue
1.9 % short (*audit 2* `reports`). The dense corners are a search and not a reference: at Q 0.5
over 0.2 to 0.3 they find 1.62e-32 where the point at a quarter reports 4.6e-31.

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
at the corner of peak 0.9 of full scale over Q, or 0.9 where Q is under 1, twelve time constants
and the last two compared. The output peaks at 0.9 of full scale, and at 0.636 at Q 0.7071; the
cells are how far the two outputs are apart, in dB under that peak (`limit`):

| | The corner, of the rate | The two words of `g` | Q 0.7071 | Q 10 | Q 30 | Q 100 |
|---|---|---|--:|--:|--:|--:|
| q31 | 0.0001, 0.01, 0.1 | the same | the same output | | | the same output |
| q31 | 0.000100002973 | 1 apart, 8.21e-02 cents | 81.7 | 60.5 | | 40.5 |
| q31 | 0.00100000517 | 1 apart | 101.6 | 80.4 | | 60.5 |
| q31 | 0.0100000072 | 1 apart | 121.6 | 100.4 | | 80.4 |
| q31 | 0.100000024 | 3 apart, 2.23e-04 cents | 132.9 | 111.5 | | 91.6 |
| q31 | 0.400000006 | 3 apart | 153.8 | 129.7 | | refused by `make()` |
| q31 | 0.488999993 | 1.86e-06 cents | 115.7 | refused | | refused |
| q15 | 0.000100002973 | 1 apart | | 60.1 | 50.8 | |
| q15 | 0.100000024 | 3 apart | | 89.4 | 89.4 | |
| `float` | 0.0001, 0.01, 0.4998 | the same | the same output | the same | | the same |
| `float` | 0.1 | 1.49e-04 cents | 125.0 | 110.7 | | 93.3 |
| `float` | 0.4 | 6.27e-05 cents | 119.0 | 103.4 | | 87.8 |

Each differing corner is the first `float` above a round one at which the two words differ. In
q15 at 0.1 of the rate the two outputs are one last bit of the sample apart. The `float` rows'
corners differ by 3 to 8 times less than the bound above, so they are not `float`'s worst.

**By response, and against the input.** The table's worst is a low-pass's, and a figure under
the output's peak is the response's own. At the same corner and Q 100, in q31 (`limit`):

| At 0.000100002973 of the rate, Q 100 | Under the output's peak | Under the input's |
|---|--:|--:|
| low-pass, band-pass | 40.5 dB | 0.5 dB |
| all-pass | 34.4 | 34.4 |
| notch | 6.1 dB *above* it | 40.5 |

A notch at its null has an output smaller than the difference of the two, so no bound under the
output's peak holds for it. Against the input's peak the three are what a corner's error of δ
does at a resonance to first order, δ here one last bit of `g`, 4.74e-05 of the corner: 2Q²δ
for a response whose gain at the corner is Q, which is 0.949 or 0.5 dB under the input; 4Qδ for
an all-pass, 34.4 dB under; 2Qδ for a notch, 40.5 under. They are two filters 0.08 cents apart,
each right for its own `g`.

So the worst of the Limit is at the lowest corners and the highest Q, and its bound is relative
to the input. The requirement states the corner's error, and its test holds the difference of
the two outputs under the input's peak times the design's own slope at its corner times that
error, with a stated margin, at these designs, Q 100 at 1e-4 of the rate and the notch among
them. The harness's second check (3.11) takes its bound from the design the same way.

**The same `g`, the same filter** (S46). With the frame before's `a1` kept where the divisor did
not move, a control that has never moved is the designer's quotient for its divisor in every
frame. Where a frame took the two Newton steps, `a1` is what they left, which is another word
than the quotient's in 23,359 of 528,264 cases tried, by one last bit of Q1.30 (`limit`). So
"the same filter" is exact for a control at rest since the reset, and within one last bit of
`a1` after any movement (S61). No run was built in which a control came back to a corner and
`a1` was another word there. `limit`'s four runs with a control an octave away for 64 frames and
back do not show it: a return from an octave away is a jump, which takes the quotient, and in
all four `a1` after the return is the designed word and the output the designed stage's in
every bit. The second audit looked for such a run and built none (its finding 29). Whether one
last bit of `a1` changes an output is not measured.

### 6.10 What is promised, and the limits

Candidates for requirements, each with the test that pins it. The range, what `make()` refuses
over it and what a controlled design reports are the controlled design's, whose header has a
requirements document of its own, `requirements/svf_controlled_design.sdoc` (S62); what the
stage does with a control is `svf.sdoc`'s.

| | Kind | Where | |
|---|---|---|---|
| Any chunking | Promise | `svf` | The harness's first check (3.11), with a control that moves every frame. |
| The held form | Promise | `svf` | 3.7: `run_held` is `run` with a repeated value. |
| Out of range, or not a number | Promise | `svf` | 6.4: by the control's bits, so under any flags (S66). |
| The clamp during a ramp | Promise | `svf` | 6.4: the intersection of every range since a ramp last landed, and the new range's nearest end where there is none. |
| Every channel under one control | Promise | `svf` | 3.9: each channel is the one-channel stage's bits. |
| The reciprocal under a control | Promise | `svf` | 6.6: at most 1.25 of the last bit below the quotient, never above. |
| A control that does not move | Limit | `svf` | 6.9: the corner's error, at stated designs, against the input. |
| The states under a moving control | Limit | `svf` | 6.6: 10.2 % found, the witness its test. |
| A ramp's words under a control | Limit | `svf` | 6.7: a state can reach its limit during a ramp; its test the ramp of 1,048,576 frames between ranges that do not meet. |
| What a ramp beside a control costs | Limit | `svf` | 7.5, from step 3's counts. |
| What `make()` refuses over a range | Promise | `svf_controlled_design` | 6.2. |
| No saturation at a steady corner | Promise | `svf_controlled_design` | 6.6. |
| A shelf's range | Limit | `svf_controlled_design` | 6.5: narrower by the factor. |
| What a controlled design reports | Promise | `svf_controlled_design` | 6.8: the largest over its points. |
| What the points miss | Limit | `svf_controlled_design` | 6.8: the deviation, a cascade's residue, a shelf's residue and a shelf's tails, each with its figure. |
| What a ranged `make()` costs | Limit | `svf_controlled_design` | 6.6: from step 3's `callmax_design` rows. |

**The card** (S74). The controlled stage is in `svf.h`, and its statements go on that header's
card: the unit of its control (S29), 5.3's value of 1, the clamp, the ranges that do not meet,
the two Limits of the states, the paragraph on a control at audio rate, CAT-SVF-006's pointer
and 7.4's cost. That card is at 52 of the 60 lines a header's comment may have (`PLAN.md` 11.2,
rule 4; `scripts/check_budgets.py`), so the budget is raised: to 72 lines, for every header (S76).
Nine statements are about nine to twelve lines, and step 3 writes the card within the 72.

Two rows the document had before its audit are not requirements and are gone from the table
(finding 27). *A control at audio rate*: the filter is then not a filter of one response, and
its output has components its input has not, at sums and differences of the two; nothing
band-limits them. That has no value a test could pin, so it is a paragraph of the card and of
the guide's page. *The dead band*: CAT-SVF-006 stands as it is, and the card of the controlled
stage points to it.

One figure waits for the battery: how far the damping of a frame's words stands from `k a2`
under a control. CAT-SVF-DESIGN-012 holds it within an eighth and quotes 1.73 % over the
battery's `float` designs. Under a control `g` takes values no design of the battery has: over
195,185,537 floats of `g` from 0.00031415 to 3184 at a `k` of 0.01 the damping stands from
-3.988 % to +4.183 % of `k a2`, the largest near the top of the range, and the kernel's test
refuses none; at a `k` of 0.02 it is within 2.1 % (*audit 2* `damping`). Step 3's battery
measures it over every `float` c, and the controlled stage's requirement states what it finds.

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

**What the counts are not.** None of the control's goes through a chain: each calls the
skeleton's `run` with pointers, so nothing here is the cost of naming, finding or slicing a
control (3.5), and none checks a control's length. The slow control keeps c at or below 0.25, so
`tanf` is counted on its cheaper branch. And the skeleton is not the stage section 6 designs:

- its filter is a `constexpr`, so the clamp's two bounds are immediates, where the stage reads
  them from its state (6.4);
- it keeps no intersection of ranges and has no rule for ranges that do not meet;
- it has no shelf, so no factor is multiplied or ramped;
- it has no held form (3.7);
- its clamp is the two comparisons, and not the test of the control's bits (S66);
- every filter is of two sections;
- no workload rests a control, so the kept case of the reciprocal (6.6) is in no row.

**The ramp's rows** are the library's stage, in two workloads. *Ramping, as the library does
today* is the ratchet's own scenario: a new design before every call, so a ramp's start in every
call of 64 frames. *One long ramp* is one design with a ramp of 16,384 frames, set once, so
every frame counted is a frame of a ramp and none starts one. The second is the one a control
is like, and the comparisons below are with it.

**Two images of one filter.** The library's steady filter counted through a chain and with its
`run` called bare, one checksum, two channels, a frame (`table`, 9):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| `float`, through the chain | 2,256.8 | 61.4 | 61.5 | 73.8 | 50.4 |
| `float`, `run` bare | 2,260.8 | 61.5 | 61.5 | 73.9 | 50.4 |
| q31, through the chain | 830.7 | 840.7 | 868.6 | 896.6 | 304.5 |
| q31, `run` bare | 850.6 | 870.6 | 876.6 | 894.7 | 304.5 |

The two do the same arithmetic. In q31 they differ by up to 29.9 instructions a frame, on the
M4F, which is the compiler's choice of code for two images. A difference of that size between
two q31 rows below is not a finding.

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

The extra channel is the dearer on every target: by 11.3 % on the M4F, 11.2 % on the M33, 8.1 %
on the M55, 2.4 % on Hexagon and 0.2 % on the M4, which is the port cheaper by 10.2, 10.1, 7.5,
2.4 and 0.2 %. As first audited the document said the two cost the same within 1.2 %; that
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
| `float`, one long ramp | 1 | 91.4 | 88.4 | 103.2 | 72.6 |
| | 2 | 120.8 | 123.9 | 153.9 | 89.5 |
| | 8 | 394.0 | 394.0 | 391.0 | 200.6 |
| `float`, a control by the fit | 1 | 62.8 | 61.8 | 70.9 | 69.3 |
| | 2 | 97.4 | 98.4 | 112.4 | 84.3 |
| | 8 | 362.2 | 372.3 | 367.3 | 186.3 |
| `float`, a control by `tanf` | 1 | 112.8 | 111.9 | 125.9 | 186.3 |
| | 2 | 142.4 | 142.5 | 161.4 | 201.3 |
| | 8 | 407.2 | 415.2 | 412.2 | 303.3 |
| q31, steady | 1 | 439.6 | 445.5 | 442.7 | 162.2 |
| | 2 | 840.7 | 868.6 | 896.6 | 304.5 |
| | 8 | 3,353.8 | 3,353.8 | 3,610.5 | 1,158.2 |
| q31, ramping, as today | 1 | 858.9 | 885.0 | 892.9 | 271.9 |
| | 2 | 1,357.0 | 1,395.8 | 1,409.6 | 413.9 |
| | 8 | 4,202.9 | 4,309.9 | 4,338.7 | 1,268.9 |
| q31, one long ramp | 1 | 847.1 | 873.0 | 881.1 | 281.6 |
| | 2 | 1,345.1 | 1,384.1 | 1,398.0 | 423.7 |
| | 8 | 4,191.1 | 4,298.1 | 4,327.1 | 1,278.7 |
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

- **On the three Cortex-M cores with an FPU a control costs less than a frame of a ramp**, at
  every channel count, in `float` and in q31, like for like: against one long ramp, 62.8 for
  91.4 at one channel of `float` on the M4F and 772.3 for 847.1 in q31 (`table`, 10). The stage
  already does a ramp frame's work; a control replaces the stepping of five words a section by
  one fit. The q31 control that moves fast is under the long ramp too, by 16.2 instructions a
  frame at one channel on the M4F, which is inside what two images differ by. Elsewhere it is
  mixed. On the M4 without an FPU a `float` control is dearer than the long ramp, 2,657.4 for
  2,525.9 at one channel, the fit's software arithmetic costing more than the stepping, and a
  q31 control cheaper, 757.3 for 845.1. On Hexagon a `float` control is cheaper by 3.3 packets a
  frame at one channel, 69.3 for 72.6, and a q31 control dearer by 100.0, 381.7 for 281.6.
- **The ramp's two workloads differ.** With a ramp's start in every call the M4F's `float`
  filter is 93.8, 122.9 and 428.0 a frame at one, two and eight channels, and with none 91.4,
  120.8 and 394.0. On Hexagon in `float` the long ramp is the dearer of the two, 72.6 for 56.4
  at one channel, which is not explained here.
- **Over the steady filter** a control by the fit adds 35.4 instructions a frame in `float` at
  one channel on the M4F, 332.7 in q31 and 325.0 in q15 (`table`, 5). In fixed point that is the
  fit, 106.5, and two sections' reciprocals and products.
- **What one more channel costs** (`table`, 7), a frame, from one channel to eight on the M4F:
  29.8 for the steady `float` filter, 42.8 with a control, 43.2 in one long ramp; in q31 416.3,
  454.6 and 477.7; in q15 216.2 and 240.9. The steady filter runs a channel at a time with its
  coefficients in registers. A filter whose coefficients move runs a frame at a time across the
  channels, and pays for it: 13.0 instructions a channel a frame in `float` (42.8 less 29.8) and
  38.3 in q31 with a control, 13.4 and 61.4 in a ramp. So S14 holds as it is worded, what the
  control determines being computed once; but the filtering a frame at a time is 44 % dearer a
  channel than the steady filter's in `float`, and the card says so. In `float` a control's
  slope a channel and a long ramp's are the same within two instructions on the four
  targets with an FPU, the control's above it on the M33 and the M55 (44.4 for 43.7, 42.3 for
  41.1), though its call is below the ramp's at all three counts.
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
| `float`: a frame of one long ramp, over the steady filter | 59.5 | 62.4 | 80.1 | 39.1 |
| q31: the same | 504.4 | 515.5 | 501.4 | 119.1 |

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
   - `PLAN.md` 6.4's table, whose `output_port` row says "it has no input port", and which
     gains the two forms.
   - The contract page (`docs/contracts/generator.md`): its opening, "writes a signal and reads
     nothing", its "no input", its table's row and its last paragraph.
   - `requirements/generator.sdoc`: its statement's "reads nothing", its "A generator has no
     input", and CAT-GENERATOR-001's "a generator that declares an input port fails too". That
     last stays, a control port not being an input port, and the requirement gains what the
     traits check of a generator's `controls`.
   - `generator_traits.h`: the card's "reads nothing" and "has no input", and its row
     "Writes". Its assertion, "a generator has no input port", stays.
   - `noise.h`'s card, "it reads nothing".
   - The glossary's row, "What writes a signal and reads nothing", in `docs/contracts/` and on
     the guide's page.
   - The guide's Test signals, which says both in two sentences; a Fable agent rewords them
     (D53).

   `grep -rn 'reads nothing\|no input' PLAN.md docs/contracts requirements/generator.sdoc
   include/catenae/generator_traits.h include/catenae/noise.h guide/src/test_signals.md` finds
   each.

   At the call a generator's control is named by the `emit` or `inject` that holds it, by its
   type or by a name on it: `emit` and `inject` declare their generator's ports as their own
   (3.3), a generator not being a stage that `named` could take.

   A generator with controls has two forms, as a stage has (S35): `generate(state&, out,
   controls...)` and `generate_held(state&, out)`. It needs the held form because an `emit`
   after a stage with a tail runs during a flush (3.7). `emit` and `inject` publish their
   generator's controls and pass them (3.3, 3.10). An oscillator's FM is a frequency, which may
   be negative (S7). Its sync is the sync source's phase in half-cycles (S16): from the phase
   at a frame and at the frame before, the synced oscillator finds that the sync source wrapped
   and where between the two frames, and resets there. The step and the turn of the slope
   there are band-limited by the two-point polynomial placed at that fraction of a frame (the
   oscillator's design, O1, not Brandt's table); how the fraction is taken from the two phases
   is `docs/design/oscillator.md` 4.6.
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
   - *A control inside a holder that works in blocks.* `steady` refuses a control at or after its
     block stage (3.10), and so does `feedback_loop`, the cancellers' combinator
     (`docs/design/cancellers.md` 7.3). Each runs the stages it holds on whole blocks, behind the
     call, so a control given at the call has no frames there to line up with. Carrying one would
     take a FIFO of control values in the holder's state, and for the stages inside it a control
     aligned with the audio the holder delayed rather than with the call's frames, which 3.8 now
     rules out. The document says whether this combinator removes the need, since a control made
     inside the holder needs no FIFO. It also says whether `feedback_loop` becomes a case of the
     combinator. Then a caller could place the loop's bus gain, a level that the howl guard inside
     its canceller makes, at a stage of its forward chain rather than after the chain (the
     cancellers' O4).
   - *The pages it revises.* The example and the guide's page of `svf`'s cutoff are written in
     the call's form, and are written again in this one where it is the shorter.


## 9. Questions for the maintainer

**No question is open.** The answers to the second audit left two, and the second revision
decided six smaller things that no answer covered. The maintainer answered all eight on
2026-12-09, and they are S75 to S82 in section 1.

**The margin (S69, S75).** A fixed-point `make()` raises a range's largest counted sum by a
margin before it compares it with a limit, and S44 set the margin at 1/32. S69 kept it, on a
condition: that the model search for an accepted range with a steady corner past a limit before
the design is decided, and that the margin is the maintainer's to choose again if one is found.
One was, in q15 (6.6): a morph of two sections near a resonance of 0.98, which the library's
own `make()` refuses at 27 corners inside a range the count accepts, and whose state reaches
its limit there. The search's largest miss over 252 designs is 5.43 %; 22 of them are past
1/32, all morph cascades, and none is past 1/16. What could be chosen:

| | The margin | What it does |
|---|---|---|
| a | 1/16 for every range wider than a point | Covers everything the search found, with one rule. One section's largest Q over a range that holds a quarter of the rate falls from 87.27 to 84.71 in q31 and from 21.82 to 21.18 in q15. |
| b | 1/16 for a morph cascade, 1/32 for every other design | Covers everything found and moves no other design. A second rule, on a fact of the design that `make()` has. |
| c | 1/32, and the Promise a Limit for a morph cascade | Nothing moves. The card says a morph cascade can saturate at a steady corner of an accepted range, by 5.4 % in what was found; the kernel saturates and returns (CAT-SVF-026, 027). |
| d | 1/32, and a count that also takes a point between each fraction and its sides | Not searched: whether more points catch a morph's peak, and what they cost a `make()`, would have to be measured first. |

The author recommended (a): the Promise is what a caller relies on, a margin is cheap beside a
saturating filter, and one rule is easier to state and to test than two. 1/16 is the smallest
power of two over what was found, with 0.8 % to spare; it is still a measurement and not a
bound, and the battery's search (section 11) is what stands behind it. The maintainer chose
(a), which is S75.

**The card's budget (S74, S76).** The controlled stage's statements go on `svf.h`'s card, which
is at 52 of the 60 lines a header's comment may have, and S74 raised the budget without saying
by how much or for which headers. The author recommended that it be raised for `svf.h` alone,
as a stated exception, to the length the card has when step 3 has written it, about 72; the
other way put to him was the rule itself moved for every header. The maintainer chose that:
72 lines for every header, which is S76. It reaches `PLAN.md` 11.2's rule 4,
`docs/contracts/conventions.md` and `scripts/check_budgets.py`, in step 3.

**What the second revision decided that no answer covered.** Six things, each smaller than a
question. He went through them the same day, each with what else could have been done, and
kept all six:

| | Where | Decided | What else could have been done |
|---|---|---|---|
| S77 | 3.5 | The call's refusals are asked in a stated order, eight rows, the first that fails printed; a chain that takes no control and a container given bare have rows and messages of their own. | Leave the order to the implementation, and let a wrong unit print two messages. |
| S78 | 6.7, 6.10 | "A ramp's words are no design's, and a state can reach its limit during one" is a Limit of the controlled stage, since no requirement of today's stage states it of its own ramp. | State it of today's `svf` too, which is a change to a card this work does not otherwise touch. |
| S79 | 6.9 | The Limit of a control that does not move is tested against the input's peak, by the design's own slope at its corner, with a stated margin. | A bound under the output's peak for each response but a notch, and a notch left out. |
| S80 | 11 | The last stop compares a control with one long ramp, by more than two images of one filter differ by, on the M4F, the M33 and the M55; the M4 without an FPU, Hexagon and q15 are recorded and stop nothing. | Stop on any of the six keys, which the sketch's counts already meet on two. |
| S81 | 10 | S33's "a pull request of their own" for `offset`, and `gain` and `convert` in `q7_24`, is step 2, shared with `octaves_to_frequency`. | A step of their own between 2 and 3. |
| S82 | 10 | The names: `tools/tablegen/control_rows.h` and `control_tables.cpp`, the check `tablegen.ControlTablesAreTheGeneratorsOutput`, and the requirements documents `control_tables.sdoc` and `svf_controlled_design.sdoc`. | Any others. |

**What was answered.** The ten questions the outline asked (commit 7bb83ba) were answered on
2026-12-08: Q1 is S12, Q2 S13, Q3 S14 and S15, Q4 S16 and S17, Q5 S18, Q6 S19, Q7 S20, Q8 S21,
Q9 S22 and Q10 S23, and when D55 is decided is S24. The ten that writing the design out raised
(commit 5d4b1df, whose section 9 has each with what else could have been done) were answered on
2026-12-09: Q11 is S25, Q12 S26, Q13 S27, Q14 S28, Q15 S29, Q16 S30, Q17 S31, Q18 S32, Q19 S33
and Q20 S34. The seventeen the audit raised (its last section has each with the lead's
recommendation) were answered the same day: Q21 to Q37 are S35 to S51, in order. The eleven the
second audit raised were answered the same day too: Q38 to Q48 are S64 to S74, in order. The
two questions those answers left, and the six smaller things, are S75 to S82. All were taken
as recommended but four: Q20, where the author recommended leaving S34's combinator out of
this work and the maintainer put it in, last; Q36; Q48; and the budget's reach, S76.

**Q48, where the recommendation was not taken.** The author recommended a header and a card of
its own for the controlled stage, beside S62's for its design, so that `svf.h`'s card stayed
inside its 60 lines. The maintainer chose to keep the stage in `svf.h`, with its statements on
that header's card, and to raise the card's budget. That is S74.

**Q36, where the recommendation was not taken.** The author recommended that
`octaves_to_frequency` give the largest value below 1 in `float` and `double`. The maintainer
leaned to exactly 1 and asked for the recommendation's reasons. They were two: S7 words a
frequency as [-1, 1) in every format, and a stage written against fixed point's range would
then meet no value in `float` that it cannot meet in q31. They did not hold up. The type rounds
2^o to 1 over 868 million inputs below 0 unless a clamp follows the polynomial (5.3), so the
largest value below 1 is an extra step whose only purpose is the wording; a stage must say what
it does at 1 and above in any case, because a caller's buffer can hold any number (6.4 does);
and Nyquist is a frequency. With that before him the maintainer chose exactly 1, which is S50.
What it reaches is small: the last clause of S7's row, 5.3's table of ends, 6.4's clamp, where
a c of 1 is above every range, and a sentence on each card of a stage that takes a frequency.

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

**The names.** The new names were listed here as the maintainer's to change, and on 2026-12-09
he kept them: `unit::level` for S8's linear gain (3.1); `check::control_length` (3.5);
`run_held` and `generate_held` (S35 gives the held form a name, and these are the names);
`control_port_for` and `control_at` (3.1, 3.3); `latency_before` (3.8); `svf_controlled_design`
and `svf_control_range` (6.1); the manifest's kind `K` and `CATENAE_C_CONTROL_LENGTH` (3.12).


## 10. Pull requests, as a candidate

1. **The contract.** `catenae/unit.h` and `control_port`, with the port's declaration in
   `fwd.h`; what a stage declares and the traits that read it, the second refusal asked of a
   stage that runs and not of a holder (3.2); what a holder publishes, the lookup through it,
   and the refusal of two entries of one type where the chain's type is formed (S73, 3.3); the
   joint's rows; the chain's entries, `control<T, Unit>`, the refusals in 3.5's order, the
   boundary check, the overlap's assumption and the rule of where a control may enter, its walk
   reading each leaf's own numbers (3.6); each holder carrying or refusing (3.10);
   `latency_before`; the event convention, with its Limit behind a stage that bursts or changes
   rate (S72, 4.2); the generic harness's checks; the compile-fail cases, the reader's wrapper's
   among them, which makes a call (3.10). The entries are tried on MSVC first.
   - *Fixtures* (`tests/fixtures/`). A stage with a control that counts what it derives; one
     with an event; and a broken one for each of 3.11's five checks and for 4.2's, as
     `docs/contracts/stage.md` asks of every check of the harness: a stage whose output under
     a moving control depends on how the frames were cut into calls, one that is not its
     designed stage under a control that does not move, one whose `run_held` is not its `run`
     with a repeated value, one that does not clamp its control, one whose reset reads its
     storage, and one whose event is not exact at a split.
   - *Requirements.* New: `requirements/unit.sdoc`, and `control.sdoc` for the contract page
     `docs/contracts/control.md`. Gaining: `fwd.sdoc`, `port.sdoc` (CAT-PORT-003 amended),
     `stage.sdoc`, `chain.sdoc` (CAT-CHAIN-015 among them), `check.sdoc`, `named.sdoc`,
     `steady.sdoc`, `oversample.sdoc`, `parallel.sdoc`, `planar_section.sdoc`, `agc.sdoc`,
     `feeding.sdoc` and `fed_by.sdoc`. AOU-007 gains its sentence, and `docs/assumptions.md` a
     new assumption for events: a caller applies an event between calls, on the thread that
     runs the chain (4.2).
   - *The contract pages.* `docs/contracts/control.md`, new; `stage.md` and `chain.md` gain
     what 2.3 says.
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
   `gain` and `convert` in `q7_24` (`gain.sdoc`, `convert.sdoc`). S33 has those three "in a
   pull request of their own": it is this one, apart from the contract's and the filter's, and
   shared with the stage they serve. The tables, by S70: the generator
   `tools/reference/make_control_tables.py` writes committed rows,
   `tools/tablegen/control_rows.h`, in the notebooks' pinned environment, with CI's `--check`
   beside the third-bands'; `tools/tablegen/control_tables.cpp` carries them into
   `catenae/detail/control_tables.h`, the `double` octave quotient among them; and a CTest
   check, `tablegen.ControlTablesAreTheGeneratorsOutput`, holds the header on every leg. The
   header's requirements document, `control_tables.sdoc`, is written here, where the header
   is. A probe and a link gate for `octaves_to_frequency<float>`. Their ratchet rows, their
   battery in an image of its own, the umbrella's entries, and the glossary's row for *format*,
   which gains `q7_24`.
3. **`svf`'s cutoff at signal rate**, which is CS's fourth. By S71 it opens with the tangent's
   three tables, carried into step 2's header by its generator, and then the measurement: the
   sketch's two workloads, `g` by the fit and by `tan` under the library's kernel
   (`docs/sketches/control/`, which may reach the kernel where `bench/` may not), counted by
   `bench.yml` on its six keys in a run on demand that gates nothing and makes no baseline, as
   the layout benchmark is counted. The run is named where the choice is recorded, so that the
   CS row's "measured by the ratchet before it is chosen" is met (S51); section 11 says what
   happens if it does not bear the fit out. Then `catenae/svf_controlled_design.h` (the
   design, the range, `make()` over a range, `from_table()`) and the stage, in `svf.h`; their
   battery in `catenae_tests_svf`; `svf.sdoc`, and `svf_controlled_design.sdoc` for the new
   header (6.10); `svf.h`'s card with the controlled stage's statements, and the budget of a
   header's comment at 72 lines in `PLAN.md` 11.2, `docs/contracts/conventions.md` and
   `scripts/check_budgets.py` (S74, S76); the ratchet's rows at 1, 2 and 8 channels in
   `float`, q31 and q15, a slow control and
   a fast one, a control at rest, and `callmax_design` rows for a ranged `make()`; the probe
   and its link gate; the umbrella's entry for `svf_controlled_design.h`; the glossary's row
   for *designer*, which gains a design made over a range. The C ABI's kind of row (3.12), with
   `c_abi.sdoc`, `PLAN.md` 7.5 and the bridge. An example of a filter swept by an LFO, its
   notebook and its guide page.
4. **The generators' amendment** and an oscillator with FM and sync, D55 decided with this
   design (S24); the glossary's row for *generator*, and the rest of 8.3's list.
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
look for one, as every milestone has. `PLAN.md` section 10 has this work's row, CC, since
the maintainer decided it, and section 13's entry for the control input points at the decision.


## 11. What would stop the work

Any of these is reported to the maintainer, not worked around:

- A stage before a control that is frame-synchronous at ratio 1 and still does not hand the
  next stage the call's own frames in each step, so that 3.6's rule is not sufficient.
- The chain's entries with controls costing an existing chain anything: a byte of its state or
  workspace, or an instruction of a call that has no control, by the ratchet.
- MSVC unable to build the entries in C++17.
- The generator of 6.3 unable to write its tables as the same text on two hosts in the pinned
  environment.
- The measurement at step 3's opening (S71) not bearing out the fit: `g` by `tan` in the
  stage's type costing no more than `g` by the fit, in `float`, on the M4F, the M33 or the M55.
  S31 chose the fit on the sketch's counts, and the maintainer chooses again on that run's. On
  the M4 without an FPU and on Hexagon the run is read and recorded and stops nothing: the
  sketch already has the fit the cheaper of the two there (7.3).
- The Promise of 6.6 broken: a steady corner inside a range a fixed-point `make()` accepted at
  which a state or a joint is at its limit under an input within full scale, or at which the
  sum `make()` itself counts is past the limit. It is worded by the Promise and not by the
  margin (S69): a sum above the count's largest raised by the margin stops nothing where the
  design stands far under its limit. The battery looks for it as the model's search does: for
  each design of the model's `promise`, in q31 and q15, every accepted range between corners
  1,920 to the octave, and `make()` at each corner inside. The model's own search met this stop
  once on paper, in q15 at a margin of 1/32 (6.6), and the margin is 1/16 for it (S75).
- A moving control under which the kernel does not saturate and return: a state that wraps, or
  that does not come back once the control is held. That a moving control reaches the limit is
  the Limit of 6.6 and stops nothing.
- A ranged `make()` costing more on a target than the largest call the harness records today
  by a factor the maintainer has not seen: step 3's `callmax_design` rows are read by him
  before the card states them (S63).
- The library's stage, measured by CI, costing more a frame with a control by the fit than in
  one long ramp, at 1, 2 or 8 channels on the M4F, the M33 or the M55, in `float` or in q31, by
  more than two images of one filter differ by (7). The control is the slow one, and the fast
  one in q31. The skeleton's does not (7.4), with what its counts leave out. On the M4 without
  an FPU and on Hexagon the sketch already has a control the dearer in one format each (7.4),
  so there the counts are recorded and stop nothing; and q15 has no ramp workload to compare
  with, so its rows are recorded.
