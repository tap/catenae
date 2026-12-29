<!-- Copyright 2026 Timothy Place -->

# The crossover in Q4.27: what the model found, for the maintainer

CQ's fifth pull request, LR4 and LR8 in Q4.27, waits for this reading (`multiband.md` section 11). A name in
brackets is a file of `out/`, written by `./measure.sh BIN NAME`. A peak is for an input of peak 1.0.

## The stop, first

Section 16 asks for the numbers where a node passes the fixed kernel's limits. For an input of peak 1.0 they are
2,880 for a state and 1,024 for a joint; for one that fills Q4.27, 16.0, they are 180 and 64.

- **At rest nothing passes, for either input.** At 2 to 16 bands the largest state met is 65.9 at LR4 and
  146.3 at LR8, the largest joint 8.3 and 12.6 (`rest-lr4`, `rest-lr8`).
- **As a design is set in one step, nodes pass.** The worst goes from corners crowded at 0.49 of the rate to the
  lowest. For a signal within 1.0 the joint passes from 12 bands of LR4 (1,035) and 7 of LR8 (1,062), and
  reaches 1,404 and 2,586 at 16; the states stay within. For a signal that fills Q4.27 a joint passes from 2
  bands, 101 and 190 (`step-lr4`, `step-lr8`).
- **From 20 kHz at 48 kHz or lower no step passes for a signal within 1.0**: the largest joint is 166 at LR4 and
  306 at LR8 (`caps-lr4`, `caps-lr8`).
- **In a ramp from the top** 64 frames still pass at LR8, 1,120 at 10 bands. Over 480 frames no signal within 1.0
  passes; one that fills Q4.27 does not at LR4 either, 136 and 20 at 16 bands, nor at 10 bands of LR8, 178 and 32,
  but does at 16, 398 and 111 (`ramp-lr4`, `ramp-lr8`).
- Two designs set by turns go no further than one does (`turn-lr4`, `turn-lr8`).
- A band's port holds 16.0, so a band whose joint is held at 1,024 is clipped already, 64 times over. Nothing
  wraps (`play-lr4`, `play-lr8`), and a memory put at its limits is silent within the exact tail (`tails`).

A designer cannot refuse this: it depends on the design before.

## The other facts

- **The model is the kernel's bits**: 720 scenarios at orders 4 to 16, into the limits and through ramps
  (`agree`). Each of 14 changes to the model is caught (`mutants`).
- **The integers lose a band's own rounding and no more**: at most 0.5 of the last bit, -173 dB, at rest and in a
  ramp; at most 5.9 in the sum of 16 bands (`error`, `ramped`).
- **The words lose more.** Against exact corners a band is at -133 dB or better at LR4 and -126 at LR8, where
  `float`'s is at -113 and -110. With a corner at 0.49 it is at -122 and -108, `float`'s at -119, since `a1` is
  there a thousandth in Q1.30 (`error`).
- **The bands sum flat** within 0.0003 dB at LR4 and 0.0007 at LR8, `float`'s within 0.016 and 0.020 (`flat`). A 20 Hz
  tone at -120 dB on a constant of 0.5 passes within 0.02 dB, where `float` loses 7 dB or all of it (`quiet`).
- **A constant is held exactly, and silence reaches 0**, in every layout run (`settle`).
- **What the designer refuses** is what `float`'s does, and two corners whose words are one: at 4.8 Hz they must
  stand 4.8e-5 of the corner apart. The damping is within 3.2e-5 of the row's, an eighth being allowed (`words`).
- **The sum of LR8 can pass 16.0 at rest from 10 bands**, 16.6 there and 21.2 at 16, and is made with a Limit, as MC39
  has it; LR4's reaches 15.3 (`rest-lr4`, `rest-lr8`).
- **It is dear.** Four stereo bands of LR4 at rest take 4,177 instructions a frame on the M4F, 16.8 times
  `float`'s, and 4,684 in a ramp: 200 million a second at 48 kHz. The M33 and the M55 are alike, 16.5 and 17.7
  times, and on an M4 with no FPU it takes a third of `float`'s. At rest
  the moving form is within 0.5 % of the static in stereo on every Cortex-M key, inside section 16's 3 % (`cost`);
  the host's 5.7 % at two bands is GCC's cloning of a call and goes without it (`cost-ipa`).

## Choices

1. **A step that passes the limits.** (a) The kernel holds it, as in `svf`; a Limit gives these numbers and the
   page says to ramp over 480 frames. (b) The fixed form has a least ramp: a jump harmless nearly
   everywhere is lost. (c) The highest corner comes down: designs that stand still lose the top.
   *Recommended: (a).*
2. **A ramp's `a1`.** (a) Two Newton steps from the frame before's, as section 11 has it. (b) The static form's
   quotient in every frame: closer (1.001 last bits at most against 1.177, `reciprocal`), its cost within 1.5 % of
   (a)'s on the Cortex-M keys save 3.4 % more on the M55 at two mono bands (`cost`), nothing kept between frames,
   and a ramping frame is the static form of its words bit for bit, so section 5.4's promise holds in Q4.27 too.
   It amends section 11. *Recommended: (b).*
3. **The residue.** (a) The closed form: 0 in the layouts run from 100 Hz up, and at the lowest corners
   up to 9 last bits at LR4 and 212 at LR8 (-116 dB) that no run met (`settle`, `tails`). (b) 0 always, which nothing
   proves. *Recommended: (a).*
4. **q15 and q31** (MB66). q31's kernel would hold every node at rest, but its port has one full scale and a
   band reaches up to 12.6. q15's, limits 45 and 16, is passed at rest by states from 7 bands of LR4 and 2 of LR8.
   (a) Neither compiles, and the message says to convert to Q4.27. (b) q31 with ports scaled down, a new
   contract. *Recommended: (a).*
5. **The input the Limits speak of.** (a) A signal within 1.0, with the figures for 16.0 beside. (b) 16.0 alone,
   where a band's own port clips first. *Recommended: (a).*

## Apart: orders 12 and 16, for the sixth pull request

The bits agree there too. At rest a signal within 1.0 passes no limit: the largest state is 235 at LR12 and
326 at LR16. One that fills Q4.27 passes a state's from 10 bands of LR12 (192) and 5 of LR16 (185), and one band's
port alone passes 16.0 at 16 bands of LR12 and from 12 of LR16 for a signal within 1.0 (`rest-lr12`, `rest-lr16`). A
step from the top passes a joint's for a signal within 1.0 from 6 and 4 bands of the counts run, and a state's
too from 13 of LR16 (`step-lr12`, `step-lr16`).

6. **Orders 12 and 16 in Q4.27.** (a) Every shape, a Limit giving the input's peak each holds at rest. (b) Not the
   shapes that can pass at 16.0. (c) Neither order. *Recommended: (a), decided with the sixth.*
