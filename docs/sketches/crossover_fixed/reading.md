<!-- Copyright 2026 Timothy Place -->

# The crossover in Q4.27: what the model found, for the maintainer

CQ's fifth pull request, the crossover's orders 4 and 8 (LR4, LR8) in Q4.27, waits for this reading (`multiband.md`
section 11). A *state* is what a filter section remembers, a *joint* what it hands on. A name in brackets is a file of
`out/`, written by `./measure.sh BIN NAME`; a figure is for an input of peak 1.0.

## The stop, first

Section 16 asks for the numbers where a node passes the fixed kernel's limits: 2,880 for a state and 1,024 for a joint
for an input of peak 1.0, 180 and 64 for one that fills Q4.27, 16.0. A figure is the worst of every input for one
design or move, and over all of them **the largest met, no bound**.

- **At rest nothing passes, for either input.** At 2 to 16 bands the largest state met is 65.9 at LR4 and 146.3 at
  LR8, the largest joint 9.5 and 14.1 (`rest-lr4`, `rest-lr8`).
- **As a design is set in one step from a rest, nodes pass**, worst from corners crowded at 0.49 of the rate to the
  lowest, one of them at times kept high. Within 1.0 a joint passes from 12 bands of LR4 (1,134; 11 come within 0.2 %
  of it, so are not safe) and 7 of LR8 (1,094), and reaches 1,576 and 2,932 at 16. For a signal that fills Q4.27 it
  passes from 2 bands, 101 and 190 (`step-lr4`, `step-lr8`).
- **Designs set again before the last move has died away add up**, and a host sets one a call. The table says from how
  many bands a joint passes within 1.0, over cycles of up to five designs at any spacing no closer than the one named.
  Each count is *at the least*: a longer search may find fewer, so none under it is safe (`turn-lr4`, `turn-lr8`).

  | No closer than | LR4 | LR8 |
  |---|---|---|
  | one step alone | 12 | 7 |
  | 128 frames | 12; at 11 it comes to 1,024.0 | 7 |
  | 64 frames | 11 | 7; at 6 it comes to 943 |
  | 32 frames | 9; at 8 it comes to 999 | 6 |
  | 16 frames | 7 | 6 |
  | 1 frame | 7; at 6 it comes to 951 | 5; at 4 it comes to 997 |

  At 128 frames no node met passes one step's by over 4 %, at 64 by over 18 %. Every frame, joints come to 19,949 and
  60,844.
- **The joint's limit shields the states from one step, not from turns.** In the integers, inputs within 1.0 searched
  for it bring a state to 1,977 at most after one step (`held`). With a design every frame it comes to its own limit,
  from 9 bands of LR4 and 7 of LR8; at 16 frames or more, to 2,136 (`held-turn`).
- **From 20 kHz at 48 kHz (0.4167 of the rate) or lower**, neither a step nor turns at 16 frames or more were met
  passing for a signal within 1.0: the largest joints are 188 and 403. A design every frame passes, from 11 bands of
  LR4 and 7 of LR8 at the least. A signal that fills Q4.27 passes after one step from 7 and 4 (`caps-*`, `turn-*`).
- **From 20 kHz at 44.1 kHz (0.4535)**, a step comes to 338 and 628. Turns at 16 frames pass at 16 bands of LR8
  (1,058), and every frame from 8 bands of LR4 and 7 of LR8. A signal that fills Q4.27 passes after one step from 5
  and 3.
- **In a ramp from the top**, 64 frames still pass within 1.0, from 16 bands of LR4 (1,030) and 10 of LR8 (1,163).
  Over 480 none met does, set once or again at 16 frames or more: the largest joints are 23 and 142. For a signal that
  fills Q4.27, 480 frames hold LR4 (a state of 137) but not LR8 from 9 bands, 198 there and 403 at 16 (`ramp-*`,
  `turn-*`).

Steps, and ramps from 0.49, are climbed until a climb twice as long moves nothing by 1 %; turns less far, at high counts
hardly past a list (`climb-*`). The one bound proven is of a step's first frame (`first-*`); the largest joints come
later. A designer cannot refuse any of this, which hangs on the designs before.

## The other facts

- **The model is the kernel's bits** over 720 scenarios (`agree`), and each of 14 changes to it is caught (`mutants`).
  Nothing wraps (`play-*`).
- **The integers lose a band's own rounding and no more**, at rest and in a ramp: 0.5 of the last bit, -173 dB, and at
  most 5.8 in the sum of 16 bands (`error`, `ramped`).
- **The words lose more.** Against exact corners a band's error at rest is at -133 dB or better at LR4 and -126 at
  LR8, `float`'s at -113 and -110; with a corner at 0.49, at -122 and -108, `float`'s at -119 (`error`).
- **A ramp from the top is 8 to 17 dB behind `float`'s**, but at two bands: at ten over 480 frames the sum's error is at
  -115.6 dB at LR4 and -108.7 at LR8. Between lower corners it is at -117 or better (`ramped`).
- **The bands sum flat** within 0.0007 dB, `float`'s within 0.020 (`flat`). A 20 Hz tone at -120 dB on a constant of 0.5
  passes within 0.02 dB, where `float` loses 7 dB or all of it (`quiet`). Silence reaches 0 (`settle`, `tails`).
- **The sum of LR8 can pass 16.0 at rest from 10 bands**, 16.6 there and 21.6 at 16, and is made with a Limit, as MC39
  has it. LR4's comes to 15.4 at 16, too near to promise (`rest-lr4`, `rest-lr8`).
- **It is dear.** Four stereo bands of LR4 at rest take 4,177 instructions a frame on the M4F, 16.8 times `float`'s,
  and 4,684 in a ramp: 200 million a second at 48 kHz. An M4 with no FPU takes a third of `float`'s (`cost`).
- **Section 16's 3 % may be passed on the host.** It is worded for 64 frames in a chain; the sketch counts the stage
  called bare. The moving form at rest costs at most 0.3 % more than the static on every Cortex-M key (`cost`), and on
  the host, at two bands, 7.7 % in mono and 5.7 % in stereo, or 0.2 % where GCC may not clone a call (`cost-ipa`).
  The fifth pull request has to count it in a chain.

## Choices

1. **A move that passes the limits.** (a) The kernel holds it, as in `svf`. The page says to ramp over 480 frames; a
   Limit gives one step's figures, the largest met, and says that steps closer than 128 frames add up, with nothing
   promised of them. The static form, with no ramp, has that Limit alone. (b) The fixed form has a least ramp, near
   480 frames, 64 being too few: a jump is lost at every count. (c) The highest corner comes down: designs that stand
   still lose the top. *Recommended: (a): turns change what the Limit says, and the ramp it points to stands up to
   them.*
2. **A ramp's `a1`.** (a) Two Newton steps from the frame before's, as section 11 has it. (b) The static form's
   quotient in every frame: closer (1.001 last bits against 1.177, `reciprocal`), at most 3.4 % dearer on a Cortex-M
   key (`cost`), and section 5.4's promise, a ramping frame the static form of its words, holds. It amends section 11.
   *Recommended: (b).*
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
