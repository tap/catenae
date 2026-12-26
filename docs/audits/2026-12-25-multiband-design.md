<!-- Copyright 2026 Timothy Place -->

# Audit of the design of the bands

2026-12-25. The design of the crossover, the holder of bands, the filter bank and the band meter,
`docs/design/multiband.md` (the milestone CQ), was drafted on 2026-12-24 from the maintainer's answers
of the day before, and revised on 2026-12-25 by his answers to what the draft had left open. It is
audited before he decides it, by the method of the earlier design audits. This is that audit, of the
document and its sketch `docs/sketches/multiband/` at `4df664a`, over `main` at `1cad190`.

Six independent reviewers each read it through one lens:
- the crossover: its mathematics, its numbers and how it moves;
- the filter bank and the band meter;
- the holder and the multiband, as C++ and as a contract;
- conformance with the contracts, the plan, the requirements and the answers;
- the counts and the records;
- fixed point, and what the plan for it needs of the kernel.

Three more then tried to refute every finding, and a critic read the record for what no lens had
covered. Each was told that the sketch and its tests were the author's and proved little by agreeing
with the author. The lead then ran again what stands behind both major findings, behind each minor one
that rests on a figure, and behind the critic's, which nobody else had tried to refute.

The lead's programs are in `docs/sketches/multiband/audit/`. A line quoted below as *lead* is their
output, its program and section named. The reviewers' own programs do not survive; where a sentence
rests on them alone it says "the reviewers", and gives no figure of theirs.

| Written | The command |
|---|---|
| *lead (`moves`, A)* to H, (`rest`, A) to I, (`bank`, A) to F, (`floor`), (`holder`, A) to E, (`refused`), (`counts`, A) and B, (`stack`) | `audit/checks.sh`, about a minute and a half; the records are `audit/out/` |
| *lead (`mutants`)*, (`rows`), (`inlined`) | `KEYS="host m4f m55" audit/longer.sh`, apart, with QEMU and a counting plugin as `bench/run.sh` needs them |

An input "of at most 1" below is the worst one: for each move the program takes the filter's response
to an impulse at every frame, and plays through the float stage the signs that add up. It is what a
rail has to hold and no music. The document is not revised in this change: the choices in the last
section but one are the maintainer's, and it is revised by them.

## Result

48 findings, 2 of them major, 31 minor and 15 notes. 52 were raised; three were one with the first major,
and one was another's double. None was refuted whole. Fourteen stood only in part and are given here as
they stand, four were lowered, and one of the critic's was corrected by the lead (36).

**What was tried hardest held.** The tree of sections is an all-pass at every order, its bands in
phase at the even ones; the two forms are one filter bit for bit at rest; every frame of a ramp is the
filter of that frame's words; the holder is nested `parallel`s; and the counts reproduce to the
instruction. But for the meter's floor (21), no error was found in the sketch's code that changes what a
stage puts out.

**What does not stand is how loud a moved filter can be.** Both major findings are of the Limits of
section 10, which are what a user is told in place of a bound, and each rests on a search that stopped
short of what the types accept.

**A crossover moved from high up (1).** The design says that a step was never met above 45 times an
input within full scale, and that 64 frames of ramp kept every row within what Q4.27 holds. Its corners
stop at 20 kHz. The stage takes corners to 0.4999 of the rate, and a crossover that leaves the top of
that range by a step is hundreds of times full scale; from 22 kHz at 44.1 kHz it is still hundreds
after 64 frames of ramp. Under a tone at 48 kHz the design's 6.68 becomes 17. The step is
catedyn's default by the maintainer's own choice (MB25). From corners of 10 kHz and under a step is at
most about half as loud again as a ramp, and a constant crossover never steps; but the figure he chose
by was not the size of the thing.

**A band ramped between unlike dampings (2).** The bank's ramp moves three words a section, each in a
straight line. Between two bands that differ much in both centre and Q the filter part way is not
between them, and is far louder than either. The design says up to 28 dB; over the range the bank
accepts it is 80 dB. Two bands within a user's reach, an octave at 125 Hz and a third of an octave at
8 kHz, give 8 to 11 dB. The same move through 16 designs between is within 2 dB in each case tried.

**The minor findings** are figures quoted without the domain they were met in, sentences wider than
what was tested, files and requirements the plan of work leaves out, and one change of code worth
making: the meter's floor applied at the hop, after which its results no longer depend on how a caller
splits its input (21).

## Major

**1. A crossover moved from near the top of its range is far louder than the Limit says, and 64 frames
of ramp are not always the remedy.**

- What the design says: 10.1, "No bound is claimed. Under a tone the most met is 6.68 times (the table
  below, at 2 and 4 bands); under any input within full scale 45.25, a step at 10 bands of LR8". And 11,
  "a step between distant designs can saturate a Q4.27 port and a q15 joint, which 64 frames of ramp did
  not in any row, and the page says to ramp there". Its tones stop at 20 kHz, its corners at 15 kHz
  under tones and 20 kHz under any input, and neither is said.
- What is so: a design may cross at up to 0.4999 of the rate in `float` and 0.49 in Q4.27. The memory
  of a section is the old corner's, and grows with that corner's `g`; a step reads it at the new one.
  *Lead (`moves`, A)*, two bands, the largest the sum comes to under an input of at most 1:

  | From, to | `g` left | LR4: a step, 64 frames, 480 | LR8 |
  |---|---|---|---|
  | 10,000 to 1,000 Hz at 48 kHz | 0.8 | 4.2, 3.4, 3.4 | 6.5, 4.3, 4.3 |
  | 15,000 to 1,000 | 1.5 | 5.5, 3.4, 3.4 | 9.4, 4.4, 4.3 |
  | 20,000 to 1,000 | 3.7 | 11.5, 3.5, 3.4 | 20.3, 4.7, 4.3 |
  | 23,000 to 1,000 | 15.3 | 43.8, 3.8, 3.4 | 79.0, 6.9, 4.5 |
  | 23,520 to 1,000, Q4.27's highest | 31.8 | 90.7, 5.1, 3.7 | 164.4, 14.2, 4.9 |
  | 20,000 to 1,000 at 44.1 kHz | 6.8 | 19.9, 3.5, 3.3 | 35.3, 5.0, 4.3 |
  | 22,000 to 1,000 at 44.1 kHz | 280.7 | 787.2, 373.3, 5.8 | 1426.4, 1043.3, 21.6 |

  A move upward does not do it: from 1,000 to 23,520 Hz a step comes to 3.0 and 2.9. With ten bands of
  LR8 from 2,000 to 23,520 Hz moved to 100 to 1,000 Hz it is 177.1 by a step and 22.7 over 64 frames,
  one band 16.7, past the 16 of Q4.27 (`moves`, B). Under a sine of peak 1 the most is 10.45 and 17.22 from
  20 kHz at 48 kHz, LR4 and LR8, and 716.69 and 1164.98 from 22 kHz at 44.1 kHz, each by a tone at the top
  of the band, which nobody hears; by tones to 20 kHz those four are 6.52, 5.77, 9.66 and 10.43. From 15
  kHz to 100 Hz, the design's own row, it is 8.66 at 23,988 Hz where the design has 6.68 (`moves`, C).
- The bank steps too, by default, and 10.3 has no figure for a corner near the top. A band from 23,900
  Hz read by its centre is 149.82 times a tone of 1 by a step and 105.63 over 64 frames; one read by its
  edges, held at 0.49, is 13.74 at most in the cases tried and 1.24 over 64 frames (`bank`, C).
- What this touches: MB25, and MC38 of catedyn's design, by which the default forms stay in Q4.27 where
  a step can pass a port. Both were chosen with the smaller figures in view.
- Found by: the crossover's reviewer and the fixed point's, apart, and by one who tried to refute them,
  for the bank. Lead: `moves` A to D, `bank` C.
- Correction: Q1. Whatever is chosen, the Limit states the old top corner, the range of corners and of
  tones, and the format's own highest corner, and section 11's sentence on 64 frames goes.

**2. A ramp of the bank between unlike dampings is up to 80 dB over the filters at its ends, not 28.**

- What the design says: 10.3, "Of unlike dampings up to +11.60, +18.15 and +28.21 dB at two, three and
  four sections", and by edges "up to +2.91 dB at three sections and +5.52 at four". These are the worst
  of 200 random pairs with Q from 0.35 to 20 and centres from 20 Hz to 20 kHz. The row gives neither the
  domain nor the count.
- What is so: the bank accepts a Q from 0.0625 to 100, and from 0.01 at some counts of sections. Each
  section's `g`, `k` and mix move in a straight line, and the band's gain at rest is a product of them
  over the sections, so part way it is neither end's. *Lead (`bank`, A)*, the largest a tone of 1 comes
  to on the float stage, no end passing 0 dB at rest:

  | Band | From | To | Over 480 frames | Over 48,000 |
  |---|---|---|---|---|
  | 2 sections, by centre | 232.7 Hz, Q 0.0626 | 12,636 Hz, Q 5.24 | +40.37 dB | +40.61 dB |
  | 3 sections, by centre | 391.8 Hz, Q 0.0627 | 12,327 Hz, Q 8.64 | +43.92 | +44.28 |
  | 4 sections, by centre | 157 Hz, Q 0.07 | 12,838 Hz, Q 3.1 | +79.98 | +80.38 |
  | 4 sections, by centre, inside the design's domain | 730.7 Hz, Q 0.36 | 15,139 Hz, Q 19.02 | +31.61 | +32.51 |
  | 3 sections, by edges | 106 Hz, Q 0.0702 | 19,784 Hz, Q 43.4 | +45.53 | +45.85 |
  | 4 sections, by edges, one Q of 0.103 | 20,746 Hz | 2,412 Hz | +17.51 | +17.29 |
  | 3 sections, by edges, an octave to a third | 1,000 Hz | 8,000 Hz | +5.10 | +5.45 |
  | 4 sections, by edges, an octave to a third | 125 Hz | 8,000 Hz | +8.40 | +10.66 |

  A longer ramp does not help, since the words between are what is loud. Designs between do. Taken
  through 1, 4, 8, 16 and 32 of them, even in the logarithm of centre and Q and 480 frames each, the
  third row's move is +79.98, +14.65, +4.04, +1.18 and +0.42 dB, and at 16 the five moves tried are
  within +1.50 (`bank`, B).
- What this touches: MB52, by which the ramping bank is built in this milestone. The draft it answered
  had no figure for four sections. Section 10.3's own reading, that by centres one Q is one damping and
  is never loud, holds, so a bank moved at one Q by centres, a vocoder's formant shift, is not touched.
- Found by: the bank's reviewer. Lead: `bank` A and B.
- Correction: Q2.

## Minor

### The crossover

**3. The click's figures are at one phase of the tone.** 10.1 has a largest jump of "0.3110 at the new
design" from 500 to 2,000 Hz under 1 kHz, and says "at one tone a ramp can be the larger", 1.40 after a
step and 1.97 over 480 frames from 8,000 to 200 Hz. *Lead (`moves`, E)*: over 48 phases the step's jump
is 0.1900 to 0.4598 and 64 frames' 0.1561 to 0.1592; and the second case is 1.19 to 2.34 by a step
against 1.40 to 1.97, so the step is the larger at the worst phase of each. Take the largest over the
phases, and drop the case or find one that holds. The remedy the row gives, a ramp, is the stronger for
it.

**4. At an odd order with three bands or more the sum leaves the gains' range.** 5.3 says of an even
and an odd order that "neither leaves the range of the two gains", which is so of two bands. *Lead
(`rest`, A)*, bands at 0 or 12 dB: at order 1 the sum is -2.24 to +12.82 dB at three bands and -7.84 to
+13.21 at four; at order 3, four bands, -3.34 to +12.67; at order 5, -0.82 to +12.19. With some bands
muted and the rest at 0 dB it rises to +1.58 dB. Orders 2 and 4 stay within 0 and 12. Say two bands in
5.3, and put these in the odd orders' Limit and the sixth pull request's page.

**5. Nothing says what a moving crossover does in silence.** `svf` promises it (CAT-SVF-013) and states
its states under a moving design (CAT-SVF-015); section 5.4 and 10.1 say neither. What is so: with no
input a section's energy never rises whatever the words, new ones every frame, and the sections after it
are fed by it and rest after it. *Lead (`moves`, G)*: over 400,000 frames with a random corner each, the
first section's energy is at most 0.999999999991 of the frame before's, and the bands end at 9.8e-308.
That is no bound on what comes out: a step from 23,000 to 1,000 Hz with silence from that frame on gives a
sum of 42.93, and 2.57 over 64 frames. One sentence and one test in the second pull request.

**6. A design set after a reset is ramped to.** 5.4: "A design set and replaced before a frame ran is
never ramped from". A reset takes its design's words, so a design set after it and before any frame is
ramped to from them: *lead (`moves`, H)*, 479 of 480 frames left after one, the bands up to 0.744 from a
stage reset at the second design. It is `svf`'s behaviour too, and right. Add "but for the design it was
reset at" to the sentence and the card, and test it. Section 8.2 says the same of the bank, which was
not run.

**7. The sum's delay does not fall to almost nothing at Nyquist from a high corner.** 5.6 says it does.
*Lead (`rest`, B)*: LR4 at 1 kHz is 21.577 frames at DC and 0.093 at Nyquist, at 12 kHz 1.414 and 1.414,
at 20 kHz 0.379 and 5.278, with a stated deviation of 6.182 about 0.379. The numbers the stage reports
are right. Say it of a corner well under a quarter of the rate, and that above one the deviation is many
times the nominal.

**8. The low corners' figures are two bands'.** 10.1: a constant's sum is "off by 0.0012, 0.0041 and
0.0044 dB at LR4, LR8 and LR16". *Lead (`rest`, C)* has those at two bands, and 0.01044 dB at LR4 with
ten bands a third of an octave apart from 5 Hz and 0.01145 with thirteen. A quiet tone under a constant
depends on the layout more: 20 Hz at -100 dB on 0.5 comes out 10.68 dB low with four bands of LR4 from
100 to 8,000 Hz and 52.36 dB low at 100, 200 and 400. Name the bands and the layout in both rows.

**9. "A knob is gentler" holds of one range and of short buffers.** 10.1 has 1.03 at most, a design every
64 frames from 200 to 4,000 Hz in a second. *Lead (`moves`, F)*: that is 1.01 here; from 1 to 20 kHz with
a design every 512 frames a step reaches 1.20 at 48 kHz and 1.37 at 44.1, and 1.88 where the knob takes a
fifth of a second. A ramp over the buffer brings it to 1.02 at most. Say so, and that a host with long
buffers ramps over about one. It is worth catedyn's knowing, whose default is the step.

**10. Two sentences of the ramp are held by no test.** 5.4 says that a frame's `g` is "held at or above
the lower of the two ends", and that "a design that moves one starts the others' ramps again". *Lead
(`mutants`)*: with the floor held at the lowest crossover alone, and with a longer length cut to what a
running ramp has left, the crossover's battery passes; a ramp a frame too long is caught. The floor does
bind there, in 15 of 3,591 ramps of an upper crossover (`rest`, G). The second pull request's battery
gets a case of each. The bank's battery holds the second, the reviewers found.

### The holder

**11. At 1:2 the holder's flush is not nested `parallel`s' to the last frame.** 7.1 says it is, in calls
of any lengths, and section 16 stops the work where it is not. *Lead (`holder`, A)*: with bands of 1
frame in and 2 out and delays of 3, 2, 0 and 1, the holder gives 10,664 values and the nested pairs
10,672, its tail 22 and theirs 23. What both write is the same bits. The holder rounds its wait once
where the pairs round at each level, so it is the better answer. Say in both places that the frames both
write are the same bits, the tails too at 1:1, and that at another ratio the holder's is at most theirs;
and give the battery a flush at 1:2.

**12. The workspace is not the widest band's where a band has its own.** 7.3 says it is "the widest
band's and not every band's at every level". That is so of the buffer a band runs in. A band that is a
chain, or a `steady`, brings a workspace, and each band's is held: *lead (`holder`, B)*, a band of two
gains is 516 bytes and holders of 1, 4 and 8 of them 1,032, 2,580 and 4,644; eight bands of an FFT FIR
in `steady` take 24,900 against one's 3,080. Say it in 7.3 and give the row of a band that is a chain,
which is what catedyn's bands are. One workspace the bands share in turn is possible, since they run in
turn; if the third pull request does it, it says so.

**13. What makes a first part "side by side" is not said, and the test lets a wrong one through.** 7.2
says that a first part that does not write its bands side by side is refused (MB33). The sketch reads a
member called `bands` and a product of widths. *Lead (`holder`, C)*: two mono stages widened to stereo
and laid side by side are taken for a two-band crossover, and what comes out on both sides is left plus
right. The other way, a chain that ends in a crossover is refused, with a message. Say what the test
is; better, make it a small trait that the crossover, the bank and a `named` of either state, as
`is_size_exempt` is stated, and say that a chain ending in a crossover is written with `|`.

**14. Five refusals of a band are the holder's, and print more than one error.** 7.2 promises one message
each for the multiband's own three refusals, which hold, and the sketch's README says that the one
message is the only one. *Lead (`refused`)*: a band of a half-frame latency, one that bursts, one of
another ratio, a planar one and one of another format each print 1 error under g++ (2 for the format)
and 5 under clang++, in `each_band<>`'s words. The first is the ordinary mistake, a filter in a band by
type, and its message does not name the remedy, `multiband_of<align::by_caller>`. Give the maker these
rungs too, that one naming its remedy.

### The bank and the meter

**15. In `float` the meter can read 0.26 dB low at its longest time, not 0.0390.** 10.3 has the smaller,
of one tone. A step smaller than half a last place of the level leaves it, so the dead band is up to a
sixteenth of the level at 2^20 frames. *Lead (`bank`, F)*, a tone at a quarter of the rate: -0.0100 dB
at 48,000 frames, -0.1240 at 524,288 and -0.2556 at 1,048,576. State it by the dead band and pin that
tone, or lower the longest time in `float`.

**16. "At one section never" is of the filter at rest.** 10.3 says that a band of one section is never
louder between two designs than at either. The words between are not. The memory adds to it, as the row
above it states: *lead (`bank`, D)*, a Q of 20 taken to 5 at 1 kHz passes the louder design's own level
by 9.31 dB over 64 frames, 4.09 over 480 and 0.89 over 4,800. Say "a filter at rest on the words
between".

**17. The bound in silence is of a band's first section.** 10.3: "In silence a band's energy grows by at
most 1.42e-07 of itself a frame". *Lead (`bank`, F)*: with three sections and one design, after an
impulse, the band's whole energy grows by up to 1.06e-02 of itself in a frame, as the first section
feeds the next, and the first section's falls. Say whose energy it is and that the others rest after it.

**18. The meter's `from_table()` takes coefficients no time has.** 9 says it refuses them. *Lead
(`bank`, E)*: the shortest time, one frame, has 0.632121, and a table of 1.00 is taken. Bound it there,
with room for the last place, or say that it takes up to 1.

**19. For an uneven list the bank's edges are not the list's.** 8.1: "the edges are where the list puts
them at any rate". A band has a centre and one Q, so its edges are even about its centre. *Lead (`bank`,
E)*, a list of 100, 200, 1,000 and 4,000 Hz: `band_edges()` of 200 Hz are 141.4 and 447.2, its band's
98.9 and 404.6. For the standard lists they are one. Say that they are for an evenly spaced list. If an
uneven list's bands are to meet, the spec would carry edges, which nobody has asked for.

**20. The vocoder is told to give fewer bands, which it cannot.** 8.7 says that at a low rate several of
CatTools' centres are one, "which `explicit_bands` refuses: its caller gives fewer bands there". The
count is the type's (MB11). And the bank does not need it: *lead (`bank`, E)*, two bands of one centre
written as an aggregate are made. Say that.

**21. The meter's floor breaks a tap's promise where nothing flushes, and need not.** The sketch raises a
level under the smallest normal value to 0 at the end of each piece of a call, and 10.3 states the
result as a Limit: 4 of 6,004 results depend on the split. CAT-TAP-002 promises that a tap's results are
its analyzer's in calls of any sizes. *Lead (`floor`)*: the same 4 of 6,004 as the sketch has it, and 0
with the floor at the hop, where a result is taken; where the thread flushes, 0 of either. MB64 stands
as he answered it, and half of a Limit goes. `ppm_meter` does it every frame, which would serve too.

### The counts

**22. The ramp's cost is stated of the stage called bare, and in stereo.** 5.7's "most of twelve shapes",
2.25, 1.47, 1.46, 1.43 and 2.34 times rest, and "with the vectorisers off no shape passes 1.47", are of
the stage called bare; the rows 12.2 lists run in a chain, as a user's do. *Lead (`counts`, A)*, from
the design's own record: in a chain 2.240, 1.477, 1.463, 1.429 and 2.440, the last at three bands of LR4
on the M55, a shape with a row. *Lead (`rows`)*, one channel in a chain: at most 1.748 on the host, 1.685
on the M4F and 2.253 on the M55. Section 16's stop, "above 2.34", is for Hexagon and for compilers not
counted, so it is not tripped, but the first M55 baseline would stand above the card. State the figures
in a chain, by channels, and set the stop by them. MB43, that the loop is left as it is, stands, and he
should have the corrected figure.

**23. What a constant multiband of compressors saves depends on the threshold.** 5.7 has "4.0 to 13.8 %
cheaper", at the example's -18 dB, where the lowest band of the counted noise does not compress, the
reviewers found, and a compressor known when it is compiled has that much less to do. *Lead (`rows`)*,
three and five bands of LR4 and three of LR8:

| | -18 dB | -40 dB |
|---|---|---|
| Host | 13.81, 10.40, 9.46 % | 8.73, 7.76, 5.98 % |
| M4F | 10.53, 5.75, 8.34 | 1.47, 1.39, 1.21 |
| M55 | 7.83, 3.97, 5.63 | 1.97, 1.58, 1.44 |

One reason MB25 gives for the step as catedyn's default is that a constant design folds into it.
With every band at work that is worth 1 to 2 % on a Cortex-M. State both, and send a reader of 7.4 to
catedyn's own table for its figures.

**24. The percentages at rest have the harness in them.** 5.7's cost table is less the harness, and the
table of what the moving form adds beside it is not, which it does not say. *Lead (`counts`, B)*, as
counted and less the harness, in calls of 64 frames in a chain: 0.83 and 1.33 % on the host, 1.37 and
1.75 on the M4F, 1.94 and 2.18 on the M55; in calls of one frame 10.63 and 15.38, 11.84 and 19.38, 12.08
and 20.72; and with a sum behind 2.33 and 2.75 on the M33, the worst. The stop at 3 % holds either way.
Say which it is measured by.

**25. In mono on the M55 the static form is the dearer at two shapes.** 5.7 speaks of "what a static
context saves" in general, and its table is stereo. *Lead (`rows`)*, one channel, instructions a frame
less the harness: at two bands of LR4 38.5 static and 31.2 moving at rest, at three 98.7 and 66.5, the
same bits; as counted the moving form is 15.56 and 30.08 % cheaper there. At the other eight shapes on
the M55 it is 1.25 to 2.11 % dearer, and at all ten on the host and the M4F 0.44 to 1.73 %. The reviewers
found the same with one shared resting function, so it is GCC's code for that core and not the copy MB42
allows. Say the table is stereo, put the two beside the other compiler's cases, and add mono rows to
12.2: a crossover on a mono voice is an ordinary use.

### The contracts and the plan of work

**26. Section 13 leaves out four requirements that name the holders.** CAT-CONTROL-010 says how an event
reaches its stage through each holder, and `each_band` is one more; the word *event* is nowhere in the
design. CAT-CHAIN-017 and CAT-CHAIN-018, with `PLAN.md` 3.3's sentence, name what holds a stage's own type
and whose residues are compared by their bits; CAT-STAGE-024 names the message. Put the four in the third
pull request's row, with `chain.sdoc`, `stage.sdoc` and `docs/contracts/control.md` in 12.4, and give the
holder's battery an event that reaches a band.

**27. "Each is a requirement of kind Limit" is not so of every row of section 10.** The contraction row
says itself that no test holds it, and two are catedyn's to carry. And one is missing: 3.3 calls the
plain maker's drift "a Limit (MB38)", and section 10, which the batteries are to carry, has no row for
it, so the first pull request would miss it. Name the exceptions and add the row.

**28. The mailbox's own words still deny the second way.** 13 rewords `docs/contracts/mailbox.md` and
`PLAN.md` 6.3 for a table that owns its words and crosses by value (MB59). `mailbox.h`'s card and its
compile error, `table_view.h`'s card and comment, and CAT-MAILBOX-004's rationale say that a table design
is replaced through an acknowledgement. The error is what a user meets first. Add them to the seventh
pull request, with the message's new words.

**29. "The contract page says so" of `is_size_exempt`, and no page is listed.** 7.6 says it of a promise
nothing checks. Neither `docs/contracts/stage.md` nor `chain.md` is in 12.4, in section 13 or in the
patch. Add the page and the sentence to the first pull request.

**30. `PLAN.md`'s own lists of what holds stages are not in section 13.** Found by the critic, and read
again by the lead: section 2's "Out", which says that two signals meet "as groups of channels
(`parallel`)"; section 4's list of the combinators, which has no entry for `each_band` or `multiband`,
and its sentence that "`parallel`, `planar_section`, `oversample`, `feeding` and `fed_by` refuse a stage
with" a control; and 7.1's table of compiled designers, which gains the crossover's and the bank's. A row
for each, with its pull request.

### Fixed point

**31. The sum of idle bands passes Q4.27's 16 from 10 bands of LR8, not 14.** Section 11 has the larger
count, from the layouts catedyn's sketch tried. *Lead (`rest`, D)*, by a search over corners from 5 Hz to
23.5 kHz: 16.08 at 10 bands, and 16.59 at 11 and 17.40 at 12 with the corners even in the logarithm;
within 20 Hz to 20 kHz, 16.75 at 13. Ten octave bands are 13.93. MC39, a Limit and no refusal, stands;
the count it was answered by moves, and he should know.

**32. The least margin is a state's, near the top.** Section 11 has "7.8 times in q31 and 1.9 in q15, at a
joint". Its table stops at 23.0 kHz, and a fixed format takes 23.52. *Lead (`rest`, D)*: a two-band LR8 at
23,519 Hz has a state of 45.5 full scales, where the fixed kernel's limit is 45 in q15; ten and thirteen
bands crowded there 118.6 and 132.4, against 180 in q31 and Q4.27. Run the table to the highest corner and
give the margin at a state too, since MB66 will be read against it.

**33. A designer that counts as `svf`'s does would cost far too much.** Section 11 asks for one. Its cost
goes as sections times bands times the tail. *Lead (`rest`, I)*, at the M4F's cost of a section: 25
million instructions at four bands of LR4, 276 million at four of LR8 and 12,358 million at ten octaves
of LR8, where `from_spec()` in `float` is 40,944 and 69,575 for the first two by the design's own table.
And no layout the reviewers tried in LR4 or LR8 passed the kernel in Q4.27, so it would refuse nothing.
The fifth pull request's model should answer it: a measured statement that no layout passes, with the
residue in closed form, in place of the count.

## Notes

34. 5.6's "at most 0.0343" of the residue after the exact tail is of the shapes tested. A crossover of
    order 1 at 4.8 Hz rests at 0.1667 of it (`rest`, E). The bound holds.
35. No crossover that compiles has a path of 76 sections. In `float` the longest is 68, order 16 at 14
    bands (`rest`, H).
36. 5.8 tells a host to keep one set of numbers for a range, and not which set nor where `g` comes from.
    `g` is the public `svf_fit_g`'s. The critic had the lowest corners' numbers as the largest; that
    is so while the range stays well under a quarter of the rate, 1.000 throughout from 60 to 2,000 Hz,
    and not above: from 10 to 20 kHz the practical tail is 2.071 times the lowest corner's, the residue
    4.776 and the deviation 5.482 (`rest`, F).
37. The crossover's designer takes 3,480 bytes of stack in one function in `float` and 6,864 in `double`
    on the M4F, where the bank's takes 432 and 712 and `svf`'s 232 and 384 (`stack`). The design does not
    speak of stack. State it on the card, record it by a probe, and see whether arrays sized for 16 bands
    and order 16 can be sized by the caller's.
38. `spaced_bands()` can return as made a list that does not ascend: 64 bands from 1,000 to 1,000.002 Hz
    in `float` have 62 neighbours alike and 62 Qs not finite (`bank`, E). Each maker can check its result.
39. 3.3's "the 374 series the labels name" are the nine counts the sketch tried. The labels name more.
40. The bank's latency deviation is a scan's, at 66 frequencies a band, and 8.6 does not say so, where the
    crossover's row does.
41. `filter_bank_spec{}` is refused by its own designer at large counts: at one section made at 500 bands
    and refused at 600, at four made at 200 and refused at 300 (`bank`, E). Say at which it is made, or
    bound the count.
42. 12.3 says a `P` row of the C ABI sets a crossover or a bank between calls. A `P` row takes one number
    and returns none, and a design needs every frequency, the ramp's length and a status: the `M` row
    makes it again with the state kept, as `filter_sweep`'s does. 12.4's row 4 also leaves out
    `tests/capi/test_capi.cpp` and `wscript`.
43. The two-hop line of 7.2, `apply_design<low>(stage<1>(mb), ...)`, is for a multiband that stands alone.
    A multiband flattens into a chain around it, and `stage<1>` is then whatever is second: with two in
    one chain it reaches the first's band alone (`holder`, D). Show the lookup by the holder's type or
    its name.
44. By the caller the holder's latency deviation is not nested `parallel`s', as the sketch's README has
    it: 20 against 30 at three bands of 0, 10 and 20 frames, 30 against 60 at four, the output the same
    bits (`holder`, A). The holder's is the better. State its formula.
45. A band whose tail never ends, held back by another, reports a tail of 10 frames, and the chain's
    check, which would refuse the sum, does not see it. `parallel` does the same today (`holder`, E), so
    this is a finding for the library, made here and changed nowhere.
46. Section 11's ramp by `svf`'s fixed law takes `a1` by two steps from the frame before's, so a ramp's
    frame is not the static form of its words bit for bit, which section 16 stops the work for. Either
    `a1` comes from the quotient every ramp frame, at a cost the model measures, or the promise and the
    stop are worded for fixed point as CAT-SVF-028 is.
47. The seam's table splits the `float` `svf_frame` and does not name its two fixed overloads, which the
    fifth pull request needs. They go through the first pull request's gate, or have it again.
48. 10.1 states `float`'s loss at a low corner alone. The reviewers found the sum's noise to rise toward
    the highest corner too, its level staying flat. `svf` states its own (CAT-SVF-DESIGN-025). Measure it
    on the stage and add a row.

## What held

These were tried and stand. They are the reviewers' unless a program is named.

- **The mathematics.** A tree written again from Butterworth's poles sums to an all-pass at orders 1 to
  16, and at even orders each band is in phase with the sum. The sketch's stage in `double` is that tree,
  band by band. The counts of sections, the claim of least cost and the two-band figures of 5.3 hold.
- **The numbers a design reports.** The latency and its deviation agree with a closed form over random
  designs of every order. The practical tail was not passed under the worst input, nor the exact tail and
  the residue where a thread flushes.
- **The two forms.** At rest the moving form is the static one bit for bit, and a ramp's frames are an
  independent time-varying filter's. A call split anywhere gives the same bits.
- **The bank.** Its designer's words agree with a model written again from section 8.1. The held edge's
  table reproduces to its digits, and each band's peak is 0 dB with its edges 3 dB down.
- **The holder.** It is nested `parallel`s' bits on stages the sketch did not try, clean under the
  sanitizers. Its refusals of controls, keys and backings hold. The change to D54's size rule lets no
  single stage past 512 bytes through, and no public name proposed collides with one the library has.
- **The seam.** The critic built the library with the kernel split, which the sketch had not. The
  battery's checksums do not move and `svf`'s `float` rows count what they did, but for one row on one
  key inside the ratchet's tolerance.
- **The remedy at `MinSizeRel`.** Section 5.7 has the crossover at 3.46 to 5.18 times its Release count on
  a board with an FPU, and leaves always inlining its section untried. The critic tried it, and it works:
  *lead (`inlined`)*, at seven shapes 1.02 to 1.17 times on the M4F, 0.85 to 1.13 on the M55 and 0.80 to
  1.09 on the host, every checksum the same. The second pull request takes it as counted.
- **The records.** The counts taken again are the committed ones to the instruction, and every derived
  figure of 5.7 and 7.4 follows from them. MB42's count holds in mono as in stereo.
- **The tests.** Most of the reviewers' own mutants are killed. *Lead (`mutants`)* names the two that are
  not. The compile-fail cases are the counts the design gives. The sources compile at C++17, 20 and 23
  under both compilers.
- **Fixed point.** Section 11's rows were found again by a program of the reviewers' own, to the digits
  shown. The plan can be built on `svf`'s kernel as it is.

## Not checked

- Hexagon, MSVC, AppleClang and waf. The M33 and the M4 without an FPU were read from the record and not
  counted again.
- Any standard, paper or patent against its text. The design says the same of itself.
- The largest figures given here are searches' and not proven to be the largest. Findings 1, 2, 31 and 32
  may each have a worse case.
- The bank and the meter in fixed point, and a Q4.27 crossover as a stage: nothing of either is written.
  The memory's three treatments in Q1 are a model in `double`, of two bands.
- The compressor's rows as Limits, and a dry path beside a multiband.
- catenae's whole battery and catedyn's over the change of D54's rule.
- The two forms under a compiler that contracts, beyond the sketch's own run.
- A moved crossover of more than 12 bands of LR8, and the cost of `double` anywhere.
- The stack of a designer's whole call, which is more than note 37's one function.
- The C ABI's section, the notebooks and the pages, which are plans.

## What is the maintainer's

| | Choice | Recommended |
|---|---|---|
| Q1 | **What a crossover does when it is moved from near the top by a step** (1). MB25 and MC38 were answered with 6.68 and 45 in view; two bands from 20 kHz give 11.5 and 20.3 under the worst input, and from the top of a format's range 90 to over 1,000. | Keep both answers, and tell the truth about them: the Limit by the old top corner's `g`, with its range of corners and tones; and the page names a length, 64 frames for a corner up to 20 kHz and 480 above. From 23,520 Hz at 48 kHz 480 frames leave 3.7 and 4.9, where from 10 kHz they leave 3.4 and 4.3; at the very top of `float`'s range, 22 kHz at 44.1 kHz, they still leave 5.8 and 21.6, which the Limit says. Nothing is added to a crossover that stands still, and one under 10 kHz loses little by a step. The other ways: *(a)* the highest corner 0.49 in `float` and `double` too, as Q4.27 and the bank's held edge have it, which refuses 22 kHz at 44.1 kHz and takes away the hundreds after a ramp, and leaves 90 and 164 by a step; it can be taken beside the recommendation. *(b)* The step clears the memory, 4.53 at most in the cases tried (`moves`, D), and starts the filters from rest at every step, a small one included. *(c)* The step carries the memory over to the new corner, 3.10 to 6.91, but the form must then notice a new design, which the static form by its purpose does not, so it costs the static form what the moving one costs at rest. *(d)* Ramps by default in catedyn after all, which is MB25 again. |
| Q2 | **The bank's ramp between unlike dampings** (2). MB52 had the ramping bank built; its Limit is 80 dB and not 28. | Keep the straight line. State the Limit with the range it was searched in, +8 to +11 dB for an octave at 125 Hz moved to a third of an octave at 8 kHz as the example a user will meet, and say on the card and the page that a far move in both centre and Q goes through designs between: 16 of them kept every move tried within 2 dB, and a move at one Q by centres needs none. The other ways: *(a)* moving the logarithms of `g` and `k`, which is what the designs between approach, and costs an exponential for each word a frame, or a word accumulated, which section 5.4 rules out. *(b)* A fade between two banks, twice the work and the state while it lasts. *(c)* A jump where the dampings differ by more than a stated ratio, a click in place of a swell. None of the three was built or counted. |
| Q3 | **MB72: how a moving bank notices a design.** | As chosen, three words a section compared every call. The audit found nothing against it: the reviewers' mutant that leaves the last section out of the comparison is killed, and the costs reproduce. A table written again without `set_design()` is ramped to, where the hashed word would run the new words at once, a click that nothing reports. The price is 2.40 % of a call of 64 frames at most by the design's record, and 70.88 % of a call of one, which the card says. A host that calls a frame at a time and never moves its bank has the static form. |
| Q4 | **MB73: which bands' edges are held.** | As chosen, every band that is read by its edges. For the standard lists the two readings are one. Finding 19 bears on it: the edge held is the band's own, about its centre, and for an uneven list not the list's, so "the last band" would be the odder rule. And the refusal of a sharp band past 0.49 earns its place: a band read by its centre at 23,900 Hz is what gives 149.82 by a step (`bank`, C), where bands read by their edges gave 13.74 at most. |
| Q5 | **MB42: the resting loop a compiler may copy, now that five keys are counted.** | Settled as he chose. In a chain it costs nothing on any of the five, and in mono on none of the three the reviewers counted. The cases that lose, up to 50.6 % on the M4F by the design's record, are the stage called bare, which no row and no page does. Finding 25's two shapes on the M55 are not its doing. |

Four of his answers stand with a figure changed under them, and ask nothing: MB43, the ramp's cost, 2.44 in
a chain and not 2.34 (22); MC39, the sum of idle bands, from 10 bands and not 14 (31); MB25's second
reason, that a constant folds, worth 1 to 2 % on a Cortex-M with every band compressing (23); and MB64,
whose reading of 0 stays while its dependence on the split goes (21).

The rest are corrections the document owes without a choice: the crossover's sentences and rows (3 to
10), the holder's (11 to 14), the bank's and the meter's (15 to 21), the counts (22 to 25), the files and
requirements (26 to 30), section 11's (31 to 33) and the notes.

## What this does to the plan

The nine pull requests of section 15 stand in their order, and the first run can begin once the document
is revised.

- **The first, the seam**, is not touched by either major finding. It gains the Limit of the plain maker's
  drift (27), a contract page (29) and, if the split is to be gated once, the two fixed overloads (47).
- **The second, the crossover**, waits on Q1, since the Limit and the card are written there, and on
  nothing else. Its battery gains the two cases that would catch finding 10's mutants, silence (5) and a
  reset (6). Its rows gain mono and are stated in a chain (22, 25).
- **The third, the holder**, gains a flush at 1:2 (11), the maker's rungs (14), the trait of a first part
  (13), four requirements (26) and `PLAN.md`'s lists (30). catedyn's design can go on against the holder
  as it is; it should read findings 9, 23 and Q1, which touch its default.
- **The fifth, fixed crossovers**, has more for its model to answer than section 11 lists: the margins at
  the highest corner (32), what stands in place of the count (33), `a1` in a ramp (46), and the length
  of ramp that keeps a Q4.27 port under its rail (1).
- **The sixth, the remaining orders**, has the odd orders' sum in its Limits and on its page (4).
- **The seventh, the bank**, waits on Q2 and gains the mailbox's words (28); Q3 and Q4 are as built.
- **The eighth, the meter**, has its floor at the hop (21) and its dead band stated (15).

The fourth and the ninth are as they were, but for the figures their pages quote. Outside the
design one thing touches the library as it stands: `parallel`'s sum of a tail that never ends (45).
Nothing here touches `svf`'s contract, D67's backing, the MIDI queue or CN. C9 waits for what it waited
for.
