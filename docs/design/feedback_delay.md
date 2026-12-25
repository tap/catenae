<!-- Copyright 2026 Timothy Place -->

# The feedback delay: a delay whose repeats return and whose time scrubs as a tape loop's does

**Status: a draft over the maintainer's answers of 2026-12-16 (E1 to E16) and its sketch,
audited the same day (`docs/audits/2026-12-16-echo-design.md`, 9 major findings among 43) and
revised by the maintainer's seven choices on that record (E17 to E23) and by every finding
(`docs/audits/2026-12-16-echo-design-response.md` says what was done for each), the stage named
`feedback_delay` by E24. Decided on 2026-12-16: it is D68, *A feedback delay*, numbered when it
lands (D66 being CB's, the dynamics' breakout, which reached `main` first, and D67 storage the
caller supplies), its work the milestone CD. Nothing in the library has changed.** This is the design M9 of D67
asked for next (`docs/design/caller_storage.md`): the feedback delay, a delay whose repeats come back
through a feedback loop, and whose read point moves when its time changes, so the pitch bends as
a tape loop's does. By M20 of D67 it also carries the delay's time at signal rate, which
`PLAN.md` section 13 defers. It stands on D67's backing: the feedback delay's line is storage the caller
supplies. The trial's delay (`trial/taptools/delay_line.h`, TapTools' `delay::line`) is its
evidence, and goes when it lands (D67's M16), and with it the whole of `trial/` (E22).

Section 1 is what the maintainer settled on 2026-12-16, E1 to E24. Sections 2 to 8 are the
design, each choice the maintainer made marked with its row, as (E3), and each correction the
audit made marked with its finding, as (finding 1). Section 9 says what is open, section 10 what
the design decides that no answer covers, and sections 11 to 13 the pull requests, what would stop
the work, and what this design has not done. Where this document and `PLAN.md`
disagree, `PLAN.md` is right.

It is written over `main` at `893ec57` with D67 decided and none of its pull requests landed, so
the stage it designs stands on a contract not yet built. The sketch as it was audited, at
`084bdb5`, is kept as `docs/sketches/echo/audit/echo_sketch_as_audited.h` for the audit's lead
program; the sketch beside it is revised. Its numbers come from a throwaway sketch,
`docs/sketches/echo/`, whose `README.md` gives every command in full: the stage over the library's
public headers and the caller-storage sketch's reads, called directly, and counted on the M4 with
and without its FPU, the M33, the M55 and Hexagon (E16). A number below names the program and the
section that prints it: `measure 2` is section 2 of `measure`'s output, `table 1` the first table
of `table.py`'s, `fit_mix` the fit's.

## 1. What was settled on 2026-12-16 and 2026-12-18

The maintainer answered sixteen questions in four rounds before anything was written, fifteen as
recommended. One is the maintainer's own over the recommendation: E4. E17 to E23 are the seven
choices of the audit's record (`docs/audits/2026-12-16-echo-design.md`, its Q1 to Q7), made the
same day, six as recommended; E21, that `unit::frames` has its fixed-point format now, is the
maintainer's own over the recommendation. This document is revised by them. E24, the stage's name,
the maintainer chose the same day on reading the revision, over E12: the rows above it keep their
words, and where they say *echo* the stage is `feedback_delay`, its default loop stage
`dc_blocker`; *echo* is now the example's word, the tape-loop echo a caller builds from it. E25 to
E27, the fixed-point part's three (section 8.2), the maintainer chose on 2026-12-18, each as
recommended.

| Row | What was settled |
|---|---|
| E1 | When the echo's time changes, its read point moves to the new time by a critically damped second-order glide: the pitch changes continuously, with no step at the start or the end, like a transport with inertia. The glide's settling time is a number of the design. The tape transport itself (both heads on one moving tape, the write resampled too) is not modelled. |
| E2 | The feedback loop holds a 1:1 stage the caller names, a template argument, as `detect::input<F>` holds a filter: any tone, darkening of the repeats or saturation, by composition. The default is a DC blocker. |
| E3 | The feedback is held below 1, so the echo always decays. Runaway can come later through a saturating loop stage. |
| E4 | The echo mixes its dry signal and its repeats by one mix, from dry to wet, at equal power, as TapTools' delay does. *The maintainer's own choice over the recommendation, which was two levels, dry and wet, with no law built in.* |
| E5 | The echo's time at signal rate is a control of a new unit, `unit::frames`: the time in frames, fractional, the line's own measure, needing no rate. |
| E6 | A time given as a control is the read point, frame by frame: the glide does not smooth it, so an LFO makes chorus or flanging, and a caller who wants a glide puts a smoother in the control's chain, as `svf`'s cutoff control is taken directly. |
| E7 | The equal-power mix's angle ramps linearly, and its cosine and sine come from a fitted polynomial whose rows a generator commits, as `svf`'s tangent fit is: no maths library on the audio path, the power held to a stated error. |
| E8 | The echo glides and nothing else. A change of time with no pitch bend is `delay_line`'s crossfade. |
| E9 | The echo reads as `delay_line` reads (truncated, linear or Hermite). When the read point moves toward a shorter time the line is read faster than it was written, and the repeats can alias; that is a Limit on the card, measured against the speed of a glide and of a control. |
| E10 | The loop stage runs a chunk at a time: `echo<S, Ch, Read, Loop, Chunk>`, `Chunk` 32 frames by default, and the echo's least time is the chunk plus the read's reach. A flanger shorter than the chunk is out of its reach. |
| E11 | The tail is the frames a repeat takes to fall 120 dB at the design's feedback over its longest time, the loop stage's gain being at most 1 an assumption of use; above it the tail is a Limit. A DC blocker or a low-pass meets it. |
| E12 | The stage is `echo<S, Ch, Read, Loop, Chunk>`, beside `delay` and `delay_line`. |
| E13 | The read's speed is limited by the glide alone: how far the pitch bends follows from the jump and the settling time, as a tape machine's does, and the card states the largest speed for a jump. |
| E14 | With its default loop and a time that does not move, the echo matches TapTools' delay (a DC blocker in the loop, an equal-power mix, a Hermite read) to a stated tolerance: the trial's comparison is carried into the battery before `trial/` goes. While the time moves the two differ by design. |
| E15 | `float` and `double` first; q15, q31 and Q4.27 a later part, a moving interpolated read and a loop in fixed point being new numeric design. |
| E16 | The design goes as the backing's did: this document over a sketch counted on the five keys, an audit, the maintainer's choices on its record, then the decision, numbered when it lands, and its pull requests. |
| E17 | `tail_frames()` is a bound for any loop stage whose gain is at most 1: each repeat's period counts the loop stage's own tail, `(longest + 1 + loop tail)(repeats + 1) + reach`, the repeats counted from the line's largest level, 1/(1 - \|feedback\|). `practical_tail_frames()` is the period without the loop's tail, its repeats so counted; its card states the times and feedbacks at which it was measured to cover the default loop, and that a loop stage's memory lengthens the output past it. E11's sentence on a DC blocker and a low-pass is reworded to what was measured. (Q1) |
| E18 | The battery's model of TapTools' delay carries its arithmetic in `double`, whatever the format compared with it. The echo in either format is compared with it at any time, relative to the output's peak, over a feedback to 0.99, at tolerances measured again; the model covers the controlled form under an LFO too. (Q2) |
| E19 | Subnormals are stated as the library's other recursive stages state them: under the host's flush-to-zero (AOU-008) the loop's state falls to 0; with it off the residue and the cost are stated per setting, and the battery runs the residue under both. (Q3) |
| E20 | N7 stands: one arithmetic at every value. The card states that a non-finite input leaves the output non-finite until a reset, at any mix and any feedback, 0 included, and the battery pins it. (Q4) |
| E21 | `unit::frames` has its fixed-point format now: Q23.8 in an `int32_t`, 8,388,607 frames (2.9 minutes at 48 kHz) to 1/256 of a frame, so CAT-UNIT-001 and 002 hold of it as of the other four. *The maintainer's own choice over the recommendation, which was to reword the two requirements and choose the format in the fixed-point part.* (Q5) |
| E22 | `trial/` goes whole in the first pull request, with its build option, its check directories, its style step and its rows in `NOTICE.md`; T1 to T14 move to a page of their own, `docs/trial.md`, beside `docs/fit.md`, which D61, D62 and D67 then cite. (Q6) |
| E23 | N6 stands: the default loop's R is 0.999 at every rate, the echo needing no rate (E5). The card states the corner (7.6 Hz at 48 kHz, 30.6 Hz at 192 kHz) and the loss a repeat at 20 and 40 Hz at 48 and 192 kHz; a host at a high rate names a loop stage of its own. (Q7) |
| E24 | The stage is `feedback_delay<S, Ch, Read, Loop, Chunk, Control>`, with `feedback_delay_spec`, `feedback_delay_design` and `feedback_delay_control`, beside `delay` and `delay_line`: an echo is a higher abstraction than the stage, which is the mechanism, and the tape-loop echo is the example built from it. Its default loop stage is `dc_blocker<S, Ch>`, a stage of the library, R fixed by E23. *The maintainer's own choice, over E12.* |
| E25 | In fixed point the feedback's product is truncated toward zero, so every setting measured comes to rest, its floor up to 16.4 dB above a saved remainder's at a feedback of 0.99 (section 8.2.3). |
| E26 | In fixed point the spec's feedback and mix are Q1.30 in an `int32_t`, `delay_line`'s weights' format (section 8.2.1). |
| E27 | In fixed point the glide's speed is one `int64` whose fraction the design sets by its length, ending up to 0.7 % sooner than `double`'s (section 8.2.5). *Measured since at other glides and jumps, where the figure does not hold: section 8.2.5, CAT-FEEDBACK-DELAY-037.* |

## 2. Scope, sources, and what the work changes

### 2.1 Scope

In:

- `feedback_delay<S, Ch, Read, Loop, Chunk>` (E12), a delay with feedback whose line is a backing (D67),
  in `float` and `double` (E15): its glide (section 4), its loop stage (section 5), its feedback
  and its mix (section 6);
- its time at signal rate, a control of a new unit, `unit::frames` (E5, E6; section 7);
- the comparison with the trial's delay carried into its battery as a model in `double` (E14,
  E18), and `trial/` removed whole, T1 to T14 kept on a page of their own (E22);
- the harness's rows, the probe, the C ABI's section, the example, the notebook and the guide's
  page (section 8.3).

Out, each named where it is deferred:

- fixed point (E15), a part of its own (section 8.2), but for `unit::frames`' format, which is
  chosen now (E21);
- a tape transport (E1): both heads on one moving tape, the write resampled too, wow and flutter;
- runaway: a feedback of 1 or more (E3), which a saturating loop stage can make later;
- a time change with no pitch bend, which is `delay_line`'s crossfade (E8);
- `delay_line`'s time at signal rate: by E6 the feedback delay's control is the read point itself, and
  `delay_line` changes its time by a crossfade, which a control at every frame cannot drive;
- `multitap`, reverse, a freeze or hold, a tap tempo or a time in beats: a host's or a later
  design's;
- a flanger shorter than a chunk (E10): `Chunk` is the caller's, and what a shorter chunk costs is
  section 8.1's.

### 2.2 Sources

- The interpolated reads, and D67: `docs/design/caller_storage.md` 2.2 and 4.3 (Keys' cubic at
  a = -1/2 for Hermite, linear as first-order Lagrange). The feedback delay reads exactly as `delay_line`
  reads (E9), by the same weights.
- A delay line read at a moving point, the pitch it bends and the interpolation it needs: J.
  Dattorro, "Effect Design, Part 2: Delay-Line Modulation and Chorus", Journal of the Audio
  Engineering Society 45(10), 1997; and J. O. Smith III, *Physical Audio Signal Processing*, W3K
  Publishing, 2010, its chapter on variable delay lines (a read point moving at v frames a frame
  plays the line at 1 - v times its speed). The feedback delay cites them for the read's speed and pitch,
  and for nothing of a product's.
- The glide: a critically damped second-order system, whose step response is
  1 - (1 + w t) e^(-w t), as in K. Ogata, *Modern Control Engineering*, 5th ed., Prentice Hall,
  2010, chapter 5 (second-order systems). Two first-order sections in cascade, each with its pole
  at 1 - a, are its discrete form; the recurrence of section 4.1 is that cascade carried as a
  position and a speed.
- The DC blocker: J. O. Smith III, *Introduction to Digital Filters with Audio Applications*, W3K
  Publishing, 2007, the DC blocker of a zero at 1 and a pole at R. The trial's delay normalizes it
  by (1 + R) / 2, so its gain at Nyquist is 1, at R = 0.999 (`trial/taptools/delay_line.h`).
- The equal-power mix: the sine-cosine law, cos^2 + sin^2 = 1, which TapTools' delay evaluates
  with the maths library (`trial/taptools/delay_line.h`). The fit is Lawson's reweighted least
  squares (C. L. Lawson, *Contributions to the Theory of Linear Least Maximum Approximation*,
  PhD thesis, UCLA, 1961; J. R. Rice and K. H. Usow, "The Lawson algorithm and extensions",
  Mathematics of Computation 22, 1968), as CT's third-band designer's is.
- TapTools' delay as the trial carries it, for the comparison's model (E14, E18): its arithmetic
  is the model's, its provenance in `NOTICE.md` with the trial's commit.
- The library itself: D67's backing and `delay_line` (`docs/design/caller_storage.md`), D61's
  controls and `svf`'s cutoff at signal rate (a control taken each frame, clamped to a range, a
  NaN its lowest end), D65's detector (a stage the caller names, held by value and run a chunk at
  a time), D50's workspace and D54's 512 bytes following what a stage holds.

Of these the audit's reviewers read Smith's variable delay line (a read point moving at v frames a
frame plays the line at 1 - v times its speed) and his DC blocker, and both hold. None could read
Dattorro, Ogata, Lawson, or Rice and Usow (the audit's note 42; section 13).

### 2.3 What this decision rewords

The feedback delay is a stage with a backing (D67), a design, a loop stage held by value as a detector's
filter is (D65), and in its controlled form a control of a new unit (D61). It needs D67's first
pull request, the contract, and `delay_line`'s reads; it lands after `delay_line` (section 11).
What it rewords (the audit's finding 9), each in the pull request that changes what it describes:

- **D61's row and the units.** D61 names four units; this decision adds a fifth, `unit::frames`
  (section 7.1), with its fixed-point format, Q23.8 (E21). CAT-UNIT-001 ("four tags", "in fixed
  point each has a format of its own") counts five and names Q23.8 for frames; CAT-UNIT-002 holds
  of it unchanged. `unit.h`'s card and the table of units on `docs/contracts/control.md` gain its
  row. `sample_format.h` gains the named format `q23_8`, as it has `q7_24` for octaves, with its
  row in `sample_format.sdoc`.
- **`PLAN.md` section 13.** `delay_line`'s time at signal rate waited on the feedback delay (D67's Q4). It is
  the feedback delay's controlled form; `delay_line`'s own stays out, its crossfade not being a thing a
  control at every frame can drive (section 2.1).
- **The glossary.** *Unit*: five, frames among them. *Mix*: a third sense, the feedback delay's one value
  from dry to wet at equal power, beside the `mix` stage and its matrix. *Holder*: the feedback delay holds
  its loop stage. *Chunk*: besides a chain's, the frames a stage runs a stage it holds at a time,
  the feedback delay's `Chunk` as a detector's is.
- **The refusal lists of D61, D65 and D67.** The loop stage is a new holder: it refuses a stage
  with a control, a key or a backing, and a generator, each in its own words, as a detector's
  filter does (section 5.1).
- **The C ABI (D45).** The controlled feedback delay is the first row that is both a chain with a backing
  (D67's kind) and a chain whose stage takes a control (D61's seventh kind): a kind of row of its
  own, the backing's values and count at its init and each control's after `written` at each call.
- **The trial (E22).** `trial/` goes whole in the first pull request: `CATENAE_BUILD_TRIAL` and its
  configure check, `trial` in `scripts/check_detail.py`'s directories, the trial's words in the
  step of `style.yml` that runs it, its rows in `NOTICE.md`, and `CLAUDE.md`'s paragraph on CG's
  second part. T1 to T14, and the trial's record of how each was decided, move to `docs/trial.md`
  beside `docs/fit.md`; D61, D62 and D67, which cite them, cite that page.
- **`PLAN.md` section 10.** The work gets a milestone row of its own when it is decided, its pull
  requests section 11's.

## 3. The stage

### 3.1 Its type

```cpp
template <typename S, std::size_t Ch, delay_read Read = delay_read::hermite,
          typename Loop = dc_blocker<S, Ch>, std::size_t Chunk = 32,
          feedback_delay_control Control = feedback_delay_control::none>
class feedback_delay;   // S: float or double (E15); Control: none, or frames (section 7)
```

Ports `port<S, Ch>` in and out, 1:1, in place, input group 1. `Read` is `delay_line`'s (E9).
`Loop` is the stage in the feedback loop (E2, section 5), `Chunk` the frames it runs at a time
(E10). Configured by an `feedback_delay_design<S, Read, Chunk>`, made by `from_spec()` from an
`feedback_delay_spec<S>`; the stage has its own `from_spec()` (CAT-STAGE-017), taking the spec and, where
the loop stage has a design, the loop stage (CAT-STAGE-014's form), and the spec its `with_`
setters (CAT-STAGE-015):

| Member | What it is |
|---|---|
| `frames` | the time's whole frames, a `std::uint32_t` |
| `fraction` | its fraction of a frame, in `S`, on [0, 1); 0 at the longest; a truncated read reads at the whole frames and drops it |
| `longest_frames` | the longest whole time the design's states are bound for (D67's M17) |
| `glide_frames` | the frames the read point takes to come within 1 % of a new time (E1), reached on frame `glide_frames + 1`, the first frame not moving (finding 18); 0 jumps, on the frame the design is taken, a glide running included (N13) |
| `feedback` | the repeats' gain, on (-1, 1) (E3) |
| `mix` | 0, the dry signal, to 1, the repeats, at equal power (E4) |
| `ramp_frames` | the frames the feedback and the mix take to reach a new value; 0 jumps |

The spec is in frames and in the stage's type, as `delay_line_spec` is (D67's D3), so a `float`
image that designs a feedback delay at run time links no software double: the designer's exponential and
logarithm (sections 3.4 and 4.2) are the format's. The sketch's designer computes them in
`double`, so that is not yet shown (section 13). `from_spec` refuses, each with its status:

- a time past `longest_frames`, its fraction counted, so a time of `longest_frames` takes no
  fraction (finding 3), or below the least (section 3.3);
- a fraction outside [0, 1) or not a number, at every read, a truncated one included (finding
  19);
- a feedback outside (-1, 1) or not a number, and a mix outside [0, 1] or not a number;
- a `longest_frames` past 2^31 - 1 less the read's reach (section 4.1: the read point's whole
  frames are a signed word);
- a `glide_frames` or a `ramp_frames` past 2^24, as `svf`'s ramp is held to 2^24 (section 4.2).

A design made at run time and a design set while the feedback delay runs are each the caller's; the edges
above are `measure 9`'s: "a time of 1000.75 at a longest of 1000: refused; 1000 exactly: accepted;
a truncated read's fraction NaN: refused, 1: refused".

### 3.2 Its line, its state and its workspace

The line is the backing (D67): `(longest_frames + span) * Ch` values, `span` (the sketch's
`line_reach`) 0, 1 or 2 for a truncated, linear or Hermite read, the frames a read takes past its
whole time toward the past. D67's *reach* counts the frame `delay_line` writes before it reads as
well, so it is one more; this document says *span* for the feedback delay's and keeps *reach* for D67's
(finding 33). The feedback delay's line is one frame shorter than `delay_line`'s, being read first
(section 3.3). `backing_size()` saturates at `SIZE_MAX` as `delay_line`'s does.

The state holds the view and its length, the frame written next, the read point (a signed
Q32.32 word and its speed, section 4.1), the time it glides to as Q32.32 and that time's weights,
the feedback's and the mix's goals, steps and frames left, their values at rest, the controlled
form's last control (section 7.2), and the loop stage's state. A stereo `float` feedback delay's state over
the DC blocker is 120 bytes on x86-64, against `delay_line`'s 112, and its configuration 96
(`measure 8`).

The workspace (D50) is a chunk's reads and the loop's output over them, `2 * Chunk * Ch` values,
512 bytes for a stereo `float` feedback delay at the default chunk, and the loop stage's own workspace beside
them, which the feedback delay hands the loop stage on every chunk (finding 20): 516 bytes over the DC
blocker, whose empty workspace takes a padded byte (`measure 8`). The configuration is the design and the loop stage, so D54's 512 bytes follow the loop
stage's, as `agc`'s follow its weighting's (K35); `holds_view` and `is_chain` follow it too.

### 3.3 A call

Each call takes the design first: a new time starts a glide from where the read point is
(section 4), a new feedback or mix a ramp from where each is (section 6). Then, a chunk of at most
`Chunk` frames at a time:

1. every frame of the chunk reads the line, at the frame's read point, into the workspace;
2. the loop stage runs over those reads, `Chunk * Ch` values in, as many out;
3. every frame writes its input plus the feedback times the loop's output into the line, and
   outputs the mix of its input and its read.

The output is the read, before the loop stage, as in TapTools' delay: the loop shapes the repeats
that follow, not the one heard. Since a chunk's reads are taken before any of its frames is
written, the least time is the chunk plus what a read reaches toward the present: `Chunk` frames
for a truncated or linear read and `Chunk + 1` for Hermite, 33 frames at the default, 0.69 ms at
48 kHz (E10). A time below it is refused by the designer, and a control below it is held there
(section 4.3). TapTools' delay reads down to 2.5 frames; the trial's comparison is made above the
feedback delay's least. A flanger names a shorter chunk: at `Chunk` 8 the least is 9 frames, a first notch at
2.67 kHz at 48 kHz against 727 Hz at the default, at a few instructions either way (`table 1`; the
audit's note 38).

The output does not depend on the chunk at a time every chunk compared accepts (finding 22): at
rest, in a glide and in a ramp, chunks of 1, 8, 32 and 64 write the same bits at 4800 and 2000
frames (`measure 7`; `table 5`, the three chunks' one checksum on every key). Nor on how a caller
splits its buffers, each frame's glide and ramp being the same steps whatever the call: the
audit's stage reviewer ran calls of 64 frames, of 1000, and irregular calls with calls of zero
frames and in place, all bit for bit. The generic harness's `splitting_is_bit_exact` pins it.

### 3.4 Latency, tail and residue

The latency is nominal 0, the dry path's, and not exact (`has_exact_latency` false), as the trial
found for an effect with a dry path (T6): the repeats are the effect. A loop stage's latency adds
to each repeat's period, not to the stage's (section 5.2).

**The tail** (E17) is a bound for any loop stage whose gain is at most 1. A repeat falls from the
line's largest level, 1/(1 - |feedback|), to 1e-6 in

    repeats = ceil(log(1e-6 (1 - |feedback|)) / log |feedback|)

periods (finding 6), and each period is the longest time, a frame, and the loop stage's own tail,
which covers its latency and its memory (finding 5):

    tail_frames() = (longest + 1 + loop tail)(repeats + 1) + span.

The designer counts the repeats once; the stage adds its loop stage's tail, a number of that
stage's. The DC blocker's tail is 13,809 frames, R^n falling to 1e-6 from a step within full
scale. **The practical tail** is the same count of periods without the loop's tail,
`(longest + 1)(repeats + 1) + span`: what the output takes when the loop stage holds little
memory against the time. Both saturate at `SIZE_MAX`, so on a 32-bit target a tail past 2^32
frames, 24.9 hours at 48 kHz, is `SIZE_MAX` (finding 16).

An impulse into a feedback delay in `double`, mix 1, the longest the time, its output's last frame above
1e-6 against each tail (`measure 6`):

| Loop stage | Time | Feedback | Last above 1e-6 | `tail_frames()` | Practical tail |
|---|---:|---:|---:|---:|---:|
| DC blocker | 33 | +0.5 | 3,695 | 304,548 | 750 |
| DC blocker | 33 | -0.5 | 8,194 | 304,548 | 750 |
| DC blocker | 33 | -0.9 | 10,586 | 2,131,824 | 5,238 |
| DC blocker | 100 | -0.5 | 8,381 | 306,022 | 2,224 |
| DC blocker | 400 | -0.5 | 9,201 | 312,622 | 8,824 |
| DC blocker | 1000 | ±0.5 | 20,000 | 325,822 | 22,024 |
| DC blocker | 1000 | ±0.9 | 131,000 | 2,280,742 | 154,156 |
| DC blocker | 4800 | ±0.5 | 96,000 | 409,422 | 105,624 |
| DC blocker | 4800 | ±0.9 | 628,800 | 2,865,942 | 739,356 |
| one-pole low-pass, b = 0.999 | 33 | +0.99 | 649,431 | 25,388,064 | 62,358 |
| one-pole low-pass, b = 0.999 | 400 | +0.9 | 89,316 | 2,188,342 | 61,756 |
| one-pole low-pass, b = 0.999 | 4800 | +0.99 | 2,976,639 | 34,130,742 | 8,805,036 |
| a delay of 1000 frames | 4800 | +0.5 | 115,000 | 127,624 | 105,624 |

`tail_frames()` covers every row, at 4.3 to 4.6 times the output's at 4800 frames with the DC
blocker and up to 392 times at 33. The practical tail covers the DC blocker from 1000 frames at
feedbacks of ±0.5 and ±0.9; below that a negative or a small feedback outlasts it, 10.9 times at 33
frames and -0.5, since the DC blocker's memory is long against the time. A low-pass outlasts it
below 4800 frames, and a loop stage's latency always does. That is the card's Limit on the practical
tail, and what E11's "a DC blocker or a low-pass meets it" now reads as (E17).

**The residue** is 1e-6. A full-scale sine in phase with each repeat builds the line to 9.9 at a
feedback of 0.9 and 62.2 at 0.99; after the practical tail's zeros the largest output is 8.8e-7
and 4.2e-7, and after `tail_frames()`'s it is under 1e-25 (`measure 6`, in `float`; `double`
matches at 0.9). The audited form, its repeats counted from 1, left 8.05e-6 and 5e-5 (the audit's
finding 6).

**Subnormals** (E19). Under the host's flush-to-zero (AOU-008) the DC blocker's state falls to
0 when the input stops, and the output with it. With it off, its state settles on a subnormal and
stays there: a stereo `float` feedback delay of 480 frames at a feedback of 0.5, after a burst, writes a
subnormal from frame 73,856, its `y1` at 6.782e-43 after 20,000 calls, and a call of 64 frames costs
some 40 times as much as with flush-to-zero on (about 24,000 ns against 560 ns on the host that ran
`measure 6`, a timing that varies from run to run). The card states
both, and the battery runs the residue under each setting.

### 3.5 Holders

The feedback delay is a stage with a backing, so D67's holders carry or refuse it as they carry or refuse
`delay_line`: `named`, `steady` and `parallel` carry it, the rest refuse. Its controlled form is a
stage with a control (D61), so where a holder refuses a control it refuses that form. The feedback delay is
itself a holder of its loop stage (section 5.1), and `holds_view` and `is_chain` follow it.

## 4. The glide

### 4.1 The read point

When the design's time changes, the read point P moves to the new time T by two one-poles in
cascade, a double pole at 1 - a (E1). The sketch carries the cascade as the position and its
speed v, frames a frame, and the error e = P - T:

    P' = P + v,    v' = (1 - 2a) v - a^2 e.

Each frame reads at P, then steps. P is one signed Q32.32 word: whole frames and a fraction of
2^-32. The step is added to it as a Q32.32 word made from its magnitude, its whole frames by a
truncating conversion and its fraction, exact as m - k, scaled by 2^32 and rounded up, then given
v's sign: rounded away from zero in either direction. The error is taken from the whole frames'
difference, converted, plus the two fractions' difference in the format, so it keeps the format's
precision near the end of a glide.

Both halves of that are answers to a stall. A fraction held in the format stalls once v is under
half its ulp, P + v being P: the sketch's first form did, and in `float` a glide over 48,000 frames
never ended. The form audited held the fraction in Q0.32 but truncated a positive step's fraction,
so a lengthening glide stopped where its speed fell under 2^-32 frames a frame, about G 7e-11
frames short, which passes the end's 2^-20 from some 19,000 frames: "double 4800 -> 9600 glide
20000: still gliding after 2800000 frames, P - T = -9.767e-07" (the audit's finding 1). Rounded
away from zero, a glide moves while its speed is not zero, and every glide measured ends, to 2^24
frames either way (`measure 2`, below).

A glide ends on the frame where |e| and |v| are both under 2^-20 frames; P is then the time itself
and the stage reads at the design's weights again. A new time set while a glide runs is glided to
from where P is, at the speed it has, so the path stays smooth: its position and its speed are
continuous and its acceleration steps. A design whose `glide_frames` is 0 jumps on the frame it is
taken, a glide running included (`measure 9`: "the read at 1000 from frame 0 after"; N13).

### 4.2 Its design

`glide_frames` is the frames to come within 1 % of a jump. The continuous system's step reaches
1 % at w t = 6.6384, so the designer takes a = 1 - exp(-6.6384 / glide_frames), once, in the
format. Its two words are rounded so the poles stay real: the decay d = 1 - 2a rounded once, then
a^2 as (1 - d)^2 / 4 rounded toward zero, checked in the stored words, 1 - d as a sum and its error
and (1 - d)^2 - 4 a^2 by a fused multiply-add and the error's term, and stepped down while it is
negative. The audited form compared a `double` pull with itself, so in `double` it rounded nothing,
and 8,153,462 of the glides to 2^24 had complex poles by an exact check (the audit's finding 14).
With real poles a glide from rest does not overshoot but by its steps' rounding, at most 2^-32
frames a frame; none was seen in `measure 2`. In `float` the rounding of d moves the settling time
by up to `glide_frames` times 2.3e-9 of itself: 1.1e-4 at 48,000 frames, 3.8 % at 2^24, the
longest the designer takes.

Measured in `double` and in `float`, a frame a call, the read point taken from the state
(`measure 2`):

| Jump | Glide | 1 % reached | Largest speed (2.4421 jump / glide) | On frame | Overshoot | Ended on |
|---|---:|---:|---:|---:|---:|---:|
| 4800 to 2400 | 4800 | 4801 | 1.2211 (1.2210) | 723 | 0 | 17,882 |
| 4800 to 9600 | 4800 | 4801 | 2.4421 (2.4421) | 723 | 0 | 18,404 |
| 4800 to 2400 | 480 | 481 | 12.2107 (12.2105) | 72 | 0 | 1,800 |
| 4800 to 4700 | 4800 | 4801 | 0.0509 (0.0509) | 723 | 0 | 15,485 |
| 96000 to 33 | 48000 | 48,001 | 4.8825 (4.8825) | 7,231 | 0 | 199,910 |
| 9600 to 4800 | 48000 | 48,001 | 0.2442 (0.2442) | 7,231 | 0 | 177,412 |
| 4800 to 9600 | 48000 | 48,001 | 0.2442 (0.2442) | 7,231 | 0 | 177,412 |

1 % is reached on frame `glide_frames + 1`: the first frame does not move, its speed being 0
(finding 18). The `float` rows reach 1 % on the same frame, but 48,003 for the glides over 48,000
frames, never overshoot, and end up to 73 frames later, the end's threshold being near their
precision. A `float` path parts from the `double` path more as its glide is longer: by 0.0207
frames over a jump of 4800 in 4800 frames, 0.1247 over the same jump in 48,000, and 2.51 over a jump
of 95,967 in 48,000 (2.6e-5 of it) (finding 28). Its words are rounded, so its glide is very
slightly another critically damped glide, smooth. A tone at 0.01 cycles a sample read along either
path is within 112.7 to 115.9 dB of the tone the line held, read exactly at the path's points, in
`float` and in `double` alike: the Hermite read's own error at that frequency (section 4.4), the
`float` path adding nothing measurable.

The long glides (`measure 2`): doubling 4800 frames over 20,000, 48,000, 2^20 and 2^24 frames, and
halving 9600 over 2^20, each reaches 1 % at 1.0000 of its glide in `double` and at most 1.0248 in
`float` (2^24, inside the 3.8 % above), and ends. A jump of one frame over 2^24 frames, up or down,
reaches 1 % at 0.9901 of its glide in `double` and 1.0123 in `float`: there the steps' rounding,
2^-32 frames over 2^24 frames, is 0.4 % of the jump. The audited form's shortening glide of one
frame reached it at 0.64.

### 4.3 The pitch it bends, and the read held to its range

Reading at a point that moves at v frames a frame plays the line at 1 - v times its speed
(Dattorro; Smith): toward a shorter time the pitch rises, toward a longer one it falls. The largest
speed of a glide is K jump / `glide_frames`, K = 6.6384/e = 2.4421 for the continuous system
(finding 4; the draft's 2.4418 was wrong), reached about 0.15 of the way through (w t = 1). So
halving a time of 4800 frames over 4800 frames bends the pitch up by at most a factor of 2.22, 13.8
semitones, 15 ms in (E13).

A glide toward a longer time whose speed passes 1 reads the line backwards for a while: doubling a
time of 4800 over 4800 frames reaches 2.44, so the repeats play in reverse at up to 1.44 times
their speed near the glide's start. A tape machine slowed to lengthen its time never reverses. The
discrete glide's K is not quite the continuous one's (`measure 2`, a lengthening jump of 1000
frames, the same in both formats to 4800 frames):

| `glide_frames` | 5 | 10 | 20 | 50 | 100 | 480 | 4800 and more |
|---|---:|---:|---:|---:|---:|---:|---:|
| K | 2.70043 | 2.42349 | 2.46459 | 2.44117 | 2.44299 | 2.44213 | 2.44211 |

So the card states: a glide of at least 100 frames and at least 2.443 times a lengthening jump never
reverses, and one of at least 5 frames and 2.71 times the jump never does (E13: no limit beyond the
glide). The audited rule, 2.4418 times, reversed: 11,721 frames over a jump of 4800 reached a speed
of 1.000098. As a pitch, a lengthening glide plays at no less than 1 - K jump / glide of its speed,
so keeping it within an octave down needs a glide of 2K, 4.89 times the jump. In `float` K falls
slightly with a long glide (2.43711 at 2^20), its words' rounding slowing it.

A glide cannot carry past its range. Its poles real and positive, the position is a weighted
average, every weight non-negative, of where it started and the times it was sent to (the audit's
finding 23: over 10 million frames of random new times in `float` the read stayed between 33.16
and 9600.97). So the hold to the least time and the longest on every frame (N5) is for a rounding of
a step and for the control, which can ask for any value (section 7.2).

### 4.4 A moving read

E9 asked whether a read point moving toward a shorter time aliases. The sketch reads a tone the line
holds at a constant playing speed s = 1 - v, its time given each frame by the control, and compares
each output with the tone read exactly at that point (`measure 3`, SNR in dB, `double`; `float`
the same to 0.2 dB, and the stage in `float` to 0.26 dB, `notebooks/tape_echo.ipynb`):

| Read | Tone (cycles a sample) | Played at 0.531 | 0.909 | 1, fraction 0.5 | 1.127 | 1.472 | 1.963 |
|---|---:|---:|---:|---:|---:|---:|---:|
| truncated | 0.01 | 28.8 | 28.8 | 30.0 | 28.8 | 28.8 | 28.8 |
| linear | 0.01 | 68.9 | 68.9 | 66.1 | 68.9 | 68.9 | 68.9 |
| Hermite | 0.01 | 110.9 | 110.9 | 128.8 | 110.9 | 110.9 | 110.9 |
| truncated | 0.05 | 14.9 | 14.8 | 16.1 | 14.9 | 14.9 | 14.8 |
| linear | 0.05 | 40.9 | 41.0 | 38.2 | 40.9 | 40.9 | 40.9 |
| Hermite | 0.05 | 68.3 | 68.2 | 72.9 | 68.3 | 68.3 | 68.3 |
| truncated | 0.10 | 8.9 | 8.9 | 10.1 | 8.9 | 8.9 | 8.9 |
| linear | 0.10 | 28.9 | 28.9 | 26.2 | 28.9 | 28.9 | 28.9 |
| Hermite | 0.10 | 48.7 | 48.7 | 49.0 | 48.7 | 48.7 | 48.7 |
| truncated | 0.20 | 3.1 | 3.1 | 4.2 | 3.1 | 3.1 | 3.1 |
| linear | 0.20 | 17.1 | 17.1 | 14.4 | 17.1 | 17.1 | 17.1 |
| Hermite | 0.20 | 27.9 | 27.9 | 25.8 | 27.9 | 27.9 | 27.9 |

Where the tone played, f s, stays below half a cycle a sample, a moving read's error is the read's
own, averaged over the fractions it passes, at the frequency the line holds: the playing speed does
not change it, only where it lands. At rest the error is a fixed filter, a droop and a delay;
moving, it becomes sidebands spread over the output. The speeds avoid simple ratios on purpose: a
speed of exactly 2 keeps one fraction and measures a fixed filter.

Where f s passes half a cycle the tone folds, wholly: the read has no filter before it, so the line's
content above 0.5/s cycles a sample comes out at its alias. The comparison above cannot see that,
its exact read being sampled at the same moving points and folding the same way (finding 7), so
`measure 3` measures it apart: the output's power at the folded frequency, against the input's.

| Tone | Speed | f s | Folds to | Output power, of the input's | At the fold |
|---:|---:|---:|---:|---:|---:|
| 0.20 | 1.963 | 0.393 | (no fold) | -0.2 dB | 99.9 % |
| 0.20 | 2.6 | 0.520 | 0.480 | -0.2 dB | 100.0 % |
| 0.20 | 4.0 | 0.800 | 0.200 | -0.2 dB (0.0 dB from a whole frame) | 100.0 % |
| 0.20 | 13.2 | 2.640 | 0.360 | -0.2 dB | 99.9 % |
| 0.05 | 13.2 | 0.660 | 0.340 | 0.0 dB | 100.0 % |
| 0.03 | 13.2 | 0.396 | (no fold) | 0.0 dB | 100.0 % |

At a whole speed the fraction never moves: the stage, its read starting on a whole frame, loses
nothing at 4.0 (`notebooks/tape_echo.ipynb`). (The audit's lead measured 47 % at 13.2; that
measurement held its read at the longest for part of its window, and is the lead's error, not the
stage's.) So the Limit E9 asks for is a band: at a playing speed s the line's content above 0.5/s
cycles a sample folds, and below it the table's error holds. A glide shortening by a jump J over G
frames reaches s = 1 + K J / G, so its band is stated from the jump and the glide: halving 4800
frames over 4800 folds what is above 0.225 cycles a sample (10.8 kHz at 48 kHz), over 480 frames
what is above 0.038 (1.8 kHz). A control's band is its own speed's. A band-limited read would remove
the fold and is not designed here (section 13).

## 5. The loop

### 5.1 What a loop stage may be

`Loop` is a stage the caller names (E2), held by value in the feedback delay's configuration as a
detector's filter is (D65's 4.2): frame-synchronous, of ratio 1, input group 1, its ports
`port<S, Ch>`, the feedback delay's own, in and out. It runs over the chunk's reads into the workspace, not
in place, so any such stage serves; its state is in the stage's state and its workspace beside
the stage's own in its workspace, handed to it on every chunk (the audit's finding 20), and the
feedback delay's reset resets it. So the repeats can be darkened by a low-pass, thinned by a high-pass,
saturated, or crossed between channels by a `mix` that exchanges them (a ping-pong echo), or a
chain of those. The feedback delay is a new holder (section 2.3): it refuses, each in its own words, a loop
stage that takes a control, a key or a backing, and a generator, as a detector's filter does.

Its default is the DC blocker of TapTools' delay, `dc_blocker<S, Ch>`: y = (1 + R)/2 (x - x1)
+ R y1, gain 1 at Nyquist and a zero at DC. It is a stage of the library, so a caller may name it in
other chains too. Its R is 0.999 at every rate (E23): the feedback delay needs no rate (E5), and a host at a
high rate that wants a lower corner names a loop stage of its own. Its corner is 1.59e-4 cycles a
sample, 7.64 Hz at 48 kHz and 30.56 Hz at 192 kHz, and what a repeat loses to it is the card's
(the audit's note 39, the magnitude of its response):

| At | 48 kHz | 192 kHz |
|---|---:|---:|
| 20 Hz | -0.59 dB | -5.23 dB |
| 40 Hz | -0.16 dB | -2.00 dB |

Its tail is 13,809 frames, R^n falling to 1e-6, and its residue 1e-6; it derives from
`one_to_one` (section 3.4).

### 5.2 Its gain and its latency

The tail assumes the loop's gain is at most 1 at every frequency (E11). The DC blocker's is; a
low-pass of unity gain at DC is; a resonant filter or a saturator with gain is not, and then the
feedback delay has no tail the card can state: the card says so, and `tail_frames()` holds only for a loop
of gain at most 1. Within that, `tail_frames()` is a bound for any loop stage, its own tail counted
in each period, and the practical tail a figure measured with the DC blocker (section 3.4, E17).

A loop stage's latency adds to each repeat's period: the first repeat comes at the time, the second
at twice it plus the latency, and so on. The feedback delay does not compensate it, as a detector's filter's
latency is not (K21): the card states it, and a caller who wants the repeats on time shortens the
time by it. Its tail, which covers its latency, is in `tail_frames()`'s period, so the bound holds
where the practical tail does not (section 3.4's last row, a delay of 1000 frames in the loop).

### 5.3 A NaN in the loop

A NaN or an infinity that enters the line stays there: it is read, the loop stage carries it (the
DC blocker's state holds it), and every later write is NaN. The sketch puts one NaN in at frame
640 of a mono `float` feedback delay of 4800 frames: the output is NaN on that frame, and on every frame after
frame 10,237 for the ten seconds run, at a feedback of 0.5 and of 0 and at a mix of 0.5 and of 0
alike (`measure 5`). At a mix of 0 the wet gain is exactly 0, and 0 times NaN is NaN; at a feedback
of 0 the write is the input plus 0 times the loop's output, NaN once the loop holds one. N7 stands
(E20): one arithmetic at every value, no test on a call. The card states that a non-finite input
leaves the output non-finite until the stage is reset, at any mix and any feedback, 0 included, as
the library's recursive stages do, and the battery pins it at the four. TapTools' delay returns its
input untouched at a mix of 0 and writes nothing back at a feedback of 0, so there a NaN does not
reach its output (section 10, N7).

## 6. The feedback and the mix

### 6.1 The feedback

The feedback is on (-1, 1) (E3), so the feedback delay always decays where its loop's gain is at most 1;
a negative feedback inverts each repeat. A new feedback ramps linearly over `ramp_frames`, each
frame's value the goal less the frames left times the step, so the goal is exact on the ramp's
last frame.

### 6.2 The mix

One mix x, 0 dry to 1 wet (E4), gives the dry gain c(x) and the wet gain c(1 - x), c an
approximation of cos(pi x / 2) written

    c(x) = (1 - u)(1 + u r(u)),   u = x^2,

so c(0) = 1 and c(1) = 0 exactly in either format, and the ends of the mix are the dry signal and
the repeats themselves. r is fitted to the minimax error of c over [0, 1] by Lawson's reweighted
least squares, each coefficient rounded once (`fit_mix.py`, E7):

| Coefficients of r | Minimax error of c | In `float`: error of c | In `float`: power error |
|---:|---:|---:|---:|
| 2 | 9.2e-06 | 9.3e-06 | 8.8e-06 |
| 3 | 6.0e-08 | 1.4e-07 | 2.8e-07 |
| 4 | 2.7e-10 | 9.1e-08 | 2.2e-07 |
| 7 | 2.2e-16 | | |

`float` takes three coefficients and `double` seven; the row of seven is `fit_mix.py`'s last
(the audit's finding 26), and its 2.2e-16 is `double`'s floor of evaluation, not the fit's. As the
stage evaluates them, over every `float` x on [0, 1] and 2^26 random `double` x, the power
c(x)^2 + c(1 - x)^2 is 1 within 3.60e-7 in `float` (1.56e-6 dB, at x = 0.4937) and 6.7e-16 in
`double`, and c is the cosine within 1.52e-7 and 2.8e-16 (`measure 4`; finding 25: the draft's
figures were sampled over 65,537 points). c is monotone. The power is equal for uncorrelated dry
and wet signals; for correlated ones it is the law's own, as TapTools' is.

A new mix ramps as the feedback does, linearly in x, the angle (E7): each frame of a ramp evaluates
c twice; at rest the two gains are the design's, computed once. The rows are committed by a
generator in mpmath, carried into a header by `tools/tablegen` and checked by CTest as
`control_rows.h`'s are (section 11); the sketch's are numpy's in `double`.

## 7. The time at signal rate

### 7.1 `unit::frames`

A fifth unit, `unit::frames` (E5): a time in frames, fractional, the line's own measure, needing no
rate. In `float` and `double` a control of it is the stage's format. In fixed point it is Q23.8 in an
`int32_t` (E21), a named format `q23_8` in `sample_format.h` beside `q7_24`: a sign, 23 integer bits
and 8 of fraction, so 8,388,607 frames and 255/256 (2.9 minutes at 48 kHz) to 1/256 of a frame. Its
format being chosen now, CAT-UNIT-001 names five units each with a fixed-point format and
CAT-UNIT-002 holds unchanged (section 2.3): a fixed-point stage that takes the control compiles
once that stage exists (E15), and none is refused for want of a format (the audit's findings 9
and 13). The assertion that lists the units names five. A fixed-point feedback delay's longest time is held
to the format's, 8,388,607 frames, by its designer, which is the fixed-point part's to write.

### 7.2 The controlled feedback delay

`feedback_delay<S, Ch, Read, Loop, Chunk, feedback_delay_control::frames>` takes a control of `unit::frames` after
`out`, one value a frame for all its channels, as `svf`'s cutoff is one control for all its
channels. Each frame's value is the read point (E6): no glide, so an LFO in the control's chain
makes a chorus or a flanger, and a caller who wants a glide puts a smoother there. Its design is
`feedback_delay_design`, the same type as the stage's without a control: its time and glide are unread, and
its longest, feedback, mix and ramp read as in the other. Unlike `svf`, whose controlled form has
a design of its own (`svf_controlled_design`) holding the range a fixed-point count needs, the
feedback delay's range is its least time and its longest, both already in its design (the audit's finding
35; N10).

A value is held to the least time and the longest, and a NaN is the least, as `svf` takes a NaN as
its range's lowest end. The clamp is made in the format and then again in integers: the format's
clamp to the longest can round past it in `float` once the longest passes 2^24 frames, so the whole
frames are held to the longest and the fraction to 0 there (the audit's finding 2; `measure 9`:
"the controlled float form, longest 16777219, a control of +inf: every read inside the line").
`run_held`, which a flush calls (D61, CAT-STAGE-021), reads at the last value the control gave,
held in the state, or the design's time before any control has (`measure 9`: "before any control
the read time 500.2500 (the design's 500.25); after a control of 700.5, 700.5000"; finding 21).

A `float` control's time resolves to its ulp: from 2^16 frames (1.37 s at 48 kHz) a `float` time is
a multiple of 2^-7 frames, which is a Limit of the card. A caller whose time is longer and whose
LFO is slow keeps the read's fraction steady by keeping the control's whole frames small: the
format is the caller's.

A control's speed is the caller's: the read bends as section 4.3 says at the speed the control
moves, and section 4.4's table and its band hold at any speed. Under an LFO the controlled feedback delay is
TapTools' `process(in, time_ms)`, and the battery compares the two (section 8.3).

## 8. Costs, fixed point, and the harness

### 8.1 What it costs

Instructions a frame, the mean of 200 calls of 64 frames, stereo `float` unless it says mono
(packets on Hexagon; `table.py`'s tables 1 and 2 over `counts_<key>.json`, the sketch's fourteen
workloads in `echo_main.cpp`, counted by `count.py` from a clean build of each key):

| Workload | M4 | M4F | M33 | M55 | Hexagon |
|---|---:|---:|---:|---:|---:|
| truncated, at rest | 700.0 | 66.2 | 66.2 | 66.3 | 36.2 |
| linear, at rest | 960.8 | 86.1 | 88.1 | 85.3 | 46.2 |
| Hermite, at rest | 1252.0 | 108.2 | 109.3 | 106.5 | 54.2 |
| Hermite, at rest, mono | 633.8 | 59.5 | 59.7 | 59.4 | 32.5 |
| Hermite, a copy stage in the loop | 946.2 | 93.9 | 93.2 | 94.3 | 58.2 |
| Hermite, `svf`'s low-pass in the loop | 1928.5 | 135.0 | 135.0 | 133.5 | 82.4 |
| Hermite, chunk 8 | 1246.8 | 102.0 | 103.5 | 104.2 | 57.3 |
| Hermite, chunk 64 | 1250.4 | 106.2 | 107.3 | 105.3 | 53.6 |
| Hermite, gliding | 2387.4 | 179.4 | 180.8 | 178.0 | 92.4 |
| Hermite, gliding, mono | 1823.9 | 146.8 | 146.9 | 144.9 | 66.6 |
| Hermite, feedback and mix ramping | 2323.3 | 145.5 | 145.5 | 146.7 | 71.7 |
| truncated, the time a control | 788.4 | 79.8 | 80.9 | 80.0 | 40.9 |
| Hermite, the time a control | 2024.8 | 134.1 | 134.1 | 135.3 | 64.5 |
| the trial's delay, Hermite | 7571.4 | 684.2 | 609.7 | 459.6 | 452.2 |

The worst call of each kind, a frame (`table 3`):

| Worst call | M4 | M4F | M33 | M55 | Hexagon |
|---|---:|---:|---:|---:|---:|
| Hermite, at rest | 1493.2 | 108.9 | 109.9 | 107.2 | 54.3 |
| gliding | 2735.1 | 180.2 | 181.6 | 178.8 | 92.5 |
| ramping | 2575.0 | 146.2 | 146.2 | 147.3 | 71.9 |
| the time a control | 2253.1 | 135.3 | 135.2 | 136.4 | 64.8 |
| the trial's delay | 7980.2 | 690.4 | 612.2 | 462.1 | 456.7 |

What each row measures, and no more (the audit's finding 32):

- At rest the feedback delay costs 108.2 instructions a stereo frame on the M4F against `delay_line`'s 70.8
  (D67's 4.7). The DC blocker costs 14.3 over a copy stage there, 16.1 on the M33 and 12.2 on the
  M55; on Hexagon the copy stage costs 4.0 more than the blocker. So the row with a copy stage
  bounds what the loop costs, not the blocker alone; the rest of the difference is the write of the
  feedback and the mix.
- A glide costs 71.2 more a stereo frame on the M4F (its weights each frame, its step and its hold
  to the range), and its worst call is within 0.5 % of its mean (180.2 against 179.4).
- The trial's delay, evaluating `cos` and `sin` from the maths library and a modulo on every frame,
  costs 6.32 times the feedback delay at rest on the M4F and 8.34 times on Hexagon. Its row runs a mix of 50 %
  and a feedback of 0.5, so it is not D67's row of the same delay (323.2 on the M4F, a mix of 0);
  on Hexagon the two count the same, clang calling `cosf` and `sinf` on every frame ahead of the
  mix's tests.
- The chunk moves the cost by a few instructions either way and the bits not at all.

Every workload writes the same bits on every key but the trial's (`table 5`), whose `cos` and `sin`
are each target's library's: M4, M4F and M33 give `a06584ea68b4dc47`, M55 and Hexagon
`81934d637e23e353` (finding 30). The driver makes its input and its control from integers alone, so
every image holds the same driver and no maths library but the trial's. Each image's `.text`, in
bytes (`table 4`, from the same counts' runs; finding 31):

| Image | M4 | M4F | M33 | M55 | Hexagon |
|---|---:|---:|---:|---:|---:|
| at rest | 42,504 | 40,704 | 40,776 | 35,628 | 47,580 |
| gliding | 42,568 | 40,832 | 40,928 | 35,748 | 47,644 |
| the time a control | 41,352 | 39,616 | 39,600 | 34,532 | 48,092 |
| the trial's delay | 40,624 | 38,504 | 38,432 | 34,196 | 44,540 |

### 8.2 Fixed point

A later part (E15): q15, q31 and Q4.27. It is new numeric design, as D67's section 5 says of
`delay_line`'s, and more: a moving interpolated read, a recursion through a loop stage, a glide and
a mix whose arithmetic runs in integers, and a designer with no floating point. The control's format
is chosen, Q23.8 (E21, section 7.1), and the glide already runs on a signed Q32.32 word (section
4.1), so this part chooses the rest over those. Written on 2026-12-18; its three questions, section 9's, are E25 to E27.
The numbers below are the model's, `docs/sketches/feedback_delay_fixed/model.py` (throwaway
evidence, as `delay_line`'s is), in exact integers against the same stage in `double` with the same
words; each table names the mode that prints it, `python3 model.py MODE`.

#### 8.2.1 The spec and the design's words

In q15, q31 and Q4.27 a spec's `fraction` is a `std::uint32_t` counting 2^-32 frames, as
`delay_line`'s (M26), and its `feedback` and `mix` are `std::int32_t` in Q1.30, the format of
`delay_line`'s weights (M28): a feedback on (-2^30, 2^30), a mix on [0, 2^30]. The designer refuses
what `float`'s refuses, and a `longest_frames` past Q23.8's 8,388,607 frames (section 7.1). Q1.30
holds a feedback to 2^-30, so 1 - 2^-30, whose repeats number 3.7e10, is the largest; the sample's
own format would hold q15's to 2^-15, where 0.99997 is the largest and the steps between feedbacks
near 1 are coarse. Q4.27, `gain`'s level, would take 3 bits from it for a headroom a feedback
on (-1, 1) and a mix on [0, 1] never use. The design holds the glide's one word (8.2.5) and the
mix's two gains in Q1.30; it is made in integers alone, the same bits on every target, so a
fixed-point image links no `float` for it.

#### 8.2.2 The line, the read and the write

The line holds the stage's words, as in `float`. Each read is `delay_line`'s fixed read (D67
section 5.2): the Q1.30 weights at the read's fraction, made in integers (M27), the products summed
exactly in an `int64`, rounded once, half up, and saturated to the word. A read that moves makes
its weights each frame from the low 32 bits of the read point, as `float`'s does. The loop stage
runs in the stage's format over the reads (section 5.1), so in q31 `svf<q31, Ch>` may be the loop.
Each frame written is the input plus the feedback's product (8.2.3), saturated to the word: in q15
and q31 repeats that build past full scale clip in the line, as an input does; Q4.27 has 16 full
scales. The output is `dry x + wet read`, the two products summed exactly in an `int64` and rounded
once, half up, and saturated. q31 and Q4.27 are one kernel, their words the same.

#### 8.2.3 The repeats' rounding

The feedback's product, Q1.30 times the loop stage's word, is rounded once to the word. That
rounding is inside a recursion, so it decides both the noise the repeats gather and whether the line
comes to rest when the input stops. Three roundings were measured, each behind the read's half up:
toward zero (*truncated*), half up, and toward zero with the remainder carried to the next frame
(*saved*, error feedback). At rest, noise at -12 dBFS (-30 dBFS at a feedback of 0.99) through 331
frames and 0.37 at a mix of 0.5, the DC blocker in the loop, Hermite reads, the error's rms against
`double` in dB re 1.0 (`loop`; a word's own rounding is -101.1 dB in q15, -197.4 in q31 and -173.3
in Q4.27):

| Format | Feedback | Truncated | Saved |
|---|--:|--:|--:|
| q15 | 0.9 | -86.4 | -94.4 |
| q15 | -0.9 | -86.5 | -94.4 |
| q15 | 0.99 | -73.9 | -90.3 |
| q31 | 0.9 | -175.6 | -177.5 |
| q31 | -0.9 | -171.7 | -172.4 |
| q31 | 0.99 | -169.5 | -180.0 |
| Q4.27 | 0.9 | -158.3 | -166.3 |
| Q4.27 | -0.9 | -158.2 | -165.8 |
| Q4.27 | 0.99 | -146.2 | -162.4 |

A rounding in a loop is amplified by the loop's noise gain, 1/(1 - f^2) for a feedback f, so a
truncation's bias costs most near 1: 16.4 dB in q15 and 16.2 in Q4.27 at 0.99. Saving the remainder
cancels the bias. But it does not let the line rest. 150 settings drawn at random (the format, the
read, a time of 1 to 400 frames, a feedback of 0.5 to 1 - 2^-5 in size and either sign, a mix,
a burst of noise at -40 to -3 dBFS), then silence until the line and the DC blocker's state are all
zero (`search`, `search_saved`):

| Rounding | At rest within 2,000,000 frames | The latest, of its `tail_frames()` |
|---|--:|--:|
| Truncated | 150 of 150 | 0.091 |
| Saved | 86 of 150 | 0.093 |
| Saved, the read truncated too | 127 of 150 | 0.093 |

Those that do not rest cycle at 1 to 24 of the word's last bits, the remainder and the DC blocker's
state carrying an orbit no input feeds: every one of the 23 left with the read truncated too has a
truncated read, whose single weight is exact, so the saved remainder alone sustains it. Half up
rests at a feedback of 0.5 and cycles at ±0.9 and 0.99 in every format and read measured, at 3 to 5
of the last bit at ±0.9 and 23 to 50 at 0.99, the dead band 0.5 / (1 - |f|) (`residue`). Truncated
toward zero, the product never exceeds the exact one in size, as each section of the fixed biquad
kernel truncates its state toward zero against limit cycles (Jackson 1969, 1970, as
`detail/iir_fixed.h` cites); the stage cannot prove it at rest, the read
rounding half up and the loop stage being the caller's, so it is measured and pinned, a Limit of the
card. **E25** chooses between them (section 9). A line of twice the word, which would take the floors
to the format's in either rounding, doubles the backing and was not modelled.

#### 8.2.4 The DC blocker

`dc_blocker<S, Ch>` gains the three formats as one section of the fixed biquad kernel
(`detail/iir_fixed.h`), not a kernel of its own: b0 = -b1 = (1 + R)/2 and a1 = -R in Q2.30, rounded
once (1073204953 and -1072668082), b2 = a2 = 0, its joints the kernel's (q15's Q2.29, q31's and
Q4.27's Q2.60), each section's sum truncated toward zero and its output rounded half up and
saturated. A step to full scale and back, against `double` at R itself (`dc`): q15 within 0.530 of
the last bit, -105.7 dB rms; q31 and Q4.27 within 130 of it, -157.2 and -133.1 dB, which is R's own
rounding to Q2.30, 1.6e-10, over the step's 13,809 frames (against `double` with the stored words
both are within 0.5). Each comes to rest, its output and its state zero, q15 13,618 frames after
the step ends, q31 and Q4.27 35,094 (the library's battery, `catenae_tests_feedback_delay
--gtest_filter='dc_blocker_fixed_limits.*'`, CAT-DC-BLOCKER-007). Its tail stays 13,809 frames, the count `float`'s states, and the card says the fixed
formats' rest is measured.

#### 8.2.5 The glide

The read point stays a signed Q32.32 word, stepped by its speed rounded away from zero, and the
glide ends where its error and its speed are under 2^-20 frames, as in `float` (section 4.1). In
integers the two words d = 1 - 2a and p = a^2 become one, a, held as a 32-bit mantissa m in
[2^31, 2^32) and a shift s, a = m 2^-(32 + s), and the speed steps as

    v' = v - a (2 v + a e),

which is (1 - 2a) v - a^2 e with the double pole exact, so the rounding that section 4.2 makes to
keep `float`'s poles real is not needed. Each product of a is a 32-bit by 64-bit product, rounded
once, half up. The speed is one `int64` whose fraction the design chooses, 32 + sigma bits with
sigma = floor(log2 G) - 4 from -4 at a glide of one frame: a glide's largest speed, 2.4421 times its
jump over G (section 4.3), stays in the word for any jump within a line of 2^32 frames, and a long
glide keeps the bits its pull needs. The state records the sigma its speed is held at, and a design
of another sigma, taken up at the top of a call, takes the word to its scale: times 2^(sigma' -
sigma), toward zero where the scale narrows and held to 2^61 in magnitude where it widens, so that
twice the speed and the pull stay in the word. A glide's new length therefore keeps the speed, in
frames a frame, as `float`'s does. The stage as first built left the word as it was, and a new
length while a glide ran multiplied the speed by 2^(sigma - sigma'); the audit of the line's design
(2026-12-18) found it, and the battery now changes a running glide's length across scales both
ways. Against `double`'s glide at the same G (`glide_scaled`):

| Glide | Jump | 1 % on frame, fixed and `double` | Ends on, fixed and `double` | Largest difference, frames | Overshoot |
|--:|---|--:|--:|--:|--:|
| 1 | 900 to 100 | 2, 2 | 5, 5 | 7.87e-8 | 0 |
| 20 | 100 to 900 | 21, 21 | 73, 73 | 2.79e-9 | 0 |
| 480 | 3000 to 2000 | 481, 481 | 1,734, 1,734 | 5.26e-8 | 0 |
| 4800 | 4800 to 9600 | 4,801, 4,801 | 18,399, 18,404 | 9.58e-7 | 0 |
| 48000 | 4800 to 9600 | 48,001, 48,001 | 176,556, 177,412 | 1.35e-6 | 0 |
| 2^20 | 1000 to 2000 | 1,048,576, 1,048,576 | 3,166,655, 3,188,697 | 6.59e-6 | 0 |
| 1 | 1 to 4e9 | 4, 4 | 9, 9 | 0.390 | 0 |
| 4800 | 4e9 to 1 | 4,801, 4,801 | 28,565, 28,569 | 0.0407 | 0 |

Both glides take w t as the root of (1 + y) e^(-y) = 0.01, 6.638352067993812..., which `float`'s
designer takes too and this document writes 6.6384. The speed used at most 42 of its bits over the
first six rows and 62 over the jumps of 4e9 frames, whose paths differ from `double`'s by 1.1e-10
of the jump. A glide ends up to 0.7 % sooner, its
pull's last steps rounded; none overshoots. Kept in 96 bits instead, the speed's fraction 64 bits at
every G, the glide ends on `double`'s frame at every row but 2^20 (`glide`): a word and a half more
state and two more products a frame for what the end's threshold does not see. Held as v / a in
Q32.32 instead (`glide_w`), it stalls near its end, where a (2 v / a + e) falls under that word's
last bit: a glide of 2^20 frames had not ended after six times its length.

The designer makes a in integers: x = w t / G as Q0.64 halved k times until under 2^-4, by one
division of a 64-bit constant, w t in Q3.61; 1 - exp(-x) by its series, each product the high word of 64 by 64
bits; then k times b = b (2 - b), which is 1 - (1 - b)^2, so b becomes 1 - exp(-w t / G) with no
cancellation. Rounded to m and s, it is the word mpmath's value rounds to at every G from 1 to 4096
and at all but one of 4,000 drawn from there to 2^24 and both ends, and that one, 15,269,478, is one
of its last bit above (`designer`: 8,098 glides).

The step is held to its words (the maintainer's choices of 2026-12-23 on the fixed-point multitap's
model, `docs/design/taps.md` H19 and H20). As first built the step added the speed to the point,
and took the point's error from its time, in `int64` with nothing held, and a chain of designs of
rising sigma, each taken up while the speed is high, carried the point past its word: eleven
designs over 761 frames on a line of 20,000 frames, where the sum is undefined
(the multitap's fixed-point model, whose `README.md` has the chain and the counts:
`docs/sketches/multitap_fixed/` at commit `5d14a8e`, the last that holds it). Now the point is
held to its word as `float`'s is (section 4.3), the error is the difference held to `int64`, which a
time, never negative, lets it leave only downward, and the new speed is held to 2^61 as a speed
taken to a wider scale is. From a speed within 2^61 and an error inside the word no sum of the step
can leave `int64`, a 2^sigma being under 0.415, so the step is total with nothing to prove of the
speed's path. No bit moves where the step was defined: no run of the battery or the model reaches
the speed's hold.

A glide could also fail to end, a second finding of the same step that day (`docs/design/taps.md`
H26 and section 5.1). From rest a time e away gives v' = -round(a round(a 2^sigma e)), which is 0
where e is under about 0.5 / (a^2 2^sigma); where e is also 2^-20 frames or more the end's test
fails too, and the step gave back the state it was given on every later frame: at a G of 48,000 a
time 4,096 to 12,765 x 2^-32 frames away, at 2^24 - 1 to 6,091,433. Now a speed of 0 that would
stay 0 short of the time is made one unit toward it, so the point crawls there, 2^-32 frames a
frame, and the glide ends; the step changes nowhere else (CAT-FEEDBACK-DELAY-027;
`catenae_tests_feedback_delay --gtest_filter='feedback_delay_fixed_step.*:feedback_delay_fixed_crawl.*:*AGlideFromWithinTheBandCrawlsToItsTime'`).
The mend apart, a long glide ends in a crawl in every format: the point's step is the speed
rounded away from zero to 2^-32 frames, in `float` and `double` as here. What is fixed point's own
is that the step's change of speed, a(2v + a e), rounds to 0 wherever 2v + a e is under 0.5 / a of
the speed's word, 1.2 to 2.4 x 2^-32 frames a frame at a long G, and the speed then stands where it
is. Nearing its time it stands above `double`'s and the glide rests sooner; leaving rest toward a
time very near it stands below what `double`'s rises to, and the glide rests later. So the table's
figures are of its own glides and jumps, and past them the frame of rest parts from `double`'s
either way. A glide of 480,000 frames over one frame, its last frames 2 x 2^-32 frames each, rests
on frame 960,448 against `double`'s 987,974, 2.786 % sooner and at most 7.36e-6 frames apart. One
of 2^24 frames from 4,800 to 9,600, its last frames 1 x 2^-32 frames each and its points read every
64 frames, rests on 47,526,976 against 47,881,984, 0.741 % sooner and at most 1.07e-4 frames apart;
one of 2^24 - 1 frames, a sigma lower and its last frames 2 x 2^-32 frames each, on 46,907,648,
2.035 % sooner and 2.28e-4 frames apart. And a glide of 48,000 frames over 28,772 x 2^-32 frames
moves 1 x 2^-32 frames a frame throughout and rests on frame 24,679 against `double`'s 16,170,
52.6 % later. They are measured glides, and no bound
(CAT-FEEDBACK-DELAY-037, `--gtest_filter='feedback_delay_fixed_limits.ALongGlidePartsFromDoubles'`).
A glide of the table's own range can also end the frame after `double`'s, 480 frames from 4,900 to
5,000 on frame 1,562 against 1,561, which CAT-FEEDBACK-DELAY-035 now says
(`--gtest_filter='feedback_delay_fixed_limits.AGlideFollowsDoublesWithinItsBound'`).

#### 8.2.6 The mix

c(x) = (1 - u)(1 + u r(u)), u = x^2, as in `float` and `double`, so c(0) = 1 and c(1) = 0 exactly:
x and c in Q1.30, r's rows in Q0.31, u rounded to Q1.30, Horner's rule in an `int64` with each
product rounded half up, c rounded once. Over every 2^-14 of x, the largest error of c against
cos(pi x / 2) and of the power against 1, in Q1.30's last bit (`mix`, its rows a least-squares fit
in numpy; the library's would be Lawson's from the generator in mpmath, beside `float`'s and
`double`'s, E7):

| Rows of r | Error of c | Error of the power |
|--:|--:|--:|
| 3 | 93.2 | 134.1 |
| 4 | 1.19 | 2.82 |
| 5 | 0.99 | 2.28 |

Five rows hold c to its last bit, and the fixed formats take five, a row of `int32_t` in
`detail/feedback_delay_tables.h`. The library's rows are Lawson's, which the generator fits in
mpmath for the largest error of c and not its sum of squares: with them c is within 1.302 of the
last bit and the power within 3.007, over every 2^-16 of x (`catenae_tests_feedback_delay
--gtest_filter='feedback_delay_fixed_mix.*'`, CAT-FEEDBACK-DELAY-029). At rest the two gains are the design's, as in `float`; a ramp
evaluates c twice a frame.

#### 8.2.7 The ramps

A new feedback or mix ramps linearly over `ramp_frames`, its value `now + floor((goal - now) k /
L)` at frame k of L, carried by quotient and remainder, an add and a compare, and exactly the goal
on the last frame, as `delay_line`'s fade is (M24): a step of `(goal - now) / L` added would drift
by up to L units.

#### 8.2.8 The tail

The tail is `float`'s formula (section 3.4) with the count of repeats made in integers as a bound:
the numerator log2(1e6) + log2(1 / (1 - f)) rounded up, the denominator log2(1 / f) rounded down,
each by the bit-by-bit logarithm of a normalised word, a square a bit (Knuth, TAOCP vol. 1, 1.2.2,
exercise 25), and
within 2^-4 of a feedback of 1 the denominator by its series, -ln(1 - d) = d + d^2/2 + ...,
divided by ln 2 rounded up, so it keeps its relative precision; the quotient of two 32-bit
mantissas rounded up. Over 6,008 feedbacks, the edges among them, the count is never below the
exact one and is equal to it in 6,006; the two others are 5 and 28 above, at 2^30 - 2 and 2^30 - 1,
whose counts are 1.8e10 and 3.7e10 (`repeats`). The library's designer, over 4,224 feedbacks with
every one from 2^30 - 64 to 2^30 - 1, is never below the exact count and is above it at 40 of them,
all near 1, by at most 2.43e-9 of the count (`catenae_tests_feedback_delay
--gtest_filter='feedback_delay_fixed_designer.TheCount*'`, CAT-FEEDBACK-DELAY-032): a tail longer by
under a frame in 4e8.

#### 8.2.9 The controlled form

A control of `unit::frames` is Q23.8 in fixed point (E21): its whole frames the read point's,
its 8 bits of fraction the top of the read's 32. A value is held to the least time and the longest,
in integers, so the clamp's rounding that section 7.2 handles in `float` does not arise.

#### 8.2.10 What it does not do

No C ABI row, example or notebook takes a fixed-point feedback delay in this part, as none took
`delay_line`'s (D67 section 5). The design's costs were not counted on the five keys: the ratchet's
rows count them when the stage lands. A loop stage of gain above 1 in fixed point is the caller's,
as in `float`, and saturates in the line where `float` would grow.

### 8.3 The harness, the C ABI and the pages

- **The battery**, in an image of its own:
  - every read against its definition at rest and moving, the truncated read included, in `float`
    and `double`;
  - the glide: 1 % on frame `glide_frames + 1`, its largest speed against K(G), no overshoot but by
    the step's rounding, its end, a glide of 2^24 frames ending either way, a jump of one frame, and
    a `glide_frames` of 0 set mid-glide jumping on its frame (findings 1, 4, 17, 18);
  - the reversal rule: a lengthening glide of K(G) times its jump never reads backward, one just
    shorter does (finding 37);
  - the hold to the range, a new time mid-glide, the controlled form's clamp at a longest past 2^24
    in `float`, its NaN, and its held run before and after a control (findings 2, 21, 23);
  - the fold: at a playing speed s, a tone above 0.5/s cycles a sample lands at its alias with its
    power (finding 7, E9's Limit);
  - the ramps' last frames; the mix against the fit's bound over every `float` x;
  - chunks and splits bit for bit, at times every chunk compared accepts (finding 22);
  - the tail and the residue as section 3.4 states them, a full-scale input in phase with the
    repeats at feedbacks of 0.5, 0.9 and 0.99, under flush-to-zero on and off (findings 5, 6, 11);
  - a loop stage with a workspace of its own, a loop stage with a latency, and a loop stage of gain
    above 1, whose tail the card does not state (findings 20, 37);
  - a `float` control's resolution of 2^-7 frames from 2^16 frames (finding 37);
  - a NaN at mixes and feedbacks of 0 and 0.5 (E20);
  - the refusals: a time past the longest with a fraction, a fraction not in [0, 1) at every read,
    a glide or ramp past 2^24, a longest past the read point's word (findings 3, 19);
  - and the trial's comparison (E14, E18), below.
- **The comparison** (E18): the trial's delay's arithmetic carried as a model in `double` in the
  test support, with its provenance in `NOTICE.md` and the trial's commit, whatever the format
  compared with it. The feedback delay is compared at any time, with a fraction finer than the trial's `float`
  read point holds and without, over a feedback to 0.99, at a bound relative to the output's peak:
  1e-5 in `float` and 1e-11 in `double`. Measured (`measure 1`, 1.5 s of stereo noise then 2.5 s of
  its repeats against `delay_line<double, 2, …>` of the trial), the largest difference over the
  peak is 7.44e-6 in `float` (100.6 frames, a feedback of 0.99) and 5.6e-12 in `double`, 6.9e-15 at
  the times 4800.375, 1790.88 and 7205.9 frames; the truncated read 2.6e-6 and 0. The controlled
  feedback delay is compared with the trial's modulated delay under an LFO of 0.5 Hz between 200 and 600
  frames: 1.03e-6 and 2.12e-6 in `float` at feedbacks of 0.5 and 0.9, 1.77e-12 and 1.64e-12 in
  `double`. The differences are the read's form (weights, against the trial's Horner form) and the
  mix's (the fit, against `cos` and `sin`), carried around the loop; at a mix of 0 both stages
  output their input, so that row compares the dry path alone and is not evidence (finding 27).
- **The ratchet**: rows at rest for each read, gliding, ramping and controlled, in `float` at two
  channels, `svf`'s low-pass in the loop at `Chunk` 8 (the audit's note 38), and the designer's
  `callmax`; a probe set with a link-gate test that the `float` designer links no software double.
- **The C ABI** gains a section, the feedback delay and its controlled form, the second a kind of row of its
  own (section 2.3): a backing at init and a control at each call.
- **The example** is the tape-loop echo the maintainer asked for: a host turning a knob of time,
  its echo gliding with the pitch bending, its repeats darkened by a low-pass in the loop; beside it
  a chorus, an LFO's chain making the time, and a flanger at `Chunk` 8. **The notebook** measures
  section 4's glide and pitch curve, section 4.4's table and its fold, and the mix's power on the
  shipping stage, and **the guide's page**, written by a Fable agent (D53), after `delay_line`'s.
- **The control's rows**: `unit::frames` and `q23_8` in `requirements/unit.sdoc` and
  `sample_format.sdoc` and on the control contract page.

## 9. Questions for the maintainer

E1 to E16 answered the outline's sixteen; E17 to E23 answered the audit's seven
(`docs/audits/2026-12-16-echo-design.md`, Q1 to Q7), and the corrections it owed without a choice
are made (`docs/audits/2026-12-16-echo-design-response.md`). E24 named the stage. The fixed-point
part (section 8.2) asked three, which the maintainer answered on 2026-12-18, each as
recommended (section 1):

- **E25, the repeats' rounding** (8.2.3). The feedback's product truncated toward zero, so every
  setting measured comes to rest, at a cost of up to 16.4 dB of floor at a feedback of 0.99
  (recommended); or its remainder saved, the floors within 1 to 3 dB of a single rounding's but 64
  of 150 settings cycling at 1 to 24 of the last bit for ever.
- **E26, the feedback's and the mix's format** (8.2.1). Q1.30 in an `int32_t`, `delay_line`'s
  weights' (recommended); Q4.27, `gain`'s level; or the sample's own format.
- **E27, the glide's speed** (8.2.5). One `int64` whose fraction the design sets by G, ending up to
  0.7 % sooner than `double` and differing from its path by under 1e-5 frames (recommended); or 96
  bits at every G, ending on `double`'s frame, a word and a half of state and two more products a
  frame.

## 10. What the design decides that no answer covers

- **N1.** The line is read before it is written, a chunk's reads first, so a design's least time
  is `Chunk` frames, or `Chunk + 1` for Hermite, and the line holds one frame fewer than
  `delay_line`'s (section 3.3).
- **N2.** The output's repeats are the read before the loop stage, as TapTools' are; the loop shapes
  only what is written back (section 3.3).
- **N3.** The glide is carried as a position and a speed, the position a signed Q32.32 word, its
  step rounded away from zero, and it ends where the error and the speed are under 2^-20 frames
  (section 4.1).
- **N4.** The glide's words are rounded so its poles stay real, checked in the stored words, so it
  overshoots by no more than its steps' rounding (section 4.2).
- **N5.** The read point is held to the least time and the longest on every frame, for the control
  and for a step's rounding: a glide itself does not leave its range (section 4.3).
- **N6.** The default loop stage is the trial's DC blocker at R = 0.999 at every rate, named
  `dc_blocker<S, Ch>` (section 5.1; E23).
- **N7.** The mix's arithmetic is the same at every value: at a mix of 0 the wet gain is 0, and a
  non-finite line reaches the output as 0 times it. The alternative is TapTools': the dry signal
  alone at 0 and the read alone at 1, a branch on each frame or each call (section 5.3; E20).
- **N8.** A loop stage's latency is not compensated, and adds to each repeat's period
  (section 5.2).
- **N9.** One `ramp_frames` serves the feedback and the mix; the time has its own `glide_frames`.
- **N10.** The controlled form is a sixth template argument, `feedback_delay_control::frames`, its design the
  same type as the stage's without a control, its time and glide unread, since its range is the
  design's own least time and longest (section 7.2).
- **N11.** Superseded by E21: `unit::frames`' fixed-point format is Q23.8, chosen now.
- **N12.** The comparison with the trial's delay is a model of its arithmetic in `double` in the
  test support, so the battery keeps it after `trial/` goes (section 8.3; E18).
- **N13.** A `glide_frames` of 0 jumps on the frame the design is taken, a glide running included
  (section 4.1; the audit's finding 17).
- **N14.** A truncated read drops a valid fraction: the designer accepts one in [0, 1) and reads
  at the whole frames (section 3.1; finding 19).
- **N15.** A time of `longest_frames` takes no fraction (section 3.1; finding 3).
- **N16.** In fixed point a spec's `fraction` is a `std::uint32_t` of 2^-32 frames, as
  `delay_line`'s (M26), and its `longest_frames` is held to Q23.8's 8,388,607 frames (8.2.1).
- **N17.** The fixed read is `delay_line`'s, bit for bit; the line holds the stage's words and the
  write saturates to them (8.2.2).
- **N18.** `dc_blocker` in fixed point is one section of the fixed biquad kernel, its coefficients
  Q2.30, so it rests as that kernel's sections do (8.2.4).
- **N19.** The glide's two words are one in fixed point, a, made in integers, its double pole exact
  (8.2.5).
- **N20.** The mix's fixed rows are five, in Q0.31, from the generator in mpmath beside `float`'s
  and `double`'s (8.2.6).
- **N21.** The fixed ramps are exact by quotient and remainder, as `delay_line`'s fade (8.2.7).
- **N22.** The fixed tail's count of repeats is a bound made in integers, never below the exact
  count (8.2.8).

## 11. Pull requests

After D67's first two, the contract and `delay_line`:

1. **The feedback delay in `float` and `double`.** `unit::frames`, the named format `q23_8` and their rows
   (section 2.3); the stage, its designer, the DC blocker and the controlled form; the mix's rows
   from a generator in mpmath, carried by `tools/tablegen` and checked by CTest (finding 36); its
   battery in an image of its own with the trial's comparison carried in as a model; its
   requirements; the ratchet's rows and the probe; `trial/` removed whole and `docs/trial.md`
   written (E22); and the work's row in `PLAN.md` section 10.
2. **The pages.** The example, the C ABI's section, the notebook and the guide's page.
3. **Fixed point** (section 8.2): the stage and `dc_blocker` in q15, q31 and Q4.27, the integer
   designer, the mix's fixed rows from the generator, a battery bit for bit against a model written
   again from the requirements with its floors as Limits, the requirements, and the ratchet's rows
   and probe.

## 12. What would stop the work

- D67's contract or `delay_line` landing in a form the feedback delay cannot stand on: the feedback delay waits for them,
  and its design is revised by what they are.
- The comparison with the trial's delay passing its tolerance in the library where the sketch's did
  not: the tolerance goes back to the maintainer with the numbers, before `trial/` goes.
- A loop stage the library cannot run a chunk at a time over the workspace: the sketch ran the DC
  blocker, a copy stage, `svf`, a one-pole low-pass and a delay of 1000 frames; a chain of stages as
  the loop was not built.

## 13. What this design has not done

- The sketch calls the stage directly: no chain holds it, so neither D67's reset with a backing nor
  D61's control entry was run over it, and neither `unit::frames` nor `q23_8` is patched into the
  library. The controlled form's `run_held` is written and measured (`measure 9`).
- A chain as the loop stage and a `mix` exchanging channels were not built in the revised sketch
  (the audit's reviewers ran a ping-pong `mix` over the audited one); nor a loop stage with a
  workspace of its own, though the feedback delay now hands it one.
- MSVC and AppleClang did not compile the sketch; GCC 13 and the Hexagon clang did.
- The fit's rows are numpy's in `double`, not a generator's in mpmath, and the designer computes
  its exponential and logarithm in `double`, so no link gate was run over a `float` design.
- The fold was measured on tones at constant speeds, not on a glide's changing one.
- Dattorro, Ogata, Lawson, and Rice and Usow were read by no reviewer (section 2.2).
- The pitch was measured as the read point's speed, not as a listener hears it, and no example was
  listened to.
