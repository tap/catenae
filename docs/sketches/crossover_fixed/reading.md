<!-- Copyright 2026 Timothy Place -->

# The crossover in Q4.27: what the model found, for the maintainer

CQ's fifth pull request, LR4 and LR8 in Q4.27, waits for this reading (`multiband.md` section 11). `README.md`
says how the model is built. A peak is for an input of peak 1.0 unless it says otherwise. The file named after
a fact is in `out/`, and `./measure.sh BIN NAME` writes it.

## The stop, first

Section 16 asks for the numbers where a node passes the fixed kernel's limits. In units of the input's peak
the limits are 2,880 for a state and 1,024 for a joint while the signal stays within 1.0, and 180 and 64 when
it fills Q4.27, 16.0.

- **At rest nothing passes, for either input.** The largest state met is 65.9 at LR4 and 146.3 at LR8, the
  largest joint 8.3 and 12.7, at 2 to 16 bands (`rest-lr4`, `rest-lr8`).
- **As a design is set in one step, nodes pass.** The worst goes from corners crowded at 0.49 of the rate to
  the lowest. A signal within 1.0 passes the joint's limit from 12 bands of LR4 (1,034) and from 7 of LR8
  (1,062), at 16 bands 1,404 and @J16@; its states stay within theirs (`step-lr4`, `step-lr8`). A signal that
  fills Q4.27 passes a joint's from 2 bands (101 and 190).
- **Setting out from 20 kHz at 48 kHz or lower, no step passes for a signal within 1.0**: the largest joint is
  166 at LR4 and @C16@ at LR8 (`caps-lr4`, `caps-lr8`). **Over 480 frames from the top**, none does even for one that
  fills Q4.27 at LR4, at most 135.9 and 20.2; at LR8 the largest are @R8@ (`ramp-lr4`, `ramp-lr8`). Over 64
  frames from the top the joints still reach 947 at 16 bands of LR4.
- Two designs set by turns pass no further than one does (`turn-lr4`, `turn-lr8`).
- A band's port holds 16.0, so where the kernel's joint is held at 1,024 the band is already clipped, 64 times over.
  What is held costs the bands their shape until the old memory has died, and nothing wraps (`play-lr4`,
  `play-lr8`). A memory put at its limits is silent within the exact tail (`tails`).

A designer cannot refuse this: it depends on the design before.

## The other facts

- **The model is the kernel's bits**: 730 scenarios at orders 4 to 16, into the limits and through ramps (`agree`);
  each of 13 changes to the model is caught (`mutants`).
- **What the integers lose** is each band's own rounding: at most 0.5 of Q4.27's last bit, -173 dB, at rest and
  in a ramp alike, and in the sum of 16 bands at most 5.9 (`error`, `ramped`).
- **What the words lose** is more, and is the corner's. Against exact corners a band stands at -130 dB or
  better, except where a corner is at 0.49: -122 at LR4 and -108 at LR8, `a1` there being a thousandth in
  Q1.30. `float`'s bands stand at -131 there and at -110 to -118 at the lowest corners, where Q4.27's are at -132
  or better (`error`).
- **The bands sum flat** within 0.00026 dB at LR4 and 0.00065 at LR8 over every layout run, `float`'s within 0.016 and
  0.020 (`flat`). A 20 Hz tone at -120 dB on a constant of 0.5 comes through within 0.02 dB, where `float` loses it
  (`quiet`).
- **A constant is held exactly, and silence reaches 0** in every layout run (`settle`). The closed-form residue is under
  half a last bit, so 0, for corners from 100 Hz up; at the lowest corners it states 1 to 9 last bits at LR4 and up to
  @S16@ at LR8 that are never met (`settle`, `tails`).
- **What a designer has to refuse** is what `float`'s does and two corners whose words are one: at 4.8 Hz they
  must stand 4.8e-5 of the corner apart, from 4.8 kHz up a `float` step is the coarser. The damping is within 3.2e-5 of
  the row's everywhere, against the eighth allowed (`words`).
- **The cost.** On the M4F a stereo frame of four bands of LR4 at rest is 4,178 instructions, 16.8 times `float`'s 249,
  and in a ramp 4,684; three of LR8 take 5,682. At 48 kHz four stereo bands are 201 million a second. `svf` in q31
  costs a section the same or more. On the host the ratio is 5.9 (`cost`).

## Choices

1. **A design set in one step that passes the limits.** (a) Let the kernel hold it, as `svf` does, and state it
   as a Limit with these numbers and the page's advice to ramp over 480 frames. (b) Give the fixed form a least ramp, which
   refuses a jump that is harmless nearly everywhere. (c) Refuse corners above a height, which takes the top
   octave from designs that stand still. *Recommended: (a).*
2. **A ramp's `a1`.** (a) Two Newton steps from the frame before's, as `svf` and section 11 have it. (b) The static
   form's quotient in every frame. (b) is nearer the exact value (within 1.001 last bits, not 1.177, `reciprocal`), costs from
   1.4 % less to 1.4 % more on the M4F and 4 to 8 % less on the host (`cost`), keeps nothing between frames, and makes a
   ramping frame the static form of its words bit for bit, so section 5.4's promise would hold in Q4.27 as in
   `float`. It amends section 11. *Recommended: (b).*
3. **The residue.** (a) State the closed form. (b) State 0, which every run met and nothing proves. *Recommended:
   (a); it differs from 0 only where a corner is far below hearing.*
4. **q15 and q31** (MB66). q31 on the same kernel would hold every node at rest, but its port has one full
   scale and a band reaches 3 to 12.7 of them, the sum up to 21.2. q15's kernel, limits 45 and 16, does not hold a corner at the
   top at rest. (a) Neither compiles, the message saying to convert to Q4.27. (b) Build q31 with a stated scaling of its ports, a
   new contract. *Recommended: (a).*
5. **The input the Limits speak of.** (a) A signal within 1.0, the use Q4.27's headroom is for, with the figures for 16.0
   beside. (b) 16.0 alone. *Recommended: (a).*

The sum of ten bands of LR8 or more can pass 16.0 at rest, 16.6 here and 21.2 at sixteen, and is made with a Limit, as MC39 has it;
LR4's stays within, 15.3 at sixteen (`rest-lr4`, `rest-lr8`).

## Apart: orders 12 and 16, for the sixth pull request

Not in the fifth. At rest a signal within 1.0 passes no limit: the largest state is 237 at LR12 and @Q@ at
LR16. One that fills Q4.27 passes a state's, 180, from 10 bands of LR12 (192) and 5 of LR16 (185) (`rest-lr12`,
`rest-lr16`). @STEP12@ The bits agree there too, and the error is as LR8's (`agree`, `error-lr12`, `error-lr16`).

6. **Orders 12 and 16 in Q4.27.** (a) Make every shape, with a Limit that gives the input's peak each holds at rest, (b)
   refuse the shapes that can pass at 16.0, or (c) leave both orders in `float` and `double`. *Recommended: (a), decided
   with the sixth.*
