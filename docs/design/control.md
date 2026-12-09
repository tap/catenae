<!-- Copyright 2026 Timothy Place -->

# Controls and events: their design

**Status: written out and its questions answered; not yet audited or decided.** This is the
design of a *control*, a signal a stage reads beside its audio, and of *events*, the things a
design cannot say happened.
`PLAN.md` section 13 leaves both open, and the trial found the need for them (`trial/README.md`,
T1 and T2). The first stage to use them is `svf`, whose cutoff at signal rate waits on them
(`docs/design/svf.md` 14.4).

Section 1 is what the maintainer settled with the author: on 2026-12-08, before anything was
written, S1 to S11 in discussion and S12 to S24 in answer to the questions the outline of this
document put to him (commit 7bb83ba); and on 2026-12-09, S25 to S34 in answer to the ten
questions writing it out raised (commit 5d4b1df, whose section 9 has each with what else could
have been done). Sections 2 to 8 are the design in the detail the work is written from. It is
audited next, as `svf.md` was, and then the maintainer decides it as one
decision of `PLAN.md` section 1, numbered when it lands. Where this document and `PLAN.md`
disagree, `PLAN.md` is right. Nothing here is built, and no contract header has changed.

Each number comes from a throwaway sketch, `docs/sketches/control/`, whose `README.md` gives
every command in full. In this document a name in parentheses is the command that prints the
number beside it:

| Written | The command |
|---|---|
| (`units`), or any other section of the model | `python3 docs/sketches/control/model.py units` |
| (`host_check`) | `build-control/host_check`, built as the sketch's `README.md` says |
| (`table`) | `python3 docs/sketches/control/table.py`, over `counts_<key>.json`, which `count.py` wrote under QEMU |

A count is of instructions (of packets on Hexagon) in a call of 64 frames, the mean of 200, on
the M4 without an FPU, the M4F, the M33, the M55 and Hexagon. The counts are the sketch's, of a
skeleton and not of the library's stage: no baseline is made from them.


## 1. What was settled, on 2026-12-08 and 2026-12-09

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
| S11 | The MIDI queue carries Universal MIDI Packets, MIDI 2.0's format (M2-104-UM). A UART carries MIDI 1.0's byte stream (M2-104-UM defines no transport of its own, and names 5-pin DIN only as a MIDI 1.0 byte-stream port), so its parser turns those bytes into packets; USB MIDI 2.0, a network session or a host's own packets enter the same queue. A packet is 32 to 128 bits, so a queue of fixed capacity holds any message, SysEx in 64-bit pieces. |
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
| S25 | A control's unit is stated at the call (Q11): `control<cutoff, unit::frequency>(c)`, which amends S13's form. It does not compile if the stage has no port of that unit, and it tells two controls of one stage apart. It proves that the call and the stage agree, not what the caller's buffer holds; S34 is where that proof becomes whole. |
| S26 | A plain signal of one channel joins a control input of its sample type (Q12): it becomes a control where a stage takes it as one. A port that states a unit joins only its own unit, or a plain input. So S18's chain compiles as written. |
| S27 | During a flush a control is held at its last value, and before any frame where the stage's design rests (Q13). `flush` takes no control, and a tail means what it means today. |
| S28 | A controlled `svf` is `svf<S, Ch, Sections, svf_control::frequency>`, a value template parameter as `biquad_overflow` is, `svf_control::none` the default (Q14). Today's stage keeps its type, bits and cost, and one design type serves both. |
| S29 | The spec names the control's range in its own unit, cycles per sample, as `lowest_frequency` and `highest_frequency` beside `frequency` (Q15), in every format. A control is a fraction of Nyquist, twice that, and the card and the guide's page say so once, where a reader meets both. |
| S30 | A controlled design reports its tails and its residue as the largest over its range, and its latency nominal at its own `frequency` with the deviation widened to cover the range (Q16). |
| S31 | `g` follows a control by the fit. A control that does not move is then not the designed filter bit for bit, which the card states as a Limit that a test pins (Q17). D58's designer and its pins do not move. |
| S32 | A control outside its range is clamped to it, and one that is not a number is taken as the range's lowest (Q18). |
| S33 | The library gives a chain that makes a control what S18's needs (Q19): `offset<S, Ch>`, a stage that adds its design's value, saturating in fixed point, and `gain` and `convert` in `q7_24`, in a pull request of their own. |
| S34 | A chain may hold the chain that makes its control (Q20): a combinator that runs a control chain a block at a time and hands its output to the stage it drives, so that the joint between them is in a type and no buffer passes through the caller's hands. It is part of this work and its last part, after everything section 10 lists before it. It is designed in a document of its own, audited and decided as this one is, and this work is not done until it has landed (8.5, and section 10's last step). |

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

**Last in this work, by a design of its own** (S34, 8.5). A chain that holds the chain that
makes its control.

**Out.** A run-time graph (`PLAN.md` section 2). A control at a rate other than its stage's
input. A control of more than one channel. Events inside a call.

**Sources.** Each was read before it is cited here, and each is cited only for what it says.
The copies read are named, since two are not the editions the outline named.

- M. Puckette, *The Theory and Technique of Electronic Music*, chapter 3, the online edition
  dated 2006-12-30 (its HTML has no page or section numbers, so sections are named by title).
  "Control": audio is computed in blocks, the control computations for a block are done ahead of
  it, and there is "a delay of B samples between logical time and the appearance of audio
  output". "Control streams": a control's time is a real number and is not quantized; what
  quantizes it is the conversion to audio, of which he gives three, the most recent value at
  each block, the nearest sample, and a fraction of a sample. "Audio signals as control": audio
  signals used "to control the production of other audio signals", by analog sequencing and
  sample-and-hold. It is cited for those three things: S2's block boundary and S22's block of
  latency are his first conversion, a call split at an event is his second, and S1's signals are
  his third section. He names no technique of smaller blocks, and this document claims none
  from him.
- E. Brandt, "Hard sync without aliasing", ICMC 2001 (the author's PDF, four pages). Section 1:
  in hard sync "whenever the master cycles around, it resets the phase of the slave
  oscillator". Sections 4.2 and 6.3: the output is made by placing a band-limited step where the
  slave's phase resets, at a fraction of a frame given as an offset into an oversampled table.
  It is cited for those. It does not say how the fraction is found from the master's phase;
  that is section 8's to design, and S16's reason for carrying the phase.
- MIDI Association and AMEI, M2-104-UM, *Universal MIDI Packet (UMP) Format and MIDI 2.0
  Protocol*, version 1.1.1 (2023-07-19), the version read; the outline named 1.1.2, which was
  not. Section 2.1 and its Table 4: a packet is one to four 32-bit words, its size fixed by its
  message type. Section 7.7: SysEx in 64-bit packets of up to six bytes each. Section 7.2.2:
  jitter-reduction timestamps, 16 bits in ticks of 1/31250 s, negotiated, and not translatable
  to a MIDI 1.0 byte stream. Appendix D.3: the translation from MIDI 1.0's messages, which a
  compliant device follows by default. Section 1.3: the format is "transport-independent", and
  each transport has a specification of its own; 5-pin DIN appears only as a MIDI 1.0
  byte-stream port (section 6.2).
- `svf.md`'s sources (Simper 2013; Zavalishin 2020, chapters 3 and 4) and the log domain's
  (Trefethen 2013) are cited there for the filter while `g` moves and for the exp2 polynomial.
  This document leans on what those two documents established, by their section or requirement.

**Not yet read, so not cited.** The MIDI 1.0 Detailed Specification, whose byte stream section
8's parser reads: it is read when that part is designed.


## 3. The control port

### 3.1 A unit, and a port that carries one

A control is one channel of numbers, one a frame, in a stated unit (S4, S5). Its unit is a type
(S12), in a new public header, `catenae/unit.h`, which `catenae/stage.h` brings:

```cpp
namespace unit {
struct frequency; // a fraction of Nyquist, c = 2 f / fs, on [-1, 1)        q31 in fixed point
struct octaves;   // octaves about Nyquist, o = log2 c, 0 at Nyquist        Q7.24
struct level;     // a linear factor                                        Q4.27
struct phase;     // half-cycles, on [-1, 1), wrapping                      q31
} // namespace unit

template <typename S, typename Unit>
struct control_port {
    using sample_type = control_format_t<S, Unit>; // S in float and double; else the unit's format
    using unit_type   = Unit;
    static constexpr std::size_t channels = 1;
    static constexpr signal_kind kind     = signal_kind::control;
};
```

`S` is the stage's sample type. A `float` stage's control is `float` and a `double` stage's is
`double`; every fixed-point stage's control is the unit's own format, whatever the audio's (S7):
`svf<q15, 2, 2>` takes its frequency in q31. A unit is never made, only named, as a `named`
stage's name is. The tag for S8's unit is `level` and not `gain`: the glossary's *level* is the
linear factor, and `gain` is the stage. A delay's time has no tag yet (S17).

`signal_kind` gains `control`. A port with no unit, `port<S, Ch, L>`, is what it is today.

### 3.2 What a stage declares

A stage that takes no control declares nothing new, and no existing stage changes. A stage that
takes one declares its control ports, in the order `run` takes them, and two forms of `run`:

```cpp
using controls = control_list<control_port<S, unit::frequency>>;

std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                span<const control_value> frequency) const noexcept; // one value a frame of in
std::size_t run(state& st, workspace& ws, span<const value_type> in,
                span<value_type> out) const noexcept;                    // every control held (3.6)
```

`stage_traits<T>::controls` is the list, empty where none is declared, and the traits refuse a
stage that declares a list without both forms of `run`, or with a control port of more than one
channel. Three more rules, each checked when the traits are formed:

- A stage with a control is frame-synchronous (`input_group` 1), so a call's controls are used
  up with its input.
- A stage has at most one control of each unit. Two controls of one stage are then told apart
  by their units (an oscillator's FM is a frequency and its sync a phase), and nothing needs a
  second name. A stage that wants two of one unit needs a name on the port, which this design
  does not give; none is asked for.
- A control is read, never written: the span is of `const`, and the stage keeps nothing of it
  but what its own state holds.

A stage that *makes* a control declares the port as its output: `octaves_to_frequency`'s input is
`control_port<S, unit::octaves>` and its output `control_port<S, unit::frequency>` (5.3).

### 3.3 A joint between units

A joint is proven when a chain's type is formed, as an audio joint's format is (S12):

| Output | Input | The joint |
|---|---|---|
| a control port | a control port | compiles when the units and the sample types are the same |
| a port with no unit, of one channel | a control port | compiles when the sample types are the same (S26) |
| a control port | a port with no unit, of one channel | compiles when the sample types are the same: a control is a signal, and a meter or a `tap` may read it |
| a port of more than one channel | a control port | does not compile |

So `tone | gain | offset | octaves_to_frequency` compiles as S18 writes it, a plain signal
becoming octaves where a stage takes it as octaves; `octaves_to_frequency | octaves_to_frequency`
does not; and a stage that does not know units, a `gain` after `octaves_to_frequency`, gives a
plain signal again. The proof this buys is of the joints where both sides state a unit. It
does not cross a caller's buffer (S25), and a plain signal states none (S26); the joint between
a control chain and the stage it drives is proven when one chain holds both (S34).

### 3.4 The chain's call

The chain's entries take each control after the output, in any order (S13):

```cpp
using cutoff = named<struct cutoff_name, svf<float, 2, 2, svf_control::frequency>>;
auto strip   = gain<float, 2>{0.5f, 0} | cutoff{design} | gain<float, 2>{2.0f, 0};

std::array<float, 64> sweep; // one frequency for each frame of the call
count = strip.process(memory, in, out, control<cutoff, unit::frequency>(sweep));
```

`control<T, Unit>(c)` is a view of `c`, which is any container a span views, with the stage it
drives and its unit in its type. `T` finds the stage as `strip.stage<T>()` does (CAT-CHAIN-016):
by its name, or by its whole type where the chain has one stage of it. Each of these is refused
when the call is compiled, with a message that says which:

| The call | Its message |
|---|---|
| gives no control for a control port of the chain | `catenae: a stage of this chain takes a control the call does not give` |
| gives a control for a stage the chain does not hold, or holds twice by that type | `catenae: a control names a stage this chain does not have once` |
| gives a control whose unit the stage has no port of | `catenae: a control's unit is not one its stage takes` |
| gives one control twice | `catenae: a control is given twice` |
| gives a container of another value type | `catenae: a control's values are its port's sample type` |

The unit at the call is S25, which amends S13's `control<cutoff>(span)`: a caller's span has no
unit, and without one at the call no type would see a frequency meet a frequency.

A chain with no control keeps today's entries and nothing else; a chain with one has no entry
without controls, so forgetting one does not compile. Every entry that exists takes the
controls: over spans, over `memory`, over the caller's containers (CAT-CHAIN-019), and the fixed
block (CAT-CHAIN-015), where a control that is a `std::array` or a fixed span has its length in
its type and a wrong one does not compile.

**The boundary check.** A control whose length is in no type is checked where the caller's
buffers enter, in every build: it holds exactly one value for each frame of the input, or
`check_failed(check::control_length)`, a new boundary code, 10. Exactly, and not at least: a
longer control is as likely a mistake as a shorter one.

**How it runs.** `chain_body::run` works a block at a time (64 frames, or `with_block<N>`), and
hands each stage's step the same frames of each of its controls, `control.subspan(done, piece)`.
Nothing is copied, and the chain's state and workspace gain nothing. A stage's controls are
found by its position, a constant of the chain's type, so the names cost no instruction: the
sketch counts a control passed beside the audio against one carried as an extra channel of it,
and the two are within 1.2 % of each other on every target (7.2).

### 3.5 Where a control may enter

A control is given frame for frame with the call's input. So the frames a stage sees in one step
must be the call's own, which holds exactly when every stage before it is frame-synchronous and
has a ratio of 1. That is checked when the chain's type is formed, over the chain's leaves
(`leaves_of`, which reads through a chain inside a chain):

```
catenae: a stage that takes a control follows only frame-synchronous stages of ratio 1
```

`up2` is frame-synchronous at 2:1 and is refused before a control; a `delay` is not, and its
latency is 3.7's matter. Nothing is asked of the stages after.

### 3.6 A control during a flush

`flush` takes no control. It feeds the chain zeros to push its tails out, and a stage with a
control runs them by its second form of `run`: every control held where the last frame left it,
or, before any frame, where the stage's design rests (for `svf`, the design's own frequency).
The tail a controlled stage reports is then a steady stage's, which is what a tail has always
meant (S27).

### 3.7 Alignment

A control lines up with the call's frames, not with the audio as the stages before it delayed
it. A `fir` of latency 31 ahead of a filter means the filter's control at frame n meets the
audio the chain took in at frame n - 31. The chain does not delay a control to make up for it:
it has no state for that, and a caller who makes the control knows what it should line up with.
The chain's card gains the number a caller needs, the latency of the stages ahead of each
control, by the same sums its own latency is made of (`chain_latency_before<T>`, a constant).

### 3.8 Once a frame

What a control determines is computed once a frame, for every channel (S14). It is a
requirement of the stage contract, a Promise: *WHEN a stage of more than one channel runs a
frame THEN what its controls determine is computed once, and its work a channel is its work
with a design that does not move, done a frame at a time*. The ratchet's rows at 1, 2 and 8
channels are how it is seen: a baseline each, and the growth from one to the next is the
filtering's. The sketch's skeleton meets it: by `tan`, the most expensive way to `g`, a control
adds 85.3 instructions a frame to the steady filter at one channel and 81.1 at two on the M4F
(`table`, 5). What it also shows is that the filtering itself costs more a channel a frame at a
time than a channel at a time, as today's ramp does (7.4).

### 3.9 The combinators

S15, with the case that pins each. `tests/compile_fail/` gains a case for each refusal, and its
control compiles in the ordinary build.

| | A stage with a control inside it | The message, or the test |
|---|---|---|
| `named` | carried: it is the stage, and how a control is addressed | the chain's battery |
| a chain inside a chain | carried: the call names the stage wherever it is | the chain's battery |
| `emit`, `inject` | carry a generator's, passed to `generate` (8.3, with D55) | with the generators' part |
| `steady`, ahead of its block stage | carried: those stages see the call's own frames, `k_piece` at a time, and the control is sliced with them | `steady`'s battery |
| `steady`, at or after its block stage | refused | `catenae: steady<> carries a control only to a stage ahead of its block stage` |
| `parallel` | refused | `catenae: parallel<> carries no control: give the stage the branches' channels` |
| `planar_section` | refused | `catenae: planar_section<> carries no control: give the stage the port's channels` |
| an STFT region | refused | by 3.5's rule: `stft` is not frame-synchronous |

A stage after a `steady` in the outer chain is reached by 3.5's rule, `steady` being
frame-synchronous at its ratio from outside.

### 3.10 The generic harness

`tests/support/catenae_test/harness.h` gains what it checks of any stage with a control, run
for each such stage as the stage contract's checks are:

1. **Any chunking** (CAT-STAGE-012, extended): an input and controls that move every frame,
   divided into calls of any sizes, 0 included, give the same bits.
2. **A control that does not move**: against the stage designed at that value, within the bound
   the stage's card states, which is zero for a stage that promises the same bits (6.8).
3. **A held control**: the second form of `run` gives the bits of the first with every control
   repeating its last value.
4. **A control outside its range, or not a number**: the output is finite, and is the output for
   the control clamped as the card says, bit for bit.
5. **A reset** ignores the storage's contents with a control as without (CAT-STAGE's own check,
   run with controls).

### 3.11 The C ABI

The manifest (`PLAN.md` 7.5, `capi/catenae_manifest.h`) gains a seventh kind of row:

```
C(name, control, value type)      a control of entry `name`, one value a frame
```

An entry's `process` in the C header then takes one `const <value type>*` more for each `C` row
of that entry, in the rows' order, each of as many values as the call has frames. The boundary
check is the C++ entry's. No existing section changes, so `capi/exports.txt` moves only by the
new section's exports.


## 4. Events between calls

### 4.1 The convention

An event is a member function of a stage's configuration that acts on its state: `const
noexcept`, bounded, allocating nothing, called on the thread that runs the chain, between calls.
It takes effect from the next frame the stage runs.

```cpp
struct envelope {                                   // a stage of the reader's own
    void trigger(state& st) const noexcept;         // an event: what a design cannot say
};

strip.stage<env>().trigger(stage_state<env>(memory.state));
```

Inside a chain the stage and its state are reached by name or type, as they are today
(CAT-CHAIN-016). No new mechanism is added: an event is a convention, a requirement and a check.
A design and an event stay apart. `set_design` keeps its meaning, a value that is ramped to,
where the same value again changes nothing. An event is what a value cannot say: a trigger, a
note that begins, a phase set back to zero (T1).

### 4.2 The promise

The stage contract gains a Promise: *WHEN an event is applied after frame k of an input, the
call split there, THEN the output is the same bits however the frames before k and the frames
after it are divided into calls.* With CAT-STAGE-012 it makes S2 exact: a host that wants an
event at frame k splits its call at k, and the result does not depend on the host's block size.
The generic harness checks it for any stage that declares an event, by a list the stage's test
gives it.

### 4.3 The price of exactness

Each split is one more call of the chain. Measured on two chains of `float` stereo stages, 64
frames in one call against the same frames in two calls of 17 and 47 (`table`, 1 and 8):

| The split adds | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|
| `gain \| svf \| gain`, instructions | 381 | 374 | 441 | 1,406 |
| as a share of the whole call | 8.3 % | 8.1 % | 9.4 % | 39.2 % |
| six stages (two `svf`, four `gain`), instructions | 1,287 | 1,265 | 1,471 | 2,606 |
| as a share of the whole call | 14.1 % | 13.8 % | 15.7 % | 36.4 % |

So an event at an exact frame costs a call's fixed work, about 125 to 245 instructions a stage
on the Cortex-M cores, and on Hexagon two to four times that in packets, where a call's fixed
work is a larger share of 64 frames. A host that takes its events at the block's edge pays nothing,
which is what S22 does with MIDI.

### 4.4 Not here

An event from another thread. It needs a queue that loses nothing, which the mailbox is not: it
keeps only the newest value (D44). That is 8.2's.


## 5. Units, and octaves to a frequency

### 5.1 The units and their steps

| Unit | Its number | In fixed point | Its step (`units`) |
|---|---|---|---|
| `frequency` | c = 2f/fs, on [-1, 1) | q31 | fs/2^32: 1.118e-05 Hz at 48 kHz |
| `octaves` | o = log2 c, 0 at Nyquist | Q7.24, ±128 octaves | 2^-24 octave, 7.15e-05 cents |
| `level` | a linear factor | Q4.27, ±16, to +24.08 dB | 2^-27: 6.5e-08 dB at unity, 6.5e-05 dB at -60 dB |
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
and 24 fraction bits, the log domain's word (S10). It is an addition to a contract header, so it
is part of the decision. `fixed<std::int32_t, 24>` is a sample format already, by the template;
what is new is its name, and the stages that take it (S33).

### 5.3 `octaves_to_frequency`

`octaves_to_frequency<S>` (S18), `S` its input's type: `float`, `double` or `q7_24`. One
channel, one frame out for each frame in, no latency and no tail (`one_to_one_immediate`). Its
input is `control_port<S, unit::octaves>` and its output `control_port<S, unit::frequency>`,
which in fixed point is q31.

**In fixed point** it is the log domain's exp2 (`detail/log_domain.h`), its result rounded to
q31. Measured over 18 octaves below Nyquist, 400,000 random words and every word of the top
octave (`octaves`): within 14.34 of q31's last bit of 2^o, which as a pitch is within 1.0e-04
cents over the top 8 octaves and 0.11 cents over all 18, where the error is q31's own step. It
never falls as o rises, at any word of the top octave. Its ends:

| o | The word | |
|---|--:|---|
| 0 and above | 2,147,483,647 | the largest frequency, one step below Nyquist |
| -1 | 1,073,741,824 | a quarter of the rate, exactly |
| -31 | 1 | q31's one step |
| -32 | 1 | half a step, rounded up |
| -33 and below | 0 | |

The C++ skeleton gives the model's words at each of six octaves tried (`host_check`, `check`).

**In `float` and `double`** it is the same polynomial by Horner in the type, with no call into
the maths library: within 1.7e-04 cents of 2^o in `float` and 9.8e-06 in `double`, over the same
18 octaves (`octaves`). An o at or above 0 gives the largest value below 1; an o that is not a
number gives one that is not, and it is the stage that reads the frequency that decides what
that means (6.4).

**Its cost a frame** (`table`, 3):

| | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|
| `float`, by the polynomial | 39.2 | 38.2 | 38.3 | 26.4 |
| q31 from Q7.24, in integers | 63.2 | 62.2 | 73.2 | 19.6 |
| `float`, by the C library's `exp2f` | 273.1 | 277.1 | 39.1 | 138.2 |

The last row is what the polynomial is chosen over. This newlib builds `exp2f` on `powf` for the
M4F and the M33 (the disassembly shows the call), so it costs seven times there what it costs on
the M55.

**What it cannot say.** A negative frequency. Octaves are a logarithm, so through-zero FM (S7)
is built in frequency, by a `gain` and an `offset` of c itself.


## 6. The first stage to take a control: `svf`'s cutoff

### 6.1 Its type

```cpp
enum class svf_control : std::uint8_t { none, frequency };

template <typename S, std::size_t Ch, std::size_t Sections = 1,
          svf_control Control = svf_control::none>
class svf;
```

A value template parameter, as `biquad_overflow` is one (S28). `svf<S, Ch, Sections>` is today's
stage, unchanged in type, bits and cost. `svf<S, Ch, Sections, svf_control::frequency>` declares
`control_list<control_port<S, unit::frequency>>`, and is made from the same `svf_design<S,
Sections>`.

**What the control replaces.** `g`, and with it `a1` and `a2`. The design keeps `k` and the
mixes. A shelf's control is its corner (S19): the stage takes `g` times or over √A from the
design's gain (`svf.md` 3.1), one multiply a section a frame, the factor a word of the design.

### 6.2 The range, in the spec

`svf_spec<S>` gains two members, with their `with_` setters (CAT-STAGE-015):

```cpp
real lowest_frequency;  ///< the lowest corner a control reaches, cycles per sample; 0: the design's
real highest_frequency; ///< the highest; 0: the design's
```

In every format, not in fixed point alone: S20 asks for the range where `make()` must accept
over it, and a `float` design needs it too, for the tail and the latency it reports (6.7) and
for the clamp (6.4). Both left at zero, as an aggregate leaves them, mean the design's own
`frequency`: a controlled stage made from such a design clamps every control to that one corner
and does not move, which is safe and plain to hear. `make()` refuses a range outside the
designer's bounds (`svf_min_frequency`, `svf_max_frequency`), one whose lowest is above its
highest, and one that does not hold the design's own `frequency`, with `status::out_of_range`.

Their unit is the spec's, cycles per sample, beside `frequency`, and a control's is a fraction
of Nyquist, which is twice that (S29).

### 6.3 How `g` follows c

`g` = tan(πc/2). The stage computes it from each frame's c by a fit, with no call into the maths
library, as D58 keeps the audio path:

```
g = c R(c²) / ((1 - c)(1 + c)),    R(u) = tan(π√u / 2)(1 - u) / √u
```

`R` has no pole on [0, 1]: the tangent's pole at c = 1 is the division's, and `R`'s nearest is
at u = 9. So a polynomial in u of low degree holds it, and its error falls by about 34 a degree
(17 + √288, `double`). `tools/tablegen` writes its coefficients, interpolated at the Chebyshev
points of [0, 1], into `catenae/detail/tangent_tables.h`, one table for every rate, since c is
normalised. A frame's `g` is then `Sections` multiplies for the shelf's factor where there is
one, the polynomial, and one division; the tangent is computed once a frame, not once a section
or a channel.

**In `float`**, degree 5 (`tangent`, over the 370,303 floats tried from 0.0002 to 0.9998):

| | `g` against the true tangent of the float c |
|---|---|
| the fit, degree 3 | within 28.3 of 2^-24 of itself |
| the fit, degree 4 | 4.6 |
| the fit, degree 5 | 4.6, which is 4.8e-04 cents |
| the fit, degree 7 | 4.2 |
| `tan` in `float`, as the designer takes it | 3.3, which is 3.4e-04 cents |

Degree 5 is where the polynomial stops being the error: past it the rounding of the products and
the division is all that is left. The fit and `tan` give the same word at 39.6 % of those points
and are never further apart than 6.1 of 2^-24. At the top of the range, c = 0.9998, `g` is
3183.5 and one step of c moves it by 3.0e-04 of itself, so there the control's own step is a
thousand times the method's error.

**In `double`**, degree 11 (`double`, the fit made in mpmath at 40 digits): `g` within 3.3 of
2^-53 of the true tangent over 5,001 points, where the designer's `tan` in `double` is within
2.8. Degree 10 gives 3.9, and degree 8, 296.

**In fixed point**, c in q31 gives `g` in Q5.26 in integers: u = c² in Q0.32, `R` by Horner in
Q2.30 with each product floored, and one division of 64 bits by 32. At degree 5 over 299,989
words from 0.0002 to 0.98 (`tangent`): within 1.05 of Q5.26's last bit of the tangent up to a
quarter of the rate, where `g` is at most 1, and within 17.67 above it, which is 1.4e-08 of `g`
there. The largest word, at 0.98, is `g` = 31.821, below Q5.26's 32; the smallest, at 0.0002, is
21,082 steps, where one step is 0.08 cents. It never falls from one word of c to the next. The
C++ skeleton gives the model's words (`host_check`, `check`).

**What was tried and is not proposed.**

- *`tan` in the stage's type.* It is the designer's own word, so a `float` stage with a control
  that does not move would be the designed stage bit for bit (6.8). It costs 74.1 instructions a
  frame against the fit's 28.2 on the M4F, and 140.8 against 15.7 on Hexagon (7.3), it is a
  call into the maths library on the audio path, and fixed point cannot use it.
- *A fit over octaves*, so that a control in octaves needs no `octaves_to_frequency`. log2 `g` -
  o is flat far below Nyquist and has no bound at it. One polynomial to c = 0.98 misses by 1.7
  cents at degree 64; four pieces reach a thousandth of a cent at degrees 10, 7, 7 and 38, and
  still need an exp2 after (`tangent`). The octave stage and the fit over c are 67.4
  instructions a frame together in `float` on the M4F, and are two things a reader can check
  apart.
- *The control carrying `g` itself.* It is the cheapest (7.5), and it is not a unit: `g` is the
  tangent of a frequency, a number of this filter's form, and S7 gives every stage one unit for
  a frequency.

### 6.4 The clamp, and a control that is not a number

A frame's c is clamped to the design's range before anything is computed from it, by two
comparisons written so that a c that is not a number takes the range's lowest:
`c = !(c >= low) ? low : (c > high ? high : c)`. A negative frequency is below the range and
takes its lowest too: a filter has no through-zero. So no control makes a state that is not
finite, and the card's row is one sentence (S32). In fixed point the comparison is of words and
every word is a number.

The designer's bounds are the widest range, in cycles per sample: 1e-4 to 0.4999 in `float`,
1e-5 to 0.49999 in `double`, and 1e-4 to 0.49 in fixed point, where `g` stays below 32. A
`float` stage keeps the dead band its card states (CAT-SVF-006): a tone far under a DC is lost
at a low corner, and a control that takes the corner there takes the stage into it.

### 6.5 Fixed point

**What `make()` accepts.** `make()` counts sums of magnitudes at a design's one corner today and
refuses a design whose states or joints could pass their words (`svf.md` 10.5). It cannot run
every frame, so it runs over the range (S20). What the model shows of the sums across a range
(`range`):

- One section's state sum rises with its corner, all but: over 400 corners and seven Qs it is
  below the largest at any lower corner by at most 1.8 %. At Q 100 it is 127.3 full scales at
  1e-4 of the rate, 160 at 0.2, 200 at 0.25 and 4,054 at 0.49, against the limit of 180.
- A cascade's states are largest at the range's upper end in each of the 24 cascades tried. The
  joints of a high-pass, a notch, an all-pass and a peak are largest at its lower end.
- The largest over a range is above the larger of its two ends by at most 1.7 %.

So `make()` counts at the range's two ends and at two points to the octave between, and takes
the largest of each sum. Over 84 random ranges of half an octave to seven, a dense search of 120
corners finds a sum above that count's largest by at most 1.4 % (2.9 % at one point to the
octave, 1.1 % at four). It then compares what it counted, raised by 1/32, with the limits. The
1/32 is this document's proposal, a little over twice the 1.4 %, and the audit should press on
it. By the model's measure of a count's length, a design's tail to a millionth, the count over a
range costs at most 5.04 times its longest point's. That point can be long, as it is today: a
low-pass of Q 100 at 1e-4 of the rate is 4,513,930 frames, and one of Q 20 at 0.01 is 9,049
(`range`).

**What that acceptance is not.** It is of a filter at rest at each `g`, and a control moves `g`
every frame. With no input a moving `g` raises nothing: a frame changes `ic1² + ic2²` by
`4g(v0 v1 - k v1²)`, an identity in `g` (CAT-SVF-013), and the model's 200,000 frames of a new
`g` every frame grow it by nothing (`states`). With an input no bound is proven, as none is for
a moving design (CAT-SVF-015). What is measured, one section with an input within 1 (`states`,
the largest state in full scales):

| The control's range, of Nyquist | Q | Steady, at its worst `g` | The two ends by turns | Noise | A sine at fs/4 | `g` and the input chosen each frame to raise it |
|---|--:|--:|--:|--:|--:|--:|
| 0.0002 to 0.98 | 0.7071 | 34.7 | 11.1 | 2.9 | 2.2 | 33.7 |
| | 20 | 810.9 | 52.1 | 9.1 | 18.0 | 638.7 |
| | 100 | 4054.2 | 89.7 | 19.4 | 43.3 | 3191.2 |
| 0.01 to 0.5 | 0.7071 | 1.4 | 1.3 | 1.1 | 1.1 | 1.4 |
| | 20 | 40.0 | 9.8 | 7.1 | 8.2 | 37.6 |
| | 100 | 200.0 | 20.4 | 13.7 | 15.4 | 187.7 |
| 0.02 to 0.08 | 0.7071 | 1.1 | 0.6 | 0.5 | 0.5 | 1.1 |
| | 20 | 25.7 | 3.4 | 2.8 | 3.2 | 25.6 |
| | 100 | 128.4 | 5.9 | 4.4 | 6.0 | 128.1 |
| 0.2 to 0.8 | 0.7071 | 3.4 | 2.1 | 1.9 | 1.8 | 3.0 |
| | 20 | 83.8 | 16.7 | 11.4 | 11.7 | 77.3 |
| | 100 | 418.9 | 36.2 | 21.2 | 22.9 | 385.9 |

In none of the twelve does the hardest control the model can make pass the hardest steady `g` of
its range, which is what `make()` counts. Nothing shows that none can. Where one does, the
kernel saturates: a state stops at its limit, 180 full scales in q31 and Q4.27 and 45 in q15,
and comes back (CAT-SVF-026, CAT-SVF-027). The card states the table as a Limit with the test
that prints it, as CAT-SVF-015 does.

**The reciprocal.** A frame's `a1` is 1/(1 + g(g + k)), a section. The kernel's rule stands
(`svf.md` 10.4): two Newton steps from the frame before's where the divisor moved by less than
1/256 of itself, the quotient and one step otherwise. How fast a control may move for every
frame to take the two steps, in octaves a second at 48 kHz (`newton`):

| Q | 0.001 | 0.01 | 0.05 | 0.1 | 0.2 | 0.3 | 0.4 | 0.49 of the rate |
|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| 0.5 | 33,537 | 4,296 | 965 | 513 | 242 | 117 | 42 | 3 |
| 0.7071 | 43,623 | 5,824 | 1,199 | 587 | 250 | 115 | 40 | 3 |
| 10 | 47,999 | 35,793 | 3,979 | 1,161 | 288 | 105 | 35 | 3 |
| 100 | 47,999 | 47,932 | 4,906 | 1,282 | 294 | 104 | 35 | 3 |

A sine of 5 Hz over two octaves each way about 0.02 of the rate, a vibrato or a slow sweep,
takes the two steps at every frame, and so does one of 100 Hz over an octave each way. One of
1 kHz over an octave each way takes them at 37.5 % of frames about 0.02 and at 4.2 % about 0.2.
So a control at audio rate costs a division a section a frame, and near Nyquist any control
does. At one channel the sketch's fast control costs 17 to 30 instructions a section a frame
more than its slow one on the Cortex-M cores, and 118 packets on Hexagon, which has no divide
instruction (7.4).

**q15.** The control is q31 and `g` is the same Q5.26 word; the kernel is q15's, on its 32-bit
states. Its lowest corners keep the limit its card states (CAT-SVF-030).

### 6.6 A ramp and a control at once

`set_design` on a controlled stage ramps `k` and the mixes to the new design's over its
`ramp_frames`, by today's law, while the control sets `g` every frame (S21). The new design's
range takes effect at once: it is a clamp, and has nothing to ramp. The new design's own
`frequency` moves nothing while a control runs. In fixed point each design was accepted over its
own range, and the rows between two designs are no design, which is the ramp's limit today.

The ramp beside the control adds 23.1 instructions a frame in `float` and 69.2 in q31 on the M4F
at two channels and two sections (`table`, 6): it is the stepping of `k` and three mixes a
section, the reciprocal being computed every frame already.

### 6.7 What a controlled design reports

A design reports a latency, its deviation, two tails and a residue. Over a range each is taken
over the points `make()` counts at (6.5), in every format (S30):

- **The tails and the residue**: the largest at any of those points. A flush holds the control
  (3.6), so the stage is steady through its tail, somewhere in the range.
- **The latency**: nominal at the design's own `frequency`, its deviation widened to cover the
  range's two ends. A low-pass's delay at DC grows as its corner falls, so over a wide range the
  deviation is wide, and says so.

A control that is still moving when its input stops is covered by no tail. With no input nothing
grows (CAT-SVF-013), so the output only falls; how fast is the filter's at each frame's `g`.

### 6.8 What is promised, and the limits

Candidates for `requirements/svf.sdoc`, each with the test that pins it:

| | Kind | |
|---|---|---|
| Any chunking | Promise | The harness's first check (3.10), with a control that moves every frame. |
| A control that does not move | Limit | Against the stage designed at that corner (`host_check`, 20,000 stereo frames, two sections). In `float`: 36,365 of 40,000 values differ at 0.1 of the rate, by at most 2.38e-07, and 35,051 at 0.4, by at most 4.17e-07. In q31: none at 0.1; 37,814 at 0.4, by at most 25 of the last bit. In q15: none at 0.1. The fit's `g` and the designer's differ in their last bits (6.3), and the fit stands (S31). |
| Out of range, or not a number | Promise | 6.4. |
| Held through a flush | Promise | 3.6. |
| Once a frame | Promise | 3.8, by the ratchet's three channel counts. |
| The states under a control | Limit | 6.5's table. |
| A control at audio rate | Limit | The filter is then not a filter of one response: its output has components its input has not, at sums and differences of the two. Nothing is promised of them, and nothing band-limits them. |
| The dead band | Limit | CAT-SVF-006 stands, and a control can take the corner into it. |

### 6.9 What `svf.md` says of it

Its 14.4 then points here, and its fourth pull request is this document's third (section 10).


## 7. What the sketch measured

The skeleton is `docs/sketches/control/control_sketch.h`: the library's own kernel
(`detail/svf_kernel.h`) under a filter whose `g` a control sets every frame, the fit in `float`
and in integers, and the octave conversion. Before anything was counted it was checked on the
host (`host_check`): its words are the model's; with `tan` and a control that does not move it
is the library's designed `float` filter, no value of 40,000 differing at either corner tried;
and with a control that carries `g` itself it is the designed filter in `float`, q31 and q15.

The workloads are 200 calls of 64 frames, two sections, noise in. The slow control is a triangle
from 7 octaves below Nyquist to 2 and back in 19,200 frames, 25 octaves a second at 48 kHz. The
fast one is a sine of eight frames, an octave each way about 3 below. Each count below is
`table`'s. The M4 without an FPU runs `float` in software, so its `float` rows are left to
`table`'s own output; its fixed-point rows are within 5.1 % of the M4F's. Every fixed-point
workload prints one checksum on all five targets.

### 7.1 A call split in two

Section 4.3's table.

### 7.2 A control port against one more channel

T2's form carries a control as one more channel of the audio port, which the host interleaves
with the audio. Two channels of `float`, the control by the fit, instructions a call:

| | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|
| a control port | 6,234 | 6,298 | 7,193 | 5,393 |
| an extra channel, the interleaving counted | 6,297 | 6,236 | 7,200 | 5,330 |

The two cost the same, within 1.2 %. So the port is not chosen for its count. It is chosen for
what T2 found the extra channel costs a caller: the control in the audio's format and at the
audio's width, a port whose channel count is not the audio's, and a copy of every block to join
them.

### 7.3 `g` from c, and c from octaves, alone

Instructions a frame, the loop and the store counted:

| | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|
| `g` by `tanf` | 74.1 | 73.2 | 75.2 | 140.8 |
| `g` by the fit, `float` | 28.2 | 28.2 | 29.3 | 15.7 |
| `g` by the fit, q31 to Q5.26 | 102.4 | 102.3 | 113.2 | 132.4 |

The octave stage's are 5.3's table.

### 7.4 `svf` with a control, by channel count

Two sections, instructions a frame:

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
| q31, the slow control | 1 | 771.8 | 767.6 | 807.6 | 366.7 |
| | 2 | 1,237.5 | 1,245.2 | 1,311.2 | 508.7 |
| | 8 | 4,027.6 | 4,075.4 | 4,090.4 | 1,360.7 |
| q31, the fast control | 1 | 830.9 | 822.9 | 841.9 | 602.3 |
| | 2 | 1,287.0 | 1,295.6 | 1,345.0 | 744.3 |
| | 8 | 3,951.0 | 4,105.0 | 4,215.1 | 1,596.3 |
| q15, steady | 1 | 220.7 | 220.7 | 243.1 | 68.3 |
| | 2 | 434.1 | 434.0 | 482.3 | 112.6 |
| | 8 | 1,733.9 | 1,734.1 | 1,947.1 | 382.0 |
| q15, the slow control | 1 | 541.7 | 545.7 | 593.3 | 270.8 |
| | 2 | 821.0 | 821.0 | 897.9 | 323.8 |
| | 8 | 2,229.5 | 2,217.7 | 2,392.6 | 618.8 |

What it says:

- **A control costs less than a ramp does today**, at every channel count on the Cortex-M
  cores, in `float` and in q31: 62.8 against 93.8 at one channel of `float` on the M4F, 771.8
  against 858.9 in q31. The stage already does a ramp frame's work; a control replaces the
  stepping of five words a section by one fit. On Hexagon the fit and its division cost more
  than the stepping, and a control is 69.3 against the ramp's 56.4 in `float`, 366.7 against
  271.9 in q31.
- **Over the steady filter** a control by the fit adds 35.4 instructions a frame in `float` at
  one channel on the M4F, 332.1 in q31 and 321.0 in q15 (`table`, 5). In fixed point that is
  the fit, 102, and two sections' reciprocals and products.
- **What one more channel costs** (`table`, 7), a frame, from one channel to eight on the M4F:
  29.8 for the steady `float` filter, 42.8 with a control, 47.7 ramping; in q31 416.3, 465.1 and
  477.7; in q15 216.2 and 241.1. The steady filter runs a channel at a time with its
  coefficients in registers. A filter whose coefficients move runs a frame at a time across the
  channels, and pays for it: 13 instructions a channel a frame in `float` and 49 in q31 with a
  control, 18 and 61 with a ramp. So S14 holds as it is worded, what the control determines
  being computed once, and the growth a channel is the filtering's; but the filtering a frame at
  a time is not the steady filter's price. The card should say so.
- **The fast control** against the slow, at one channel: 59.1 instructions a frame more on the
  M4F, 55.3 on the M33 and 34.3 on the M55, and 235.6 packets on Hexagon, where the quotient is
  a loop. The two controls visit different corners as well, so this is the two workloads'
  difference and not the division's alone; at eight channels on the M4F the fast one is the
  cheaper by 76.6.

### 7.5 Two channels: `g` itself, and a ramp beside the control

Instructions a frame (`table`, 6):

| | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|
| `float`: a control carrying `g` itself, over the steady filter | 7.6 | 6.5 | 13.1 | 12.9 |
| `float`: a control by the fit, over the steady filter | 36.0 | 37.0 | 38.5 | 33.9 |
| q31: `g` itself, over the steady filter | 308.5 | 293.6 | 329.8 | 79.8 |
| q31: by the fit, over the steady filter | 396.8 | 376.6 | 414.6 | 204.1 |
| `float`: a ramp of `k` and the mixes beside the control adds | 23.1 | 21.1 | 23.2 | 4.0 |
| q31: the same | 69.2 | 76.1 | 82.0 | 12.3 |

So the frequency as the unit, over `g` itself, costs 28.4 instructions a frame in `float` and
88.3 in q31 on the M4F: the fit. That is the price of S7 for this stage, and 6.3 says why it is
paid.


## 8. Later parts of the plan

Each is designed when its turn comes. What is here is what this design must leave room for.

1. **The key, a side port of audio.** Its own channel count, in the stage's own format. The
   compressor and the leveler keyed by it, which D59 left to `PLAN.md` 3.5. This is short of
   `PLAN.md` section 2's stage with two audio inputs. A key needs no port for the compressor
   alone: its detector reads each frame's largest magnitude, so max(|L|, |R|) gives the gain a
   stereo key would. The leveler weights and filters each channel before its mean square, so it
   needs one. The call's form is 3.4's, a `key<T>(c)` beside `control<T, Unit>(c)`, and 3.5's
   rule places it.
2. **The UART's MIDI queue.** A primitive beside the mailbox: ordered, losing nothing, of a fixed
   capacity, never waiting, its overflow counted. What it carries is a Universal MIDI Packet
   (S11), whatever the source. The UART's parser reads MIDI 1.0's bytes: running status,
   real-time bytes inside a message, and SysEx, which it cuts into 64-bit packets of up to six
   bytes (M2-104-UM 7.7). It translates MIDI 1.0's messages into the MIDI 2.0 protocol (S23) by
   Appendix D.3: a velocity from 7 bits to 16, a controller from 7 to 32, pitch bend from 14 to
   32, a Note On of velocity 0 a Note Off, RPN and NRPN gathered from their four controllers
   into one message. Two things that appendix says shape the parser: the pair of controllers
   that make a 14-bit value in MIDI 1.0 "should not be merged", so each arrives as a controller
   of its own; and bank select is held until a program change carries it. Each packet is
   stamped in the audio's frames and applied one block after its stamp (S22). The
   specification's own jitter-reduction timestamps (7.2.2) are a sender's clock in ticks of
   1/31250 s, negotiated on a UMP transport, and cannot come from a byte stream: the UART's
   stamp is the receiver's own. Its battery runs on the bare-metal legs, after
   `tests/bare_metal/interrupt.cpp`.
3. **Generators.** D55 amended so a generator may declare control ports, which makes T3's `vco`
   and `vco_driven` one type, decided with D55 (S24): `generate` takes each control's span after
   its output, and `emit` and `inject` pass them through (3.9). An oscillator's FM is a
   frequency, which may be negative (S7). Its sync is the master's phase in half-cycles (S16):
   from the phase at a frame and at the frame before, the slave finds that the master wrapped
   and where between the two frames, and resets there. Brandt gives the band-limited step that
   is placed at that fraction of a frame; how the fraction is taken from the two phases is this
   part's to design and to measure.
4. **A delay's time** at signal rate, once section 13's delay whose length is set at run time is
   designed (S17).
5. **A chain that holds the chain that makes its control** (S34). The last part of this work,
   by a design document of its own. With the call's form a filter swept by an LFO is two chains,
   two memories and a buffer the host owns, sizes and carries between two calls a block, and
   the unit crosses that buffer unproven (S25). A combinator that holds both runs the control
   chain into its own workspace and hands the stage each block, as one object, one memory and
   one call, with the joint in a type. It is built on this design's port and on the stage's own
   `run`, so nothing here waits on it and nothing here is changed by it. What its document has
   to decide, none of it decided here:
   - *What feeds the control chain.* A generator needs nothing: an `emit` counts its input and
     never reads it. A control taken from the audio, an envelope follower moving a filter, forks
     the audio to the control chain and to the stage, which is `PLAN.md` section 13's stage with
     two audio inputs by another door. The document says whether it takes that case, and if so
     how it stands to that deferred design and to the key's side port, which is built before it.
   - *What it does in a flush.* S27 holds a control given at the call. A control chain inside
     could hold or run on, and the tail the chain reports depends on which.
   - *A control from the call and one from inside*, on one stage or on two stages of one chain.
   - *Its state and workspace*, a block of control for each stage it drives; where it may sit
     (`parallel`, `planar_section`, `steady`); events to the control chain, by name; its row in
     the C ABI; and what the generic harness checks of it.
   - *The pages it revises.* The example and the guide's page of `svf`'s cutoff are written in
     the call's form, and are written again in this one where it is the shorter.


## 9. Questions for the maintainer

None is open. The ten the outline asked (commit 7bb83ba) were answered on 2026-12-08: Q1 is S12,
Q2 S13, Q3 S14 and S15, Q4 S16 and S17, Q5 S18, Q6 S19, Q7 S20, Q8 S21, Q9 S22 and Q10 S23, and
when D55 is decided is S24. The ten that writing the design out raised (commit 5d4b1df, whose
section 9 has each with what else could have been done) were answered on 2026-12-09: Q11 is S25,
Q12 S26, Q13 S27, Q14 S28, Q15 S29, Q16 S30, Q17 S31, Q18 S32, Q19 S33 and Q20 S34. The first
nine were taken as the author recommended. Q20 was not: the author recommended leaving such a
combinator out of this work, and the maintainer put it in, last, by a document of its own.

Two names are the maintainer's to change without a question: the tag `unit::level` for S8's
linear gain (3.1), and `check::control_length` (3.4). A question the audit raises is put here,
numbered from Q21.


## 10. Pull requests, as a candidate

1. **The contract.** `catenae/unit.h` and `control_port`; what a stage declares and the traits
   that read it; the joint between units; the chain's entries, `control<T, Unit>`, the boundary
   check and the rule of where a control may enter; the combinators, each carrying or refusing;
   the event convention; the generic harness's checks; a fixture stage with a control and one
   with an event (`tests/fixtures/`); the compile-fail cases; the C ABI's row kind. Its
   requirements (`requirements/control.sdoc`, and what `stage.sdoc`, `chain.sdoc`, `steady.sdoc`,
   `parallel.sdoc` and `planar_section.sdoc` gain), the contract page `docs/contracts/control.md`,
   and the glossary's rows for *control*, *event* and *unit*.
2. **The units' stages.** `q7_24`; `octaves_to_frequency`; and, by S33, `offset`, with `gain`
   and `convert` in `q7_24`. Their ratchet rows and batteries.
3. **`svf`'s cutoff at signal rate**, which is CS's fourth: `tools/tablegen`'s tangent table,
   the stage, `make()` over a range, its battery in `catenae_tests_svf`, the ratchet's rows at
   1, 2 and 8 channels in `float`, q31 and q15, the probe, an example of a filter swept by an
   LFO, its C ABI section, notebook and guide page.
4. **The generators' amendment** and an oscillator with FM and sync, D55 decided with this
   design (S24).
5. **The key.**
6. **The UART's MIDI queue.**
7. **A chain that holds the chain that makes its control** (S34, 8.5). Not optional, and not a
   pull request yet: its first step is its own design document, `docs/design/`, written when
   the six above have landed, over what their examples show the call's form costs a reader. It
   is audited and decided as this document is, and its pull requests are that document's. This
   work's row in `PLAN.md` stays open until they have landed.

Each has its harness rows, example, C ABI section, notebook and guide page where a reader would
look for one, as every milestone has. `PLAN.md` section 10 gains this work's row when the
maintainer decides it, and section 13's entries for the control input and for events then point
at the decision.


## 11. What would stop the work

Any of these is reported to the maintainer, not worked around:

- A stage before a control that is frame-synchronous at ratio 1 and still does not hand the
  next stage the call's own frames in each step, so that 3.5's rule is not enough to slice a
  control.
- The chain's entries with controls costing an existing chain anything: a byte of its state or
  workspace, or an instruction of a call that has no control, by the ratchet.
- `tools/tablegen` unable to write the tangent's coefficients as the same text on every host.
- A fixed-point control found, by the battery, that takes a state past what `make()` counted
  over its range by more than the kernel's saturation was designed to catch and return from
  (CAT-SVF-027).
- A count over a range, at two points to the octave and raised by 1/32, accepting a design that
  a dense search refuses.
- The library's stage, measured by CI, costing a channel more than the ramp does today, which
  the skeleton does not (7.4).
