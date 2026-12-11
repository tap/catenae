<!-- Copyright 2026 Timothy Place -->

# An oscillator with FM and sync, and the generators' amendment: their design

**Status: a draft, of 2026-12-10, revised the same day by the maintainer's answers to its
questions (8.1); then by a skeleton of it in C++, checked against the model and counted on the
five keys (section 7); then audited (`docs/audits/2026-12-10-oscillator-design.md`: 49
findings, 5 of them major) and revised by the maintainer's eleven choices on that record, each
as recommended, and by every finding (8.2 to 8.4; `docs/audits/2026-12-10-oscillator-design-response.md`
says what was done for each). The maintainer answered what the revision brought on 2026-12-10
(8.6, O18 to O27) and decided the design the same day: it is D62, *An oscillator with FM and
sync*, numbered when it lands. Nothing of it is in the library yet.** This is
the design of the fourth step of the work on controls and events (D61, `docs/design/control.md`
section 10): the amendment by which a generator may declare control ports (D55 as accepted with
D61), and the first generator written for it, an oscillator whose frequency is a signal and
which a second oscillator can restart. The trial found the need (`trial/README.md`, T2 and T3),
and D61's 8.3 says what this step has to design and to measure. Its pull requests are section
9's, the first of them the amendment.

It is written over the contract as its first step built it, pull request 83, which reached
`main` on 2026-12-10 as `cf8b624`. Where this document and `PLAN.md` disagree, `PLAN.md` is
right; where it and `docs/design/control.md` disagree, that document is right, since it is
decided and this is not.

Section 1 lists what is settled already and binds this step. Sections 2 to 6 are the design,
each choice the maintainer made marked with its question's number, as (O3) for the draft's
questions and (Q2) for the audit's. Section 7 is what the model measured, and what the skeleton
found and counted. Section 8 is the questions and the choices as the maintainer answered them,
what the revision decided that no answer covers, what it brought to the decision, and the
decision's answers. Sections 9 to 11 are the pull requests, what would stop the work, and what
this design has not done.

Each number comes from a throwaway sketch, `docs/sketches/oscillator/`, whose `README.md` lists
its sections. In this document a name in parentheses is the section that prints the number
beside it:

| Written | The command |
|---|---|
| (`alias`), or any other section | `python3 docs/sketches/oscillator/model.py alias` |
| (`chain`) | `python3 docs/sketches/oscillator/model.py chain build-oscillator/twice_chain` |
| (`host_check`) | `build-oscillator/host_check build-oscillator/vectors.txt`, built and fed as the sketch's `README.md` says |
| (`host_check_not_held`) | the same program over the skeleton with an edge's fraction not held to 1, as it was audited |
| (`twice_chain`) | `build-oscillator/twice_chain` |
| (`table.py`, 4), a table by its number | `python3 docs/sketches/oscillator/table.py`, over the sketch's `counts_<key>.json` |
| (`double_probe.sh`), (`type_names.cpp`) | as the sketch's `README.md` has them |

The model needs numpy alone and runs whole in about a minute. A signal is measured over 65,536
frames at 48 kHz, a period of every tone it uses, so a harmonic falls on a bin and any other
line is an alias. *A line* below means one that is not a harmonic, below 20 kHz, in dB against
the largest harmonic, unless a sentence says otherwise.

**A count is the skeleton's.** `oscillator_sketch.h`, in `float`, was counted under QEMU with
the ratchet's plugin between the call markers: instructions a stereo frame, the mean over 200
calls of 64 frames, on the M4 without an FPU, the M4F, the M33 and the M55, and packets on
Hexagon. It is not the ratchet's and no baseline is made from it; the sketch's `README.md` says
what else to know when reading one. A count given with no key is the M4F's. The counts are of
the skeleton as the audit's choices mended it; every checksum of the 42 workloads counted before
the audit is the same after it, and the skeleton as it was audited is kept as
`docs/sketches/oscillator/as_audited/`, where the audit's record finds it.


## 1. What is settled already

Rows of `docs/design/control.md` section 1, and D55, as they bind this step. Nothing here
reopens one.

| | Settled | What it means here |
|---|---|---|
| S4 | A control is mono: one value a frame drives every channel of its stage. | An oscillator writes the same sample on every channel, as `tone` does. |
| S6 | A control is absolute: the parameter itself. A base, a depth and a law are built upstream. | The frequency control is the frequency. Vibrato, drift, detune and bend are a chain that makes it, and the oscillator has no parameter for any of them. |
| S7, S50 | A frequency is a fraction of Nyquist, c = 2f/fs, on [-1, 1); a negative one is through-zero FM. Its q31 word is a 32-bit phase increment bit for bit. In `float` and `double` it may be exactly 1. | The control's word is what the phase gains in a frame. The card says what happens at 1. |
| S14, S51 | What a control determines is computed once a frame, for every channel, and a test pins it. | The oscillator computes one sample a frame and copies it. |
| S16 | A phase is in half-cycles on [-1, 1), wrapping; its q31 word is a 32-bit accumulator's. | Sync's control is the sync source's accumulator, read as a signed word. A phase out of range wraps (Q8). |
| S24, S42 | D55 is accepted with D61 and amended by it: a generator reads no audio and may declare control ports. The sentences the amendment replaces are listed in 8.3, and `generate` gets the held form. | Section 3. |
| S27 | During a flush a control is held at its last value, and before any frame where the design rests. | `generate_held`; a frequency control rests at the design's frequency as the control's own conversion puts it (Q1, 4.2). |
| S32, S66 | A control out of range is clamped; one that is not a number is told by its bits. | 4.2 and 4.6. By the maintainer's answers a frequency that is not a number is 0 here, and not the range's lowest (O7), and a phase out of range wraps, that unit's rule beside this one (Q8). |
| S35 | A controlled stage has `run` with each control after `out`, and `run_held`; no `run` of four arguments. | A controlled generator has `generate` with each control after `out`, and `generate_held`; no `generate` of two. |
| S36, S73 | A holder publishes the controls inside it; a stage with a control has one type or name in its chain. | An `emit` or an `inject` declares its generator's controls as its own, and two oscillators in one chain are told apart by a name. |
| 3.2 | A stage that runs has its controls each of a unit of its own. | FM is a frequency and sync a phase, so one oscillator takes both. A pulse's width is neither: at signal rate it is a control of a unit of its own, in a later part (O8, 4.9). |
| 8.3 | Sync is the sync source's phase: from the phase at a frame and at the frame before, the synced oscillator finds that the sync source wrapped and where between the two frames, and resets there. How the fraction is taken from the two phases is this part's to design and to measure. | 4.6, and section 7. |
| D55, D47 | The library's generators are in `float` and `double` first; a fixed-point generator is new design. `PLAN.md` section 13 defers fixed-point generators. | Section 6: a part of its own after this one (O6), covering every generator (O22). |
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

- **Fixed point**: every generator in the fixed formats, `oscillator`, `phasor`, `tone`,
  `noise`, `pink_noise` and `impulse_train`, delivered and not deferred (O6, O16, O22, section
  6).
- **Phase modulation**: a phase offset as a control of `oscillator`, included and supported
  (O17, 4.10).
- A pulse's width at signal rate, with a unit of its own (O8, 4.9).
- A second kernel. The type has room for one, and the minimum-phase table and the four-point
  polynomial are weighed beside each other in a part of its own, once measured whole (O13, Q5,
  4.5).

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

The audit's conformance reviewer checked every record below against the paper or its
publisher's listing and gave the pages; where a paper's own text was not read, the entry says
so.

- T. Stilson and J. Smith, "Alias-free digital synthesis of classic analog waveforms", Proc.
  ICMC, Hong Kong, 1996, pp. 332-335. The problem stated: a shape with a step has harmonics
  without end, and sampling it folds them. Their band-limited impulse train is the root of what
  follows. Its own text was not read (the archive refused it); the attribution is from the
  descriptions in the JASA and DAFx-16 papers below.
- E. Brandt, "Hard sync without aliasing", Proc. ICMC, Havana, 2001, pp. 365-368. The
  band-limited step, held as a table of an oversampled windowed sinc and added where a step
  falls between two samples; made minimum phase so that nothing is needed before the step. It
  is the method 8.3 names. Section 4.5 measures it and does not take it, for reasons that
  section gives. It also names the case of 4.8: "Hard-synced sine, finally, has no Cn
  continuity. This approach cannot synthesize it exactly."
- V. Välimäki and A. Huovilainen, "Antialiasing oscillators in subtractive synthesis", IEEE
  Signal Processing Magazine 24(2), March 2007, pp. 116-125. The step's residual as a
  polynomial on the two samples either side, from a triangular pulse: no table. The
  attribution is the JASA paper's: "originally proposed by Välimäki and Huovilainen".
- V. Välimäki, J. Pekonen and J. Nam, "Perceptually informed synthesis of bandlimited classical
  waveforms using integrated polynomial interpolation", J. Acoust. Soc. Am. 131(1), Pt. 2, 2012,
  pp. 974-986. The polynomial residuals of higher order, the cubic B-spline's on four samples
  among them (its Table VII); a perceptual measure of which aliases are heard; and, in its
  Table VIII, the fundamental to which each kernel is free of audible aliasing (4.4).
- F. Esqueda, V. Välimäki and S. Bilbao, "Aliasing reduction in soft-clipping algorithms",
  Proc. 23rd EUSIPCO, Nice, 2015, pp. 2059-2063. Its Table 1 has the two-point band-limited
  ramp's residuals, d^3 / 6 and -d^3 / 6 + d^2 / 2 - d / 2 + 1/6, which is (1 - d)^3 / 6: the
  correction for a change of slope this design uses.
- F. Esqueda, V. Välimäki and S. Bilbao, "Rounding corners with BLAMP", Proc. 19th DAFx, Brno,
  2016, pp. 121-128. The band-limited ramp in its four-point form, for a triangle's corner among
  other things; it says that "a two-point version of the polyBLAMP function can be found in"
  the EUSIPCO paper above, which is why that paper is the one cited for the residual.
- J. Chowning, "The synthesis of complex audio spectra by means of frequency modulation", J.
  Audio Eng. Soc. 21(7), September 1973, pp. 526-534. Through-zero FM: "the instantaneous
  frequency of the modulated carrier at times becomes negative" (4.2), and the equation of
  4.10.
- A. La Pastina and S. D'Angelo, "A general antialiasing method for sine hard sync", Proc.
  DAFx20in22, Vienna, 2022. On the synced sine of 4.8, which the audit named. Its text was not
  read for this design, and its method is not taken.

The draft also cited Nam, Välimäki, Abel and Smith, IEEE Trans. Audio, Speech and Language
Processing 18(4), 2010, pp. 773-785, for nothing; it is not cited here (finding 15). The
polynomials this document uses are not copied from a paper: 4.4 derives them as a step and a
ramp convolved with a B-spline, and the model checks each against that definition (`check`).

The trial's `vco` (`trial/taptools/`) is TapTools' oscillator carried onto the generator
contract, and is not a source. `oscillator` is written from the literature, as `svf` was, and
the trial's `vco` goes when it lands, as the trial's `svf` went when CS's landed (Q11).

### 2.3 What the work changes

- **D55's words, and 8.3's list.** `PLAN.md` (D55's row, section 6.4's table),
  `docs/contracts/generator.md`, `requirements/generator.sdoc`, `generator_traits.h`'s card,
  `noise.h`'s card, the glossary's row, and two sentences of the guide's Test signals. The
  command `docs/design/control.md` 8.3 gives finds sixteen lines today; one is D58's row, which
  is another matter, and one is the traits' assertion, which stays. And beyond that list, which
  the audit found (finding 14): `PLAN.md`'s and the generator page's words that the library's
  own generators "are test signals"; `docs/contracts/control.md`'s table of holders, which has
  no row for `emit` and `inject` and leaves them "with the generators' part"; `emit.h`'s and
  `inject.h`'s cards, whose port is "interleaved audio or a spectrum" where an `emit` of
  `phasor` has control ports; and the control design's sentence that "Brandt gives the
  band-limited step that is placed at that fraction", which O1 answered otherwise.
- **The plan's order.** `PLAN.md` has the amendment "in that work's fourth pull request", and
  O9 lets it land ahead of the units' stages and `svf`'s cutoff. The rows say so when the
  design is decided, and not before.
- **Headers.** `generator_traits.h`, `emit.h` and `inject.h` change. `catenae/oscillator.h` and
  `catenae/phasor.h` are new, with the kernel in `catenae/detail/`. `tone.h` does not change
  (O5); its conversion of a frequency is used by `oscillator` as it stands (Q6).
- **The contract pages.** `docs/contracts/generator.md` gains the amendment, and the section the
  control contract page has, on why the held form has its own name (O14), with the rest of a
  controlled generator as Q1 has it.
- **The glossary.** *sync source*, *synced oscillator*, *edge* and *restart* (O12), and a second
  sense of *kernel*, how an edge is band-limited, told apart in its row as *profile*'s two are
  (finding 25).
- **The trial.** Removing its `vco` reaches `trial/README.md`, three files of
  `trial/taptools/`, `NOTICE.md`, the CG row of `PLAN.md`, `CLAUDE.md` and the sentence of
  `docs/design/svf.md` that names it; and T8 and T14, which are about the `vco`'s figures and
  its `vco_params`, are settled first (Q11): T8 is closed, `convert` staying among `float` and
  the fixed formats (O25), and T14 decided, `detail/with.h` and `detail/made.h` becoming
  public in a change of their own (O26).
- **Nothing of the chain's.** The chain's entries, the rule of where a control may enter and
  every holder are the first step's, and an `emit` is a stage to them.


## 3. The generators' amendment

The second audit of the control design wrote 8.3 into a copy of the library's headers
(`docs/sketches/control/audit2/prototype.patch`: `generator_traits.h`, `emit.h`, `inject.h`).
This design's audit applied it to the contract as pull request 83 built it, where it builds and
the repository's seven generator and control test files pass over it. Two things of it are
changed here by the maintainer's choice (Q9): `emit` and `inject` take their `run` from a base
chosen by the generator's list of controls, and 3.1's five refusals are each a message of the
library's own. The audit's contract reviewer wrote that shape as a patch of the library's
headers (`docs/sketches/oscillator/audit/shape_b.patch`), built it with GCC 13 and Clang 18 at
C++17, 20 and 23 and both check levels, and ran the audit's cases over it (findings 10 and 11).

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

**A control's rest value** is the generator's to say, from its design, and it is a value the
control can hold (Q1): the held form from a reset is then `generate` with that value repeating,
by construction, as CAT-STAGE-021 and the harness's check have it for a stage. A generator whose
design holds a parameter more finely than its control can puts its control's rest where the
control's own conversion of that parameter puts it, and its card says how far that is from the
free generator of its design; the oscillator's says it in 4.2. A design set after a reset and
before any frame is the one whose rest the held frames take (8.4).

The second name is the decided design's (8.3), after a stage's `run_held` (S35), and for the
same two reasons. The first audit of the control design put a stage that had both forms under
the one name `run` inside four holders that had not been taught controls: each compiled, and of
64 frames ran 64 held and none with its control (that audit's finding 3). And the held form is
not the free generator. After a call with controls it carries on at the last value each
control had, which a `generate` of two arguments would not say. The control contract page has
the reasons for a stage (`docs/contracts/control.md`, "Why the held form has its own name"),
and the generator contract page gains the same with the amendment; the guide gets a page on
writing a controlled stage when the first one, `svf`'s cutoff, exists to compile (O14).

`generator_traits<T>` gains `controls` and `has_controls`, and one `static_assert` for each of
five refusals, each printing a message of the library's own (Q9):

1. a `controls` that is not a list of control ports: not a `control_list`, or one that holds a
   port that is not a control port;
2. a `generate` that does not take the list's views;
3. a missing `generate_held`;
4. a `generate` of two arguments beside a list, `noexcept` or not;
5. two controls of one unit.

Under the prototype's three files the audit found the first refusal printing five errors, none
of them the library's, a list of a plain port compiling, and a `generate` of two arguments that
is not `noexcept` let through beside a list, so that a holder written before controls compiled
around it; under the reviewer's shape each case is one error with its own message (finding 11;
`audit/refusals.cpp`). The traits' assertion that a generator has no input port stays as it is:
a control port is not an input port.

A generator has no latency and no tail, and the amendment does not give it one. When a control
takes effect is its generator's card's to say; the oscillator's says it in 4.2 and 4.6.

### 3.2 `emit` and `inject`

Each takes its `run` from a base chosen by its generator's list of controls (Q9). For an empty
list the base is today's `emit` and `inject` whole: today's `run`, and no `controls` member.
For a list of ports the base declares the generator's `controls` as its own, as a stage that
runs declares a list of ports (control.md 3.3), a generator not being a stage that `named`
could take; its `run` takes exactly those views after `out`, as a function and not a template,
and passes them to `generate`; and its `run_held` calls `generate_held`. So with a generator
that has controls there is no `run` of four arguments, and no member is chosen by `enable_if`,
which is where MSVC was most likely to differ (section 10). `inject` takes a call a block at a
time, and gives each block its part of every control.

An `emit` or an `inject` of a generator with no control is then today's type, with today's
members, bits and cost: no `controls` member, `run` one function, the same 12 bytes, 4 of state
and 1 of workspace, and the same instructions in 51 of 57 builds of eight functions from `-O0`
to `-Os` and for the M4F, the M33 and the M55; the six at `-O0` gain three constructor frames
of the base, which an optimizing build folds away (finding 10). The prototype's shape gave
every `emit` a `controls` and made its `run` a template over a pack; 3.2's sentence was not
true of it. Section 10 makes any cost in the ratchet's workloads a stop.

At the call the control is named by the stage that holds the generator, by its type or by a
name on it (S36). `named` and `emit` are stages, so the call is a chain's:

```cpp
using fm_saw = oscillator<float, 2, oscillator_control::frequency>;

constexpr auto voice = chain(name<lead>(emit{fm_saw{design}}));

voice.process(memory, buffer, buffer, control<lead, unit::frequency>(pitch));
```

The draft had `name<lead>(emit{...})` called with `process`, which does not compile; with
`chain(...)` around it it does (finding 12; `audit/snippets.cpp`).

A chain that an `emit` heads has nothing ahead of it, so the rule of where a control may enter
(control.md 3.6), that every stage ahead is frame-synchronous and of ratio 1, holds there by
having nothing to check (the audit's note 28). Two oscillators share one chain as
`emit{a} | inject{b}`, each with a name, which is how a sync source that is heard and the
synced oscillator it restarts are one chain. `parallel` refuses a stage with a control (S15),
so they are not two arms.

### 3.3 The harness, the fixtures and the refusals

An `emit` of a controlled generator is a stage with controls, so the generic harness drives it
through each of its checks and through the five that are a control's own
(`tests/support/catenae_test/harness.h`): any division into calls, a control that does not move
against the designed stage, the held form, a control out of range or not a number, and reset.
The held form's check reads the rest value from the generator (Q1), as a stage's does. Those
checks are each proven already on a fixture broken in the one way it finds
(`tests/fixtures/catenae_fixtures/controlled.h`), so the amendment adds no broken fixture. It
adds one generator with a control to the fixtures, the simplest that shows a value taken once a
frame, and through it tests `emit`, and `inject` at a block that does not divide the call; and
a generator of two controls whose test gives each by name and sees which parameter moved, the
order of `controls` and of `generate`'s views being what the traits cannot tell apart (finding
26).

The compile-fail cases are the five refusals of 3.1, and a holder of the reader's own that
calls `generate` with two arguments on a generator with controls.

### 3.4 The requirements and the sentences

`requirements/generator.sdoc` gains what the traits check of `controls`, the held form's
statement and a control's rest; CAT-GENERATOR-001's "a generator that declares an input port
fails too" stays. `emit.sdoc` and `inject.sdoc` gain the carrying. The sentences reworded are
8.3's list and those 2.3 adds to it, and the two of the guide's page are a Fable agent's to
reword (D53).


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
    double           frequency = 0.0;  ///< cycles per sample, signed, taken modulo 1 as tone's
    S                amplitude = S{1}; ///< the peak; a negative one inverts the shape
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
what the maintainer asked of this parameter for a pulse's width (O8, 4.9); the audit's reviewer
found the same 136 symbols and the same disassembly with one added. It answers T3: the trial's
`vco` and `vco_driven` are one template.

The type refuses a `Control` with a bit no control has, by an assertion of its own: in the
skeleton as it was audited such a type was refused only by accident of its overloads, in words
about something else (finding 26). The traits cannot tell the order of `controls` from the order
of `generate`'s views, both being spans of the format, so the battery gives each control by
name and sees which parameter moved.

A compiler's message prints such a type two ways. Of the skeleton's, GCC 13 prints the one that
takes both as `sketch::oscillator<float, 2, (sketch::oscillator_control)3>`, and Clang 18 as it
was written, `control::frequency | control::sync`, the program's alias for the enumeration
among it (`type_names.cpp`). An
enumerator for the union, `frequency_sync = 3`, would give GCC a name to print, and a third
control would then bring four enumerators and not one. There is none (Q10).

**Which kernel.** The last parameter is how an edge is band-limited. It has one value, the
two-point polynomial of 4.4, and is there so that a second is an enumerator added later and not
a parameter added later (O13, 4.5). Added later as a parameter, a partial specialization written
over the three there are would go on compiling and silently not match a type of the new kernel.
An enumerator added later breaks a `switch` that names every one, which the warning sets ask
for and which then says so; that is the reason, and not that an enumerator breaks nothing (the
audit's note 27).

One design type serves every `oscillator`. Its `frequency` is in cycles per sample, as `tone`'s
and a filter spec's are, and a control is a fraction of Nyquist, twice that, which the card says
once (S29). It is where a free oscillator runs, and where a frequency control rests (4.2). It is
taken to its 32-bit word by `tone`'s own conversion, one function in the library (Q6): modulo
1, to the nearest word with a tie rounded up, and 0 where it is not finite or is 1e9 or more,
as `tone`'s card has it. The word is read as a signed increment: a frequency below 0 runs the
shape backwards, a saw that falls, and one past a half is the same as that frequency less 1, a
half itself being half a cycle a frame backwards (8.4). So the free sine is `tone` at every
design (4.8). A frequency control is not taken so: it clamps at Nyquist, by S32 (4.2).

**The ranges, in one place.** Several things here run to 1 or to a half, in three units, and
they are the same for every shape and every `oscillator_control`:

| | Range | Its unit | Outside it, and not a number |
|---|---|---|---|
| The output | from -amplitude to +amplitude; the amplitude is 1 unless given | the port's samples | |
| The frequency control | [-1, 1] | a fraction of Nyquist: 1 is half the rate, forwards | clamped (S32); not a number is 0 (O7) |
| The design's `frequency` | any, taken modulo 1 | cycles per sample: 1/2 is half the rate | `tone`'s: not finite, or 1e9 or more, is 0 (Q6) |
| The sync control | [-1, 1), wrapping | half-cycles: the whole range is one cycle | wrapped; not finite is -1, the lowest (Q8) |
| The design's `phase` | any, taken modulo 1 | cycles | `tone`'s, as the frequency's |
| A pulse's `width` | between 0 and 1, held a word inside either end | cycles | clamped; not a number is the lowest (Q8) |
| The amplitude | any finite value | the port's samples | a negative one inverts the shape (Q8) |
| A width control, in its later part (4.9) | [0, 1] | a proportion, of a unit of its own | |

The design's frequency and the control's differ by two. That is S29's for the filter, kept here
so that `oscillator_design` reads as `tone_design` does; the card says it once. A negative
amplitude inverts the shape, each sample the positive one's negation, as `tone`'s does; the
clamp's bound is the amplitude's magnitude (8.4). In the skeleton as it was audited a width
that is not a number was undefined behaviour, and a negative amplitude was cut by the clamp
(finding 9); `host_check` now has both as this table does.

The shape is a member of the design and not of the type (O3): the three straight shapes are
one kernel (4.3), and the sine shares their phase, their controls and their restart (4.8). A
`set_design` between calls changes the shape, the width and the amplitude from the next frame
and leaves the running phase alone, so the oscillator is continuous in phase, as `tone` is.

An image that wants only a saw carries every shape's code. Counted, with the design made at run
time (`table.py`, 7): 1,024 bytes of `.text` on the M4F, from 848 on the M55 to 2,688 on
Hexagon, over an image whose type has the saw alone. And in one loop for the three straight
shapes a saw's frame is 30.5 instructions where the type with the saw alone has 25.3 on the
M4F, and on the M33 and the M55 30.5 where it has 20.3: the loop tests for a second segment a
saw does not have. A loop for the saw alone, chosen by the shape once a call, takes that back,
26.4 on the M4F and 21.5 on the M33 and the M55, for 240 to 768 bytes more (`table.py`, 9), and
writes the same bits: the audit's reviewer compared every frame of 2,000 designs of 2,048 frames,
free, under each control and under both, in both formats, and none differs. So the stage chooses
its loop by the shape once a call (Q7); 7.3 has the rows, under sync and under both controls
too. Where the design is a constant the compiler sees, it keeps the one shape's code and none
of this is paid.

The configuration holds the design realised: the increment and the starting phase as 32-bit
words, the width as one, and the two segments' rows of 4.3 scaled by the amplitude, in `S`. The
skeleton's is 96 bytes in `float` and 136 in `double`, of which 40 are the design it was made
from, which the skeleton keeps and the library's would give back from its words, as `tone`
does (`host_check`). It is trivially copyable. Its state is the phase, what the frame before
left for this one (4.4), and, by its controls, the last increment, the sync source's last word
and whether a frame has run since a reset (4.4): five words at most, 20 bytes in `float` and 32
in `double`, and no state for each channel.

### 4.2 The phase, and a frequency that is a control

The phase is a 32-bit integer that wraps, 2^32 to a cycle, as `tone`'s is. Frame n's sample is
the shape at the phase the frame starts with, and the frame then adds its increment. So a
frame's frequency says how far the phase moves from this frame to the next.

With a frequency control the increment is the control's value each frame: in `float` and
`double`, c times 2^31 with its fraction dropped, a signed word, 2^31 - 1 at and above 1 and
-2^31 at and below -1; in q31, were there a fixed-point oscillator, the control's own word with
nothing done to it (S7). A negative increment runs the phase backwards, which is FM through
zero. At exactly 1 the increment is the largest below half a cycle, 2^31 - 1, so that it is a
signed word in every format; the card says so (S50). A value that is not a number is told by
its bits (S66) and taken as 0, a phase that stands still. S32 would take it as the range's
lowest, which here is Nyquist backwards; the maintainer chose 0 for this control (O7), which is
what `tone` makes of a frequency that is not finite, and the card says so. A `phasor`'s
frequency control does the same, so that a phasor and an oscillator given one control stay
together (4.7).

**The fraction is dropped** (Q10). The conversion is one multiply and one conversion to an
integer, which rounds toward zero, and the audit's reviewer found it agreeing with this rule on
every one of the 2^32 `float` values. Rounding to the nearest word instead costs a saw 6.0
instructions a frame on the M4F, 4.0 on the M33, 7.0 on the M55 and 3.0 packets on Hexagon
(`table.py`, 4), in a workload whose control is above 2^-8 of Nyquist, where, as the next
sentences say, the rounding never acts: the two workloads print one checksum. In `float` a
product between 2^23 and 2^24, a control of 2^-8 to 2^-7 of Nyquist, 94 to 188 Hz at 48 kHz,
has a half for a fraction where it is odd, and adding a half makes a tie that rounds to even,
so a rounding there is a word wrong at about half of them and one that is right costs more
again. A `float` control of 2^-7 or more has no fraction to drop: its product is a whole
number. Below that, and in `double`, dropping it is an error of less than one word, 11 uHz at
48 kHz.

A control that does not move is the free oscillator of that increment bit for bit: from the
increment on the two run the same arithmetic. The harness's check gives the free oscillator the
control's increment as its design and needs no tolerance.

**Where a frequency control rests** (Q1). Before any frame, and in the held form until a value
has been given, a frequency control is at its rest value, the design's frequency (S27). The type
rests where the control's own conversion of that value puts it: the design's frequency is taken
to its word as a free oscillator's is (4.1), the word to a value of `S`, a fraction of Nyquist,
and that value to an increment by the conversion above (8.4). So the held form from a reset is
`generate` with that value repeating, by construction, and CAT-STAGE-021 and the harness's check
stand as the contract built them. The type gives the value, `rest_frequency()`, so that a host,
the battery and the harness's rest signal read it and do not compute it. The draft rested at the
design's own word, and in `float` no control value reaches most of those words: the audit found
the held form unlike `generate` at most designs (finding 1).

The price, which the card states: a controlled oscillator left alone is the free oscillator of
its design bit for bit in `double`, whose values hold every word exactly, and in `float` up to
64 words from it, 0.7 mHz at 48 kHz, a `float` holding 24 bits. Over every whole hertz from 20
to 20,000 at 44.1, 48 and 96 kHz, 59,943 designs, with an oscillator that has a frequency
control, one with a sync source too, and a `phasor` with a frequency control: the held form from
a reset is `generate` at the rest value bit for bit at every design in both formats, and the
controlled type's increment is the free type's at all 59,943 in `double` and at 2,894 in
`float`, at most 64 words, 0.715 mHz, from it (`host_check`). Before any frame the held form
runs at the rest of the design set last, a design set after a reset among them (8.4; the
audit's note 36).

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
and for the slope the two-point band-limited ramp of Esqueda, Välimäki and Bilbao's EUSIPCO
paper, whose Table 1 has both expressions (2.2). The model checks both residuals against the
definition above, and the kernel a frame at a time against the same edges rendered at once, to
8e-12 (`check`); the audit's reviewer found them equal to a numerical convolution to 2.1e-12
and, in exact rationals, the kernel's output equal to its definition. The skeleton in `double`
is the model's kernel bit for bit over 24 cases: each shape free, under FM, under sync and under
both, and backwards, 4,096 frames each, and six of 8 frames that begin on an edge and are
restarted there (`host_check`).

**No delay.** An edge between frames n and n + 1 is known at frame n, since frame n has its
increment. Frame n's sample is written with its part, and the other part waits one frame in the
state. So the oscillator answers its controls with no latency, under FM and under sync alike.

**The fraction.** d is the phase past the edge over the increment's magnitude: one division for
an edge, and none for a frame without one. A saw at 440 Hz of 48 kHz has an edge in one frame
of 48,000 / 440, 109. Floored to 16 bits the fraction leaves every line where it was and the
largest below the fundamental at -148.7 dB where the exact fraction has -158.5; at 12 bits that
is -125.0 (`fraction`).

**An edge's fraction is held to 1** (Q2). In a restarted frame the move before the restart is
the increment less the part after it, and that part is rounded toward zero (4.6), so the move
before can be a word longer than its share. An oscillator that starts such a frame exactly on an
edge and runs backwards then had the edge placed before the frame's start: phase 0 is an edge
of a saw and of every pulse, and a reset to the default design under a frequency control of 0
stands there. The audit found the written sample wrong and, before the clamp, up to 3
amplitudes past (finding 2), in the model and the skeleton alike, and section 10's third stop
met. Held to 1, the edge is at the frame's start at the earliest, which is where it is. The
model and the skeleton hold it, and the integer kernel of section 6 held its own already.

**Where the increment changes.** Under FM the phase's line turns at each frame, so the shape's
slope in time changes there too, by the shape's slope times the change of increment. That is an
edge exactly on a sample, d = 0, and its correction is a sixth of the turn on that one sample.
The design includes it: one multiply in a frame whose increment moved. With it the output is
exactly the convolution above, whatever the controls do, which gives the bound below. It
changes no number for a saw or a pulse, whose steps dominate, and under deep FM it takes a
triangle from -48.0 to -54.3 dB of error against the reference (`fm`). It is in (O11). It is
derived here from the convolution and checked against it; no published source for it was
found (section 11).

**The first frame after a reset turns nothing.** There is no frame before it for the slope to
have turned from, so its own increment is taken as the one before it. The state has a word that
says no frame has run since a reset (Q7). The skeleton found the need: a state that starts at
the rest increment makes a first control value unlike it a turn, and a control at Nyquist over
a design at rest would add a third of the amplitude to a triangle's first sample, a sixth of a
turn of two amplitudes a frame.

**What follows from the convolution.**

- *A bound.* The triangle is nowhere negative and its area is 1, so each sample is a weighted
  mean of the shape's values: **no sample exceeds the amplitude** in exact arithmetic, at any
  frequency, under any FM and any sync, and in `float` and `double` by no more than the last
  rounding (Q2). The model's largest are 0.9945 for a saw, 1.0000 for a pulse and 0.9984 for a
  triangle over 400 frequencies to 0.45 of the rate; 1, a pulse's flat top, over six runs under
  FM, five with deviations of 0.44 to 3.5 kHz and one of 16.8 kHz, three with a sync source; and
  1.000000 over 300 designs a cell that begin on an edge, run backwards and are restarted there,
  in five bands of increment from 1 word up, where the fraction not held reaches 3.95 (`bound`).
  The skeleton's largest before its clamp, over twelve seeds of 1,500 designs a row of 2,048
  frames in calls of 1 to 17 frames, every frequency to half the rate either way, free, under a
  frequency control that is a sine or noise over its whole range and at its ends, under a sync
  source to half the rate either way, and under both, is the amplitude, in `double` and in
  `float`. Over 100,000 designs a row that begin on an edge, in four bands of increment from 1
  word up, backwards and forwards, with a sync source and with a frequency control turning
  there too, it is the amplitude in `double` and one rounding past it in `float`, 1.2e-07, at
  17 to 1,000 words (`host_check`). At increments of 16 words or fewer, which Q2 asked to be
  measured after the change, nothing is left in either format; the audit's reviewer had 7e-10
  in `double` there, by a mend of that reviewer's own. Whether a fixed-point oscillator needs
  saturation inside is that milestone's to measure (section 6).
- *What the clamp is for.* Three things, none of them the kernel over one design. The last
  rounding, as `tone`'s clamp is. A design set between calls: what the old design's last edge
  left for the next frame is added to the new design's first. Over twelve seeds of 20,000 pairs
  of designs, the largest of each seed passes the new amplitude before the clamp by 5.5 to 8.9
  times it, which is 0.987 to 1.000 of the old amplitude, and the 64 frames after it pass the new
  amplitude by nothing (`host_check`). The card says that a design set between calls is a bare
  change, as a reset is (4.6, Q7). And a sine under sync (4.8). A frame that no edge, turn,
  carry or restart touched is the shape's own value, within the amplitude as it is computed, so
  the stage clamps only the frames something touched (Q7): the skeleton does, and is the model
  bit for bit.
- *The mean.* It is the shape's own: a saw's and a triangle's is 0.
- *The response.* A harmonic at frequency f is the ideal shape's times sinc^2(f/fs). At 48 kHz
  that is -0.31, -1.26, -3.30 and -5.28 dB at 5, 10, 16 and 20 kHz, the formula's values
  (`alias`), and it is a Limit on the card as the formula at stated frequencies. The model's
  harmonics of a saw at 440 Hz nearest those frequencies, the 11th, 22nd, 36th and 45th, measure
  -0.29, -1.18, -3.23 and -5.17. That droop is the kernel's price.

**What it leaves** is 4.5's table: a saw's largest line is -59.3 dB at 111 Hz and -22.7 dB at
7 kHz, where the shape sampled has -48.1 and -12.0. What is heard of it is Välimäki, Pekonen and
Nam's measure: whether any alias stands above the larger of the harmonics' masking thresholds
and the threshold of hearing. By their Table VIII, a saw at 44.1 kHz, the two-point polynomial
is free of audible aliasing to a fundamental of 2135 Hz and the four-point B-spline to 7845 Hz;
the card states both (Q5). The draft read the model's largest line below the fundamental as
that measure, and it is not: the audit's reviewer applied the paper's measure at 48 kHz and
found the audible lines of the two-point kernel at 7 kHz to be smaller ones between 1.3 and 4.5
kHz, the largest below the fundamental standing 8 dB under the fundamental's masking (finding
16). The same kernel at twice the rate, into a decimator by 2, has -46.6 dB at 7 kHz and a
quarter of the droop, with limits of its own (4.5).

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

| Kernel | Droop at 16 kHz | Largest sample of a pulse | Frames an edge touches |
|---|--:|--:|--:|
| two-point polynomial | -3.30 dB | 1.0000 | 2 |
| four-point B-spline | -6.60 dB | 1.0000 | 4 |
| windowed sinc, 8 crossings | 0.00 dB | 1.2733 | 16 |
| minimum-phase step, 8 crossings | 0.00 dB | 1.4929 | 16 |
| minimum-phase step, 16 crossings | 0.00 dB | 1.6431 | 32 |

(`alias`, `bound`.) The polynomials' droop is the formula's value at 16 kHz, sinc^2 and
sinc^4; the tables' is a harmonic's near it, under 0.01 dB. The tables are of the smoothed step,
64 entries a frame, read with linear interpolation. The four-point kernel's 1.0000 is from its
fourth frame on: in its first three a turn reaches before the first frame, and the audit's
reviewer found the second passing the amplitude before the clamp (the audit's note 38, not run
again here). The later kernel's part measures them.

The four-point B-spline is the same idea of a higher order, the cubic B-spline of the paper's
orders 2, 3 and 4, and two up: 11 dB fewer aliases, twice the droop, and a frame of delay,
because an edge between n and n + 1 changes sample n - 1. For a generator that means every
control acts a frame late, sync included. By the paper's own measure it is free of audible
aliasing to 7845 Hz where the two-point kernel is to 2135 (4.4).

Brandt's minimum-phase table is the cleanest by far: 64 dB below the two-point kernel at 7 kHz
with 16 crossings, and nothing before the edge. Its costs are a table of 2,049 entries, 8 KB in
`float`; 32 pending corrections an edge in a ring; a pulse that reaches 1.64 times its
amplitude at 16 crossings and 1.69 at a width of 0.05 (`bound`), so headroom or saturation in
fixed point, as the chain at twice the rate has below; a mean that moves with frequency, by 2f
times the kernel's mean delay of 2.2 to 2.7 frames (`alias`); and a second table for a
triangle's corners.

**The kernel is the two-point polynomial** (O1), and the maintainer kept it on the audit's
figures (Q5). It has no table, no delay, a bound that is a theorem, the shape's own mean, one
division an edge, and a triangle's corners by the same arithmetic. What it gives up is 11 dB
to the four-point kernel and far more to a table, at the base rate, and by the paper's measure
it is free of audible aliasing to about 2 kHz where the four-point kernel is to about 8.

**What the two polynomial kernels cost**, a saw in `float`, instructions a stereo frame and
packets on Hexagon, the M4 the one without an FPU (`table.py`, 3, 5 and 6):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| two-point, 440 Hz | 148.6 | 27.0 | 27.0 | 27.0 | 15.1 |
| four-point, 440 Hz | 167.2 | 30.4 | 30.5 | 30.6 | 12.8 |
| two-point, 7040 Hz | 294.2 | 37.1 | 37.1 | 37.1 | 22.3 |
| four-point, 7040 Hz | 554.7 | 46.4 | 46.7 | 49.0 | 24.0 |
| two-point, an edge | 1058.5 | 73.0 | 73.0 | 73.0 | 52.0 |
| four-point, an edge | 2818.0 | 116.0 | 118.0 | 134.0 | 82.0 |
| two-point at 96 kHz into `down2`, an output frame | 4461.4 | 491.2 | 491.2 | 575.5 | 102.6 |
| two-point at 96 kHz into `iir_down2`, an output frame | 1671.1 | 120.4 | 124.4 | 124.4 | 58.2 |

On the M4F the four-point kernel is 13 % more a frame at 440 Hz and 25 % more at 7 kHz, an
edge costing it 1.6 times the two-point kernel's, for its 11 dB, its frame of delay and twice
the droop.

**More, by rate** (O2, Q5). The card and the example name the oscillator at twice the rate as
the way to fewer aliases: `emit{oscillator} | down2`, the chain's own composition, with its
controls given at the high rate. Nothing new is built for it. Beside it the card names
`emit{oscillator} | iir_down2` as the cheaper, which at its defaults is the nonlinear-phase
variant of the recursive half-band. Its cost is every frame's, twice over, and a decimator's.
The model's row for twice the rate, which stood in an ideal decimator, is replaced by the real
chains, the skeleton at 96 kHz into the library's `down2<float, 2>` and `iir_down2<float, 2>`
(`chain`, `twice_chain`):

| A saw, its largest line | 111 Hz | 440 Hz | 1760 Hz | 3521 Hz | 7041 Hz | The kernel's droop at 16 kHz |
|---|--:|--:|--:|--:|--:|--:|
| two-point at 48 kHz | -59.3 | -47.4 | -35.3 | -29.2 | -22.7 | -3.30 dB |
| four-point at 48 kHz | -70.5 | -58.7 | -46.6 | -40.3 | -33.4 | -6.60 dB |
| two-point at 96 kHz into `down2` | -81.5 | -69.5 | -58.8 | -52.7 | -46.6 | -0.80 dB |
| two-point at 96 kHz into `iir_down2` | -81.3 | -69.4 | -58.8 | -52.7 | -46.6 | -0.80 dB |

At these five tones the chain is 22.0 to 23.9 dB under the two-point kernel at the base rate
and 10.8 to 13.2 under the four-point. Across the band it is not so simple. Over 512 saws from
1 to 10 kHz, the largest line of each: the chain is under the two-point kernel at the base rate
at every one, by 13.3 to 29.4 dB through `down2` and 13.1 to 34.7 through `iir_down2`; against
the four-point kernel it is from 18.9 and 24.3 dB below it to 5.2 and 5.3 above it, above it at
25 of the 512, fundamentals from 6912 to 9305 Hz. Its worst line, -42.5 dB through `down2` and
-42.4 through `iir_down2`, is at 9516 Hz, a harmonic the rate of 96 kHz itself folds under 20
kHz, which no decimator removes: an ideal one has -42.4 there. Where a decimator adds to that,
it is a harmonic between 28 and 30 kHz that folds to 18 to 20 kHz, inside the band measured:
each decimator's gain for a tone at the higher rate is -31.8 and -38.3 dB at 27,981 Hz, -46.5
and -51.7 at 28,976, -60.5 and -62.0 at 29,529, and -80.3 and -77.6 at 30,000, `down2`'s first
(`twice_chain`). So `down2` stands above an ideal decimator by up to 9.0 dB, at 9346 Hz (-44.2
against -53.3), and `iir_down2` by up to 2.5 (`chain`). The card states the chain's lines across
the band as a Limit, and 8.5 reports what that does to the four-point comparison.

The chain's output is not bounded by the amplitude as the oscillator's own is: a decimator
rings at an edge, as any low-pass does. Its largest sample, 2,000 designs a row from 20 Hz to
20 kHz of 48 kHz, unit amplitude, after 1,024 output frames (`twice_chain`):

| Into | Saw | Pulse, width 0.5 | Pulse, width 0.05 to 0.95 | Triangle |
|---|--:|--:|--:|--:|
| `down2<float, 2>` | 1.1298 | 1.2303 | 1.3401 | 0.9996 |
| `iir_down2<float, 2>` | 1.3514 | 1.5437 | 1.7884 | 0.9995 |

These are the card's Limits for the chain (Q5), the table's figures rounded up: 1.13 for a saw
and 1.35 for a pulse through `down2`, 1.36 and 1.79 through `iir_down2`. The cheaper chain passes the amplitude as far as
the minimum-phase table does, so a largest sample past the amplitude counts against neither of
the two ways to fewer aliases, and this design no longer counts it against the table.

Counted, in the table above: an output frame of the chain is 491.2 instructions on the M4F
with `down2`, the FIR half-band of the economy profile, and 120.4 with `iir_down2`. That is 18
and 4.5 times the two-point kernel's frame at the base rate, and 16 and 4.0 times the
four-point kernel's. Of it the decimator is 437.7 and 67.0: the chain less a saw frame at 48
kHz and a frame no edge touches, its saw at 96 kHz passing the edges one saw passes at 48 kHz
(`table.py`, 6). What it buys is the table before and a quarter of the droop, with the
decimator's latency. So it is the way to fewer aliases than either polynomial kernel has at the
base rate at most fundamentals, and for the four-point kernel's own 11 dB the four-point kernel
is by far the cheaper way. Section 10's fifth stop is met at the 25 fundamentals as it is
worded, and 8.5 reports it.

**A second kernel, later** (O13, Q5). The maintainer asked whether there should be two
qualities to choose from, as a converter has profiles. The answer is room for one now, the
`oscillator_kernel` parameter of 4.1, and the second as a part of its own once it has been
measured whole, which weighs the four-point polynomial beside the minimum-phase table of 16
crossings, with the paper's figures for the first. For the table: 64 dB fewer aliases at 7 kHz,
no droop, and a cost that follows the edges and not the frames. A saw at 440 Hz has an edge in
one frame of 109, so 32 corrections an edge are a third of one a frame, where twice the rate
doubles every frame and adds a decimator, 4.5 to 18 times the frame as counted above; on cost
the table is likely the better way to more, and it is not counted. For the four-point
polynomial: 11 dB at 13 to 25 % more a frame, no table, and the same bound and mean, for a
frame of delay. Against the table, it is another contract and not the same one at better
numbers, which is why a kernel is a value parameter with rows of its own on the card, as a
half-band's phase is, and not a profile:

- its mean moves with the frequency, by an edge's height times the kernel's mean delay of 2.65
  frames (`alias`) times the edges a frame, and has to be taken out, under FM too;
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

**The control's word.** A value is taken to a signed 32-bit word as a frequency's is (4.2):
times 2^31, its fraction dropped. A value outside [-1, 1) wraps into it first. S32 clamps a
control that is out of range; a phase is periodic, S16 has it "wrapping", and the wrap is that
unit's rule beside S32's (Q8). A value that is not finite, an infinity or not a number, is -1,
the range's lowest (S32). A value so large that the format holds only even numbers there is an
even number of half-cycles, phase 0.

**The test, on the words.** At frame n the synced oscillator has the control's word m and the
one before it, m'. A cycle began between them if m' < 0 <= m and the change from m' to m, taken
the short way round, is upward. It is said of the words and not of the values: the conversion
drops a fraction toward zero, so a value within a word below 0 is the word 0 and is not below
0. From a reset, a source at -1e-09 and then at 0.25 is the word -2 and restarts the
oscillator; at -4e-10 it is the word 0 and does not (`host_check`). The cycle began a fraction
d = m / (m - m') of a frame before the later value: the phase is a straight line between the
two, so this is exact for a sync source of constant frequency across the frame, and it is
8.3's "where between the two frames". The synced oscillator then, within its frame:

1. moves by the part of its increment before the restart, 1 - d of it, and corrects any edge of
   its own on the way;
2. is put at its design's `phase`, where a reset starts it: 0 unless given, and 0 in the model.
   The jump in its value and in its slope is one more edge, at fraction d, corrected on the
   same two samples by the same kernel;
3. moves by the rest of its increment, d of it rounded toward zero, and corrects any edge on
   the way.

The rounding in step 3 is not a detail. Rounded down, an edge the synced oscillator crosses just
after restarting while it runs backwards lands before the restart, and the output passes the
amplitude: the model found it, by 4.5e-8, and prints it both ways (`bound`). The part before
the restart is the increment less that part, so it can be a word long, which is why an edge's
fraction is held to 1 (4.4). A frame has at most five corrections, two for each part and the
restart.

In `double` the part after the restart is the exact quotient's, rounded toward zero, or a word
less: never more, over 2,174,935 restarts, and a word less in 38,263 of them. In `float` the
fraction and the product are each rounded, and the part is up to 251 words more than the exact
one's or 225 less over 1,001,750 restarts at every increment, and 64 either way where the
source is a `phasor` and the oscillator runs at 1 to 8 times it (`host_check`). The bound does
not rest on it: an edge's fraction is taken from the phase as it was moved, and the searches
of 4.4 are in `float` too. The part is held to the increment's magnitude: in `float` the
fraction can round to 1 and the magnitude up, 2^31 - 1 to 2^31, and their product would not be
a signed word. The skeleton found that (Q7).

**Which frame.** The crossing the control shows lies between its frames n - 1 and n. The synced
oscillator finds it at frame n and places the restart in the frame that starts there, between
its samples n and n + 1: one frame after the control shows it, exactly. With a kernel that
changes the sample before an edge, nothing that reads the control as it arrives and adds no
delay can do otherwise; a minimum-phase kernel can, which is what Brandt's is for, and 4.5 has
its price. `phasor` (4.7) therefore writes the phase its frame *ends* at. A synced oscillator
given that restarts in the same frame as an oscillator of the phasor's design wraps, at the same
fraction, so the two agree in time to the frame and within it. The first frame is the
exception: before any frame the source is taken at 0, so a phasor whose design starts it just
short of a wrap is not seen to wrap in its first frame. A host that makes the sync source's
phase itself, by any other means, has the restart a frame late, and the card says so (O4).

In value the two differ, and by a bound. Step 3's rounding displaces every edge after a restart
by up to a word of phase, and a `float` phasor's top 24 bits by up to 256 words, so the two
samples at an edge move by about the amplitude times 2 over the increment in words, and 512
over it in `float`. A triangle and a sine have no step and move far less. Measured, a synced
oscillator given a phasor of its own design against itself running free, the amplitude 1, over
8,192 frames at eight frequencies (`host_check`):

| | A saw or a pulse, at worst | At | The bound there | A triangle or a sine, at worst |
|---|--:|--:|--:|--:|
| `double` | 5.10e-08 | 440 Hz of 48 kHz | 5.08e-08 | 1.46e-09 |
| `float` | 8.97e-05 | 55 Hz of 48 kHz | 1.04e-04 | 4.17e-07 |

Where the increment divides a cycle exactly the two are the same bits in `double`. So the
difference grows as the frequency falls, and the card states it as that bound and not as a
figure.

**What does not restart it.** A sync source that runs backwards: its phase passes 0 going down.
A sync source whose phase moves half a cycle or more in a frame, which is taken the short way
round as moving back. A `phasor` at exactly half the rate is not seen, the synced oscillator
being the free one bit for bit; a word short of it is seen in `double` and restarts the
oscillator every second frame, and in `float`, whose phasor carries 24 bits, it is not, where
512 words short is (`host_check`). The draft had a source at Nyquist never seen (the audit's
note 34). And a held control (S27): the sync source stands still, so the synced oscillator runs
free. Before any frame the sync source is taken to be at 0, where the synced oscillator's own
cycle starts. A value that is not finite is -1 and restarts nothing itself: neither -1 from any
value nor any value from -1 is a rise through 0 the short way. It can hide a restart that was
due.

**What it measures.** A saw at 2.37 times a sync source of 440 Hz has a largest line of -39.2 dB
by the kernel. With its own edges by the kernel and only the restart left on the frame it has
-32.3, so the restart's fraction buys 6.9 dB; the shape sampled with no kernel at all has
-30.1. A triangle has -49.5 where either of the other two has -33.7. The fraction's bits from
6 up change none of the saw, the pulse and the triangle by more than 0.1 dB (`sync`). With the
synced oscillator's own frequency moving as well the error against the reference is -37.1 dB
and the largest sample 0.9820.

**A restart between calls.** A note that begins wants the phase put at its start. `reset` does
that and drops what the frame before left, so the jump is a bare step, and the card says so. An
event that restarts with the jump band-limited, the kernel's correction at d = 0, is three
lines, and is left for the voice it belongs to (O10).

### 4.7 `phasor`

```cpp
enum class phasor_control : std::uint8_t { none, frequency };

struct phasor_design {                 // an aggregate, with a with_ setter for each member
    double frequency = 0.0;            ///< cycles per sample, taken as an oscillator's is
    double phase     = 0.0;            ///< cycles: where a reset starts
};

template <typename S, phasor_control Control = phasor_control::none>
class phasor;
```

A generator whose output port is `control_port_for<S, unit::phase>`: one channel, the phase of a
32-bit accumulator in half-cycles. It is made from its design, and has `design()` and
`set_design()` as every stage and generator with parameters does; the design is one type for
every format, its members `double` as an oscillator's are (8.4). Frame n is the phase after
frame n's increment, the phase the frame ends at (4.6). With `phasor_control::frequency` it
declares that control and has the held form, its increment is the control's, and it rests as
the oscillator does (4.2, Q1). So a sync source under FM can be followed: the phasor and the
oscillator that is heard beside it are given one frequency control and make the same
increments, in integers, so they stay together for ever.

In `double` the word is exact. In `float` it is the word's top 24 bits, so that it is never 1,
in steps of 256 words. A synced oscillator reading that finds its fraction to one part in the
source's increment over 256: 12.8 bits under a sync source at 20 Hz of 48 kHz and 15.2 at 110
Hz, the base-2 logarithm of 2^32 f / fs / 256. `fraction` has 12 bits leaving the largest line
below a fundamental of 111 Hz at -125.0 dB. A phasor's frame is 8.2 instructions on the M4F,
and 19.2 with a frequency control (`table.py`, 4). The skeleton's is 24 bytes and its state 12,
its design 16 (`host_check`).

`chain(emit{phasor<float>{...}})` is a chain of one stage whose ports are control ports. The
host runs it in place into a buffer and gives the buffer to the synced oscillator's chain as
`control<synced, unit::phase>(buffer)`, two calls a block, until the last step of D61 gives a
chain that holds the chain that makes its control (S34). The audit's contract reviewer built
that against the library and it runs: the buffer restarts a synced oscillator (finding 13).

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
phase, from the same word for the design's frequency (Q6), so that the free oscillator of that
shape is `tone` bit for bit at every design, a requirement with no range and a pin, as
`ramped_biquad` at rest is `biquad`. Of 15 stated designs, a half and past it, either infinity
and what is not a number among them, and 200,000 at random with a frequency and a phase from
-2 to 2 cycles, no frame differs in either format (`host_check`). It has no edge of its own,
and no turn where the increment changes: its samples are the sine's at the phases the control
gives. In a type without sync, what a straight shape's last edge left when the design was set
to a sine is taken by the first frame of the next call, once, as 4.4 has a design set between
calls (8.4).

**Its restart.** A restart is a step and a change of slope, corrected by the same kernel on the
same two samples, and what is left is a jump in curvature. Brandt's paper names the case and
leaves it: "Hard-synced sine, finally, has no Cn continuity. This approach cannot synthesize it
exactly." La Pastina and D'Angelo's paper is on this case (2.2); this design keeps the kernel
the straight shapes have and did not weigh that paper's method. Measured (`sinesync`), lines
that are not the sync source's harmonics:

| Sync source | Synced oscillator | Restart on the frame | Where the sync source wrapped, uncorrected | The step | The step and the slope |
|--:|--:|--:|--:|--:|--:|
| 440 Hz | 660 Hz | -37.2 | -70.3 | -70.3 | -81.6 |
| 440 Hz | 1043 Hz | -34.2 | -47.2 | -58.1 | -58.5 |
| 440 Hz | 3139 Hz | -23.1 | -48.4 | -59.3 | -59.4 |
| 1760 Hz | 4171 Hz | -20.3 | -34.5 | -42.0 | -45.4 |

So a synced sine is cleaner than a synced saw, which has -39.2 dB in the second row's case
(`sync`), having no edge but its restart. The slope's correction buys 0.1 to 11.3 dB over the
step's alone, most at low ratios, and the maintainer kept it (Q3).

**Its bound is not a theorem, and has a closed form.** Let a restart fall on a sample, from an
angle x past a peak to x short of the next. The step is 0 and the slope turns by 2w sin x a
frame, w the radians a frame; the kernel puts a sixth of the turn on that sample, which is
then cos x + (w / 3) sin x, at most sqrt(1 + w^2 / 9) where tan x = w / 3. With every frequency
within c of Nyquist, w is at most pi c. The audit's reviewer derived it (finding 3). So before
the clamp a synced sine passes its amplitude by at most

    sqrt(1 + (pi c)^2 / 9) - 1

of it, and this is the card's Limit (Q3):

| Every frequency within | The closed form | A grid of every restart | The grid, a design of phase 0 | A search at random, twelve seeds |
|--:|--:|--:|--:|--:|
| 0.125 of Nyquist | 0.0085 | 0.0085 | 0.0000 | 0.0005 to 0.0075 |
| 0.25 | 0.0337 | 0.0337 | 0.0000 | 0.0151 to 0.0327 |
| 0.5 | 0.1288 | 0.1288 | 0.0000 | 0.0884 to 0.1261 |
| 1 | 0.4480 | 0.4480 | 0.2928 | 0.3636 to 0.4382 |

(`host_check`: the grid is 512 phases before the restart, 512 the design restarts to and 8
places in the frame, forwards and backwards, in both formats.) The grid equals the closed form
and no search passes it; it is not proven as a bound (section 11). The excess is not the
sine's curvature across a frame, as the draft had it: it is the slope's correction landing on
a sample already near the peak. With the step alone corrected the audit's reviewer has the
supremum at 0.0028, 0.0109, 0.0417 and 0.1401. A design whose phase is 0 restarts at a zero
crossing and passes nothing while every frequency is within half of Nyquist, which the card
says too. The model's own search, 40 cases, had 1.033 (`sinesync`), and the draft's four
figures were one seed's largest.

The clamp of 4.4 therefore does real work for this shape, and the card says the straight
shapes are bounded by the kernel and the sine by the clamp, by how much, and when by nothing.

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
has: its width is a parameter, and it takes no signal for it. A design's width that is not a
number is the range's lowest, as S32 has a control that is not one, so that the later control
and the design agree (Q8).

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
- *Out of range.* It inherits the rule the maintainer gave sync's control (Q8): a phase out of
  range wraps, and one that is not finite is the range's lowest.

What is done now: `oscillator_control` is a set (4.1), so the control is an enumerator added
then, and the kernel's increment is already a frame's. By the author's reading nothing in 4.1
to 4.8 has to change for it, which that part's design and its audit are to try.


## 5. Floating point

The phase, the width and the comparisons that find an edge are integers in every format. Past
the phase the arithmetic is in `S`: the value is a row's offset plus its slope times the phase
as a fraction of a cycle, and an edge's fraction is one division. In `float` the kernel
differs from `double` by at most 9.9e-8 and has the same lines to a tenth of a dB (`float`); the
skeleton's `float` is within 4.7e-07 of the model's `double` over its 24 cases (`host_check`).
There is no call to the maths library on the audio path and no `double` in a `float`
oscillator's `generate`, which a link gate holds, as it holds the test signals' image. The
design's members are `double`, as `tone_design`'s are, and are realised by a `constexpr`
constructor (Q10).

So a `float` image whose design is a constant links no software double, and one whose design is
made at run time links it, as `tone`'s does. On the M4F each of the two links the same 17
entries of libgcc's double arithmetic, 14 bodies and 1,896 bytes, where a constant design links
none (`double_probe.sh`). That is the cost, about 1.9 KB, for the oscillator and for `tone`
alike, and the card says so. The two images' `.text` says more and compares unlike things:
4,036 bytes against 260 for the oscillator and 2,456 against 396 for `tone`, the oscillator's
run-time image holding every shape and the edges' search where its constant image is a saw
alone.

A voice sets a frequency for each note. With a frequency control it does so through the
control, and its design can stay a constant; a free oscillator retuned at run time, on a core
with no `double`, is what pays.

`double` is the golden model and the pins' column; `float` is pinned against it.


## 6. Fixed point

D55 has the library's generators in `float` and `double`, a fixed format reached by `convert`
after the `emit`, and section 13 deferred fixed-point generators. A fixed-point oscillator is a
part of its own after this one, by a design of its own (O6). It is a milestone of this work and
not a deferral: the maintainer's word of 2026-12-10 is that the plan has a milestone that
delivers the fixed-point implementations (O16, section 9), and at the decision that it covers
every generator (O22). What it delivers is `oscillator` with every shape and every control it
then has, `phasor`, `tone`, whose series the sine shape is, `noise`, `pink_noise` and
`impulse_train`, in q15 and q31, with Q4.27 that design's to weigh. The model measured the
oscillator's part of it, and that design starts from these numbers; the other three it has not
measured.

- **The controls cost nothing.** A q31 frequency is the increment and a q31 phase is the
  accumulator (S7, S16): neither is converted, clamped or multiplied. Nor has a q31 control a
  rest that differs from the design's word (Q1).
- **The kernel in integers.** Values in Q1.30 in 32-bit words, products of 32 by 32, an edge's
  fraction 16 bits by one division of 32 bits by 16 after a count of leading zeros, held to 1.
  Against the `double` kernel it is within about 2 q15 steps for a saw and a pulse and half a
  step for a triangle (`fixed`): 0.99 and 0.29 at the model's five tones, whose increments
  have 14 significant bits so that the division is exact, and up to 2.00 and 0.46 at
  increments that are not multiples of 2^16, 440 Hz of 48 kHz among them at 1.11. The 16-bit
  fraction is within two of its own steps of the quotient over 200,000 pairs, and that is what
  shows through; with a fraction of 31 bits every case is within 0.00 of a step. Its largest
  line and its lines' power, in q31 and in q15, are the `double` kernel's to a tenth of a dB;
  the largest line below the fundamental is not, where the format's own floor stands above it
  (a triangle at 111 Hz in q15, -149.9 dB where `double` has -211.3). Its largest sample is
  1.000000.
- **A sine.** A fixed-point `tone` needs sin(pi/2 t) in integers. As t P(t^2) in Q2.30, four
  terms are within 0.02 of a q15 step, with a spur at -127.2 dB where an exact sine rounded to
  q15 has -126.9; six terms are within 5.7 q31 steps, with a spur at -193.6 dB (`sine`).

What that part adds to the work: a Q-format design for each of `oscillator`, `phasor`
and `tone`; the choice between the 16-bit fraction's 2 steps and a longer division; the pins'
Q15 and Q31 columns; whether the kernel needs saturation inside, which this design no longer
says it does not (Q2): the model's integer kernel never passes 1.000000 at its tones, and its
search on an edge, running backwards and restarted, is that part's to make; and a division an
edge, which on Hexagon is a routine and not an instruction as far as the author knows, counted
before it is chosen.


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
saw's do: of a triangle at 440 Hz, the odd harmonics nearest 5, 10 and 16 kHz are -0.29, -1.29
and -3.42 dB against the ideal shape's.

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
modulation visits. A row depends on the phase of the sine that moves the increment: the third,
with that sine turned by eighths of a cycle, is -41.3, -39.3, -37.9, -39.1, -41.2, -42.7, -43.7
and -42.7 dB.

**Sync** (`sync`): lines that are not the sync source's harmonics, the largest and their power.
*Sampled* is the shape with no kernel, restarted on the frame. *On the frame* has the synced
oscillator's own edges by the kernel and only its restart on the frame, so the last two pairs
of columns differ by the restart's fraction alone.

| Shape | Sync source | Synced oscillator | Sampled | | On the frame | | By the kernel | |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| saw | 440 Hz | 660 Hz | -32.4 | -19.3 | -35.8 | -20.9 | -43.7 | -39.5 |
| saw | 440 Hz | 1043 Hz | -30.1 | -17.5 | -32.3 | -19.7 | -39.2 | -36.8 |
| saw | 440 Hz | 3139 Hz | -23.1 | -12.0 | -23.2 | -14.0 | -30.6 | -30.0 |
| saw | 1760 Hz | 4171 Hz | -16.9 | -11.3 | -20.6 | -13.0 | -32.0 | -30.0 |
| pulse | 440 Hz | 1043 Hz | -28.7 | -19.0 | -33.0 | -21.5 | -40.0 | -38.4 |
| triangle | 440 Hz | 1043 Hz | -33.7 | -21.9 | -33.7 | -21.9 | -49.5 | -43.1 |
| triangle | 1760 Hz | 5808 Hz | -15.9 | -12.0 | -15.9 | -12.1 | -37.0 | -36.5 |

### 7.2 The skeleton against the model

`oscillator_sketch.h` is the kernel of 4.4 over the library's generator contract, in the model's
order of operations: the three straight shapes by one kernel and the sine by `tone`'s series,
free, with a frequency control, with sync and with both; the four-point kernel beside it, free
and with a frequency control; and `phasor`, with its design, its control port and its held
form. On the host, built with contraction off (`host_check`):

| | `double` | `float`, against the `double` it should be |
|---|---|---|
| The two-point kernel against the model, 24 cases: each shape free, under FM, under sync and under both, and backwards, 4,096 frames each, and six of 8 frames that begin on an edge and are restarted there | bit for bit | within 4.7e-07 |
| The sine, 4 cases | within 6.9e-16 | within 1.7e-07 |
| The four-point kernel, 5 cases, free and under FM | within 9.5e-13 | within 1.7e-07 |
| The free sine against `tone`: 15 stated designs (a half and past it, either infinity, not a number, 2^-33 backwards, 1e9) and 200,000 at random, 64 frames each | no frame differs | no frame differs |
| The held form from a reset against `generate` with each control repeating its rest value: 59,943 designs, an oscillator with a frequency control, one with a sync source too, and a `phasor` with a frequency control | bit for bit at every design | bit for bit at every design |
| One call, a frame a call and calls of 1 to 17 frames, 80,000 runs | no bit differs | no bit differs |
| The largest sample of a straight shape before the clamp, twelve seeds of 1,500 designs a row | the amplitude at most | the amplitude at most |
| The same over restarted frames that begin on an edge, 100,000 designs a row | the amplitude at most | 1.2e-07 of it past, one rounding |

Writing it found eight things the draft did not have, each now in its section:

- the first frame after a reset turns no slope, and the state has a word for it (4.4);
- what the clamp is for, a design set between calls and a synced sine, and that only a frame
  something touched needs it (4.4);
- the part of a restarted frame after its restart is held to the increment (4.6);
- the control's conversion drops its fraction (4.2);
- a synced sine passes its amplitude before the clamp, by up to 0.45 of it (4.8);
- a design made at run time links software double in a `float` image (5);
- one loop for the three straight shapes costs a saw half as much again on the M33 and the M55,
  and a loop chosen by shape once a call takes it back (4.1);
- GCC prints a type of two controls as a number (4.1).

The audit found nine more in the skeleton as it then was, kept as `as_audited/`. Each is mended
in the skeleton and the model, and `host_check` has a section that fails without the mend:

- an edge's fraction passed 1 in a restarted frame that begins on an edge and runs backwards
  (4.4; finding 2);
- a controlled type's held form from a reset was not `generate` at its rest value (4.2;
  finding 1);
- a design's frequency was not taken as `tone` takes it at and past a half (4.1; finding 6);
- a width that is not a number was undefined behaviour, and a negative amplitude was cut by
  the clamp (4.1; finding 9);
- a run divided into calls could write -0 where one call writes +0 (finding 19): what a frame
  leaves for the next is now told by its not being zero;
- a sync source within a word below 0 was not below 0 (4.6; finding 20);
- in a type without sync a straight shape's leftover outlived a sine (4.8; finding 21);
- `phasor` had no design type, no control port and no held form (4.7; finding 13);
- a `Control` with a bit no control has was refused by accident, and the skeleton's name
  `control` was ambiguous with the library's `control<Stage, Unit>()` (4.1; finding 26).

Every checksum of the 42 workloads counted before the audit is the same after the mends.

### 7.3 The counts

Instructions a stereo frame in `float`, packets on Hexagon, of the mended skeleton. The M4 is
the one without an FPU, whose `float` is a library's and whose rows say little of the method. A
design is a constant the compiler sees unless a row says it is made at run time, as a voice's
is that sets a frequency for each note. The kernels' table is 4.5's.

**A free oscillator, against `tone`** (`table.py`, 1, 2 and 9):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| `tone` | 717.0 | 37.2 | 36.2 | 37.2 | 10.3 |
| saw at 440 Hz | 148.6 | 27.0 | 27.0 | 27.0 | 15.1 |
| pulse at 440 Hz | 146.3 | 33.3 | 33.3 | 33.3 | 17.0 |
| triangle at 440 Hz | 186.0 | 29.2 | 29.2 | 29.2 | 16.6 |
| sine at 440 Hz | 717.0 | 37.3 | 36.3 | 37.3 | 10.4 |
| saw at 7040 Hz | 294.2 | 37.1 | 37.1 | 37.1 | 22.3 |
| pulse at 7040 Hz | 464.2 | 60.1 | 60.1 | 60.1 | 32.3 |
| triangle at 7040 Hz | 518.2 | 56.0 | 56.0 | 56.0 | 31.9 |
| saw at 440 Hz, its design made at run time | 177.7 | 30.5 | 30.5 | 30.5 | 15.1 |
| the same, its loop chosen by shape once a call | 165.7 | 26.4 | 21.5 | 21.5 | 10.6 |
| the same, the saw alone in the type | 139.5 | 25.3 | 20.3 | 20.3 | 10.4 |
| pulse at 440 Hz, its design made at run time | 146.9 | 32.9 | 32.8 | 32.8 | 17.0 |
| triangle at 440 Hz, its design made at run time | 190.3 | 32.4 | 32.4 | 32.4 | 16.6 |

A difference near one instruction a frame is code layout and not the method: `tone` with its
design made at run time is 36.2 on the M4F, 1.0 less than with a constant (`table.py`, 10).

**A frame no edge touches, an edge, and where a shape passes `tone`** (`table.py`, 3 and 10).
A frame's cost is taken as linear in the edges a frame, from the workloads at 440 and at 7040
Hz; the last rows are the fundamental, in Hz at 48 kHz, at which a shape's frame then costs
what `tone`'s does.

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| a saw's frame no edge touches | 138.9 | 26.4 | 26.4 | 26.4 | 14.6 |
| a pulse's | 125.1 | 31.5 | 31.5 | 31.5 | 16.0 |
| a triangle's | 164.0 | 27.4 | 27.4 | 27.4 | 15.6 |
| a saw's wrap | 1058.5 | 73.0 | 73.0 | 73.0 | 52.0 |
| a pulse's edge | 1156.0 | 97.4 | 97.4 | 97.4 | 55.5 |
| a triangle's corner | 1207.8 | 97.5 | 97.5 | 97.5 | 55.5 |
| a saw passes `tone` at | never | 7130 | 6473 | 7140 | always |
| a pulse | 12289 | 1408 | 1162 | 1412 | always |
| a triangle | 10990 | 2417 | 2171 | 2421 | always |
| a saw, its design made at run time | 23114 | 3375 | 2927 | 3457 | always |
| the same, its loop chosen by shape | 23478 | 5516 | 7297 | 7805 | always |
| a pulse, its design made at run time | 12236 | 1245 | 1027 | 1274 | always |
| a triangle, its design made at run time | 10865 | 1341 | 1124 | 1372 | always |

So a frame no edge touches costs less than `tone`'s on every Cortex-M, having no series, by 6
to 11 instructions on the M4F. An edge is 73 instructions for a saw and 97 for a pulse or a
triangle there, the division among them, and a pulse and a triangle have two a cycle. A saw is
under `tone` to about 7 kHz, a pulse to 1.4 kHz and a triangle to 2.4 kHz, and with the design
made at run time to 3.4, 1.2 and 1.3 kHz. Above that a shape is the dearer, by an edge's cost
times the edges a frame. That is the card's number and the guide's (Q4). In Hexagon's packets
a shape's frame is over `tone`'s at every frequency: its frame no edge touches is 14.6 to 16.0
packets against 10.3, and the saw's own loop 10.1 against 10.1 (section 10).

The mends cost an edge. The audit's Q4 had 63.0 for a saw and 87.4 for a pulse on the M4F, of
the skeleton as it was audited; the mended one is 10.0 more for each on the three Cortex-M with
an FPU, 66.0 and 69.0 more on the M4 and 1.0 and 2.0 packets more on Hexagon. A frame no edge
touches is a saw's as it was on those three and a pulse's 1.0 more, 2.0 more for either on the
M4, and 1.0 packet less on Hexagon (the reckoning of `table.py`'s 3 and 10 over `as_audited/`'s
counts, which had no triangle at 7040 Hz). Which mend costs what was not taken apart.

The skeleton runs a frame at a time and tests each for an edge. A free oscillator can run from
one edge to the next with no test in its loop, which the skeleton does not do, so its free rows
are a ceiling for a loop written that way.

**What a control adds a frame** (`table.py`, 4):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| saw: a frequency control that moves | 436.7 | 33.0 | 32.0 | 33.0 | 20.9 |
| saw: one that stands still | 129.1 | 17.2 | 16.1 | 17.1 | 14.0 |
| triangle: one that moves | 466.6 | 38.8 | 36.8 | 36.8 | 19.9 |
| sine: one that moves | 125.2 | 11.0 | 11.0 | 11.9 | 13.2 |
| saw at 1043 Hz synced at 440 Hz, over a free saw at 440 Hz | 153.2 | 20.4 | 20.5 | 20.5 | 16.1 |
| pulse the same | 173.2 | 24.0 | 24.1 | 24.1 | 15.8 |
| saw with both | 589.0 | 54.0 | 54.0 | 52.0 | 29.1 |
| a `phasor`'s frame, one channel | 56.2 | 8.2 | 8.2 | 7.2 | 1.8 |
| a `phasor`'s with a frequency control | 182.3 | 19.2 | 19.2 | 19.2 | 8.8 |

A frequency control that moves more than doubles a saw's frame: the conversion, and in every
frame the turn of 4.4 and its clamp. One that stands still costs about half of that. Sync's row
has its restarts, one in 109 frames, and the faster saw's own edges.

**The loop chosen by the shape once a call**, a saw whose design is made at run time
(`table.py`, 9):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| free at 440 Hz: the one loop | 177.7 | 30.5 | 30.5 | 30.5 | 15.1 |
| its loop chosen | 165.7 | 26.4 | 21.5 | 21.5 | 10.6 |
| a frequency control: the one loop | 650.3 | 68.4 | 65.4 | 68.5 | 36.1 |
| its loop chosen | 633.3 | 54.4 | 53.4 | 56.4 | 30.0 |
| at 1043 Hz synced at 440 Hz: the one loop | 332.4 | 52.9 | 52.9 | 48.9 | 31.2 |
| its loop chosen | 315.2 | 36.8 | 36.8 | 36.9 | 27.2 |
| both controls: the one loop | 793.0 | 90.3 | 88.3 | 89.3 | 44.2 |
| its loop chosen | 779.0 | 74.3 | 74.3 | 74.3 | 44.2 |
| `.text` the chosen loops add: free | 256 | 256 | 240 | 240 | 768 |
| with a frequency control | 448 | 448 | 408 | 424 | 800 |
| with a sync source | 1,408 | 1,152 | 1,192 | 1,152 | 1,056 |
| with both | 1,024 | 832 | 832 | 792 | 1,344 |

The chosen loop saves a saw 4 to 16 instructions a frame on the M4F, most under sync, and a
pulse nothing: its loop is the one loop.

**An image's `.text`**, bytes, what one image has that another does not (`table.py`, 7 and 8):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|--:|--:|--:|--:|--:|
| A design made at run time: every shape, over `tone` | 3,136 | 2,304 | 2,272 | 2,056 | 4,480 |
| every shape, over the saw alone in the type | 1,152 | 1,024 | 1,048 | 848 | 2,688 |
| a frequency control adds | 704 | 576 | 576 | 920 | 1,760 |
| sync adds | 4,544 | 3,200 | 3,144 | 3,112 | 416 |
| both add | 4,032 | 3,072 | 3,024 | 3,272 | 2,208 |
| A constant design: a saw, over `tone` | 768 | 384 | 400 | 392 | 3,552 |
| a frequency control adds | 576 | 512 | 480 | 808 | -960 |
| sync adds | 1,984 | 1,280 | 1,232 | 1,224 | -1,024 |
| both add | 2,624 | 1,792 | 1,776 | 2,080 | 448 |

Two images differ by more than the one thing a row names, the compiler laying each out as a
whole, which is how a difference comes out negative and how both controls can add less than
one; Hexagon's rows show it most. Sync is the large one, about 3 KB on a Cortex-M where the
design is made at run time: the restart's three parts, each with its edges. The four-point
skeleton has no sine and no sync, so its frames compare with the two-point kernel's and its
`.text` does not.

### 7.4 What neither shows

How the two-point kernel sounds, which no number here settles. A sync source that is itself
under FM, where the straight line between two phases is still exact but neither has a case of
it. A free oscillator's loop written from edge to edge. What MSVC makes of the amendment. And
the library's stage: these are a sketch's counts, and the ratchet's will be CI's.


## 8. The questions and the choices, as the maintainer answered them

### 8.1 The draft's questions

The first draft asked thirteen questions. The maintainer answered them on 2026-12-10, with two
more that the answers raised, and the sections above are written by the answers. O16 and O17
are two requirements the maintainer added the same day, while the audit ran.

| | The question | The answer | Where |
|---|---|---|---|
| O1 | The kernel: the two-point polynomial, the four-point B-spline or Brandt's table. | The two-point polynomial. | 4.4, 4.5 |
| O2 | Whether the card and the example name the oscillator at twice the rate, into `down2`, as the way to fewer aliases. | Both do. | 4.5 |
| O3 | The shape, in the design or in the type. | In the design. | 4.1 |
| O4 | Sync's frame: whether `phasor` writes the phase its frame ends at or starts with. | The phase it ends at, so that with the library's own sync source a restart falls in the frame the source wraps in. | 4.6, 4.7 |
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

### 8.2 The audit's choices

The audit (`docs/audits/2026-12-10-oscillator-design.md`) left eleven choices to the maintainer,
each with the lead's recommendation. The maintainer took all eleven as recommended, on
2026-12-10, and the document, its model and its skeleton are revised by them.

| | The choice | As chosen | Where |
|---|---|---|---|
| Q1 | Where a controlled generator rests. | Where the control's conversion of its rest value puts it. The held form from a reset is then `generate` with that value repeating, by construction; the requirement and the harness's check stand as built; a `phasor` with a frequency control does the same. The card states the price. | 3.1, 4.2, 4.7 |
| Q2 | The part of a restarted frame before its restart, and the third stop. | An edge's fraction is held to 1. The bound is said within the last rounding; the checks begin on an edge and run backwards; the fixed-point sentence waits for that milestone; the stop stays as worded and was tried again on the mended skeleton. | 4.4, 6, 10 |
| Q3 | A synced sine's restart. | The step and the slope, as designed. The card states the closed form as its Limit, and that a design of phase 0 passes nothing within half of Nyquist. | 4.8 |
| Q4 | The sixth stop's words. | A frame no edge touches dearer than `tone`'s. What an edge costs is a number of its own, with the frequency at which a shape passes `tone`, and a triangle is counted at 7040 Hz. | 7.3, 10 |
| Q5 | Fewer aliases: what the card says, and what O1 and O2 stand on. | O1 and O2 stand. The card's chain is `emit{oscillator} \| down2` with its largest sample as a Limit, and `iir_down2` beside it as the cheaper, with its own and its phase. The amplitude is not counted against a table. The card states the paper's figures for the two polynomial kernels, and the later kernel's part weighs the four-point polynomial beside the table. | 4.4, 4.5 |
| Q6 | A design's frequency at and past a half. | `tone`'s conversion itself. A control still clamps at Nyquist. | 4.1, 4.8 |
| Q7 | What the skeleton led to. | Each kept, and listed in 8.3. | 8.3 |
| Q8 | Values out of range or not numbers that O7 did not reach. | A phase control out of range wraps, and one that is not finite is the range's lowest. A design's width that is not a number is the range's lowest. A negative amplitude inverts the shape. | 4.1, 4.6 |
| Q9 | The shape of `emit` and `inject`. | `run` from a base chosen by the generator's list. MSVC is the first thing its pull request's CI shows. The five refusals are written each with a message of its own. | 3.1, 3.2 |
| Q10 | Three of the draft's own that the audit tried. | The control's conversion drops its fraction. The design's members stay `double`, the card saying what a design made at run time costs a `float` image. No enumerator for a union of controls, and an assertion that refuses a bit no control has. | 4.1, 4.2, 5 |
| Q11 | The trial's `vco`, T8 and T14. | T8 and T14 are decided, or said to be closed by this work, before the pull request that removes the `vco`. | 2.3, 9 |

### 8.3 What the skeleton led to, each kept (Q7)

The draft wrote these as decided and did not list them. They are the maintainer's now:

- the state's fifth word, which says no frame has run since a reset, so that the first frame
  turns nothing (4.4);
- the clamp on the frames something touched, and on no other (4.4);
- the part of a restarted frame after its restart held to the increment's magnitude (4.6);
- the loop chosen by the shape once a call, counted now under sync and under both controls too
  (4.1, 7.3);
- a design set between calls as a bare change, its first frame cut by the clamp (4.4).

### 8.4 What the revision decided that no answer covers

Mending the skeleton and writing the choices out settled these. Each is small and each is the
author's; the maintainer kept all eleven at the decision (O20).

1. **The rest value is taken from the design's word** (Q1). The recommendation's words were
   that `reset` takes the increment of `S(2f)` as a control would. The revision takes the
   design's frequency to its word by `tone`'s conversion first (Q6), and rests the control at
   that word as a value of `S`. In `double` the word is exact as a value, so a controlled type
   left alone is the free type of its design bit for bit, and the price Q1 named is paid in
   `float` alone (4.2).
2. **The type says where its control rests.** `rest_frequency()`, the value whose conversion is
   the rest increment, so that a host, the battery and the harness's rest signal read it and do
   not compute it (4.2).
3. **Before any frame the held form runs at the current design's rest.** A design set after a
   reset and before any frame is the one the held frames run at (3.1; the audit's note 36).
4. **A design's frequency past a half runs backwards.** It follows from Q6: `tone`'s word read
   as the signed increment every other part of the kernel uses. A half itself is half a cycle
   a frame backwards (4.1).
5. **`phasor_design` is one type**, a frequency and a phase in `double`, for every format
   (4.7).
6. **Sync's test is said on the words** (4.6; finding 20), where the other mend would have a
   phase's conversion round down and a frequency's toward zero.
7. **What a straight shape leaves, and a sine after it.** In a type without sync the first
   frame of the next call takes it, once (4.8; finding 21).
8. **What a frame leaves for the next is told by its not being zero**, so that a run divided
   into calls writes the same bits, the sign of a zero among them (7.2; finding 19).
9. **The clamp's bound is the amplitude's magnitude**, which a negative amplitude needs (4.1;
   finding 9).
10. **The glossary's *kernel* gains a second sense**, told apart in its row as *profile*'s two
    are, the type's name `oscillator_kernel` staying as O12 has it (2.3; finding 25).
11. **The card is written to the budget in force when its header lands**: 60 lines if that is
    before the control work's third step raises it, with what does not fit carried by the
    requirements (9; the audit's note 48).

### 8.5 What the revision brought to the decision

Two things the revision measured that the audit did not have:

- **The chain at twice the rate is not under the four-point kernel at every fundamental.** At
  the model's five tones it is, by 11 to 13 dB. Over 512 saws from 1 to 10 kHz it is above it
  at 25, from 6912 to 9305 Hz, by up to 5.2 dB, and at 9516 Hz it has a line at -42.4 dB that no
  decimator removes (4.5). It is under the two-point kernel at the base rate at every one of
  the 512, by 13 dB at least. Section 10's fifth stop is met at those fundamentals as it is
  worded. The maintainer kept O2 and Q5, the card stating this as a Limit (O18).
- **In Hexagon's packets a frame no edge touches is dearer than `tone`'s**, for the one loop and
  for a pulse and a triangle by any loop (7.3), and on every Cortex-M it is not. The skeleton
  tests every frame for an edge; the library's stage runs from one edge to the next. The
  maintainer had it recorded, and measured again on the stage's pull request, not a block
  (O19).

And what was open before the audit, each answered at the decision (8.6): how an oscillator takes
a phase that modulates beside sync's (O24); which generators the fixed-point milestone covers
(O22); the order of the later parts (O23); and T8 and T14 (O25, O26). The fifth unit's name and
its fixed-point format stay its own part's decision (4.9).

### 8.6 The decision's answers

The maintainer answered what the revision brought on 2026-12-10, and decided the design the
same day.

| | The question | The answer | Where |
|---|---|---|---|
| O18 | The chain at twice the rate, above the four-point kernel at 25 of 512 fundamentals. | O1 and O2 stand; the card states where the chain is above the four-point kernel and by how much, as a Limit. The four-point kernel stays a later part. | 4.5, 9, 10 |
| O19 | A frame no edge touches, dearer than `tone`'s on Hexagon. | Recorded on the card, and measured again by the ratchet on the stage's pull request, whose loop runs from edge to edge. Not a block. | 7.3, 9, 10 |
| O20 | The eleven things the revision decided (8.4). | Kept, each as written. | 8.4 |
| O21 | The audit's note 29: the contract as built accepts a stage that declares an empty list of controls and no `run`. | Refused by the traits, with a compile-fail case, in the amendment's pull request: an amendment of D61's contract in that one point. | 3.3, 9 |
| O22 | Which generators the fixed-point milestone covers. | All six: `oscillator`, `phasor`, `tone`, `noise`, `pink_noise` and `impulse_train`, in q15 and q31. None stays on `PLAN.md` section 13's list. | 6, 9 |
| O23 | The order of the later parts. | As section 9 has it: fixed point, phase modulation, a pulse's width at signal rate, a second kernel. | 9 |
| O24 | How an oscillator takes a phase that modulates beside sync's. | Left to the phase modulation milestone's design, which proposes and measures; nothing here closes any of its three ways. | 4.10 |
| O25 | T8: whether `convert` learns `double`. | Closed. `convert` stays among `float` and the fixed formats, and `double` stays the golden model, compared with the other formats by a battery and kept out of chains. | 2.3, 9 |
| O26 | T14: whether `detail/with.h` and `detail/made.h` become public. | Both become public, in a change of their own, with their requirements, before the pull request that removes the trial's `vco`. | 2.3, 9 |
| O27 | The decision. | Decided: D62, *An oscillator with FM and sync*, numbered when it lands. | `PLAN.md` |


## 9. Pull requests

By O9 the first two wait on nothing but pull request 83, which has reached `main`, and the
third keeps D61's order. The design was decided on 2026-12-10 (O27), and the first is begun.

1. **The amendment.** `generator_traits.h`, `emit.h`, `inject.h`, in the shape Q9 chose, with
   3.1's five refusals each a message of its own. Its CI's first question is MSVC (section 10).
   The generator contract page, with its section on why the held form has its own name (O14)
   and the held form's rest as Q1 has it; `docs/contracts/control.md`'s table of holders, a row
   each for `emit` and `inject`; `emit.h`'s and `inject.h`'s cards, whose port may now be a
   control port; D55's row and 6.4 of `PLAN.md`, and the sentences there and on the generator
   page that the library's own generators are test signals; `generator.sdoc`, `emit.sdoc`,
   `inject.sdoc`; `noise.h`'s card; the glossary's row; the guide's two sentences, by a Fable
   agent (D53); a fixture generator with a control; the compile-fail cases of 3.3; the test
   that gives each control by name and sees which parameter moved; and the traits' refusal of
   a stage that declares an empty list of controls and no `run` (O21), with its case.
2. **`oscillator` and `phasor`**, in `float` and `double`: the two headers and the kernel;
   their requirements, with the Limits pinned at what the battery measures (the bound within
   the last rounding, the droop by its formula, the lines, the synced sine's closed form, the
   chain at twice the rate's largest sample and its lines across the band, what a design made
   at run time links), the sine pinned to `tone` at every design, and the controlled type's
   rest; the battery in an image of its own, `catenae_tests_oscillator`, with pins, its
   searches starting on an edge and running backwards as `host_check`'s do; the ratchet's rows
   (free, under FM, under sync, each shape, at 440 and at 7040 Hz; and the saw at twice the
   rate with `down2`); a probe set and its link gate; the umbrella's entries; the glossary's
   rows (*sync source*, *synced oscillator*, *edge*, *restart*, and *kernel*'s second sense).
   The card is written to the budget in force (8.4). The control design's sentence that
   "Brandt gives the band-limited step that is placed at that fraction" is reworded to what O1
   chose.
   The trial's `vco` is removed (Q11), T8 being closed (O25) and T14's change having landed
   first: `trial/README.md`, its three files of `trial/taptools/`, `NOTICE.md`, the CG row of
   `PLAN.md`, `CLAUDE.md` and the sentence of `docs/design/svf.md` that names it.
   Before it, T14's change of its own (O26): `catenae/detail/with.h` and `detail/made.h`
   public, with their requirements, the umbrella's entries, `scripts/check_detail.py` and the
   library's examples that write a setter or a `make()` by hand moved to them.
3. **The pages**, after `svf`'s cutoff. An example of a voice with FM and a synced pair, and
   the saw at twice the rate, its constants in a header; the C ABI's section, on the kind of
   row S41 brings; the executed notebook, which draws the spectra of section 7 from the
   shipping code; and the guide's page, by a Fable agent (D53), with what an edge costs and
   where a shape passes `tone` (Q4).

Then four later parts, each a milestone by a design document, an audit and a decision of its
own, as every design here has gone. The first two are in `PLAN.md`'s row for this work by
name, the maintainer having asked for each on 2026-12-10:

4. **Fixed point** (O6, O16, O22). Every generator in q15 and q31: `oscillator`, `phasor` and
   `tone` from section 6's numbers (a Q-format design for each, the edge's fraction by one
   division, a sine in integers, and whether the kernel needs saturation inside, Q2), and
   `noise`, `pink_noise` and `impulse_train`, which the model has not measured; their
   requirements and cards; the pins' Q15 and Q31 columns and the saturation tests in each
   generator's image; the ratchet's fixed-point rows, a probe set and its link gate; the
   example's fixed-point voice, the C ABI's rows, the notebooks' sections and the guide's.
5. **Phase modulation** (O17, 4.10). A phase offset as a control of `oscillator`, for every
   shape, free and beside the frequency control, and beside sync by whichever way the
   maintainer chooses there; its requirements, its battery and pins, its ratchet rows, and its
   part of the example, the notebook and the guide's page. It inherits Q8's rule for a phase.
6. **A pulse's width at signal rate**, with its unit (O8, 4.9).
7. **A second kernel** (O13, Q5, 4.5): the table and the four-point polynomial weighed beside
   each other.

Whichever of the fourth and the fifth lands second covers the other: phase modulation after
fixed point is delivered in the fixed formats too, and fixed point after phase modulation takes
that control with the rest. The order is the maintainer's (O23): fixed point, phase
modulation, the width, the second kernel.


## 10. What would stop the work

Any of these is reported to the maintainer, not worked around. The list is the draft's, its
sixth reworded by the maintainer's choice (Q4). Under each is what the skeleton, its counts and
the audit have shown of it so far.

- **An `emit` or an `inject` of a generator with no control costing anything the amendment
  added**: a byte of its state or workspace, or an instruction of its call, by the ratchet.
  *The audit:* in the shape chosen (Q9) the same bytes, and of 57 builds of eight functions the
  same instructions in 51; the six at `-O0` gain three constructor frames of the base (finding
  10). The ratchet's workloads are optimized, and the amendment's pull request tries the stop
  for real.
- **MSVC unable to build a generator's two forms and their refusals in C++17.** *Not tried:* no
  reviewer had MSVC. The shape chosen chooses no member by `enable_if`, which is where MSVC was
  most likely to differ, and it is the first thing the amendment's pull request shows (Q9).
- **A sample above the amplitude in `float` or `double` before the clamp of 4.4, by more than
  the last rounding**: the bound is a theorem of exact arithmetic, and a larger excess means
  the kernel is not the convolution. *The audit met it* (finding 2): a restarted frame that
  begins on an edge and runs backwards, up to 3 amplitudes past. *Tried again on the mended
  skeleton* (Q2; `host_check`): nothing in `double`, and one rounding in `float`, 1.2e-07 of
  the amplitude, over 100,000 designs a row that begin on an edge, in four bands of increment
  from 1 word up, backwards and forwards, with a sync source and with a control turning there
  too; and nothing over twelve seeds of the wider search of 4.4. With the fraction not held the
  same program finds 3.0 amplitudes past and exits with 1 (`host_check_not_held`). So the stop
  is not met after the mend. A design set between calls and a synced sine do pass the
  amplitude, for reasons that are not the kernel's, and the clamp is for them.
- **The oscillator's pins differing between two hosts**, with contraction off as the battery is
  built. *Not tried:* a sketch has no pins. Twenty-four of its 47 workloads print one checksum
  on the five keys, and the other 23 have a fused multiply and add on a core with an FPU (the
  sketch's `README.md`).
- **The counts showing the two-point kernel at twice the rate, with `down2`, dearer on the M4F,
  the M33 or the M55 than the four-point kernel at the base rate for lines as low.** That bears
  on the answers to O1 and O2. *Counted* (4.5): it is 16 times the four-point kernel's frame on
  the M4F with `down2` and 4.0 times with `iir_down2`. *Its lines* (`chain`): at the model's
  five tones 11 to 13 dB lower, so there the stop is not met. Over 512 saws from 1 to 10 kHz
  they are higher than the four-point kernel's at 25, fundamentals from 6912 to 9305 Hz, by up
  to 5.2 dB through `down2` and 5.3 through `iir_down2`: there the stop is met as it is worded.
  It is reported in 8.5, and the maintainer kept the chain with this as its Limit (O18).
- **A frame no edge touches dearer than `tone`'s** (Q4), `tone` being 42.0 instructions a
  stereo frame on the M4F in the ratchet's record (`bench/baselines.json`, `tone_f32`, Bench
  run 47980779055's count over the workload's 64,000 frames) and 37.2 between the sketch's
  markers. A shape's common frame is one multiply and no series, so that would mean the edge's
  search is not written as it should be. *Counted* (7.3; `table.py`, 10): on no Cortex-M. On
  the M4F such a frame is 26.4 for a saw, 31.5 for a pulse and 27.4 for a triangle where
  `tone`'s is 37.2, and with the design made at run time 29.6, 31.0 and 30.6 where `tone`'s is
  36.2. In Hexagon's packets it is dearer: 14.6, 16.0 and 15.6 against 10.3, and the saw's own
  loop 10.1 against 10.1. It is reported in 8.5; it is recorded, and the stage's pull request
  measures it again with a loop that runs from edge to edge, not as a block (O19).


## 11. What this design has not done

- **Been built by MSVC**, or, for the contract, by AppleClang, arm64's GCC or Hexagon's clang.
  The amendment's shape was built by GCC 13 and Clang 18 at C++17, 20 and 23, by the audit's
  reviewer, as a patch over the contract as pull request 83 built it
  (`docs/sketches/oscillator/audit/shape_b.patch`).
- **Counted the library's stage.** The counts are a sketch's, in `float`, of a skeleton that
  runs a frame at a time. The ratchet's rows come with the stage, from CI.
- **Proven the synced sine's closed form as a bound.** It is derived for one case, and a grid
  of every restart of two frames equals it and no search passes it (4.8).
- **Found a published source for the turn where the increment changes** (4.4). It is derived
  from the convolution and checked against it.
- **Measured audibility itself.** The paper's two figures are quoted (4.4); the audit's
  reviewer applied the paper's measure at 48 kHz and the lead did not run that program again,
  so its figures are in the audit's record and not here.
- **Designed fixed point or phase modulation.** Each is a milestone of this work with a
  design of its own (section 9). Section 6 has what the model measured for the first, and 4.10
  what the second has to settle, the unit of its control above all.
- **Listened.** Every claim here is a spectrum.
- **Settled the requirements.** Section 9 names the documents, and their statements are
  written with the headers.
