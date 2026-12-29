<!-- Copyright 2026 Timothy Place -->

# The crossover in Q4.27: what the model found, for the maintainer

CQ's fifth pull request, LR4 and LR8 in Q4.27, waits for this reading (`multiband.md` section 11). A name in brackets
is a file of `out/`, written by `./measure.sh BIN NAME`. A peak is for an input of peak 1.0.

## The stop, first

Section 16 asks for the numbers where a node passes the fixed kernel's limits: for an input of peak 1.0, 2,880 for a
state and 1,024 for a joint; for one that fills Q4.27, 16.0, 180 and 64. For one design, or one move to another, a
figure here is the worst of every input. Over the designs it is **the largest met, and no bound**.

- **At rest nothing passes, for either input.** At 2 to 16 bands the largest state met is 65.9 at LR4 and 146.3 at
  LR8, the largest joint 9.5 and 14.1 (`rest-lr4`, `rest-lr8`).
- **As a design is set in one step, nodes pass**, worst from corners crowded at 0.49 of the rate to the lowest, one of
  them at times kept high. For a signal within 1.0 a joint passes from 12 bands of LR4 (1,134) and 7 of LR8 (1,094),
  and reaches 1,576 and 2,932 at 16. Eleven bands of LR4 come to 1,022, within 0.2 % of the limit, so they are not to
  be called safe. For a signal that fills Q4.27 a joint passes from 2 bands, 101 and 190 (`step-lr4`, `step-lr8`).
- **The joint's limit then shields the states.** With no limit a state would reach 2,998 at 11 bands of LR8 and 4,600
  at 16. In the integers, inputs within 1.0 searched for it bring a state to 1,977 at most at LR4 and 1,962 at LR8
  (`held`).
- **From 20 kHz at 48 or 44.1 kHz, or lower, no step met passes for a signal within 1.0**: from 0.4167 of the rate the
  largest joint is 187 at LR4 and 347 at LR8. One that fills Q4.27 passes there from 7 bands of LR4 and 4 of LR8
  (`caps-lr4`, `caps-lr8`, `climb-caps-lr4`).
- **In a ramp from the top**, 64 frames still pass within 1.0, from 16 bands of LR4 (1,030) and 10 of LR8 (1,163).
  Over 480 none met does. For a signal that fills Q4.27, 480 frames hold LR4 (137 and 23 at 16 bands) but not LR8 from
  9 bands: a state comes to 198 there and 403 at 16, a joint there to 142 (`ramp-lr4`, `ramp-lr8`).
- Two designs set by turns bring no joint further than one, and a state up to 17 % further (`turn-lr4`, `turn-lr8`).

Each search of a step or a ramp climbs from the worst shapes known and from random corners until a climb twice as long
moves nothing by 1 % (`climb-*`). The one bound proven is of the step's first frame (`first-lr4`, `first-lr8`), and
the largest joints come later. A designer cannot refuse any of this: it depends on the design before.

## The other facts

- **The model is the kernel's bits**: 720 scenarios at orders 4 to 16, into the limits and through ramps (`agree`).
  Each of 14 changes to the model is caught (`mutants`). Nothing wraps (`play-lr4`, `play-lr8`).
- **The integers lose a band's own rounding and no more**, at rest and in a ramp: 0.5 of the last bit, -173 dB, and at
  most 5.8 in the sum of 16 bands (`error`, `ramped`).
- **The words lose more.** At rest, against exact corners, a band's error is at -133 dB or better at LR4 and -126 at
  LR8, `float`'s at -113 and -110. With a corner at 0.49 it is at -122 and -108, `float`'s at -119, since `a1` is
  there a thousandth in Q1.30 (`error`).
- **A ramp from the top is 8 to 17 dB behind `float`'s**, for that reason, but at two bands. At ten the sum's error is
  at -110.4 dB over 64 frames and -115.6 over 480 at LR4, `float`'s at -118.2 and -125.3; at LR8 -97.7 and -108.7,
  `float`'s -108.5 and -118.4. In the ramps run between lower corners it is at -117 or better (`ramped`).
- **The bands sum flat** within 0.0003 dB at LR4 and 0.0007 at LR8, `float`'s within 0.016 and 0.020 (`flat`). A 20 Hz
  tone at -120 dB on a constant of 0.5 passes within 0.02 dB, where `float` loses 7 dB or all of it (`quiet`). A
  constant is held exactly, and silence reaches 0, from the limits too (`settle`, `tails`).
- **The designer refuses** what `float`'s does, and two corners of one word: at 4.8 Hz, 4.8e-5 of it apart (`words`).
- **The sum of LR8 can pass 16.0 at rest from 10 bands**, 16.6 there and 21.6 at 16, and is made with a Limit, as MC39
  has it. LR4's comes to 15.4 at 16, too near to promise (`rest-lr4`, `rest-lr8`).
- **It is dear.** Four stereo bands of LR4 at rest take 4,177 instructions a frame on the M4F, 16.8 times `float`'s,
  and 4,684 in a ramp: 200 million a second at 48 kHz. The M33 and the M55 are alike; an M4 with no FPU takes a third
  of `float`'s (`cost`).
- **Section 16's 3 % is passed on the host.** The moving form at rest costs at most 0.3 % more than the static on
  every Cortex-M key (`cost`). On the host, with the library's shipping flags, it costs 7.7 % more in mono and 5.7 %
  in stereo at two bands, where GCC clones a call in the static form; without that, 0.2 % and 0.1 % (`cost-ipa`). The
  fifth pull request has to settle it.

## Choices

1. **A step that passes the limits.** (a) The kernel holds it, as in `svf`. The page says to ramp over 480 frames, and
   a Limit gives these figures as the largest met. (b) The fixed form has a least ramp: a jump harmless nearly
   everywhere is lost. (c) The highest corner comes down: designs that stand still lose the top. *Recommended: (a).*
2. **A ramp's `a1`.** (a) Two Newton steps from the frame before's, as section 11 has it. (b) The static form's
   quotient in every frame: closer (1.001 last bits at most against 1.177, `reciprocal`), its cost within 1.6 % of
   (a)'s on the Cortex-M keys save 3.4 % more on the M55 at two mono bands (`cost`), nothing kept between frames, and
   section 5.4's promise, a ramping frame the static form of its words, holds in Q4.27 too. It amends section 11.
   *Recommended: (b).*
3. **The residue.** (a) The closed form: 0 in the layouts run from 100 Hz up, and at the lowest corners up to 9 last
   bits at LR4 and 212 at LR8 (-116 dB) that no run met (`settle`, `tails`). (b) 0 always, which nothing proves.
   *Recommended: (a).*
4. **q15 and q31** (MB66). q31's kernel would hold every node at rest, but its port has one full scale and a band
   reaches 14. q15's limits, 45 and 16, are passed at rest by states from 7 bands of LR4 and 2 of LR8. (a) Neither
   compiles, and the message says to convert to Q4.27. (b) q31 with ports scaled down, a new contract. *Recommended:
   (a).*
5. **The input the Limits speak of.** (a) A signal within 1.0, with the figures for 16.0 beside. (b) 16.0 alone, where
   a band's own port clips first. *Recommended: (a).*

## Apart: orders 12 and 16, for the sixth pull request

The bits agree there too. At rest a signal within 1.0 passes no limit: the largest state is 235 at LR12 and 326 at
LR16. One that fills Q4.27 passes a state's from 10 bands of LR12, 9 standing at 179.8, and from 5 of LR16, and one
band's port alone can pass 16.0 from 13 bands of LR12 and 10 of LR16 for a signal within 1.0 (`rest-lr12`,
`rest-lr16`). In a step from the top a joint passes within 1.0 from 5 bands of LR12 and 4 of LR16 (`step-lr12`,
`step-lr16`).

6. **Orders 12 and 16 in Q4.27.** (a) Every shape, a Limit giving the input's peak each holds at rest. (b) Not the
   shapes that can pass at 16.0. (c) Neither order. *Recommended: (a), decided with the sixth.*
