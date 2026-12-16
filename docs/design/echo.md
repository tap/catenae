<!-- Copyright 2026 Timothy Place -->

# The echo: a delay with feedback whose time scrubs as a tape loop's does

**Status: a draft, over the maintainer's sixteen answers of 2026-12-16 (E1 to E16) and its
sketch, to be audited before it is decided. Nothing in the library has changed.** This is the design M9 of D66
asked for next (`docs/design/caller_storage.md`): the echo, a delay whose repeats come back
through a feedback loop, and whose read point moves when its time changes, so the pitch bends as
a tape loop's does. By M20 of D66 it also carries the delay's time at signal rate, which
`PLAN.md` section 13 defers. It stands on D66's backing: the echo's line is storage the caller
supplies. The trial's delay (`trial/taptools/delay_line.h`, TapTools' `delay::line`) is its
evidence, and goes when it lands (D66's M16).

Section 1 is what the maintainer settled on 2026-12-16, E1 to E16. Sections 2 to 8 are the
design, each choice the maintainer made marked with its row, as (E3). Section 9 says what is open,
section 10 what the draft decides that no answer covers, and sections 11 to 13 the pull requests,
what would stop the work, and what this design has not done. Where this document and `PLAN.md`
disagree, `PLAN.md` is right.

It is written over `main` at `893ec57` with D66 decided and none of its pull requests landed, so
the stage it designs stands on a contract not yet built. Its numbers come from a throwaway sketch,
`docs/sketches/echo/`, whose `README.md` gives every command in full: the stage over the library's
public headers and the caller-storage sketch's reads, called directly, and counted on the M4 with
and without its FPU, the M33, the M55 and Hexagon (E16). A number below names the program and the
section that prints it: `measure 2` is section 2 of `measure`'s output, `table 1` the first table
of `table.py`'s, `fit_mix` the fit's.

## 1. What was settled on 2026-12-16

The maintainer answered sixteen questions in four rounds before anything was written, fifteen as
recommended. One is the maintainer's own over the recommendation: E4. E17 to E23 are the seven
choices of the audit's record (`docs/audits/2026-12-16-echo-design.md`, its Q1 to Q7), made the
same day, six as recommended; E21, that `unit::frames` has its fixed-point format now, is the
maintainer's own over the recommendation. This document is not yet revised by them.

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
| E22 | `trial/` goes whole in the first pull request, with its build option, its check directories, its style step and its rows in `NOTICE.md`; T1 to T14 move to a page of their own, `docs/trial.md`, beside `docs/fit.md`, which D61, D62 and D66 then cite. (Q6) |
| E23 | N6 stands: the default loop's R is 0.999 at every rate, the echo needing no rate (E5). The card states the corner (7.6 Hz at 48 kHz, 30.6 Hz at 192 kHz) and the loss a repeat at 20 and 40 Hz at 48 and 192 kHz; a host at a high rate names a loop stage of its own. (Q7) |

## 2. Scope, sources, and what the work changes

### 2.1 Scope

In:

- `echo<S, Ch, Read, Loop, Chunk>` (E12), a delay with feedback whose line is a backing (D66),
  in `float` and `double` (E15): its glide (section 4), its loop stage (section 5), its feedback
  and its mix (section 6);
- its time at signal rate, a control of a new unit, `unit::frames` (E5, E6; section 7);
- the comparison with the trial's delay carried into its battery (E14), and the trial's delay
  removed (D66's M16);
- the harness's rows, the probe, the C ABI's section, the example, the notebook and the guide's
  page (section 8.3).

Out, each named where it is deferred:

- fixed point (E15), a part of its own (section 8.2);
- a tape transport (E1): both heads on one moving tape, the write resampled too, wow and flutter;
- runaway: a feedback of 1 or more (E3), which a saturating loop stage can make later;
- a time change with no pitch bend, which is `delay_line`'s crossfade (E8);
- `delay_line`'s time at signal rate: by E6 the echo's control is the read point itself, and
  `delay_line` changes its time by a crossfade, which a control at every frame cannot drive;
- `multitap`, reverse, a freeze or hold, a tap tempo or a time in beats: a host's or a later
  design's;
- a flanger shorter than a chunk (E10): `Chunk` is the caller's, and what a shorter chunk costs is
  section 8.1's.

### 2.2 Sources

- The interpolated reads, and D66: `docs/design/caller_storage.md` 2.2 and 4.3 (Keys' cubic at
  a = -1/2 for Hermite, linear as first-order Lagrange). The echo reads exactly as `delay_line`
  reads (E9), by the same weights.
- A delay line read at a moving point, the pitch it bends and the interpolation it needs: J.
  Dattorro, "Effect Design, Part 2: Delay-Line Modulation and Chorus", Journal of the Audio
  Engineering Society 45(10), 1997; and J. O. Smith III, *Physical Audio Signal Processing*, W3K
  Publishing, 2010, its chapter on variable delay lines (a read point moving at v frames a frame
  plays the line at 1 - v times its speed). The echo cites them for the read's speed and pitch,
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
- The library itself: D66's backing and `delay_line` (`docs/design/caller_storage.md`), D61's
  controls and `svf`'s cutoff at signal rate (a control taken each frame, clamped to a range, a
  NaN its lowest end), D65's detector (a stage the caller names, held by value and run a chunk at
  a time), and D54's 512 bytes following what a stage holds.

### 2.3 What the work changes

One thing in the library's contracts, and a small one: a fifth unit, `unit::frames` (section 7), in
`unit.h`, with its rows in the requirements and its page; and nothing else. The echo is a stage
with a backing (D66), a design, a loop stage held by value as a detector's filter is (D65), and in
its controlled form a control of that unit (D61). It needs D66's first pull request, the contract,
and `delay_line`'s reads; it lands after `delay_line` (section 11).

## 3. The stage

### 3.1 Its type

```cpp
template <typename S, std::size_t Ch, delay_read Read = delay_read::hermite,
          typename Loop = echo_dc_blocker<S, Ch>, std::size_t Chunk = 32,
          echo_control Control = echo_control::none>
class echo;   // S: float or double (E15); Control: none, or frames (section 7)
```

Ports `port<S, Ch>` in and out, 1:1, in place, input group 1. `Read` is `delay_line`'s (E9).
`Loop` is the stage in the feedback loop (E2, section 5), `Chunk` the frames it runs at a time
(E10). Configured by an `echo_design<S, Read, Chunk>`, made by `from_spec()` from an
`echo_spec<S>`; the stage has its own `from_spec()` (CAT-STAGE-017), taking the spec and, where
the loop stage has a design, the loop stage (CAT-STAGE-014's form), and the spec its `with_`
setters (CAT-STAGE-015):

| Member | What it is |
|---|---|
| `frames` | the time's whole frames, a `std::uint32_t` |
| `fraction` | its fraction of a frame, in `S`, on [0, 1); 0 for a truncated read |
| `longest_frames` | the longest whole time the design's states are bound for (D66's M17) |
| `glide_frames` | the frames the read point takes to come within 1 % of a new time (E1); 0 jumps |
| `feedback` | the repeats' gain, on (-1, 1) (E3) |
| `mix` | 0, the dry signal, to 1, the repeats, at equal power (E4) |
| `ramp_frames` | the frames the feedback and the mix take to reach a new value; 0 jumps |

The spec is in frames and in the stage's type, as `delay_line_spec` is (D66's D3), so a `float`
image that designs an echo at run time links no software double: the designer's exponential and
logarithm (sections 3.4 and 4.2) are the format's. The sketch's designer computes them in
`double`, so that is not yet shown (section 13). `from_spec` refuses, each with its status:

- a time past `longest_frames`, or below the least (section 3.3);
- a fraction outside [0, 1) or not a number, and a fraction other than 0 for a truncated read;
- a feedback outside (-1, 1) or not a number, and a mix outside [0, 1] or not a number;
- a `longest_frames` past 2^31 - 1 less the read's reach (section 4.1: the read point's whole
  frames are a signed word);
- a `glide_frames` or a `ramp_frames` past 2^24, as `svf`'s ramp is held to 2^24 (section 4.2).

### 3.2 Its line, its state and its workspace

The line is the backing (D66): `(longest_frames + reach) * Ch` values, `reach` 0, 1 or 2 for a
truncated, linear or Hermite read, the frames a read reaches past its whole time. That is one frame
fewer than `delay_line`'s, whose line is written before it is read; the echo's is read first
(section 3.3). `backing_size()` saturates at `SIZE_MAX` as `delay_line`'s does.

The state holds the view and its length, the frame written next, the read point (its whole
frames, its fraction in Q0.32 and its speed, section 4.1), the time it glides to and that time's
weights, the feedback's and the mix's goals, steps and frames left, their values at rest, and the
loop stage's state. A stereo `float` echo's state over the DC blocker is 112 bytes on x86-64, as
`delay_line`'s is, and its configuration 88 (`measure 8`); on the M4 both states are 104.

The workspace (D54) is a chunk's reads and the loop's output over them, `2 * Chunk * Ch` values,
512 bytes for a stereo `float` echo at the default chunk, and the loop stage's own workspace beside
them. The configuration is the design and the loop stage, so D54's 512 bytes follow the loop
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
48 kHz (E10). A time below it is refused by the designer, and a read point gliding or controlled
below it is held there (section 4.3). TapTools' delay reads down to 2.5 frames; the trial's
comparison is made above the echo's least.

The output does not depend on the chunk: at rest, in a glide and in a ramp, chunks of 1, 8, 32 and
64 write the same bits (`measure 7`; `table 5`, the three chunks' one checksum on every key). It
should not depend on how a caller splits its buffers either, each frame's glide and ramp being the
same steps whatever the call; the generic harness's `splitting_is_bit_exact` will pin it, and the
sketch measured the chunk, not the split.

### 3.4 Latency, tail and residue

The latency is nominal 0, the dry path's, and not exact (`has_exact_latency` false), as the trial
found for an effect with a dry path (T6): the repeats are the effect. A loop stage's latency adds
to each repeat's period, not to the stage's (section 5.2).

The tail is the frames a repeat takes to fall 120 dB at the design's feedback over its longest
time (E11): `(longest + 1)(ceil(log 1e-6 / log |feedback|) + 1) + reach`, the loop stage's gain
being at most 1 an assumption of use. At a time of 4800 frames an impulse's output last passes
1e-6 at frame 96,000 at a feedback of 0.5 and 628,800 at 0.9, against tails of 201,623 and
1,276,935 frames reckoned at the longest, 9600 (`measure 6`). The designer computes it once, so it
is a number of the design and the stage reads it. A loop stage whose gain passes 1 at some
frequency makes the tail a Limit: the repeats decay only where the loop's gain times the feedback
is under 1.

The residue is 1e-6, the level the tail falls to.

### 3.5 Holders

The echo is a stage with a backing, so D66's holders carry or refuse it as they carry or refuse
`delay_line`: `named`, `steady` and `parallel` carry it, the rest refuse. Its controlled form is a
stage with a control (D61), so where a holder refuses a control it refuses that form.

## 4. The glide

### 4.1 The read point

When the design's time changes, the read point P moves to the new time T by two one-poles in
cascade, a double pole at 1 - a (E1). The sketch carries the cascade as the position and its
speed v, frames a frame, and the error e = P - T:

    P' = P + v,    v' = (1 - 2a) v - a^2 e.

Each frame reads at P, then steps. P is held as whole frames, a signed 32-bit word, and a fraction
in Q0.32. The step is added to it by its floor, a whole number of frames, and its fraction scaled
by 2^32 and converted to an unsigned word, one multiply and one conversion. The error is taken
from the whole frames' difference, converted, plus the two fractions' difference in the format, so
it keeps the format's precision near the end of a glide. A fraction held in the format instead
stalls: once v is under half the fraction's ulp, P + v is P. The sketch's first form held it so,
and in `float` a glide over 48,000 frames never ended; by the estimate (half the fraction's ulp
over a, near the end v being about a e) it stalls some 2e-4 frames short of the time, above the
end's 2^-20. The Q0.32 fraction is the sketch's answer.

A glide ends on the frame where |e| and |v| are both under 2^-20 frames; P is then the time
itself and the stage reads at the design's weights again. A new time set while a glide runs is
glided to from where P is, at the speed it has, so the path stays smooth: its position and its
speed are continuous and its acceleration steps.

### 4.2 Its design

`glide_frames` is the frames to come within 1 % of a jump. The continuous system's step reaches
1 % at w t = 6.6384, so the designer takes a = 1 - exp(-6.6384 / glide_frames), once, in the
format. Its two words are rounded so the poles stay real: the decay d = 1 - 2a rounded once, then
a^2 as (1 - d)^2 / 4 rounded toward zero, so (1 - d)^2 - 4 a^2 >= 0 in the stored words and a
glide from rest cannot overshoot in either format (one turned back mid-way can, section 4.3). In `float` the rounding of d moves the settling time by
up to `glide_frames` times 2.3e-9 of itself: 1.1e-4 at 48,000 frames, 3.8 % at 2^24, the
longest the designer takes.

Measured in `double` and in `float`, a frame a call, the read point taken from the state
(`measure 2`):

| Jump | Glide | 1 % reached | Largest speed (2.4418 jump / glide) | On frame | Overshoot | Ended on |
|---|---:|---:|---:|---:|---:|---:|
| 4800 to 2400 | 4800 | 4801 | 1.2211 (1.2209) | 723 | 0 | 15,833 |
| 4800 to 9600 | 4800 | 4801 | 2.4421 (2.4418) | 723 | 0 | 18,670 |
| 4800 to 2400 | 480 | 481 | 12.2107 (12.2090) | 72 | 0 | 1,744 |
| 4800 to 4700 | 4800 | 4801 | 0.0509 (0.0509) | 723 | 0 | 13,415 |
| 96000 to 33 | 48000 | 48,001 | 4.8825 (4.8819) | 7,231 | 0 | 168,951 |

The `float` rows reach 1 % on the same frame (48,003 for the two longest glides), never overshoot,
and end up to 347 frames later, the end's threshold being near its precision. A `float`
path parts from the `double` path by at most 0.0207 frames over a jump of 4800 and 2.51 frames over
one of 95,967 (2.6e-5 of it): its words are rounded, so its glide is very slightly another
critically damped glide, smooth. A tone at 0.01 cycles a sample read along either path is within
112.0 to 116.0 dB of the tone the line held, read exactly at the path's points, in `float` and in
`double` alike: the Hermite read's own error at that frequency (section 4.4), the `float` path
adding nothing measurable.

### 4.3 The pitch it bends, and the read held to its range

Reading at a point that moves at v frames a frame plays the line at 1 - v times its speed
(Dattorro; Smith): toward a shorter time the pitch rises, toward a longer one it falls. The largest
speed of a glide is 2.4418 times the jump over `glide_frames`, reached about 0.15 of the way
through (the continuous system's w t = 1), so halving a time of 4800 frames over 4800 frames bends
the pitch up by at most a factor of 2.22, 13.8 semitones, 15 ms in (E13).

A glide toward a longer time whose speed passes 1 reads the line backwards for a while: doubling a
time of 4800 over 4800 frames reaches 2.44, so the repeats play in reverse at up to 1.44 times
their speed near the glide's start. A tape machine slowed to lengthen its time never reverses. The
card states it: a glide of `glide_frames` at least 2.4418 times a lengthening jump never reverses
(E13: no limit beyond the glide).

The read point is held to the least time and the longest on every frame: a glide turned back by a
new time can carry past the range, and there the read waits at its end until the point returns.

### 4.4 A moving read

E9 asked whether a read point moving toward a shorter time aliases. The sketch reads a tone the line
holds at a constant playing speed, 1 - v, its time given each frame by the control, and compares
each output with the tone read exactly at that point (`measure 3`, in `double`, SNR in dB):

| Read | Tone (cycles a sample) | Played at 0.531 | 0.909 | 1, fraction 0.5 | 1.127 | 1.472 | 1.963 |
|---|---:|---:|---:|---:|---:|---:|---:|
| linear | 0.01 | 68.9 | 68.9 | 66.1 | 68.9 | 68.9 | 68.9 |
| Hermite | 0.01 | 110.9 | 110.9 | 128.8 | 110.9 | 110.9 | 110.9 |
| linear | 0.05 | 40.9 | 41.0 | 38.2 | 40.9 | 40.9 | 40.9 |
| Hermite | 0.05 | 68.3 | 68.2 | 72.9 | 68.3 | 68.3 | 68.3 |
| linear | 0.10 | 28.9 | 28.9 | 26.2 | 28.9 | 28.9 | 28.9 |
| Hermite | 0.10 | 48.7 | 48.7 | 49.0 | 48.7 | 48.7 | 48.7 |
| linear | 0.20 | 17.1 | 17.1 | 14.4 | 17.1 | 17.1 | 17.1 |
| Hermite | 0.20 | 27.9 | 27.9 | 25.8 | 27.9 | 27.9 | 27.9 |

A moving read's error is the read's own, averaged over the fractions it passes, at the frequency
the line holds; the playing speed does not change it. What it changes is where the error lands: at rest
the error is a fixed filter, a droop and a delay, and moving it becomes sidebands spread over the
output. So the Limit E9 asks for is the read's error at the line's frequency, the table's, and a
tone at 0.2 cycles a sample (9.6 kHz at 48 kHz) is read 27.9 dB clean by Hermite whatever its
playing speed. A playing speed whose output passes Nyquist (the tone times the speed past 0.5
cycles a sample) has no exact read to measure against; the table leaves those out, and the card
says the output folds there. The speeds avoid simple ratios on purpose: a speed of exactly 2 keeps
one fraction and measures a fixed filter.

## 5. The loop

### 5.1 What a loop stage may be

`Loop` is a stage the caller names (E2), held by value in the echo's configuration as a
detector's filter is (D65's 4.2): frame-synchronous, of ratio 1, input group 1, its ports
`port<S, Ch>`, the echo's own, in and out. It takes no control, no key and no backing, and it is no
generator. It runs over the chunk's reads into the workspace, not in place, so any such stage
serves; its state is in the echo's state and its workspace in the echo's workspace, and the echo's
reset resets it. So the repeats can be darkened by a low-pass, thinned by a high-pass, saturated, or
crossed between channels by a `mix` that exchanges them (a ping-pong echo), or a chain of those.

Its default is the DC blocker of TapTools' delay, `echo_dc_blocker<S, Ch>`: y = (1 + R)/2 (x - x1)
+ R y1, R = 0.999, gain 1 at Nyquist and a zero at DC, its corner at 1.59e-4 cycles a sample (7.6 Hz
at 48 kHz, 30.6 Hz at 192 kHz: R is not scaled by rate, so the trial's comparison holds). It is a
stage of the library, so a caller may name it in other chains too.

### 5.2 Its gain and its latency

The tail assumes the loop's gain is at most 1 at every frequency (E11). The DC blocker's is; a
low-pass of unity gain at DC is; a resonant filter or a saturator with gain is not, and then the
tail is a Limit (section 3.4).

A loop stage's latency adds to each repeat's period: the first repeat comes at the time, the second
at twice it plus the latency, and so on. The echo does not compensate it, as a detector's filter's
latency is not (K21): the card states it, and a caller who wants the repeats on time shortens the
time by it.

### 5.3 A NaN in the loop

A NaN or an infinity that enters the line stays there: it is read, the loop stage carries it (the
DC blocker's state holds it), and every later write is NaN. The sketch puts one NaN in at frame
640 of a mono echo of 4800 frames and a feedback of 0.5: the output is NaN on that frame, again
from its first repeat, and on every frame after frame 10,237 for the ten seconds run
(`measure 5`). At a mix of 0 too: the wet gain is exactly 0, and 0 times NaN is NaN. TapTools'
delay returns its input untouched at a mix of 0, so there a NaN in its line does not reach its
output (section 10, N7). The card states it: a non-finite input makes the output non-finite until
the stage is reset, as the library's recursive stages do.

## 6. The feedback and the mix

### 6.1 The feedback

The feedback is on (-1, 1) (E3), so the echo always decays where its loop's gain is at most 1;
a negative feedback inverts each repeat. A new feedback ramps linearly over `ramp_frames`, each
frame's value the goal less the frames left times the step, so the goal is exact on the ramp's
last frame.

### 6.2 The mix

One mix x, 0 dry to 1 wet (E4), gives the dry gain c(x) and the wet gain c(1 - x), c an
approximation of cos(pi x / 2) written

    c(x) = (1 - u)(1 + u r(u)),   u = x^2,

so c(0) = 1 and c(1) = 0 exactly in either format, and the ends of the mix are the dry signal and
the repeats themselves (`measure 1`: at a mix of 0 the echo is the trial's delay bit for bit). r is
fitted to the minimax error of c over [0, 1] by Lawson's reweighted least squares, each coefficient
rounded once (`fit_mix`, E7):

| Coefficients of r | Minimax error of c | In `float`: error of c | In `float`: power error |
|---:|---:|---:|---:|
| 2 | 9.2e-06 | 9.3e-06 | 8.8e-06 |
| 3 | 6.0e-08 | 1.4e-07 | 2.8e-07 |
| 4 | 2.7e-10 | 9.1e-08 | 2.2e-07 |
| 7 | 2.2e-16 | | |

`float` takes three coefficients and `double` seven. As the stage evaluates them over 65,537
points, the power c(x)^2 + c(1 - x)^2 is 1 within 3.0e-7 in `float` (1.3e-6 dB) and 4.4e-16 in
`double`, and c is the cosine within 1.5e-7 and 2.2e-16 (`measure 4`). The power is equal for
uncorrelated dry and wet signals; for correlated ones it is the law's own, as TapTools' is.

A new mix ramps as the feedback does, linearly in x, the angle (E7): each frame of a ramp evaluates
c twice; at rest the two gains are the design's, computed once. The rows are committed by a
generator in mpmath, committed and checked as `control_rows.h`'s are (section 8.3); the sketch's are
numpy's in `double`.

## 7. The time at signal rate

### 7.1 `unit::frames`

A fifth unit, `unit::frames` (E5): a time in frames, fractional, the line's own measure, needing no
rate. In `float` and `double` a control of it is the stage's format; its fixed-point format is the
fixed-point part's to choose (section 8.2), so until then `unit_format<unit::frames>::type` is
`void` and a fixed-point stage with such a control does not compile, with the unit's message. The
assertion that lists the units names five.

### 7.2 The controlled echo

`echo<S, Ch, Read, Loop, Chunk, echo_control::frames>` takes a control of `unit::frames` after
`out`, one value a frame for all its channels, as `svf`'s cutoff is one control for all its
channels. Each frame's value is the read point (E6): no glide, so an LFO in the control's chain
makes a chorus or a flanger, and a caller who wants a glide puts a smoother there. A value is
held to the least time and the longest, and a NaN is the least, as `svf` takes a NaN as its range's
lowest end. The design's time and glide are unread in this form; its longest, feedback, mix and
ramp are read as in the other. `run_held`, which a flush calls (D61), reads at the last value the
control gave, held in the state, or the design's time before any control has.

A `float` control's time resolves to its ulp: from 2^16 frames (1.37 s at 48 kHz) a `float` time is
a multiple of 2^-7 frames, which is a Limit of the card. A caller whose time is longer and whose
LFO is slow keeps the read's fraction steady by keeping the control's whole frames small: the
format is the caller's.

A control's speed is the caller's: the read bends as section 4.3 says at the speed the control
moves, and section 4.4's table holds at any speed.

## 8. Costs, fixed point, and the harness

### 8.1 What it costs

Instructions a frame, the mean of 200 calls of 64 frames, stereo `float` unless it says mono
(packets on Hexagon; `table 1` and `table 2`, the sketch's fourteen workloads, `echo_main.cpp`):

| Workload | M4 | M4F | M33 | M55 | Hexagon |
|---|---:|---:|---:|---:|---:|
| truncated, at rest | 701.6 | 69.0 | 67.0 | 66.5 | 36.2 |
| linear, at rest | 959.5 | 89.1 | 90.0 | 85.6 | 48.2 |
| Hermite, at rest | 1252.7 | 108.2 | 109.1 | 107.6 | 54.2 |
| Hermite, at rest, mono | 633.4 | 59.4 | 59.4 | 59.5 | 33.5 |
| Hermite, no loop stage | 946.0 | 94.0 | 94.2 | 95.1 | 58.2 |
| Hermite, `svf`'s low-pass in the loop | 1926.0 | 136.7 | 134.8 | 134.3 | 82.4 |
| Hermite, chunk 8 | 1246.7 | 101.5 | 103.1 | 104.4 | 57.4 |
| Hermite, chunk 64 | 1250.4 | 108.2 | 108.2 | 107.2 | 53.6 |
| Hermite, gliding | 2418.8 | 177.1 | 177.5 | 176.6 | 89.4 |
| Hermite, gliding, mono | 1861.0 | 139.9 | 140.0 | 138.3 | 66.7 |
| Hermite, feedback and mix ramping | 2323.2 | 144.3 | 143.5 | 145.7 | 72.7 |
| truncated, the time a control | 786.8 | 78.6 | 80.6 | 76.1 | 39.4 |
| Hermite, the time a control | 2077.2 | 129.9 | 133.9 | 128.2 | 62.3 |
| the trial's delay, Hermite | 7571.3 | 683.2 | 608.8 | 462.8 | 452.2 |

At rest the echo costs 108.2 instructions a stereo frame on the M4F against `delay_line`'s 70.8
(D66's 4.7): the DC blocker is 14.2 of the difference (the row with no loop stage), the write of
the feedback and the mix the rest. The trial's delay, evaluating `cos` and `sin` from the maths
library and a modulo on every frame, costs 6.3 times as much on the M4F and 8.3 times on Hexagon.
A glide costs 68.9 more a stereo frame on the M4F (its weights each frame, its step and its hold to
the range), and its worst call is within 1 % of its mean (`table 3`: 177.9 against 177.1). The
chunk moves the cost by a few instructions either way and the bits not at all. The trial's checksum differs by
key, its `cos` and `sin` being each target's library's (`table 5`); every other workload writes
the same bits on every key. Each image's `.text`, in bytes (`table 4`; each image also holds the
workload's driver and its `sin`):

| Image | M4 | M4F | M33 | M55 | Hexagon |
|---|---:|---:|---:|---:|---:|
| at rest | 46,920 | 45,312 | 45,384 | 38,876 | 43,900 |
| gliding | 46,984 | 45,440 | 45,464 | 38,996 | 43,996 |
| the time a control | 45,832 | 44,224 | 44,312 | 37,748 | 53,148 |
| the trial's delay | 45,556 | 43,628 | 43,492 | 37,484 | 44,604 |

### 8.2 Fixed point

A later part (E15): q15, q31 and Q4.27. It is new numeric design, as D66's section 5 says of
`delay_line`'s, and more: a moving interpolated read, a recursion through a loop stage whose
format may differ, and a mix whose polynomial runs in integers. It chooses `unit::frames`' format,
and runs the glide on the same Q0.32 fraction the sketch already uses.

### 8.3 The harness, the C ABI and the pages

- **The battery**, in an image of its own: every read against its definition at rest and moving;
  the glide's settling, largest speed, absence of overshoot and end against section 4.2's numbers;
  the hold to the range; a new time mid-glide; the ramps' last frames; the mix against the fit's
  bound; chunks and splits bit for bit; the tail; a NaN; the controlled form, its clamp, its NaN and
  its held run; the refusals; and the trial's comparison (E14): the trial's delay's arithmetic
  carried as a model in the test support, with its provenance in `NOTICE.md` and its commit, the
  echo at rest against it at `measure 1`'s numbers (below), before `trial/` loses its delay.
- **The comparison's numbers** (`measure 1`: 1.5 s of stereo noise then 2.5 s of its repeats, a time
  of 100.0078125 ms at 48 kHz, 4800.375 frames, against the trial's `delay_line<S, 2, 9600>`): in
  `float`, bit for bit at a mix of 0 at every feedback; otherwise the largest difference is 1.5e-7
  at no feedback, 6.6e-7 at 0.5 and 2.4e-6 at 0.9, the error's RMS over the output's at most
  1.4e-6; in `double`, 3.7e-15 with a fraction and 4.4e-16 without. The differences are the read's
  form (weights, against the trial's Horner form) and the mix's (the fit, against `cos` and `sin`),
  carried around the loop. The card's tolerance is those numbers' order: 1e-5 in `float` and
  1e-13 in `double`, relative to full scale, over a feedback to 0.9.
- **The ratchet**: rows at rest for each read, gliding, ramping and controlled, in `float` at two
  channels, and the designer's `callmax`; a probe set with a link-gate test that the `float`
  designer links no software double.
- **The C ABI** gains a section, the echo and its controlled form, of D66's kind of row with a
  backing and D61's with a control.
- **The example** is the tape-loop echo the maintainer asked for: a host turning a knob of time,
  its echo gliding with the pitch bending, its repeats darkened by a low-pass in the loop; beside it
  a chorus, an LFO's chain making the time. **The notebook** measures section 4's glide and pitch
  curve, section 4.4's table and the mix's power on the shipping stage, and **the guide's page**,
  written by a Fable agent (D53), after `delay_line`'s.
- **The control's rows**: `unit::frames` in `requirements/unit.sdoc` and its contract page.

## 9. Questions for the maintainer

None is open: E1 to E16 answer the sixteen the outline put. The audit may raise more.

## 10. What the draft decides that no answer covers

- **N1.** The line is read before it is written, a chunk's reads first, so a design's least time
  is `Chunk` frames, or `Chunk + 1` for Hermite, and the line holds one frame fewer than
  `delay_line`'s (section 3.3).
- **N2.** The output's repeats are the read before the loop stage, as TapTools' are; the loop shapes
  only what is written back (section 3.3).
- **N3.** The glide is carried as a position and a speed, the position's fraction in Q0.32, and it
  ends where the error and the speed are under 2^-20 frames (section 4.1).
- **N4.** The glide's words are rounded so its poles stay real, so it never overshoots
  (section 4.2).
- **N5.** A glide or a control is held to the least time and the longest on every frame
  (section 4.3).
- **N6.** The default loop stage is the trial's DC blocker at R = 0.999 at every rate, named
  `echo_dc_blocker<S, Ch>` (section 5.1).
- **N7.** The mix's arithmetic is the same at every value: at a mix of 0 the wet gain is 0, and a
  non-finite line reaches the output as 0 times it. The alternative is TapTools': the dry signal
  alone at 0 and the read alone at 1, a branch on each frame or each call (section 5.3).
- **N8.** A loop stage's latency is not compensated, and adds to each repeat's period
  (section 5.2).
- **N9.** One `ramp_frames` serves the feedback and the mix; the time has its own `glide_frames`.
- **N10.** The controlled form is a sixth template argument, `echo_control::frames`, as `svf`'s is;
  its design is the same type, its time and glide unread (section 7.2).
- **N11.** `unit::frames`' fixed-point format is chosen in the fixed-point part; until then a
  fixed-point stage with that control does not compile (section 7.1).
- **N12.** The comparison with the trial's delay is a model of its arithmetic in the test support,
  so the battery keeps it after `trial/` loses the delay (section 8.3).

## 11. Pull requests

After D66's first two, the contract and `delay_line`:

1. **The echo in `float` and `double`.** `unit::frames` and its rows; the stage, its designer, the
   DC blocker and the controlled form; its battery in an image of its own with the trial's
   comparison carried in; its requirements; the ratchet's rows and the probe; and the trial's delay
   removed, with `trial/README.md`'s rows.
2. **The pages.** The example, the C ABI's section, the notebook and the guide's page.
3. **Fixed point**, by a design of its own (section 8.2).

## 12. What would stop the work

- D66's contract or `delay_line` landing in a form the echo cannot stand on: the echo waits for them,
  and its design is revised by what they are.
- The comparison with the trial's delay passing its tolerance in the library where the sketch's did
  not: the tolerance goes back to the maintainer with the numbers, before the trial's delay goes.
- A loop stage the library cannot run a chunk at a time over the workspace: the sketch ran the DC
  blocker, no stage, and `svf`; a chain of stages as the loop was not built.

## 13. What this design has not done

- The sketch calls the stage directly: no chain holds it, so neither D66's reset with a backing nor
  D61's control entry was run over it, and `unit::frames` is not patched into `unit.h`. The
  controlled form's `run_held` is not written.
- A chain as the loop stage, a `mix` exchanging channels, and a loop stage with a latency were not
  built; nor a loop stage with a workspace of its own.
- MSVC and AppleClang did not compile the sketch; GCC 13 and the Hexagon clang did.
- The fit's rows are numpy's in `double`, not a generator's in mpmath, and the designer computes
  its exponential and logarithm in `double`, so no link gate was run over a `float` design.
- The pitch was measured as the read point's speed, not as a listener hears it, and no example was
  listened to.
