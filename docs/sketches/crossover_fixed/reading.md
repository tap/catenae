<!-- Copyright 2026 Timothy Place -->

# The crossover in Q4.27: what the model found, for the maintainer

CQ's fifth pull request, the crossover's orders 4 and 8 (LR4, LR8) in Q4.27, waits for this reading (`multiband.md`
section 11). A *state* is what one of its filter sections remembers, a *joint* what a section hands on. A name in
brackets is a file of `out/`, written by `./measure.sh BIN NAME`; a figure is for an input of peak 1.0.

## The stop, first

Section 16 asks for the numbers where a node passes the fixed kernel's limits: for an input of peak 1.0, 2,880 for a
state and 1,024 for a joint; for one that fills Q4.27, 16.0, 180 and 64. A figure is the worst of every input for one
design or move, and over all of them **the largest met, no bound**.

- **At rest nothing passes, for either input.** At 2 to 16 bands the largest state met is 65.9 at LR4 and 146.3 at
  LR8, the largest joint 9.5 and 14.1 (`rest-lr4`, `rest-lr8`).
- **As a design is set in one step from a rest, nodes pass**, worst from corners crowded at 0.49 of the rate to the
  lowest, one of them at times kept high. For a signal within 1.0 a joint passes from 12 bands of LR4 (1,134; 11 come
  within 0.2 % of it, so are not safe) and 7 of LR8 (1,094), and reaches 1,576 and 2,932 at 16. For one that fills
  Q4.27 it passes from 2 bands, 101 and 190 (`step-lr4`, `step-lr8`).
- **Designs set again before the last move has died away add up**, and a host sets one a call. Two set by turns
  settle, but higher. Every 128 frames they reach what one step does; every 64 too, but for up to 18 % more at 11 and
  12 bands of LR8. Every 32 a joint passes within 1.0 from 9 bands of LR4 (1,117), and every 16 from 7 (1,495, where
  one step makes 576); LR8 from 7 still (2,690 and 3,196). Every frame, joints come to 19,949 and 60,844. At 2 to 6
  bands no spacing takes a joint 0.2 % further than one step (`turn-lr4`, `turn-lr8`).
- **The joint's limit shields the states from one step, not from turns.** In the integers, inputs within 1.0 searched
  for it bring a state to 1,977 at most after one step (`held`). With a design every frame it comes to its own limit,
  from 9 bands of LR4 and 7 of LR8; every 16 frames or more, to 2,136 (`held-turn`).
- **From 20 kHz at 48 or 44.1 kHz, or lower, no step met passes for a signal within 1.0**, nor turns every 16 frames
  or more: from 0.4167 of the rate the largest joint is 187 at LR4 and 347 at LR8. A design every frame passes, from
  13 bands of LR4 and 9 of LR8. A signal that fills Q4.27 passes after one step from 7 and 4 (`caps-lr4`, `caps-lr8`,
  `turn-lr4`, `turn-lr8`).
- **In a ramp from the top**, 64 frames still pass within 1.0, from 16 bands of LR4 (1,030) and 10 of LR8 (1,163).
  Over 480 none met does, and set again every 64 or 480 frames it goes no further than once. For one that fills Q4.27,
  480 frames hold LR4 but not LR8 from 9 bands: a state comes to 198 there, and at 16 to 403, a joint to 142
  (`ramp-lr4`, `ramp-lr8`, `turn-lr4`, `turn-lr8`).

A step or ramp from 0.49, and a step from 0.4167, is climbed until a climb twice as long moves nothing by 1 %. Turns
are climbed less far, and some of them and every ramp from 0.4167 not at all, their figures a list's (`climb-*`). The
one bound proven is of a step's first frame (`first-lr4`, `first-lr8`); the largest joints come later. A designer
cannot refuse any of this, which hangs on the designs before.

## The other facts

- **The model is the kernel's bits** over 720 scenarios, into the limits and through ramps (`agree`), and each of 14
  changes to it is caught (`mutants`). Nothing wraps (`play-lr4`, `play-lr8`).
- **The integers lose a band's own rounding and no more**, at rest and in a ramp: 0.5 of the last bit, -173 dB, and at
  most 5.8 in the sum of 16 bands (`error`, `ramped`).
- **The words lose more.** Against exact corners a band's error at rest is at -133 dB or better at LR4 and -126 at
  LR8, `float`'s at -113 and -110; with a corner at 0.49, whose `a1` is a thousandth in Q1.30, at -122 and -108,
  `float`'s at -119 (`error`).
- **A ramp from the top is 8 to 17 dB behind `float`'s**, for that reason, but at two bands. At ten over 480 frames
  the sum's error is at -115.6 dB at LR4 and -108.7 at LR8, `float`'s at -125.3 and -118.4. Between lower corners it
  is at -117 or better (`ramped`).
- **The bands sum flat** within 0.0003 dB at LR4 and 0.0007 at LR8, `float`'s within 0.016 and 0.020 (`flat`). A 20 Hz
  tone at -120 dB on a constant of 0.5 passes within 0.02 dB, where `float` loses 7 dB or all of it (`quiet`). Silence
  reaches 0, from the limits too (`settle`, `tails`).
- **The sum of LR8 can pass 16.0 at rest from 10 bands**, 16.6 there and 21.6 at 16, and is made with a Limit, as MC39
  has it. LR4's comes to 15.4 at 16, too near to promise (`rest-lr4`, `rest-lr8`).
- **It is dear.** Four stereo bands of LR4 at rest take 4,177 instructions a frame on the M4F, 16.8 times `float`'s,
  and 4,684 in a ramp: 200 million a second at 48 kHz. An M4 with no FPU takes a third of `float`'s (`cost`).
- **Section 16's 3 % may be passed on the host.** The stop is worded for 64 frames in a chain; the sketch counts the
  stage called bare. There the moving form at rest costs at most 0.3 % more than the static on every Cortex-M key
  (`cost`), and on the host, with the shipping flags, 7.7 % more in mono and 5.7 % in stereo at two bands; where GCC
  may not clone a call, at most 0.2 % (`cost-ipa`). The fifth pull request has to count it in a chain.

## Choices

1. **A move that passes the limits.** (a) The kernel holds it, as in `svf`. The page says to ramp over 480 frames, and
   a Limit gives one step's figures from a rest, the largest met, and says that steps set closer than 128 frames add
   up, with nothing promised of them. The static form has no ramp, so that Limit is all it has. (b) The fixed form has
   a least ramp, near 480 frames, 64 being too few: a jump is lost, though to 6 bands none met passes within 1.0
   however often it is made. (c) The highest corner comes down: designs that stand still lose the top. *Recommended:
   (a), as before the turns were searched: they change what the Limit says, and the ramp it points to stands up to
   them.*
2. **A ramp's `a1`.** (a) Two Newton steps from the frame before's, as section 11 has it. (b) The static form's
   quotient in every frame: closer (1.001 last bits at most against 1.177, `reciprocal`), at most 3.4 % dearer on a
   Cortex-M key (`cost`), nothing kept between frames, and section 5.4's promise, a ramping frame the static form of
   its words, holds in Q4.27 too. It amends section 11. *Recommended: (b).*
3. **The residue.** (a) The closed form: 0 in the layouts run from 100 Hz up, and at the lowest corners up to 9 last
   bits at LR4 and 212 at LR8 (-116 dB) that no run met (`settle`, `tails`). (b) 0 always, which nothing proves.
   *Recommended: (a).*
4. **q15 and q31** (MB66). q31's kernel would hold every node at rest, but its port has one full scale and a band
   reaches 14. q15's limits, 45 and 16, are passed at rest by states from 7 bands of LR4 and 2 of LR8. (a) Neither
   compiles, and the message says to convert. (b) q31 with ports scaled down, a new contract. *Recommended: (a).*
5. **The input the Limits speak of.** (a) A signal within 1.0, with the figures for 16.0 beside. (b) 16.0 alone, where
   a band's own port clips first. *Recommended: (a).*

## Apart: orders 12 and 16, for the sixth pull request

The bits agree there too. At rest a signal within 1.0 passes no limit: the largest state is 235 at LR12 and 326 at
LR16. One that fills Q4.27 passes a state's from 10 bands of LR12 and 5 of LR16, and for one within 1.0 a band's port
can pass 16.0 from 13 and 10 (`rest-lr12`, `rest-lr16`). In a step from the top a joint passes within 1.0 from 5 bands
of LR12 and 4 of LR16 (`step-lr12`, `step-lr16`).

6. **Orders 12 and 16 in Q4.27.** (a) Every shape, a Limit giving the input's peak each holds at rest. (b) Not the
   shapes that can pass at 16.0. (c) Neither order. *Recommended: (a), decided with the sixth.*
