# A fixed-point redesign that ramps: an exploration

**Status: explored 2026-12-06, for the maintainer's choice (section 5). Nothing in the library
changed. Everything in this directory is throwaway evidence, as `docs/sketches/third-band/`
is: nothing is copied from it unread.** `findings.md` holds what was measured (R1 to R8).

## 1. The question

`PLAN.md` section 13 defers smoothing a fixed-point filter's redesign (D56): "two designs' rows are
scaled each for itself and may differ in gain shift, and the rows between them do not inherit
the joints' headroom". `ramped_biquad` does not compile in q15, q31 or Q4.27
(CAT-RAMPED-BIQUAD-014). There a redesign is `biquad`'s step.

The exploration asks three things:

1. What does a fixed-point redesign do now, in `biquad`, under a live signal?
2. Do rows ramped between two fixed-point designs keep the joints inside their word (4 full
   scales in q15, 8 in q31 and Q4.27)? It asks this for the changes the float ramp is for, which
   are adjustments, and for unlike filters.
3. Where they do not, does another way do better, and at what cost?

## 2. The ways

Each way is run bit-true on the library's own ladders (`detail/iir_fixed.h`), on the tables
`biquad_design::make()` and `butterworth_design::make()` give. Each section's exact value is
computed in 128 bits beside the ladder's, so a wrap is seen. A model in double over the same rows,
with no word, shows what each way asks of the joints. (`fixed_ramp.h`)

- **jump**: `biquad`'s redesign as it is. The new rows apply from the next frame, and the
  history stands, the last joint at the old gain shift.
- **jump_rescaled**: the same, with the last joint's two histories shifted to the new gain shift.
- **ramp**: the float stage's mechanism. Each frame's rows are computed from the goal, linear
  from the old design's to the new one's over n frames, at the larger of the two gain shifts. For
  the ramp alone, the other design's last numerator is shifted right to that shift, rounded half
  up. The last joint's two histories are shifted to that gain shift where the ramp starts, and to
  the new design's where it ends.
- **ramp_saturating**: the same, with each joint saturated to its word while the rows move and
  wrapping again, as `biquad` does, once they rest.
- **fade_copied**: two cascades whose outputs are crossfaded linearly over n frames, then the new
  one alone. The new one starts from the old one's joints, its last joint shifted to its own gain
  shift.
- **fade_cold**: the same, with the new cascade started from rest.

## 3. The cases

The cases are the float card's battery (CAT-RAMPED-BIQUAD-013), with one change. Its low-pass at
0.05 and high-pass at 0.3 are at Q 3, not Q 8, because fixed point refuses those two (+12.04 dB).

- Unlike filters: eight cookbook sections of six responses, from 0.002 to 0.45 of the rate and of
  Q up to 20, each pair both ways (56 pairs). Also Butterworths of order 8 at 0.01 and 0.4, both
  ways.
- Adjustments of 1 dB: +1 dB on a peaking section (at 0.005, 0.02, 0.1 and 0.3, Q 0.7, 2 and 8,
  from -12 to +10 dB) and on a low or high shelf. That is 186 pairs, 4 of which change the gain
  shift.
- Adjustments of a cutoff: a cutoff moved up by a semitone or an octave, on a low-pass, a high-pass
  and a Butterworth of order 4, and on a Butterworth of order 8 both ways (56 pairs).

Each pair changes at frame 4,000 of fourteen inputs: full-scale noise and thirteen full-scale
sines from 0.0015 to 0.45 of the rate. It changes over 48, 480 and 4,800 frames, and a run is
counted as wrapped if any of its inputs wraps. The constant case is the float card's
CAT-RAMPED-BIQUAD-011, at a level of 0.5.

## 4. Running it

The programs build against the library at the boundary level, with GCC or Clang:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --target catenae
    for p in asks recovery saturating; do
      g++ -std=c++17 -O2 -Iinclude -Ibuild/generated/include docs/sketches/fixed-ramp/$p.cpp \
          build/libcatenae.a src/handler/trap.cpp -o /tmp/$p && /tmp/$p
    done

`asks` takes about 30 seconds, `recovery` 20 and `saturating` 5, in q15 and then q31.

## 5. What is proposed

**Recommended: carry the float stage's ramp to q15, q31 and Q4.27.** `ramped_biquad<S, Ch,
Sections>` would come in every format `biquad` has, as one stage with one design type:

- At rest it is `biquad` of its filter, bit for bit, as in float.
- A ramp's rows are computed from the goal each frame, at the larger of the two designs' gain
  shifts. The last joint's history is shifted to that gain shift where the ramp starts and to the
  new design's where it ends. At a length of 0 that shift is all there is, so its jump does not
  scale the output's history (R2).
- The restart rule, latency, residue and tail are float's.
- Its limits are measured and pinned as float's are:
  - For adjustments the battery's rows ask the joints no more than the filters do, and nothing
    wraps (R3).
  - A constant is left alone (R7).
  - Between unlike filters a joint can pass its word, wrap, and stay wrong until the stage is
    reset (R4). `biquad`'s own redesign does the same between single sections, in more pairs
    (R1).
  - Through the Butterworths' sweep between 0.01 and 0.4 the ramp wraps in both directions, where
    the jump wraps in one (R4).
  - Saturation does not bound it (R5).

The case for it is that it keeps one contract in every format, at float's order of cost. Its end
is exactly the new filter, and the battery finds it no worse than the jump except in the
Butterworths' sweep. The cost: each ramp frame takes, per coefficient, a 32-by-32 multiply into
64 bits and a shift, from a step held with extra fraction bits and computed once a ramp, where
float takes a multiply and a subtraction. The state gains the goal, the steps, the count and the
gain shift it runs at.

**The alternative: a crossfade from rest** (`fade_cold`, R6). It is bounded wherever each design
switched on from rest is, and nothing in the battery wraps. It costs a second cascade's state,
held always, and twice the sections while it fades. A fade shorter than the new filter's settling
shows its onset, more is left after the change than after a jump, and while it fades the output
is a sum of two filters. It is not the float stage's mechanism, so it would be a stage of its own
name, or one name would mean two things in two formats.

**Not recommended:** saturating while the rows move (R5), which moves the wrap past the ramp's end
and buys no bound; and a crossfade from the old state (R8), which is the jump at twice the cost.

**Raised for `biquad`, whichever is chosen.** `biquad.h`'s card owns these, so they are only
raised here:

- R1: a requirement of kind Limit on the card, stating that a fixed-point redesign under a live
  signal can wrap the last joint and leave the stage wrong until it is reset, with a case the
  battery pins.
- R2: whether `biquad` should keep in its state the gain shift it last ran at, and shift the last
  joint's history when a design's shift differs. That is a byte of state and a compare a call. If
  the ramp is chosen, a caller who wants this has it from the ramped stage at a length of 0.

## 6. The work, if the ramp is chosen

It would be one pull request, in the order float's took (D56):

1. D56's sentence "`float` and `double` first" changed, section 13's entry removed, and
   `CLAUDE.md`'s paragraph updated.
2. `ramped_biquad.h`'s fixed-point path. Its rows come from the goal in integers, exact at the
   ramp's end, with the gain shift at both ends. The compile-fail case
   `ramped_biquad_fixed_format.cpp` goes, and CAT-RAMPED-BIQUAD-014 with it.
3. Its requirements in every format where they hold, each pinned by a test: bit for bit at rest
   against `biquad` in q15, q31 and Q4.27, the ramp's end exact, the restart rule and the tail. R3,
   R4 and R7 become Limits, also pinned by tests.
4. The ratchet's `ramped_biquad_rest` and `ramped_biquad_ramp` in Q15 and Q31, with their
   baselines from the run that measures them, and the page that names the stage
   (`guide/src/audio_callback.md`) written by a Fable agent (D53).
