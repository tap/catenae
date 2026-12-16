<!-- Copyright 2026 Timothy Place -->

# The echo: a delay with feedback whose time scrubs as a tape loop's does

**Status: being written, over the maintainer's sixteen answers of 2026-12-16. Its sketch and the
rest of the document follow; nothing in the library has changed.** This is the design M9 of D66
asked for next (`docs/design/caller_storage.md`): the echo, a delay whose repeats come back
through a feedback loop, and whose read point moves when its time changes, so the pitch bends as
a tape loop's does. By M20 of D66 it also carries the delay's time at signal rate, which
`PLAN.md` section 13 defers. It stands on D66's backing: the echo's line is storage the caller
supplies. The trial's delay (`trial/taptools/delay_line.h`, TapTools' `delay::line`) is its
evidence, and goes when it lands (D66's M16).

Section 1 is what the maintainer settled on 2026-12-16, E1 to E16. The design is written over a
throwaway sketch, `docs/sketches/echo/`, counted on the M4 with and without its FPU, the M33, the
M55 and Hexagon, then audited, as the oscillator's, the key's and the backing's were (E16).
Where this document and `PLAN.md` disagree, `PLAN.md` is right.

## 1. What was settled on 2026-12-16

The maintainer answered sixteen questions in four rounds before anything was written, fifteen as
recommended. One is the maintainer's own over the recommendation: E4.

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
