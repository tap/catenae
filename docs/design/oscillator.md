<!-- Copyright 2026 Timothy Place -->

# An oscillator with FM and sync, and the generators' amendment: their design

**Status: a draft, of 2026-12-10, revised the same day by the maintainer's answers to its
questions (section 8), and then by a skeleton of it in C++ that was checked against the model
and counted on the five keys (section 7). It is not decided as a whole, nothing of it is in the
library, and it has not been audited.** This is the design of the fourth step of the work on
controls and events (D61, `docs/design/control.md` section 10): the amendment by which a
generator may declare control ports (D55 as accepted with D61), and the first generator written
for it, an oscillator whose frequency is a signal and which a second oscillator can restart.
The trial found the need (`trial/README.md`, T2 and T3), and D61's 8.3 says what this step has
to design and to measure. What comes next is the maintainer's choice too: the skeleton, which
is done, then an audit, then the decision (section 11).

It is written over the contract as its first step built it: the branch `cc-contract` at
`8fe8949`, pull request 83, which has not reached `main`. Where this document and `PLAN.md`
disagree, `PLAN.md` is right; where it and `docs/design/control.md` disagree, that document is
right, since it is decided and this is not.

Section 1 lists what is settled already and binds this step. Sections 2 to 6 are the design,
each choice the maintainer made marked with its question's number, as (O3). Section 7 is what
the model measured, and what the skeleton found and counted. Section 8 is the questions as the
maintainer answered them, and what the answers and the skeleton leave to settle. Sections 9 to
11 are the pull requests as a candidate, what would stop the work, and what this draft has not
done.

Each number comes from a throwaway sketch, `docs/sketches/oscillator/`, whose `README.md` lists
its sections. In this document a name in parentheses is the section that prints the number
beside it:

| Written | The command |
|---|---|
| (`alias`), or any other section | `python3 docs/sketches/oscillator/model.py alias` |
| (`host_check`) | `build-oscillator/host_check build-oscillator/vectors.txt`, built and fed as the sketch's `README.md` says |
| (`table.py`, 4), a table by its number | `python3 docs/sketches/oscillator/table.py`, over the sketch's `counts_<key>.json` |
| (`double_probe.sh`), (`type_names.cpp`) | as the sketch's `README.md` has them |

The model needs numpy alone and runs whole in under a minute. A signal is measured over 65,536
frames at 48 kHz, a period of every tone it uses, so a harmonic falls on a bin and any other
line is an alias. *A line* below means one that is not a harmonic, below 20 kHz, in dB against
the largest harmonic, unless a sentence says otherwise.

**A count is the skeleton's.** `oscillator_sketch.h`, in `float`, was counted under QEMU with
the ratchet's plugin between the call markers: instructions a stereo frame, the mean over 200
calls of 64 frames, on the M4 without an FPU, the M4F, the M33 and the M55, and packets on
Hexagon. It is not the ratchet's and no baseline is made from it; the sketch's `README.md` says
what else to know when reading one. A count given with no key is the M4F's.


## 1. What is settled already

Rows of `docs/design/control.md` section 1, and D55, as they bind this step. Nothing here
reopens one.

| | Settled | What it means here |
|---|---|---|
| S4 | A control is mono: one value a frame drives every channel of its stage. | An oscillator writes the same sample on every channel, as `tone` does. |
| S6 | A control is absolute: the parameter itself. A base, a depth and a law are built upstream. | The frequency control is the frequency. Vibrato, drift, detune and bend are a chain that makes it, and the oscillator has no parameter for any of them. |
| S7, S50 | A frequency is a fraction of Nyquist, c = 2f/fs, on [-1, 1); a negative one is through-zero FM. Its q31 word is a 32-bit phase increment bit for bit. In `float` and `double` it may be exactly 1. | The control's word is what the phase gains in a frame. The card says what happens at 1. |
| S14, S51 | What a control determines is computed once a frame, for every channel, and a test pins it. | The oscillator computes one sample a frame and copies it. |
| S16 | A phase is in half-cycles on [-1, 1), wrapping; its q31 word is a 32-bit accumulator's. | Sync's control is the sync source's accumulator, read as a signed word. |
| S24, S42 | D55 is accepted with D61 and amended by it: a generator reads no audio and may declare control ports. The sentences the amendment replaces are listed in 8.3, and `generate` gets the held form. | Section 3. |
| S27 | During a flush a control is held at its last value, and before any frame where the design rests. | `generate_held`; the design's `frequency` is where a frequency control rests. |
| S32, S66 | A control out of range is clamped; one that is not a number is told by its bits. | 4.2 and 4.6. By the maintainer's answer a frequency that is not a number is 0 here, and not the range's lowest (O7). |
| S35 | A controlled stage has `run` with each control after `out`, and `run_held`; no `run` of four arguments. | A controlled generator has `generate` with each control after `out`, and `generate_held`; no `generate` of two. |
| S36, S73 | A holder publishes the controls inside it; a stage with a control has one type or name in its chain. | An `emit` or an `inject` declares its generator's controls as its own, and two oscillators in one chain are told apart by a name. |
| 3.2 | A stage that runs has its controls each of a unit of its own. | FM is a frequency and sync a phase, so one oscillator takes both. A pulse's width is neither: at signal rate it is a control of a unit of its own, in a later part (O8, 4.9). |
| 8.3 | Sync is the sync source's phase: from the phase at a frame and at the frame before, the synced oscillator finds that the sync source wrapped and where between the two frames, and resets there. How the fraction is taken from the two phases is this part's to design and to measure. | 4.6, and section 7. |
| D55, D47 | The library's generators are in `float` and `double` first; a fixed-point generator is new design. `PLAN.md` section 13 defers fixed-point generators. | Section 6: a part of its own after this one (O6). |
| D12 | Published literature only, cited; honest limits stated and pinned by a test. | 2.2. Nothing is ported from the trial's `vco`. |


## 2. Scope, sources, and what the work changes

### 2.1 Scope

In:

- **The amendment.** What a generator with controls declares, the traits that read it, `emit`
  and `inject` carrying it, and the sentences of 8.3's list reworded.
- **`oscillator`.** A saw, a pulse of a set width and a triangle, their edges band-limited, at a
  set amplitude, on every channel of its port. Free running; with its frequency a control; with
  a sync source's phase a control that restarts it; with both.
- **`phasor`.** A generator whose output is a phase, so that a host has a sync source to give.
- **A sine** as a fourth shape of `oscillator`, so that a sine whose frequency is a signal, the
  FM of Chowning's paper, and a synced sine are this oscillator's. `tone` is untouched (O5,
  4.8).

Later parts of this work, each a milestone by a design document, an audit and a decision of
its own (section 9). The first two the maintainer asked for by name on 2026-12-10:

- **Fixed point**: `oscillator`, `phasor` and `tone` in the fixed formats, delivered and not
  deferred (O6, O16, section 6).
- **Phase modulation**: a phase offset as a control of `oscillator`, included and supported
  (O17, 4.10).
- A pulse's width at signal rate, with a unit of its own (O8, 4.9).
- A second way of band-limiting an edge. The type has room for one, and Brandt's table is a
  part of its own once it has been measured whole (O13, 4.5).

Out, each for a later document if it is wanted:

- A level control, which is a multiply after the `emit` by a stage that takes one, and the
  library has none yet.
- A shape that is a number, blending between the named ones as the trial's `vco` does. 4.8
  says why it is within this kernel's reach.
- Soft sync, and sync from an audio signal's zero crossing, which is how the trial's `vco` took
  it: S16 makes sync a phase.
- A wavetable, noise shapes, a sub-oscillator, unison, and the thirteen parameters and sixteen
  presets of the trial's `vco` (T7). By S6 each modulation is a chain that makes the control.
- A voice: an envelope, a note's start. A note is an event (D61 section 4), and the one event
  this document raised, a band-limited restart, is left for the voice (O10).

### 2.2 Sources

The citations are from the author's memory of the papers and are the audit's to check against
them, page numbers above all.

- T. Stilson and J. Smith, "Alias-free digital synthesis of classic analog waveforms", Proc.
  ICMC, 1996. The problem stated: a shape with a step has harmonics without end, and sampling it
  folds them. Their band-limited impulse train is the root of what follows.
- E. Brandt, "Hard sync without aliasing", Proc. ICMC, 2001. The band-limited step, held as a
  table and added where a step falls between two samples; made minimum phase so that nothing is
  needed before the step. It is the method 8.3 names. Section 4.4 measures it and does not take
  it, for reasons that section gives.
- V. Välimäki and A. Huovilainen, "Antialiasing oscillators in subtractive synthesis", IEEE
  Signal Processing Magazine 24(2), 2007. The step's residual as a polynomial on the two samples
  either side, from a triangular pulse: no table.
- V. Välimäki, J. Pekonen and J. Nam, "Perceptually informed synthesis of bandlimited classical
  waveforms using integrated polynomial interpolation", J. Acoust. Soc. Am. 131(1), 2012. The
  polynomial residuals of higher order, the cubic B-spline's on four samples among them, and a
  perceptual measure of which aliases are heard.
- F. Esqueda, V. Välimäki and S. Bilbao, "Rounding corners with BLAMP", Proc. DAFx-16, 2016. The
  band-limited ramp: the same correction for a change of slope, which is what a triangle's
  corner is.
- J. Nam, V. Välimäki, J. Abel and J. Smith, "Efficient antialiasing oscillator algorithms using
  low-order fractional delay filters", IEEE Trans. Audio, Speech and Language Processing 18(4),
  2010.
- J. Chowning, "The synthesis of complex audio spectra by means of frequency modulation", J.
  Audio Eng. Soc. 21(7), 1973.

The polynomials this document uses are not copied from a paper: 4.4 derives them as a step and
a ramp convolved with a B-spline, and the model checks each against that definition (`check`).

The trial's `vco` (`trial/taptools/`) is TapTools' oscillator carried onto the generator
contract, and is not a source. `oscillator` is written from the literature, as `svf` was, and
the trial's `vco` goes when it lands, as the trial's `svf` went when CS's landed.

### 2.3 What the work changes

- **D55's words, and 8.3's list.** `PLAN.md` (D55's row, section 6.4's table),
  `docs/contracts/generator.md`, `requirements/generator.sdoc`, `generator_traits.h`'s card,
  `noise.h`'s card, the glossary's row, and two sentences of the guide's Test signals. The
  command 8.3 gives finds sixteen lines today; one is D58's row, which is another matter, and
  one is the traits' assertion, which stays.
- **Headers.** `generator_traits.h`, `emit.h` and `inject.h` change. `catenae/oscillator.h` and
  `catenae/phasor.h` are new, with the kernel in `catenae/detail/`. `tone.h` does not change
  (O5).
- **The contract pages.** `docs/contracts/generator.md` gains the amendment, and the section the
  control contract page has, on why the held form has its own name (O14).
- **The glossary.** *sync source*, *synced oscillator*, *edge* and *restart* (O12).
- **Nothing of the chain's.** The chain's entries, the rule of where a control may enter and
  every holder are the first step's, and an `emit` is a stage to them.


## 3. The generators' amendment

The second audit of the control design wrote 8.3 into a copy of the library's headers
(`docs/sketches/control/audit2/prototype.patch`: `generator_traits.h`, `emit.h`, `inject.h`),
and it compiled there. This section is that prototype's shape, said in full.

### 3.1 What a generator declares

A generator with controls declares what a stage with controls does (S35), under its own names:

| Member | Meaning |
|---|---|
| `controls` | `control_list<control_port<...>...>`, in the order `generate` takes their views. A generator with no `controls` member takes none, as a stage. |
| `generate(state&, out, c...) const noexcept` | Fills all of `out`, with each control's view after it: one value for each frame of `out`. Trusted, as today's `generate` is. |
| `generate_held(state&, out) const noexcept` | The same with every control held at its last value, or its rest value before any frame: the bits `generate` gives with each control repeating it. What a flush runs (S27). |

It has no `generate` of two arguments, so a holder of generators written before controls does
not compile around it. Its controls are each of a unit of its own, and their format is
`control_port_for<S, Unit>` for a generator of sample type `S`: the generator's own type in
`float` and `double`. What a control determines it computes once a frame, for every channel
(S14).

The second name is the decided design's (8.3), after a stage's `run_held` (S35), and for the
same two reasons. The first audit of the control design put a stage that had both forms under
the one name `run` inside four holders that had not been taught controls: each compiled, and of
64 frames ran 64 held and none with its control (that audit's finding 3). And the held form is
not the free generator. After a call with controls it carries on at the last value each
control had, which a `generate` of two arguments would not say. The control contract page has
the reasons for a stage (`docs/contracts/control.md`, "Why the held form has its own name"),
and the generator contract page gains the same with the amendment; the guide gets a page on
writing a controlled stage when the first one, `svf`'s cutoff, exists to compile (O14).

`generator_traits<T>` gains `controls` and `has_controls`, and one `static_assert` for each of:
a `controls` that is not a list of control ports; a `generate` that does not take the list's
views; a missing `generate_held`; a `generate` of two arguments beside a list; and two controls
of one unit. Its assertion that a generator has no input port stays as it is: a control port is
not an input port.

A generator has no latency and no tail, and the amendment does not give it one. When a control
takes effect is its generator's card's to say; the oscillator's says it in 4.2 and 4.6.

### 3.2 `emit` and `inject`

Each declares its generator's `controls` as its own, as a stage that runs declares a list of
ports (control.md 3.3), a generator not being a stage that `named` could take. Its `run` takes
the views after `out` and passes them to `generate`; its `run_held` calls `generate_held`; and
with a generator that has controls it has no `run` of four arguments. `inject` takes a call a
block at a time, and gives each block its part of every control.

An `emit` or an `inject` of a generator with no control is today's type, with today's members,
bits and cost. Section 10 makes anything else a stop.

At the call the control is named by the stage that holds the generator, by its type or by a
name on it (S36):

```cpp
using fm_saw = oscillator<float, 2, oscillator_control::frequency>;

constexpr auto voice = name<lead>(emit{fm_saw{design}});

voice.process(memory, buffer, buffer, control<lead, unit::frequency>(pitch));
```

Nothing ahead of an `emit` that heads a chain delays it, so the rule of where a control may
enter (control.md 3.6) holds there. Two oscillators share one chain as `emit{a} | inject{b}`,
each with a name, which is how a sync source that is heard and the synced oscillator it restarts
are one chain. `parallel` refuses a stage with a control (S15), so they are not two arms.

### 3.3 The harness, the fixtures and the refusals

An `emit` of a controlled generator is a stage with controls, so the generic harness drives it
through each of its checks and through the five that are a control's own
(`tests/support/catenae_test/harness.h`): any division into calls, a control that does not move
against the designed stage, the held form, a control out of range or not a number, and reset.
Those checks are each proven already on a fixture broken in the one way it finds
(`tests/fixtures/catenae_fixtures/controlled.h`), so the amendment adds no broken fixture. It
adds one generator with a control to the fixtures, the simplest that shows a value taken once a
frame, and through it tests `emit`, and `inject` at a block that does not divide the call.

The compile-fail cases are the five refusals of 3.1, and a holder of the reader's own that
calls `generate` with two arguments on a generator with controls.

### 3.4 The requirements and the sentences

`requirements/generator.sdoc` gains what the traits check of `controls` and the held form's
statement; CAT-GENERATOR-001's "a generator that declares an input port fails too" stays.
`emit.sdoc` and `inject.sdoc` gain the carrying. The sentences reworded are 8.3's list, and the
two of the guide's page are a Fable agent's to reword (D53).


## 4. The oscillator

### 4.1 Its type and its design

```cpp
enum class oscillator_shape : std::uint8_t { saw, pulse, triangle, sine };

enum class oscillator_control : std::uint8_t { none = 0, frequency = 1, sync = 2 };
constexpr oscillator_control operator|(oscillator_control a, oscillator_control b) noexcept;

enum class oscillator_kernel : std::uint8_t { two_point };

template <typename S>
struct oscillator_design {             // an aggregate, with a with_ setter for each member
    oscillator_shape shape     = oscillator_shape::saw;
    double           frequency = 0.0;  ///< cycles per sample, signed, to a half either way
    S                amplitude = S{1}; ///< the peak
    double           phase     = 0.0;  ///< cycles: where a reset starts, and a restart
    double           width     = 0.5;  ///< a pulse's high part of its cycle
};

template <typename S, std::size_t Ch, oscillator_control Control = oscillator_control::none,
          oscillator_kernel Kernel = oscillator_kernel::two_point>
class oscillator;
```

**Which controls.** A value template parameter says which controls it takes, as `svf_control`
does for the filter (S28). `oscillator<float, 2>` is the free one, a generator with no
`controls` member. This is the first stage or generator with more than one control, so its
parameter is a set and not a list of combinations: each control is a bit, and
`oscillator_control::frequency | oscillator_control::sync` is the type that takes both. Its
`controls`, and `generate`'s views, are in the order of the bits: the frequency, then sync. A
third control is then one more enumerator and no change to a type already written, which is
what the maintainer asked of this parameter for a pulse's width (O8, 4.9). It answers T3: the
trial's `vco` and `vco_driven` are one template.

A compiler's message prints such a type two ways. Of the skeleton's, GCC 13 prints the one that
takes both as `sketch::oscillator<float, 2, (sketch::control)3>`, and Clang 18 as it was
written, `control::frequency | control::sync` (`type_names.cpp`). An enumerator for the union,
`frequency_sync = 3`, would give GCC a name to print, and a third control would then bring four
enumerators and not one. It is in section 8's list.

**Which kernel.** The last parameter is how an edge is band-limited. It has one value, the
two-point polynomial of 4.4, and is there so that a second, Brandt's table, is an enumerator
added later and not a parameter added later (O13, 4.5): a parameter added to a template breaks
every partial specialization written over it, and an enumerator breaks nothing.

One design type serves every `oscillator`. Its `frequency` is in cycles per sample, as `tone`'s
and a filter spec's are, and a control is a fraction of Nyquist, twice that, which the card says
once (S29). It is where a free oscillator runs and where a frequency control rests (S27). It is
signed: a negative one runs the shape backwards, a saw that falls. Outside a half either way it
is clamped, and one that is not finite is 0.

**The ranges, in one place.** Several things here run to 1 or to a half, in three units, and
they are the same for every shape and every `oscillator_control`:

| | Range | Its unit |
|---|---|---|
| The output | from -amplitude to +amplitude; the amplitude is 1 unless given | the port's samples |
| The frequency control | [-1, 1] | a fraction of Nyquist: 1 is half the rate, forwards |
| The design's `frequency` | [-1/2, 1/2] | cycles per sample: 1/2 is half the rate |
| The sync control | [-1, 1), wrapping | half-cycles: the whole range is one cycle |
| The design's `phase`; a pulse's `width` | [0, 1); between 0 and 1 | cycles |
| A width control, in its later part (4.9) | [0, 1] | a proportion, of a unit of its own |

The design's frequency and the control's differ by two. That is S29's for the filter, kept here
so that `oscillator_design` reads as `tone_design` does; the card says it once.

The shape is a member of the design and not of the type (O3): the three straight shapes are
one kernel (4.3), and the sine shares their phase, their controls and their restart (4.8). A
`set_design` between calls changes the shape, the width and the amplitude from the next frame
and leaves the running phase alone, so the oscillator is continuous in phase, as `tone` is.

An image that wants only a saw carries every shape's code. Counted, with the design made at run
time (`table.py`, 7 and 9): 1,024 bytes of `.text` on the M4F, from 976 on the M33 to 2,592 on
Hexagon, over an image whose type has the saw alone. And in one loop for the three straight
shapes a saw's frame is 30.4 instructions where the type with the saw alone has 25.2, and on
the M33 and the M55 30.4 where it has 20.2: the loop tests for a second segment a saw does not
have. A loop for the saw alone, chosen by the shape once a call, takes that back, 26.3 on the
M4F and 21.5 on the M33 and the M55, for 192 to 448 bytes more, and writes the same bits. So
the stage chooses its loop by the shape once a call; 7.3 has the rows. Where the design is a
constant the compiler sees, it keeps the one shape's code and none of this is paid.

The configuration holds the design realised: the increment and the starting phase as 32-bit
words, the width as one, and the two segments' rows of 4.3 scaled by the amplitude, in `S`. The
skeleton's is 56 bytes in `float` and 96 in `double`, beside the 40 of the design it was made
from, which the skeleton keeps and the library's would give back from its words, as `tone`
does (`host_check`). It is trivially copyable. Its state is the phase, what the frame before
left for this one (4.4), and, by its controls, the last increment, the sync source's last phase
and whether a frame has run since a reset (4.4): five words at most, 20 bytes in `float`, and no
state for each channel.

### 4.2 The phase, and a frequency that is a control

The phase is a 32-bit integer that wraps, 2^32 to a cycle, as `tone`'s is. Frame n's sample is
the shape at the phase the frame starts with, and the frame then adds its increment. So a
frame's frequency says how far the phase moves from this frame to the next.

With a frequency control the increment is the control's value each frame: in `float` and
`double`, c times 2^31 with its fraction dropped, a signed word, 2^31 - 1 at and above 1 and
-2^31 at and below -1; in q31, were there a fixed-point oscillator, the control's own word with
nothing done to it (S7). A negative
increment runs the phase backwards, which is FM through zero. At exactly 1 the increment is the
largest below half a cycle, 2^31 - 1, so that it is a signed word in every format; the card says
so (S50). A value that is not a number is told by its bits (S66) and taken as 0, a phase that
stands still. S32 would take it as the range's lowest, which here is Nyquist backwards; the
maintainer chose 0 for this control (O7), which is what `tone` makes of a frequency that is not
finite, and the card says so. A `phasor`'s frequency control does the same, so that a phasor
and an oscillator given one control stay together (4.7).

**The fraction is dropped, where the first draft had it rounded.** The skeleton's conversion is
one multiply and one conversion to an integer, which rounds toward zero. Rounding to the nearest
word instead costs a saw 6.0 instructions a frame on the M4F, 4.0 on the M33, 6.0 on the M55
and 3.0 packets on Hexagon (`table.py`, 4). And in `float` the half that rounding adds is lost
for an odd product between 2^23 and 2^24, a control of 94 to 188 Hz at 48 kHz, so a rounding
that is right there costs more again. A `float` control of 2^-8 or more has no fraction to
drop: its product is a whole number. Below that, and in `double`, dropping it is an error of
less than one word, 11 uHz at 48 kHz. Which of the two the card has is in section 8's list.

A control that does not move is the free oscillator of that increment bit for bit: from the
increment on the two run the same arithmetic. Where c times 2^31 is a whole number that free
oscillator's design frequency is c/2. Where it is not, a design's frequency is rounded to the
nearest word, as `tone`'s is, and a control's fraction is dropped, so the two can be a word
apart. The harness's check gives the free oscillator the control's increment as its design and
needs no tolerance.

In `float` a control's step at 440 Hz and 48 kHz is 2^-29 of Nyquist, 45 uHz, and near Nyquist
1.4 mHz. An exponential law is `octaves_to_frequency`'s, the second step's, and a linear one is
a `gain` and an `offset` ahead of the control (S33).

### 4.3 The shapes

Each shape is two straight segments over a cycle, p the phase in cycles on [0, 1) and w where
the second begins:

| Shape | On [0, w) | On [w, 1) | w | At 0 | At w |
|---|---|---|---|---|---|
| saw | 2p - 1 | (never reached) | 1 | a step of -2 | |
| pulse | 1 | -1 | its width | a step of +2 | a step of -2 |
| triangle | 4p - 1 | 1 - 4(p - 1/2) | 1/2 | the slope turns by +8 | the slope turns by -8 |

times the amplitude. So a cycle has at most two *edges*, at 0 and at w, and an edge is a step,
a change of slope, or both. A cycle starts at phase 0: a saw at its lowest, a pulse as it goes
high, a triangle at its lowest. The design's `phase` starts it anywhere else, 1/2 for a saw
that starts at 0, 1/4 for a triangle that does. A pulse's mean is 2w - 1 times the amplitude,
and is not removed.

One kernel runs all three from five numbers and the width, which is why the shape is a number
of the design. It would run any shape of two segments, a triangle whose peak moves toward a saw
among them; this design gives it the three. The fourth shape, the sine, has no segment and no
edge of its own: 4.8.

### 4.4 The edges, band-limited

**The kernel.** Take the shape as a function of continuous time, its phase a straight line
across each frame. Convolve it with a triangle two frames wide and of unit area, and sample
that. A step h through such a triangle is h times S(t), where S rises from 0 to 1 over the two
frames, and S(t) less the plain step is (1 - |t|)^2 / 2, positive before the step and negative
after it, and nothing beyond a frame either side. A change of slope does the same through the
integral of S, whose difference from the plain ramp is (1 - |t|)^3 / 6. So an edge that falls
between frame n and frame n + 1, a fraction d of a frame before n + 1, changes two samples and
no others:

| Sample | Gains |
|---|---|
| n | h d^2 / 2 + s d^3 / 6 |
| n + 1 | -h (1 - d)^2 / 2 + s (1 - d)^3 / 6 |

where h is the edge's step and s its change of slope in a frame, the table's turn times the
increment's magnitude as a fraction of a cycle. Run backwards, an edge's step changes sign and
its turn does not. This is the two-point polynomial of Välimäki and Huovilainen for the step,
and the band-limited ramp of Esqueda, Välimäki and Bilbao for the slope. The model checks both
residuals against the definition above, and the kernel a frame at a time against the same edges
rendered at once, to 8e-12 (`check`). The skeleton in `double` is the model's kernel bit for bit
over 18 cases of 4,096 frames: each shape free, under FM, under sync and under both, and
backwards (`host_check`).

**No delay.** An edge between frames n and n + 1 is known at frame n, since frame n has its
increment. Frame n's sample is written with its part, and the other part waits one frame in the
state. So the oscillator answers its controls with no latency, under FM and under sync alike.

**The fraction.** d is the phase past the edge over the increment's magnitude: one division for
an edge, and none for a frame without one. A saw at 440 Hz has an edge in one frame of 109.
Floored to 16 bits it leaves every line where it was and the largest below the fundamental at
-148.7 dB where the exact fraction has -158.5; at 12 bits that is -125.0 (`fraction`).

**Where the increment changes.** Under FM the phase's line turns at each frame, so the shape's
slope in time changes there too, by the shape's slope times the change of increment. That is an
edge exactly on a sample, d = 0, and its correction is a sixth of the turn on that one sample.
The design includes it: one multiply in a frame whose increment moved. With it the output is
exactly the convolution above, whatever the controls do, which gives the bound below. It
changes no number for a saw or a pulse, whose steps dominate, and under deep FM it takes a
triangle from -48.0 to -54.3 dB of error against the reference (`fm`). It is in (O11).

**The first frame after a reset turns nothing.** There is no frame before it for the slope to
have turned from, so its own increment is taken as the one before it. The state has a word that
says no frame has run since a reset. The skeleton found the need: a state that starts at the
design's increment makes a first control value unlike it a turn, and a control at Nyquist over a
design at rest would add a third of the amplitude to a triangle's first sample, a sixth of a
turn of two amplitudes a frame.

**What follows from the convolution.**

- *A bound.* The triangle is nowhere negative and its area is 1, so each sample is a weighted
  mean of the shape's values: **no sample exceeds the amplitude**, at any frequency, under any
  FM and any sync. The model's largest are 0.9945 for a saw, 1.0000 for a pulse and 0.9984 for a
  triangle over 400 frequencies, and exactly 1 over six runs under FM to 17 kHz of deviation,
  three of them with a sync source (`bound`). The skeleton's largest before its clamp is the
  amplitude exactly, in `double` and in `float`: 9,000 designs of 2,048 frames in each, every
  frequency to half the rate either way, free, under a frequency control that is a sine or
  noise over its whole range, under sync, and under both (`host_check`). A fixed-point
  oscillator would need no saturation inside.
- *What the clamp is for.* Three things, none of them the kernel over one design. The last
  rounding, as `tone`'s clamp is. A design set between calls: what the old design's last edge
  left for the next frame is added to the new design's first, which before the clamp reaches
  the new amplitude and 0.996 of the old one over 20,000 pairs of designs, the frames after it
  passing the new amplitude by nothing (`host_check`). The card says that a design set between
  calls is a bare change, as a reset is (4.6). And a sine under sync (4.8). A frame that no
  edge, turn, carry or restart touched is the shape's own value, within the amplitude as it is
  computed, so the stage clamps only the frames something touched: the skeleton does, and is
  the model bit for bit.
- *The mean.* It is the shape's own: a saw's and a triangle's is 0.
- *The response.* A harmonic at frequency f is the ideal shape's times sinc^2(f/fs): at 48 kHz,
  -0.29, -1.18, -3.23 and -5.17 dB near 5, 10, 16 and 20 kHz (`alias`). That droop is the
  kernel's price, and a Limit on the card.

**What it leaves** is 4.5's table: a saw's largest line is -59.3 dB at 111 Hz and -22.7 dB at
7 kHz, where the shape sampled has -48.1 and -12.0. Two things make that better than it reads.
The lines it leaves are high in the band: the largest below the fundamental is -158.5 dB at
111 Hz, -92.3 at 1760 Hz and -50.0 at 7 kHz, and it is a line below the fundamental that
nothing masks (the measure of Välimäki, Pekonen and Nam, which the audit is asked to apply).
And the same kernel at twice the rate, with a decimator by 2 after the `emit`, has -46.6 dB at
7 kHz and a quarter of the droop (4.5).

### 4.5 The kernels that were measured, and the choice

A saw at 48 kHz, its largest line (`alias`):

| Kernel | Frames late | Table | 111 Hz | 440 Hz | 1760 Hz | 3521 Hz | 7041 Hz |
|---|--:|--:|--:|--:|--:|--:|--:|
| none: the shape sampled | 0 | 0 | -48.1 | -36.1 | -24.1 | -18.1 | -12.0 |
| two-point polynomial | 0 | 0 | -59.3 | -47.4 | -35.3 | -29.2 | -22.7 |
| four-point B-spline | 1 | 0 | -70.5 | -58.7 | -46.6 | -40.3 | -33.4 |
| windowed sinc, 8 crossings | 7 | 1,025 | -70.8 | -59.3 | -47.2 | -41.2 | -35.2 |
| windowed sinc, 16 crossings | 15 | 2,049 | -107.4 | -98.1 | -85.6 | -79.8 | -73.7 |
| minimum-phase step, 8 crossings | 0 | 1,025 | -71.4 | -60.0 | -47.8 | -41.9 | -35.8 |
| minimum-phase step, 16 crossings | 0 | 2,049 | -120.5 | -111.0 | -98.6 | -92.7 | -86.6 |

And what else each costs:

| Kernel | Droop at 16 kHz | Largest sample of a pulse | Samples an edge touches |
|---|--:|--:|--:|
| two-point polynomial | -3.23 dB | 1.0000 | 2 |
| four-point B-spline | -6.47 dB | 1.0000 | 4 |
| windowed sinc, 8 crossings | 0.00 dB | 1.2733 | 16 |
| minimum-phase step, 8 crossings | 0.00 dB | 1.4929 | 16 |
| minimum-phase step, 16 crossings | 0.00 dB | 1.6431 | 32 |

(`alias`, `bound`.) The tables are of the smoothed step, 64 entries a frame, read with linear
interpolation.

The four-point B-spline is the same idea one order up: 11 dB fewer aliases, twice the droop,
and a frame of delay, because an edge between n and n + 1 changes sample n - 1. For a generator
that means every control acts a frame late, sync included.

Brandt's minimum-phase table is the cleanest by far: 64 dB below the two-point kernel at 7 kHz
with 16 crossings, and nothing before the edge. Its costs are a table of 2,049 entries, 8 KB in
`float`; 32 pending corrections an edge in a ring; a pulse that reaches 1.64 times its
amplitude at 16 crossings and 1.69 at a width of 0.05 (`bound`), so headroom or saturation in
fixed point; a mean that moves with frequency, by 2f times the kernel's mean delay of 2.2 to
2.7 frames (`alias`); and a second table for a triangle's corners.

The same polynomial kernels at 96 kHz, a decimator by 2 to follow (`twice`):

| | 111 Hz | 440 Hz | 1760 Hz | 3521 Hz | 7041 Hz | Droop at 16 kHz |
|---|--:|--:|--:|--:|--:|--:|
| two-point at 48 kHz | -59.3 | -47.4 | -35.3 | -29.2 | -22.7 | -3.23 dB |
| two-point at 96 kHz | -81.3 | -69.4 | -58.8 | -52.7 | -46.6 | -0.79 dB |
| four-point at 96 kHz | -105.8 | -94.0 | -84.6 | -78.6 | -72.3 | |

less what the decimator lets through: at 96 kHz the saw's largest line from 28 to 48 kHz is
-14.4 dB against its fundamental (`twice`), and a decimator of the economy profile holds 70 dB
from 30 kHz, by `profile.h`'s card.

**The kernel is the two-point polynomial** (O1). It has no table, no delay, a bound that is a
theorem, the shape's own mean, one division an edge, and a triangle's corners by the same
arithmetic. What it gives up is 11 dB to the four-point kernel and far more to a table, at the
base rate.

**What the two polynomial kernels cost**, a saw in `float`, instructions a stereo frame and
packets on Hexagon, the M4 the one without an FPU (`table.py`, 3, 5 and 6):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| two-point, 440 Hz | 146.0 | 26.9 | 26.9 | 26.9 | 16.1 |
| four-point, 440 Hz | 167.2 | 30.4 | 30.5 | 30.6 | 12.8 |
| two-point, 7040 Hz | 282.5 | 35.6 | 35.6 | 35.6 | 23.1 |
| four-point, 7040 Hz | 554.7 | 46.4 | 46.7 | 49.0 | 24.0 |
| two-point, an edge | 992.5 | 63.0 | 63.0 | 63.0 | 51.0 |
| four-point, an edge | 2818.0 | 116.0 | 118.0 | 134.0 | 82.0 |
| two-point at 96 kHz into `down2`, an output frame | 4442.7 | 485.1 | 485.1 | 575.5 | 104.6 |
| two-point at 96 kHz into `iir_down2`, an output frame | 1671.4 | 120.3 | 124.3 | 124.4 | 60.1 |

On the M4F the four-point kernel is 13 % more a frame at 440 Hz and 30 % more at 7 kHz, an
edge costing it nearly twice, for its 11 dB, its frame of delay and twice the droop.

**More, by rate.** The card and the example name the oscillator at twice the rate as the way to
fewer aliases (O2): `emit{oscillator} | down2`, the chain's own composition, with its controls
given at the high rate. Nothing new is built for it. Its cost is every frame's, twice over, and
a decimator's. And a decimator rings at an edge, as any low-pass does, so that chain's output is
not bounded by the amplitude as the oscillator's own is; by how much is the battery's to measure
and the card's to state, the model having no decimator.

Counted, in the table above: an output frame of that chain is 485.1 instructions on the M4F
with `down2`, the FIR half-band of the economy profile, and 120.3 with `iir_down2`, the
recursive one. That is 18 and 4.5 times the two-point kernel's frame at the base rate, and 16
and 4.0 times the four-point kernel's, of which the decimator is 431.2 and 66.4. What it buys
is the table before: 22 to 24 dB under the two-point kernel at the base rate, 11 to 13 under
the four-point, and a quarter of the droop, with the decimator's latency. So it is the way to
*fewer* aliases than either polynomial kernel has at the base rate, and for the four-point
kernel's own 11 dB the four-point kernel is by far the cheaper way. That is what the counts
say of O1 and O2, and it is in section 8's list for the maintainer to weigh.

**A table, later.** The maintainer asked whether there should be two qualities to choose from,
as a converter has profiles: the two-point polynomial, and the minimum-phase table of 16
crossings. The answer (O13) is room for it now, the `oscillator_kernel` parameter of 4.1, and
the table as a part of its own once it has been measured whole. For it: 64 dB fewer aliases at
7 kHz, no droop, and a cost that follows the edges and not the frames. A saw at 440 Hz has an
edge in one frame of 109, so 32 corrections an edge are a third of one a frame, where twice the
rate doubles every frame and adds a decimator, 4.5 to 18 times the frame as counted above; on
cost the table is likely the better way to more, and it is not counted. Against it, it is
another contract and not the same one at better numbers, which is why it is a value parameter
with rows of its own on the card, as a half-band's phase is, and not a profile:

- its output passes the amplitude, 1.42 times for a saw and 1.64 to 1.69 for a pulse (`bound`);
- its mean moves with the frequency, by an edge's height times the kernel's mean delay of 2.65
  frames (`alias`) times the edges a frame, a tenth of the amplitude for a saw at 1 kHz, and
  has to be taken out, under FM too;
- the turn where the increment changes (4.4) would cost 32 corrections in every frame under FM,
  so that kernel would leave it out;
- a triangle's corners need a second table; a table of 2,049 entries is 8 KB in `float`; each
  oscillator holds a ring of pending corrections; and the worst call grows by 32 corrections
  for each edge in a frame, of which sync allows several (4.6).

The model has a steady saw's lines by it and its largest sample. FM, sync, a pulse, a triangle,
the mean taken out and a count on a target are owed before that part is designed.

### 4.6 Sync

The control is the sync source's phase (S16). The sync source begins a cycle where its phase
passes 0 going up, which is where its 32-bit accumulator wraps.

At frame n the synced oscillator has the control's value m and the one before it, m'. A cycle
began between them if m' < 0 <= m and the change from m' to m, taken the short way round, is
upward. It began a fraction d = m / (m - m') of a frame before the later value: the phase is a
straight line between the two, so this is exact for a sync source of constant frequency across
the frame, and it is 8.3's "where between the two frames". The synced oscillator then, within
its frame:

1. moves by the part of its increment before the restart, 1 - d of it, and corrects any edge of
   its own on the way;
2. is put at its design's `phase`, where a reset starts it: 0 unless given, and 0 in the model.
   The jump in its value and in its slope is one more edge, at fraction d, corrected on the
   same two samples by the same kernel;
3. moves by the rest of its increment, rounded toward zero, and corrects any edge on the way.

The rounding in step 3 is not a detail. Rounded down, an edge the synced oscillator crosses just
after restarting while it runs backwards lands before the restart, and the output passes the
amplitude: the model found it, by 4.5e-8, and prints it both ways (`bound`). A frame has at most
five corrections, two for each part and the restart. The rest of step 3 is held to the
increment's magnitude: in `float` the fraction can round to 1 and the magnitude up, 2^31 - 1 to
2^31, and their product would not be a signed word. The skeleton found that.

**Which frame.** The crossing the control shows lies between its frames n - 1 and n. The synced
oscillator finds it at frame n and places the restart in the frame that starts there, between
its samples n and n + 1: one frame after the control shows it, exactly. With a kernel that
changes the sample before an edge, nothing that reads the control as it arrives and adds no
delay can do otherwise; a minimum-phase kernel can, which is what Brandt's is for, and 4.5 has
its price. `phasor` (4.7) therefore writes the phase its frame *ends* at. A synced oscillator
given that restarts in the same frame as an oscillator of the phasor's design wraps, at the same
fraction, and the two are exact to the sample in time. In value they differ by what step 3's
rounding and the phasor's format leave: the skeleton's synced oscillator is within 1.50e-09 of
itself running free in `double` and 6.91e-06 in `float`, the amplitude 1, over four frequencies
and the four shapes (`host_check`). A host that makes the sync source's phase itself,
by any other means, has the restart a frame late, and the card says so (O4).

**What does not restart it.** A sync source that runs backwards: its phase passes 0 going down.
A sync source whose phase moves half a cycle or more in a frame, which is taken the short way
round as moving back: a sync source at or above Nyquist is not seen. And a held control (S27):
the sync source stands still, so the synced oscillator runs free. Before any frame the sync
source is taken to be at 0, where the synced oscillator's own cycle starts. A value outside
[-1, 1) wraps into it, phase being periodic, and one that is not a number is taken as -1, the
range's lowest (S32), which restarts nothing: neither -1 from any value nor any value from -1 is
a rise through 0 the short way. It can hide a restart that was due.

**What it measures.** A saw at 2.37 times a sync source of 440 Hz has a largest line of -39.2 dB
where a restart on the frame has -30.1, and a triangle -49.5 where it has -33.7; the fraction's
bits from 6 up change neither (`sync`). With the synced oscillator's own frequency moving as
well the error against the reference is -37.1 dB and the largest sample 0.9820.

**A restart between calls.** A note that begins wants the phase put at its start. `reset` does
that and drops what the frame before left, so the jump is a bare step, and the card says so. An
event that restarts with the jump band-limited, the kernel's correction at d = 0, is three
lines, and is left for the voice it belongs to (O10).

### 4.7 `phasor`

```cpp
enum class phasor_control : std::uint8_t { none, frequency };

template <typename S, phasor_control Control = phasor_control::none>
class phasor;
```

A generator whose output port is `control_port_for<S, unit::phase>`: one channel, the phase of a
32-bit accumulator in half-cycles. Its design is a frequency and a starting phase, as an
oscillator's. Frame n is the phase after frame n's increment, the phase the frame ends at (4.6).
With `phasor_control::frequency` its increment is a control, so a sync source under FM can be
followed: the phasor and the oscillator that is heard beside it are given one frequency control
and make the same increments, in integers, so they stay together for ever.

In `double` the word is exact. In `float` it is the word's top 24 bits, so that it is never 1. A
synced oscillator reading that finds its fraction to 12 bits under a sync source at 20 Hz and to
15 at 110 Hz, by the author's arithmetic; `fraction` has 12 bits leaving the largest line below
a fundamental of 111 Hz at -125.0 dB. A phasor's frame is 8.2 instructions on the M4F, and 19.2
with a frequency control (`table.py`, 4).

`emit{phasor<float>{...}}` is a chain of one stage whose ports are control ports. The host runs
it into a buffer and gives the buffer to the synced oscillator's chain as `control<synced,
unit::phase>(buffer)`, two calls a block, until the last step of D61 gives a chain that holds
the chain that makes its control (S34).

### 4.8 A sine

The sine is a fourth shape of `oscillator`, and `tone` is left exactly as it is (O5). The
first draft had it the other way, a frequency control on `tone` and no sine here; this is why
it changed.

**Why a sine is not one of the three.** The three shapes are straight segments, and what 4.4
proves rests on that: the output is the shape through a triangle, so it is bounded by the
amplitude, keeps the shape's mean and droops by sinc^2. A sine has no edge, so the kernel has
nothing to do for it. It is computed as `tone` computes it, by its series, and has none of the
three properties. And `tone`'s card is a measuring instrument's, a purity of 140 dB in `float`
and a period that is exact, which the batteries, the notebooks and the pilot example rely on.

**Why it is a shape of `oscillator` all the same.** The first two reasons are from reading the
trial's `vco` again, as a statement of what a host asks for:

- TapTools' oscillator has it. Its shape is a number: 0 a sine, 1 a triangle, 2 a saw, 3 a
  pulse, and a blend between two. A host that changes shape with `set_design` expects the sine
  among them, and with two types it cannot reach it without a second chain.
- A sine is synced there, as every shape is. A `tone` with a frequency control would have FM
  and no sync, and to give it sync is to give it this kernel and this state a second time.
- With a frequency control on both generators, the clamp, the value that is not a number, the
  held form and the increment are written, required and tested twice.

**What it is.** `oscillator_shape::sine`: the value by `tone`'s series on the same 32-bit
phase, so that the free oscillator of that shape is `tone` bit for bit, a requirement and a pin,
as `ramped_biquad` at rest is `biquad`. It has no edge of its own, and no turn where the
increment changes: its samples are the sine's at the phases the control gives. A restart is a
step and a change of slope, corrected by the same kernel on the same two samples, and what is
left is a jump in curvature. Measured (`sinesync`), lines that are not the sync source's
harmonics:

| Sync source | Synced oscillator | Restart on the frame | Where the sync source wrapped, uncorrected | The step | The step and the slope |
|--:|--:|--:|--:|--:|--:|
| 440 Hz | 660 Hz | -37.2 | -70.3 | -70.3 | -81.6 |
| 440 Hz | 1043 Hz | -34.2 | -47.2 | -58.1 | -58.5 |
| 440 Hz | 3139 Hz | -23.1 | -48.4 | -59.3 | -59.4 |
| 1760 Hz | 4171 Hz | -20.3 | -34.5 | -42.0 | -45.4 |

So a synced sine is cleaner than a synced saw, which has -39.2 dB in the second row's case
(`sync`), having no edge but its restart. Its bound is not a theorem: over 40 sync sources,
ratios and starting phases at random the model's largest sample is 1.033 (`sinesync`). The
skeleton searched wider, 1,500 designs a row, and before the clamp the sine passes its amplitude
by 0.0027 of it with every frequency within an eighth of Nyquist, 0.015 within a quarter, 0.12
within a half and 0.39 over the whole range (`host_check`): the restart's slope is corrected as
a straight line's, which a sine near Nyquist is not across a frame. The clamp of 4.4 does real
work for this shape, and the card says the straight shapes are bounded by the kernel and the
sine by the clamp.

In the skeleton the free sine prints `tone`'s checksum on every key, at 37.3 instructions a
frame on the M4F where `tone` is 37.2, and a frequency control adds 11.0 (`table.py`, 1 and 4).

`tone` then gains nothing and loses nothing: no control, and the same type, bits, pins and
card. It is the test signal, and `oscillator` the instrument.

**The blends.** A blend of a triangle and a saw, or of a saw and a pulse, is itself two
straight segments, so the kernel runs it as it runs either and 4.4's properties hold for it:
`check` has half a triangle and half a saw, equal to its edges rendered to 5e-12. A blend with
a sine is the sine's part and a straight shape's, added. So the trial's whole shape axis is
within this kernel's reach as numbers of the configuration. This design gives the named shapes;
a shape that is a number would be one more maker over the same configuration, if it is wanted.

### 4.9 A pulse's width at signal rate, later

The maintainer's answer (O8): a width that moves within a call is a control, of a unit of its
own, and a later part of this work. It is a proportion on [0, 1], and none of the four units is
that: a phase wraps and is in half-cycles, and a level is a signed gain. A unit is a decision of
its own, D61 having settled four, and that part makes it, with the unit's name and its
fixed-point format. What is done now is to shape the type for it: `oscillator_control` is a set
(4.1), so `oscillator_control::width` is an enumerator added then.

What that part has to design and to measure, none of which the model has:

- *The edge that moves.* A pulse falls where the phase passes the width. With both moving
  across a frame the crossing is where their difference passes zero, found from its two values
  as sync's is (4.6). It can be passed in either direction, and by a width that jumps over a
  phase standing still. Each is a step the kernel places, and the wave under it is still
  between the two levels, so 4.4's bound should hold; the model is to show it.
- *The count of corrections in a frame*, which the worst call follows, with sync beside it.
- *The lines* of a pulse whose width a sine moves, against a reference, as `fm` has them for a
  frequency.
- *The port and the shape.* The shape is the design's (O3), so an oscillator typed for a width
  control takes one at every call whatever its shape, and a saw reads none of it. The card says
  which shapes read it.

Until then a pulse's width is the design's, set between calls, which is what the trial's `vco`
has: its width is a parameter, and it takes no signal for it.

### 4.10 Phase modulation, later

The maintainer's word of 2026-12-10 (O17): phase modulation is an included and supported part
of this work, a milestone with a design of its own. The first draft had left a phase control
out. This section is what that part has to design, written now so that nothing here closes a
door on it. None of it is measured: the model and the skeleton have no phase offset.

- *What it is.* A control that is a phase (S16), added to the running phase where the shape is
  read: frame n's sample is the shape at the accumulator plus the control's value. For a sine
  it is Chowning's equation as the paper has it, a sine of αt + I sin βt: the modulator is added to
  the phase and its level is the index I, in half-cycles here where the paper has radians.
  Under 4.2's FM the same modulator's index is its deviation over its frequency.
- *The unit.* **Sync's control is a phase too, and as the contract stands one oscillator cannot
  take both.** A stage's controls are each of a unit of its own, since a call names a control
  by its stage and its unit: the control design's 3.2 has "A stage that wants two of one unit
  needs a name on the port, which this design does not give; none is asked for", the traits
  refuse it (`tests/compile_fail/control_units_twice.cpp`), and 3.1 above carries the same
  refusal to a generator. Phase modulation beside sync asks for it. That part chooses among a
  unit of its own for a phase that modulates, as a width gets one (4.9); a name on the port,
  which amends D61's contract; and an oscillator that takes one of the two and not both. It is
  the maintainer's choice, made in that part's design, and it is the one thing found that the
  milestone waits on.
- *A sine.* The sample is the series at the sum, exact at any index, with no edge, no kernel
  and no delay.
- *The straight shapes.* A frame's movement is its increment plus the change in the control
  across the frame, and the kernel already takes an increment that moves every frame (4.2,
  4.4): by the author's reading a phase-modulated saw is this kernel given that sum, its edges
  placed and its turns corrected as under FM, and 4.4's bound with it. Two things are that
  part's to settle. An edge between frames n and n + 1 needs the control at n + 1 while frame n
  is written, so either the control is the offset its frame ends at, as `phasor`'s phase is
  (4.6), or the modulation is a frame late for these shapes. And a movement of half a cycle or
  more in a frame, which a large index reaches and FM's increment cannot.
- *By a stage ahead instead.* A phase's difference from frame to frame is a frequency, in q31
  bit for bit, so phase modulation is also FM by the modulator's difference. In `float` a
  frequency control clamps where a phase wraps, and its fraction is dropped each frame (4.2),
  so the offset would wander. That part weighs it and, by the author's reading, does not take
  it.
- *What it measures.* A sine's lines against Chowning's Bessel weights; the straight shapes
  against the reference `fm` uses; the bound; sync with it; and its counts on the five keys.

What is done now: `oscillator_control` is a set (4.1), so the control is an enumerator added
then, and the kernel's increment is already a frame's. By the author's reading nothing in 4.1
to 4.8 has to change for it, which that part's design and its audit are to try.


## 5. Floating point

The phase, the width and the comparisons that find an edge are integers in every format. Past
the phase the arithmetic is in `S`: the value is a row's offset plus its slope times the phase
as a fraction of a cycle, and an edge's fraction is one division. In `float` the kernel
differs from `double` by at most 9.9e-8 and has the same lines to a tenth of a dB (`float`); the
skeleton's `float` is within 4.7e-07 of the model's `double` over its 18 cases (`host_check`).
There is no call to the maths library on the audio path and no `double` in a `float`
oscillator's `generate`, which a link gate holds, as it holds the test signals' image. The
design's members are `double`, as `tone_design`'s are, and are realised by a `constexpr`
constructor.

So a `float` image whose design is a constant links no software double, and one whose design is
made at run time links it, as `tone`'s does. On the M4F that is 17 routines and 3,936 bytes of
`.text` where the constant design has none and 260, and for `tone` 17 and 2,456 where it has
none and 396 (`double_probe.sh`). A voice sets a frequency for each note. With a frequency
control it does so through the control, and its design can stay a constant; a free oscillator
retuned at run time, on a core with no `double`, is what pays. Whether the design's members
stay `double` is in section 8's list.

`double` is the golden model and the pins' column; `float` is pinned against it.


## 6. Fixed point

D55 has the library's generators in `float` and `double`, a fixed format reached by `convert`
after the `emit`, and section 13 defers fixed-point generators. A fixed-point oscillator is a
part of its own after this one, by a design of its own (O6). It is a milestone of this work and
not a deferral: the maintainer's word of 2026-12-10 is that the plan has a milestone that
delivers the fixed-point implementations (O16, section 9). What it delivers is `oscillator`
with every shape and every control it then has, `phasor`, and `tone`, whose series the sine
shape is, in q15 and q31, with Q4.27 that design's to weigh. The model measured what it would
be, and that design starts from these numbers.

- **The controls cost nothing.** A q31 frequency is the increment and a q31 phase is the
  accumulator (S7, S16): neither is converted, clamped or multiplied.
- **The kernel in integers.** Values in Q1.30 in 32-bit words, products of 32 by 32, an edge's
  fraction 16 bits by one division of 32 bits by 16 after a count of leading zeros. It differs
  from the `double` kernel by at most 0.99 of a q15 step for a saw and a pulse and 0.29 for a
  triangle, its lines in q31 and in q15 are the `double` kernel's to a tenth of a dB, and its
  largest sample is 1.000000 (`fixed`). The 16-bit fraction is within two of its own steps of
  the quotient over 200,000 pairs.
- **A sine.** A fixed-point `tone` needs sin(pi/2 t) in integers. As t P(t^2) in Q2.30, four
  terms are within 0.02 of a q15 step, with a spur at -127.2 dB where an exact sine rounded to
  q15 has -126.9; six terms are within 5.7 q31 steps, with a spur at -193.6 dB (`sine`).

What that part adds to the work: a Q-format design for each of `oscillator`, `phasor`
and `tone`, the pins' Q15 and Q31 columns, saturation tests that the bound says should find
nothing, and a division an edge, which on Hexagon is a routine and not an instruction as far as
the author knows, counted before it is chosen.


## 7. What the model measured, and what the skeleton found and counted

### 7.1 The model

Every table of sections 4 to 6 that names a section of the model is the model's. The rest of
what it printed, in one place.

**The shapes, by the two-point kernel** (`shapes`), the largest line:

| | 111 Hz | 440 Hz | 1760 Hz | 3521 Hz | 7041 Hz |
|---|--:|--:|--:|--:|--:|
| pulse, width 0.50, sampled | -48.1 | -36.3 | -24.6 | -19.1 | -14.0 |
| pulse, width 0.50 | -59.4 | -48.0 | -37.6 | -33.9 | -33.0 |
| pulse, width 0.25 | -56.3 | -45.5 | -37.0 | -33.9 | -33.0 |
| pulse, width 0.05 | -45.0 | -34.0 | -23.8 | -13.5 | -11.2 |
| triangle, sampled | -96.3 | -72.5 | -49.2 | -38.2 | -28.0 |
| triangle | -107.6 | -84.2 | -62.2 | -53.0 | -47.0 |

A narrow pulse is the hard case: at width 0.05 its fundamental is small against its upper
harmonics, so the same aliases stand higher against it. A triangle's odd harmonics droop as a
saw's do, -0.29, -1.29 and -3.42 dB near 5, 10 and 16 kHz.

**The power of all such lines** against the harmonics' (`alias`): for a saw by the two-point
kernel, -46.9, -40.7, -33.4, -28.9 and -22.9 dB at the five frequencies.

**FM** (`fm`): what is not the reference's signal below 20 kHz, its power against the signal's.
The reference is the same edges through a windowed sinc of 32 crossings, weighted by sinc^2. A
steady saw at 440 Hz is -40.7 dB by this measure, which is `alias`'s power.

| Shape | Carrier | Modulator | Deviation | Largest sample | Without 4.4's turn | With it |
|---|--:|--:|--:|--:|--:|--:|
| saw | 440 Hz | 5 Hz | 44 Hz | 0.9835 | -40.8 | -40.8 |
| saw | 440 Hz | 111 Hz | 220 Hz | 0.9904 | -40.8 | -40.8 |
| saw | 440 Hz | 440 Hz | 440 Hz | 0.9828 | -41.3 | -41.3 |
| saw | 440 Hz | 111 Hz | 1321 Hz, through zero | 0.9978 | -37.6 | -37.6 |
| saw | 1760 Hz | 440 Hz | 3520 Hz, through zero | 0.9996 | -32.8 | -32.8 |
| pulse | 440 Hz | 111 Hz | 1321 Hz, through zero | 1.0000 | -39.3 | -39.3 |
| triangle | 440 Hz | 111 Hz | 220 Hz | 0.9939 | -76.6 | -77.3 |
| triangle | 440 Hz | 111 Hz | 1321 Hz, through zero | 0.9984 | -64.5 | -66.1 |
| triangle | 1760 Hz | 440 Hz | 3520 Hz, through zero | 0.9991 | -48.0 | -54.3 |

So FM costs the kernel nothing it does not already cost a steady shape of the frequencies the
modulation visits.

**Sync** (`sync`): lines that are not the sync source's harmonics, the largest and their power.

| Shape | Sync source | Synced oscillator | Restart on the frame | | By the kernel | |
|---|--:|--:|--:|--:|--:|--:|
| saw | 440 Hz | 660 Hz | -32.4 | -19.3 | -43.7 | -39.5 |
| saw | 440 Hz | 1043 Hz | -30.1 | -17.5 | -39.2 | -36.8 |
| saw | 440 Hz | 3139 Hz | -23.1 | -12.0 | -30.6 | -30.0 |
| saw | 1760 Hz | 4171 Hz | -16.9 | -11.3 | -32.0 | -30.0 |
| pulse | 440 Hz | 1043 Hz | -28.7 | -19.0 | -40.0 | -38.4 |
| triangle | 440 Hz | 1043 Hz | -33.7 | -21.9 | -49.5 | -43.1 |
| triangle | 1760 Hz | 5808 Hz | -15.9 | -12.0 | -37.0 | -36.5 |

### 7.2 The skeleton against the model

`oscillator_sketch.h` is the kernel of 4.4 over the library's generator contract, in the model's
order of operations: the three straight shapes by one kernel and the sine by `tone`'s series,
free, with a frequency control, with sync and with both; the four-point kernel beside it, free
and with a frequency control; and `phasor`. On the host, built with contraction off
(`host_check`):

| | `double` | `float`, against the `double` it should be |
|---|---|---|
| The two-point kernel against the model, 18 cases of 4,096 frames: each shape free, under FM, under sync and under both, and backwards | bit for bit | within 4.7e-07 |
| The sine, 4 cases | within 6.9e-16 | within 1.7e-07 |
| The four-point kernel, 5 cases, free and under FM | within 9.5e-13 | within 1.7e-07 |
| A synced oscillator given a phasor of its own design, against itself free | within 1.50e-09 | within 6.91e-06 |
| The largest sample of a straight shape before the clamp, 9,000 designs | the amplitude exactly | the amplitude exactly |

Writing it found eight things the draft did not have, each now in its section:

- the first frame after a reset turns no slope, and the state has a word for it (4.4);
- what the clamp is for, a design set between calls and a synced sine, and that only a frame
  something touched needs it (4.4);
- the part of a restarted frame after its restart is held to the increment (4.6);
- the control's conversion drops its fraction, and what that does to the check of a control
  that does not move (4.2);
- a synced sine passes its amplitude before the clamp by up to 0.39 of it, where the model's 40
  cases had 0.033 (4.8);
- a design made at run time links software double in a `float` image (5);
- one loop for the three straight shapes costs a saw half as much again on the M33 and the M55,
  and a loop chosen by shape once a call takes it back (4.1);
- GCC prints a type of two controls as a number (4.1).

### 7.3 The counts

Instructions a stereo frame in `float`, packets on Hexagon. The M4 is the one without an FPU,
whose `float` is a library's and whose rows say little of the method. A design is a constant
the compiler sees unless a row says it is made at run time, as a voice's is that sets a
frequency for each note. The kernels' table is 4.5's.

**A free oscillator, against `tone`** (`table.py`, 1, 2 and 9):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| `tone` | 717.0 | 37.2 | 36.2 | 37.2 | 10.3 |
| saw at 440 Hz | 146.0 | 26.9 | 26.9 | 26.9 | 16.1 |
| pulse at 440 Hz | 143.1 | 32.1 | 32.1 | 32.1 | 18.0 |
| triangle at 440 Hz | 183.8 | 29.0 | 29.0 | 29.0 | 17.6 |
| sine at 440 Hz | 717.0 | 37.3 | 36.3 | 37.3 | 10.9 |
| saw at 7040 Hz | 282.5 | 35.6 | 35.6 | 35.6 | 23.1 |
| pulse at 7040 Hz | 442.0 | 56.2 | 56.2 | 56.2 | 32.7 |
| saw at 440 Hz, its design made at run time | 174.1 | 30.4 | 30.4 | 30.4 | 16.1 |
| the same, its loop chosen by shape once a call | 164.1 | 26.3 | 21.5 | 21.5 | 9.9 |
| the same, the saw alone in the type | 138.7 | 25.2 | 20.2 | 20.2 | 9.4 |
| pulse at 440 Hz, its design made at run time | 142.8 | 32.7 | 32.7 | 32.7 | 18.0 |
| triangle at 440 Hz, its design made at run time | 186.2 | 32.3 | 32.3 | 32.3 | 17.6 |

A straight shape costs less than `tone` on every Cortex-M, having no series. In Hexagon's
packets the one loop costs more than `tone`, 16.1 to 18.0 against 10.3, and the saw's own loop
does not, at 9.9. An edge costs a saw 63.0 instructions on the M4F and a pulse 87.4
(`table.py`, 3), the division among them, so a saw at 7040 Hz, an edge in every 6.8 frames, is
still under `tone`. The skeleton runs a frame at a time and tests each for an edge. A free
oscillator can run from one edge to the next with no test in its loop, which the skeleton does
not do, so its free rows are a ceiling for a loop written that way.

**What a control adds a frame** (`table.py`, 4):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| saw: a frequency control that moves | 438.6 | 34.1 | 33.1 | 33.1 | 19.8 |
| saw: one that stands still | 131.9 | 18.2 | 17.2 | 17.2 | 11.9 |
| triangle: one that moves | 464.5 | 38.9 | 36.9 | 36.9 | 18.8 |
| sine: one that moves | 125.2 | 11.0 | 11.0 | 11.9 | 12.7 |
| saw at 1043 Hz synced at 440 Hz, over a free saw at 440 Hz | 153.1 | 21.3 | 21.4 | 21.4 | 15.0 |
| pulse the same | 171.6 | 26.9 | 27.0 | 27.0 | 14.7 |
| saw with both | 589.9 | 55.9 | 54.9 | 52.9 | 28.0 |
| a `phasor`'s frame, one channel | 56.2 | 8.2 | 8.2 | 7.2 | 1.8 |
| a `phasor`'s with a frequency control | 182.2 | 19.2 | 19.2 | 19.2 | 8.8 |

A frequency control that moves more than doubles a saw's frame: the conversion, and in every
frame the turn of 4.4 and its clamp. One that stands still costs about half of that. Sync's row
has its restarts, one in 109 frames, and the faster saw's own edges. With the loop chosen by
shape a saw with a moving control and a design made at run time is 54.3 instructions on the M4F
where the one loop has 69.3 (`table.py`, 9).

**An image's `.text`**, bytes, what one image has that another does not (`table.py`, 7, 8 and 9):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| A design made at run time: every shape, over `tone` | 2,944 | 2,176 | 2,104 | 1,864 | 4,544 |
| every shape, over the saw alone in the type | 1,088 | 1,024 | 976 | 1,648 | 2,592 |
| the loop chosen by shape adds | 256 | 192 | 248 | 240 | 448 |
| a frequency control adds | 640 | 512 | 528 | 944 | 1,344 |
| sync adds | 4,480 | 3,136 | 3,160 | 3,088 | 288 |
| both add | 4,160 | 3,072 | 3,088 | 3,544 | 1,920 |
| A constant design: a saw, over `tone` | 768 | 320 | 336 | 328 | 3,552 |
| a frequency control adds | 640 | 512 | 480 | 800 | -1,056 |
| sync adds | 1,856 | 1,216 | 1,192 | 1,192 | -1,120 |
| both add | 2,432 | 1,728 | 1,728 | 2,032 | 320 |

Two images differ by more than the one thing a row names, the compiler laying each out as a
whole, which is how a difference comes out negative and how both controls can add less than
one; Hexagon's rows show it most. Sync is the large one, about 3 KB on a Cortex-M where the
design is made at run time: the restart's three parts, each with its edges.

### 7.4 What neither shows

How the two-point kernel sounds, which no number here settles. A sync source that is itself
under FM, where the straight line between two phases is still exact but neither has a case of
it. A free oscillator's loop written from edge to edge. And the library's stage: these are a
sketch's counts, and the ratchet's will be CI's.


## 8. The questions, as the maintainer answered them

The first draft asked thirteen questions. The maintainer answered them on 2026-12-10, with two
more that the answers raised, and the sections above are written by the answers. O16 and O17
are two requirements the maintainer added the same day, while the audit ran.

| | The question | The answer | Where |
|---|---|---|---|
| O1 | The kernel: the two-point polynomial, the four-point B-spline or Brandt's table. | The two-point polynomial. | 4.4, 4.5 |
| O2 | Whether the card and the example name the oscillator at twice the rate, into `down2`, as the way to fewer aliases. | Both do. | 4.5 |
| O3 | The shape, in the design or in the type. | In the design. | 4.1 |
| O4 | Sync's frame: whether `phasor` writes the phase its frame ends at or starts with. | The phase it ends at, so that with the library's own sync source a restart is exact to the sample. | 4.6, 4.7 |
| O5 | The sine: a shape of `oscillator`, or a frequency control on `tone`. | A shape of `oscillator`. `tone` is untouched. | 4.8 |
| O6 | Fixed-point generators, in this work or after. | A part of its own after this one, by a design of its own. | 6 |
| O7 | A frequency control that is not a number. | It is 0, and not the range's lowest as S32 has it. A phase that is not a number is -1, which is S32. | 4.2, 4.6 |
| O8 | A pulse's width at signal rate. | A control of a unit of its own, a proportion on [0, 1], as a later part. The type's control parameter is shaped for three controls from the start. | 4.1, 4.9 |
| O9 | The order. | The amendment and the two headers, with their batteries, may land once pull request 83 has. The example, the C ABI's section, the notebook and the guide's page keep D61's order, after `svf`'s cutoff. | 9 |
| O10 | A restart as an event. | Left for the voice. The card says that `reset` between calls is a step. | 4.6 |
| O11 | The turn where the increment changes. | Corrected. | 4.4 |
| O12 | The names. | The types' names as written. A synced pair is the *sync source* and the *synced oscillator*; the literature's words for them are used nowhere, here or in the control design. | 4.6 |
| O13 | A second kernel, as a tier. | Room for one, a kernel parameter that defaults to the two-point polynomial; the table is a later part, once measured whole. | 4.1, 4.5 |
| O14 | Where it is written why the held form has its own name. | On the contract pages: the control contract's now, the generator's with the amendment. The guide gets a page on writing a controlled stage when `svf`'s cutoff exists to compile. | 3.1 |
| O15 | What is next. | This revision; a skeleton in C++ counted on the targets; an audit; then the decision. | 11 |
| O16 | Whether fixed point is delivered or deferred. | Delivered: the plan has a milestone for the fixed-point implementations. | 2.1, 6, 9 |
| O17 | Phase modulation. | An included and supported milestone. | 2.1, 4.10, 9 |

**What the answers and the skeleton leave to settle.** Each is the author's proposal in the
sections above, for the audit to try and the maintainer to choose. The first four are the
skeleton's:

- *More aliases removed, by rate or by the four-point kernel.* O1 chose the two-point kernel and
  O2 names twice the rate as the way to fewer aliases. Counted (4.5), twice the rate is 4.5 to
  18 times the frame for 22 to 24 dB, and the four-point kernel 13 to 30 % more for 11 dB, a
  frame of delay and twice the droop. The draft keeps both answers as they were given: the
  two-point kernel, and the card naming twice the rate with what it costs.
- *The control's conversion*: its fraction dropped, where the first draft had it rounded, and
  what a control that does not move is then equal to (4.2).
- *The design's members*: `double`, as `tone_design`'s are, so that a `float` image whose design
  is made at run time links software double (5). Members of `S` would end that and make
  `oscillator_design` unlike `tone_design`; the draft keeps `double`, and the card says that a
  voice moves its frequency by the control.
- *An enumerator for each union of controls*, so that GCC prints a name (4.1). The draft has
  none.
- *The control parameter as a set.* O8 asks that a third control break nothing. 4.1 answers
  with bits and an `operator|`; a list of units in a type would do it too. With bits GCC prints
  a type that takes two controls as a number, and Clang as it was written (4.1).
- *The kernel parameter's names*, `oscillator_kernel` and `two_point` (4.1).
- *The fifth unit*: its name and its fixed-point format, which are its own part's decision
  (4.9).
- *A `phasor`'s frequency that is not a number*, taken as 0 as the oscillator's is (4.2), so
  that the two stay together. O7 was asked of the oscillator.
- *By how much the oscillator at twice the rate passes the amplitude* after its decimator
  (4.5), which the card states and the model does not have.
- *How an oscillator takes a phase that modulates beside sync's* (4.10), both being phases and
  a stage's controls each of a unit of its own. It is that milestone's design to propose and
  the maintainer's to choose.
- *Which generators the fixed-point milestone covers.* The draft has `oscillator`, `phasor`
  and `tone` (section 6). `noise`, `pink_noise` and `impulse_train` stay on `PLAN.md` section
  13's list unless the maintainer says otherwise.
- *The order of the later parts* (section 9).


## 9. Pull requests, as a candidate

By O9 the first two wait on nothing but pull request 83, and the third keeps D61's order.

1. **The amendment.** `generator_traits.h`, `emit.h`, `inject.h`; the generator contract page,
   with its section on why the held form has its own name (O14); D55's row and 6.4 of
   `PLAN.md`; `generator.sdoc`, `emit.sdoc`, `inject.sdoc`; `noise.h`'s card; the glossary's
   row; the guide's two sentences, by a Fable agent (D53); a fixture generator with a control;
   the compile-fail cases of 3.3.
2. **`oscillator` and `phasor`**, in `float` and `double`: the two headers and the kernel;
   their requirements, the bound, the droop and the lines as Limits pinned at what the battery
   measures, the sine pinned to `tone`, and what the oscillator at twice the rate does to the
   bound; the battery in an image of its own, `catenae_tests_oscillator`, with pins; the
   ratchet's rows (free, under FM, under sync, each shape; and the saw at twice the rate with
   `down2`); a probe set and its link gate; the umbrella's entries; the glossary's four rows.
   The trial's `vco` is removed.
3. **The pages**, after `svf`'s cutoff. An example of a voice with FM and a synced pair, and
   the saw at twice the rate, its constants in a header; the C ABI's section, on the kind of
   row S41 brings; the executed notebook, which draws the spectra of section 7 from the
   shipping code; and the guide's page, by a Fable agent (D53).

Then four later parts, each a milestone by a design document, an audit and a decision of its
own, as every design here has gone. The first two are in `PLAN.md`'s row for this work by
name, the maintainer having asked for each on 2026-12-10:

4. **Fixed point** (O6, O16). `oscillator`, `phasor` and `tone` in q15 and q31, from section
   6's numbers: a Q-format design for each, the edge's fraction by one division, a sine in
   integers; their requirements and cards; the pins' Q15 and Q31 columns and the saturation
   tests in the oscillator's image; the ratchet's fixed-point rows, a probe set and its link
   gate; the example's fixed-point voice, the C ABI's rows, the notebook's section and the
   guide's.
5. **Phase modulation** (O17, 4.10). A phase offset as a control of `oscillator`, for every
   shape, free and beside the frequency control, and beside sync by whichever way the
   maintainer chooses there; its requirements, its battery and pins, its ratchet rows, and its
   part of the example, the notebook and the guide's page.
6. **A pulse's width at signal rate**, with its unit (O8, 4.9).
7. **The table as a second kernel** (O13, 4.5).

Whichever of the fourth and the fifth lands second covers the other: phase modulation after
fixed point is delivered in the fixed formats too, and fixed point after phase modulation takes
that control with the rest. The draft has fixed point first. The order of the four is the
maintainer's.

The first three, too, come after the audit and the maintainer's decision.


## 10. What would stop the work

Any of these is reported to the maintainer, not worked around:

- An `emit` or an `inject` of a generator with no control costing anything the amendment
  added: a byte of its state or workspace, or an instruction of its call, by the ratchet.
- MSVC unable to build a generator's two forms and their refusals in C++17.
- A sample above the amplitude in `float` or `double` before the clamp of 4.4, by more than
  the last rounding: the bound is a theorem of exact arithmetic, and a larger excess means the
  kernel is not the convolution. *The skeleton:* none, for a straight shape over one design
  (4.4). A design set between calls and a synced sine do pass it, for reasons that are not the
  kernel's, and the clamp is for them.
- The oscillator's pins differing between two hosts, with contraction off as the battery is
  built.
- The counts showing the two-point kernel at twice the rate, with `down2`, dearer on the M4F,
  the M33 or the M55 than the four-point kernel at the base rate for lines as low. That bears
  on the answers to O1 and O2, and is the maintainer's to weigh again. *Counted* (4.5): it is 16
  times the four-point kernel's frame on the M4F with `down2` and 4.0 times with `iir_down2`,
  and its lines are not as low but 11 to 13 dB lower. So the stop is not met as it is worded,
  and it is reported all the same, in section 8's list: for the four-point kernel's own 11 dB
  the four-point kernel is by far the cheaper.
- The counts showing the free oscillator dearer a frame than `tone`, which is 42.0
  instructions a stereo frame on the M4F (`bench/baselines.json`, `tone_f32`, Bench run
  47980779055's count over the workload's 64,000 frames). A shape's common frame is one
  multiply and no series, so that would mean the edge's search is not written as it should be.
  *Counted* (7.3): it is not, on any Cortex-M. Between the same markers `tone` is 37.2 on the
  M4F and the straight shapes 26.9 to 32.1. In Hexagon's packets the one loop for the three
  shapes is dearer than `tone`, 16.1 to 18.0 against 10.3, and the saw's own loop is 9.9.


## 11. What this draft has not done

- **Been audited.** Next, by O15, the skeleton and its counts being done. The convolution
  argument of 4.4, the citations of 2.2, each number, and the skeleton's findings and the
  choices made on them (7.2, section 8) are the audit's to check.
- **Counted the library's stage.** The counts are a sketch's, in `float`, of a skeleton that
  runs a frame at a time. The ratchet's rows come with the stage, from CI.
- **Written the amendment against the library.** 3.1 and 3.2 rest on the second audit's
  prototype of 8.3, which was written before the contract was built as pull request 83 has it.
- **Designed fixed point or phase modulation.** Each is a milestone of this work with a
  design of its own (section 9). Section 6 has what the model measured for the first, and 4.10
  what the second has to settle, the unit of its control above all.
- **Listened.** Every claim here is a spectrum.
- **Settled the requirements.** Section 9 names the documents, and their statements are
  written with the headers.
