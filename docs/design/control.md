<!-- Copyright 2026 Timothy Place -->

# Controls and events: their design

**An outline.** This is the shape of the design of a *control*, a signal a stage reads beside its
audio, and of *events*, the things a design cannot say happened. `PLAN.md` section 13 leaves both
open, and the trial found the need for them (`trial/README.md`, T1 and T2). The first stage to use
them is `svf`, whose cutoff at signal rate waits on them (`docs/design/svf.md` 14.4).

Section 1 is what the maintainer settled with the author on 2026-12-08, before anything was
written: S1 to S11 in discussion, and S12 to S24 in answer to the questions this outline first put
to him. Sections 2 to 8 list what each will say once filled in, and section 9 holds the questions
the filled document puts to him, none of which is open now. Filled in, it is audited,
as `svf.md` was, and then he decides it as one decision of `PLAN.md` section 1, numbered when it
lands. Where this document and `PLAN.md` disagree, `PLAN.md` is right.

Each number the filled document quotes will come from a throwaway sketch,
`docs/sketches/control/`, and be quoted with the command that prints it. The numbers in this
outline are arithmetic, each given with its formula.


## 1. What was settled on 2026-12-08

| | Settled |
|---|---|
| S1 | The motivating case is signals: an oscillator's FM and sync, a filter's frequency moved by a signal, a compressor's side chain. Events are in scope too: a design is a value, so it cannot say that something happened (T1). |
| S2 | A discrete event (a MIDI message, an envelope's trigger) is applied between calls, on the thread that runs the chain. A host that wants an event at frame k of a call splits the call at k. Every stage gives the same bits however its input is divided into calls (CAT-STAGE-012), so the split is exact, and a call carries no events. |
| S3 | MIDI from a UART is part of the plan, as a later milestone of this work (section 8). |
| S4 | A control is mono: one value a frame drives every channel of its stage. Nothing modulates a stage's channels differently. A key is audio, not a control, and is a later part of this work (section 8). |
| S5 | A control is a real number in a stated unit, and means the same in every format. The format sets only its range and its step. |
| S6 | A control is absolute: it is the parameter itself, not a modulation around the design's value. A base, a depth and a law are built upstream, in the chain that makes the control, from what catenae has. |
| S7 | A frequency is a fraction of Nyquist, c = 2f/fs, on [-1, 1). A negative one is through-zero FM. In every fixed-point stage it is q31, whatever the audio's format: q15's step is fs/65536, which is 23 cents at 55 Hz at 48 kHz. Its q31 word is a 32-bit phase increment, f/fs · 2^32, bit for bit. |
| S8 | A gain is linear. In fixed point it is Q4.27, as `gain`'s level is: ±16, up to +24.08 dB, signed for ring modulation. In `float` and `double` it is any value. |
| S9 | An exponential law is in octaves below Nyquist, o = log2 c, converted to a frequency by one stage, so every stage that takes a frequency takes one unit. In fixed point octaves are Q7.24, the log domain's word, ±128 octaves. The conversion rounds its result to q31. Q4.27's ±16 octaves were refused: 0.1 Hz at 48 kHz is log2(24000 / 0.1) = 17.9 octaves below Nyquist. |
| S10 | The log domain's word, called Q8.24, is a sign, 7 integer and 24 fraction bits: Q7.24 by the count `q4_27` uses. It is renamed (commit b6fdf25), and no bit moved. |
| S11 | The MIDI queue carries Universal MIDI Packets, MIDI 2.0's format (M2-104-UM). A UART carries MIDI 1.0's byte stream, the only MIDI specified over one, so its parser turns those bytes into packets; USB MIDI 2.0, a network session or a host's own packets enter the same queue. A packet is 32 to 128 bits, so a queue of fixed capacity holds any message, SysEx in 64-bit pieces. |
| S12 | A control's unit is a tag in its port's type (Q1). When a chain's type is formed it proves that a frequency goes only where a frequency is taken, as it proves an audio joint's format. The octave stage's input is tagged octaves and its output a frequency. |
| S13 | The chain's call names each control by the stage it drives, `named<Name, Stage>` (Q2): `process(state, workspace, in, out, control<cutoff>(span), ...)`, in any order. A control that is missing, extra or given twice does not compile. |
| S14 | A stage that takes a control computes what the control determines once a frame, for all its channels, as `svf<S, Ch, Sections>` computes a ramp's rows today. Its cost a frame grows with its channel count only by the filtering. The ratchet measures `svf` with a control at 1, 2 and 8 channels. |
| S15 | Which combinators carry a control (Q3). `named` does: it is how a control is addressed. `emit` and `inject` carry a generator's (S24). `planar_section` and `parallel` refuse a stage with a control when the chain's type is formed, the message pointing to the stage's own channel count: inside them its coefficients would be computed once a channel, or its groups of channels given different controls (S4, S14). `steady` carries one to a stage ahead of its block stage, which sees the call's own frames undelayed, so the control is sliced with the audio; a stage after `steady` is reached by section 3's rule. A stage after the block stage inside `steady`, or inside an STFT region, is refused: a control there would need a FIFO of its own and a rule reducing it to one value a block or a hop, which nothing yet asks for. |
| S16 | A phase is in half-cycles on [-1, 1) (Q4): π radians, one cycle the whole range, which wraps. It matches a frequency's unit, a fraction of Nyquist being π radians a frame, and its q31 word is a 32-bit phase accumulator's, bit for bit, as a frequency's word is its increment. |
| S17 | A delay's time takes its unit when section 13's delay whose length is set at run time is designed (Q4), since the unit depends on whether its longest delay is a constant of its type. |
| S18 | The stage from octaves to a frequency is `octaves_to_frequency` (Q5), so a chain reads as what it does: `lfo \| gain \| offset \| octaves_to_frequency \| filter`. |
| S19 | A frequency control sets a shelf's corner, as it sets every other response's (Q6). The stage applies √A from the design's gain (`svf.md` 3.1), a multiply a frame. |
| S20 | In fixed point a spec names the lowest and highest frequency its control will reach (Q7). `make()` counts its sums over that range and accepts or refuses it, the design carries it, and the stage clamps the control to it. |
| S21 | `k` and the mixes ramp to a new design over its `ramp_frames` while a control sets `g` every frame (Q8), so a change of Q or of response under modulation does not click. |
| S22 | A MIDI packet from the UART is applied one block after its stamp (Q9): no jitter, and a block's latency, 64 frames being 1.33 ms at 48 kHz. |
| S23 | A MIDI 1.0 message from the UART is translated into the MIDI 2.0 protocol on arrival, by M2-104-UM's rules (Q10), so every stage reads one protocol, its controllers and pitch bend 32-bit values that a q31 control takes without loss. |
| S24 | D55, the generators' contract, is still proposed. This design proposes its amendment, a generator that declares a control port, and the maintainer decides D55's shape and the amendment together when he decides this design. |

Three of T2's four costs fall to these: a control has its own format (S5, S7, S8); it is a port
of its own, so the audio stays in place; and it carries no hertz, so a design holds no rate. Its
fourth, interleaving a host's control with the audio, goes with the extra channel. And a mono
control on a stage of many channels computes its coefficients once a frame (S14), which is T12.


## 2. Scope and sources

**In.** The control port: what a stage declares, what the chain's call takes, and where a control
may enter a chain. The convention for an event between calls. `q7_24` as a public format beside
`q4_27`. The stage that turns octaves into a frequency. `svf`'s cutoff at signal rate, the first
stage to take a control. And the harness's rows, an example, the C ABI's section, a notebook and
a guide page, as for every milestone.

**Later in the plan** (section 8). The key, as a side port of audio. The UART's MIDI queue. An
oscillator's FM and sync, once D55 is accepted. A delay's time at signal rate, once section 13's
delay whose length is set at run time is designed.

**Out.** A run-time graph (`PLAN.md` section 2). A control at a rate other than its stage's
input. A control of more than one channel. Events inside a call.

**Sources.** Each is read before it is cited, and one that is not read is not cited:
- M. Puckette, *The Theory and Technique of Electronic Music* (2007), chapter 3: control
  streams, events and their quantization to blocks, audio signals used as control.
- E. Brandt, "Hard sync without aliasing" (ICMC 2001): why sync is carried as the master's
  phase rather than a pulse.
- The MIDI 1.0 Detailed Specification: the UART's byte stream, which section 8's parser reads.
- MIDI Association and AMEI, M2-104-UM, *Universal MIDI Packet (UMP) Format and MIDI 2.0
  Protocol*, version 1.1.2 (2023): the packets section 8's queue carries, the translation from
  MIDI 1.0's messages, and the jitter-reduction timestamps S22's stamp may lean on.
- A. Simper (2013), and V. Zavalishin, *The Art of VA Filter Design* (2020), chapters 3 and 4:
  the filter while `g` moves. These are `svf.md`'s.
- L. N. Trefethen, *Approximation Theory and Approximation Practice* (2013): the exp2
  polynomial. This is the log domain's.


## 3. The control port

1. **What a stage declares.** A `control_port`: one channel, its sample type and its unit, a tag
   (S12). `run` receives the control's span beside its input and output. The tags, how a stage
   that makes a control declares its output's, and what a joint proves of them.
2. **The chain's call.** `process(state&, workspace&, in, out, ...)` takes each control by the
   name of its stage (`named<Name, Stage>`, CAT-NAMED-001 to 003), in any order (S13). The chain
   works a block at a time (64 frames, or `with_block<N>`), so it slices each control with the
   audio. What a missing, extra or repeated control's error says.
3. **Where a control may enter.** It is given frame for frame with the call's input. So every
   stage before the one it drives must be frame-synchronous and 1:1, checked when the chain's
   type is formed. `up2` is frame-synchronous at 2:1, and is refused before a control.
4. **Once a frame.** The promise of S14, as a requirement of the stage contract, and how the
   ratchet's three channel counts pin it.
5. **Alignment.** A control lines up with the call's frames, not with the audio as the stages
   before it delayed it. The card says so, with their latency, which a caller adds to the
   control to line it up with the content.
6. **Combinators.** S15, worked through: `named`, `emit` and `inject` carrying a control,
   `planar_section` and `parallel` refusing one and their message, and `steady` slicing one to the
   stages ahead of its block stage and refusing it behind, with the compile-fail case of each.
7. **The generic harness.** What it checks of a stage with a control: any chunking with a control
   that moves, and a constant control against the stage designed at that value.
8. **The C ABI.** A control in the manifest's rows (`PLAN.md` 7.5).


## 4. Events between calls

1. **The convention.** An event is a member of the configuration that acts on the state:
   `const noexcept`, bounded, called on the thread that runs the chain between calls, taking
   effect from the next frame. Inside a chain its state is reached by the stage's name or type
   (`stage_state`, CAT-CHAIN-016).
2. **A promise for the stage contract.** An event applied at frame k, the call split there, gives
   the same bits however the rest of the input is divided into calls.
3. **A design and an event.** `set_design` keeps its meaning: a value that is ramped to, where
   the same value again changes nothing. An event is what a value cannot say: a trigger, a note
   that begins, a phase set back to zero.
4. **The price of exactness.** Each split costs one more call of the chain, measured in section 7.
5. **Not here.** An event from another thread. It needs a queue that loses nothing, which the
   mailbox is not: it keeps only the newest value (D44). That is section 8's.


## 5. Units, and octaves to a frequency

1. **The units.** Frequency, c = 2f/fs, q31. Gain, linear, Q4.27. Octaves, log2 c, Q7.24. A
   phase, for sync, in half-cycles on [-1, 1), q31 (S16). A delay's time waits on its delay
   (S17).
2. **`q7_24` as a public format** in `sample_format.h`, beside `q4_27`. It is an addition to a
   contract header, so it is part of the decision.
3. **`octaves_to_frequency`** (S18). Its error, the log domain's exp2 rounded to q31, measured
   over the whole range. Its cost a frame. What it does with o at or
   above 0 (the largest frequency) and below q31's smallest step (1.1e-5 Hz at 48 kHz).
4. **The resolution.** Each format's step at each frequency, printed by the sketch:

| At 48 kHz | q15's step, fs/65536 = 0.73 Hz | q31's step, fs/2^32 = 1.1e-5 Hz |
|---|--:|--:|
| 440 Hz | 2.9 cents | 4.4e-5 cents |
| 55 Hz | 22.9 cents | 3.5e-4 cents |
| 20 Hz | 62.3 cents | 9.7e-4 cents |
| 0.1 Hz | none | 0.19 cents |


## 6. The first stage to take a control: `svf`'s cutoff

1. **What the control replaces.** `g`. The design keeps `k` and the mixes. A shelf's control
   is its corner, and the stage takes `g` over or times √A (`svf.md` 3.1, S19).
2. **How `g` follows c.** `g` = tan(πc/2) a frame, by `tan` in the stage's type, or by one fit
   over c that `tools/tablegen` writes for every rate. This is 14.4's measurement. Beside it, a
   fit over octaves directly, against the octave stage and a fit over c.
3. **The bounds.** The designer's frequency bounds (`svf.md` 5.2) clamp c. The dead band below a
   `float` stage's DC (2.2) is what a slow control has to stay above.
4. **Fixed point.** `make()`'s count cannot run every frame. So a spec names the range of
   frequency the control will reach, `make()` accepts the design over it, and the stage clamps
   to it (S20): how the count runs over a range, and what it costs. The reciprocal (`svf.md` 10.4) takes two
   Newton steps while `d` moves less than 1/256 a frame, and the quotient otherwise, so a fast
   control costs a division a section a frame, and Hexagon has no divide instruction.
5. **A ramp and a control at once.** `k` and the mixes ramp to a new design while the control
   sets `g` (S21): the rows a frame then computes, and the states under both.
6. **What `svf.md` says of it.** Its 14.4 then points here, and its fourth pull request is this
   document's second (section 10).


## 7. What the sketch measures

On the M4, M4F, M33 and M55 under QEMU, and Hexagon, by the ratchet's count:

1. A chain's cost a call, which is the price of splitting a call at an event.
2. A control port against today's form, a control as one more channel of the audio port (T2).
3. `g` from c: `tan`, a fit over c, a fit over octaves. And the octave stage's exp2 to q31.
4. `svf` with a control: its cost a frame and a section at 1, 2 and 8 channels (S14), and its
   states under the hardest controls, as `svf.md` 8.4 measured them under the hardest designs,
   with `g` moving every frame.


## 8. Later parts of the plan

1. **The key, a side port of audio.** Its own channel count, in the stage's own format. The
   compressor and the leveler keyed by it, which D59 left to `PLAN.md` 3.5. This is short of
   section 2's stage with two audio inputs. A key needs no port for the compressor alone: its
   detector reads each frame's largest magnitude, so max(|L|, |R|) gives the gain a stereo key
   would. The leveler weights and filters each channel before its mean square, so it needs one.
2. **The UART's MIDI queue.** A primitive beside the mailbox: ordered, losing nothing, of a fixed
   capacity, never waiting, its overflow counted. What it carries is a Universal MIDI Packet
   (S11), whatever the source. The UART's parser reads MIDI 1.0's bytes: running status,
   real-time bytes inside a message, and SysEx, which it cuts into 64-bit packets. It
   translates MIDI 1.0's messages into the MIDI 2.0 protocol (S23). Each packet is stamped in the
   audio's frames and applied one block after its stamp (S22). Its battery runs on the bare-metal legs, after
   `tests/bare_metal/interrupt.cpp`.
3. **Generators.** D55 amended so a generator may declare a control port, which makes T3's
   `vco` and `vco_driven` one type, decided with D55 (S24). An oscillator's FM, a frequency, and
   its sync, the master's phase in half-cycles (S16).
4. **A delay's time** at signal rate, once section 13's delay whose length is set at run time is
   designed.


## 9. Questions for the maintainer

None is open. The ten this outline asked (commit 7bb83ba) were answered on 2026-12-08: Q1 is
S12, Q2 S13, Q3 S14 and S15, Q4 S16 and S17, Q5 S18, Q6 S19, Q7 S20, Q8 S21, Q9 S22 and Q10 S23,
and when D55 is decided is S24. A question the filled document raises is put here, numbered from
Q11.


## 10. Pull requests, as a candidate

1. **The contract.** The control port, the event convention, `q7_24`, the octave stage, the
   harness's checks, their requirements, battery and contract pages, and the glossary's rows for
   *control*, *event* and *side port*.
2. **`svf`'s cutoff at signal rate**, which is CS's fourth.
3. **The generators' amendment** and an oscillator with FM and sync, D55 decided with this
   design (S24).
4. **The key.**
5. **The UART's MIDI queue.**

Each has its harness rows, example, C ABI section, notebook and guide page, as every milestone
has. `PLAN.md` section 10 gains this work's row when the maintainer decides it.
