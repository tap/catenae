# Audit of the oscillator's design

2026-12-10. The design of the generators' amendment and of an oscillator with frequency
modulation and sync, `docs/design/oscillator.md`, was revised by the maintainer's answers of
today (its O1 to O15) and given a skeleton in C++ that was held to its model and counted on five
targets. By O15 it is audited before the maintainer decides it. This is that audit, of the
document and its sketch `docs/sketches/oscillator/` at `940df07`, by the method of the earlier
design audits. Five independent reviewers each read it through one lens (the contract in C++;
the numerics; the skeleton tried against the design's words; conformance with the library, the
plan, the answers and the sources; the evidence and the counts), each told that the model, the
skeleton and `host_check` were the author's and proved little by agreeing with the author, and
each required to verify a claim before reporting it. The lead, who wrote the design, then re-ran
what stands behind every major finding, and behind the minor ones that bear on a settled point,
with programs of the lead's own: `docs/sketches/oscillator/audit_checks.py` and the one-file
programs under `docs/sketches/oscillator/audit/`. A line quoted below as *lead:* is that file's
output, and its section is named. The reviewers' programs were under the session's scratch
directory and do not survive it, but for three files of the contract reviewer's that are kept in
`audit/` and said to be that reviewer's where they are used: three patches of the library's
headers.

While the audit ran the maintainer asked for two milestones, fixed point delivered and phase
modulation, and they were written into the design and the plan as `f6d0ffd` (its O16 and O17,
4.10, and the later parts of section 9). The reviewers read `940df07` and none of that. Nothing
below is a finding of it; the three questions it left open are in the design's section 8 and are
not this audit's.

Nothing of the design is built, so nothing here is a defect of the library. Every finding is of
the design, its model or its skeleton. The document is not revised in this change: the choices
in the last section are the maintainer's, and it is revised by them.

## Result

49 findings. The method held where it was tried hardest. The kernel is the convolution it is
said to be: one reviewer derived the residuals again and found them equal to a numerical
convolution to 2.1e-12 and, in exact rationals, the kernel's output equal to its definition with
no sample past the amplitude; another compared 190 million samples of the skeleton, free and
under frequency modulation through zero, with a quadrature of that reviewer's own and found them
within 7.6e-16, and nothing before the clamp past the amplitude in `double`. The generators'
amendment builds as 3.1 to 3.3 word it, in strict C++17, 20 and 23 on GCC 13 and Clang 18 under
the repository's warning sets, costs a generator with no control no instruction in 57 of 57
builds, and carries a control through every holder that carries one and is refused by every one
that does not. Every count on the M4F, the M33, the M55 and Hexagon reproduced to the
instruction from a clean build, and every table of the model reproduced ("What held", below).
What does not stand is in three places.

**At rest.** A controlled generator's held form, before any frame, is to be `generate` with each
control repeating its rest value. The design rests a frequency control at the design's
frequency, whose increment is rounded from a `double` and has 32 bits; a control's conversion
drops its fraction, and a `float` control carries 24 bits. So the two are not the same bits at
most designs, and in `float` no control value gives the design's increment. Three reviewers
found it apart.

**A restart.** Two things. An oscillator that stands exactly on an edge, runs backwards and is
restarted in that frame has the edge placed before the frame's start: the written sample is
wrong, and before the clamp it reaches 1.9 and, by one reviewer's search, 4 times the amplitude.
It is in the model and the skeleton alike, so it is the method as the design has it; `host_check`
and the model's `bound` never start there. That is the third of section 10's stops, met. And a
synced sine passes its amplitude before the clamp by up to 0.45 of it, not 0.39, by a closed
form the design does not have, for a reason that is not the one the design gives.

**What the counts were read as.** Section 10's sixth stop is said not to be met "on any
Cortex-M", from rows at 440 Hz; in 7.3's own table a free pulse at 7040 Hz is 56.2 instructions
a frame where `tone` is 37.2. And the chain O2 names for fewer aliases is weighed without the
figure the table kernel is charged with: its output passes the amplitude by 1.13 to 1.79 times,
as far as the table's.

| Severity | Count | Meaning |
|---|---:|---|
| major | 5 | a claim that does not hold, a bound that fails, a promise the design cannot keep, or a stop judged wrongly |
| minor | 21 | a real point with a small fix or a narrow reach |
| note | 23 | recorded so the record is whole |

No answer of O1 to O15 is contradicted by a finding. Three have their grounds changed: O1 and O2
(the paper's own measure of the two kernels, and the chain's largest sample, were not in front
of the maintainer), and O5 (a synced sine was answered on the model's 0.033). O7 is asked again
of a phase and of a width. Eleven choices are the maintainer's (the last section).

## Major

### The contract in C++

**1. The held form before any frame is not `generate` at the rest value, and in `float` no
control value makes it so.** 3.1: `generate_held` is "The same with every control held at its
last value, or its rest value before any frame: the bits `generate` gives with each control
repeating it." 4.1: the design's frequency "is where a free oscillator runs and where a
frequency control rests (S27)". The requirement as built, CAT-STAGE-021: "It writes the bits
``run`` writes with every control repeating its last value, or, before any frame since its
reset, its rest value", which the harness checks bit for bit. 4.2 says "a design's frequency is
rounded to the nearest word, as `tone`'s is, and a control's fraction is dropped, so the two can
be a word apart", and repairs the steady check alone; the held form's rest is not addressed and
is not in section 8's list. Three reviewers found it, one by running the repository's harness
over an `emit` of the skeleton: "run_held from reset is not run with every control at rest".
*Lead (`held`):* at a design frequency of 0.01 "design's increment 42949673 control's 42949672
frames that differ 255 of 256" in `double` and 159 in `float`; at 1/3 in `float` "1431655765
control's 1431655808 frames that differ 253 of 256"; at 1/8 and 1/4, which a control carries,
none; and over "whole hertz from 20 to 20000 at 44.1, 48 and 96 kHz: 59943 designs; the
control's increment is the design's at 30023 in double and 2800 in float". A `phasor` with a
frequency control has the same question. Either a controlled generator rests where the control's
conversion of its rest value puts it, and is then not the free generator of its design, or the
held form's promise is said in increments and the harness's check with it: Q1.

### The kernel

**2. A restarted frame that begins on an edge and runs backwards places the edge before the
frame.** 4.4: "**no sample exceeds the amplitude**, at any frequency, under any FM and any
sync"; "The skeleton's largest before its clamp is the amplitude exactly"; "A fixed-point
oscillator would need no saturation inside." Section 10's third stop: "A sample above the
amplitude in `float` or `double` before the clamp of 4.4, by more than the last rounding". In a
restarted frame the move before the restart is the increment less the part after it, and that
part is rounded toward zero (4.6's third step), so the move before is up to a word long; an edge
it passes is given the fraction `dm + past / |inc|`, which passes 1 by less than 1/|inc| when
the oscillator starts the frame exactly on an edge and runs backwards. Phase 0 is an edge of a
saw and of every pulse, and a reset to the default design under a frequency control of 0 stands
there. The model's `kernel_run` has the same expression, so this is the method and not a slip of
the port. Two reviewers found it apart; one searched 3,000,000 runs and found the largest before
the clamp, over the amplitude and less 1, "+3.000e+00" at increments of one or two words,
"+1.715e-03" between 1,001 and 2^20 words and "+1.032e-06" above. *Lead (`step1`):* a saw one
word a frame backwards, on an edge, restarted a quarter of a frame before the frame's end,
writes "+0.500000000 -0.500000000" where the definition has -0.0625 and -0.4375; at 0.6 and 0.95
the largest before the clamp is "1.200000001" and "1.900000001" of the amplitude; a search of
200,000 designs a row finds "saw increments of a few words: double +1.000e+00 float +9.995e-01".
*Lead (`small`):* through the type's own interface, "the default design under a frequency
control of 0 and then one word backwards, restarted in that frame: ... the largest before the
clamp 1.997780 of the amplitude". With the six fractions of `edges()` held to 1, as the integer
kernel of section 6 holds its own, *lead (`step1`)* the same case writes "-0.062500000
-0.437500000", the definition's, and the search's rows are "-4.657e-10" and "+0.000e+00" for a
saw and at most one rounding of `float`, "+1.192e-07", for a pulse and a triangle. A reviewer
who made the same change found `host_check` printing the same text, so no figure of the design
moves but these. The stop is met by the skeleton as it was audited: Q2.

**3. A synced sine passes its amplitude by more than 4.8 says, by a closed form, and not for
4.8's reason.** 4.8: "before the clamp the sine passes its amplitude by 0.0027 of it with every
frequency within an eighth of Nyquist, 0.015 within a quarter, 0.12 within a half and 0.39 over
the whole range (`host_check`): the restart's slope is corrected as a straight line's, which a
sine near Nyquist is not across a frame." A reviewer derived the worst case: let the restart
fall on a sample, from an angle x past a peak to x short of it. The step is 0, the slope turns
by 2w sin x a frame, w being the radians a frame, and the kernel puts a sixth of the turn on
that sample, which is then cos x + (w/3) sin x: at most sqrt(1 + w^2/9), where tan x = w/3. With
every frequency within c of Nyquist, w is at most pi c. A second reviewer's search of 4,000,000
restarted frames a row stays just under it. *Lead (`sine`):* the case built through the
skeleton's interface, and a grid of every restart of two frames:

| Every frequency within | Closed form | Built | Grid | Grid, the design's phase 0 | The design's |
|--:|--:|--:|--:|--:|--:|
| 0.125 of Nyquist | 0.0085 | 0.0085 | 0.0085 | 0.0000 | 0.0027 |
| 0.25 | 0.0337 | 0.0336 | 0.0337 | 0.0000 | 0.0150 |
| 0.5 | 0.1288 | 0.1286 | 0.1288 | 0.0000 | 0.1200 |
| 1 | 0.4480 | 0.4477 | 0.4480 | 0.2928 | 0.3900 |

So the design's figures are a random search's largest and are low by up to 3.1 times. With the
step alone corrected the reviewer's supremum is 0.0028, 0.0109, 0.0417 and 0.1401: it is the
slope's correction, landing on a sample already near the peak, that about triples what the clamp
cuts, and not the sine's curvature across a frame. A design whose phase is 0 restarts at a zero
crossing and passes nothing while every frequency is within half of Nyquist. O5 made the sine a
shape on the model's 1.033; 4.8's table has what the slope buys, 0.1 to 11 dB: Q3.

### The evidence

**4. Section 10's sixth stop is judged wrongly.** The stop: "The counts showing the free
oscillator dearer a frame than `tone`". Section 10: "*Counted* (7.3): it is not, on any
Cortex-M. Between the same markers `tone` is 37.2 on the M4F and the straight shapes 26.9 to
32.1." 7.3: "A straight shape costs less than `tone` on every Cortex-M, having no series." Those
are rows at 440 Hz, where an edge comes every 109 frames. *Lead (`stop6`):* from the committed
counts, instructions a stereo frame at 440 Hz and at 7040 Hz, and where the shape's cost passes
`tone`'s if it is linear in the edges a frame:

| Key | Shape | 440 Hz | 7040 Hz | `tone` | Passes `tone`'s at |
|---|---|--:|--:|--:|--:|
| m4f | saw, a constant design | 26.9 | 35.6 | 37.2 | 8275 Hz |
| m4f | saw, a design made at run time | 30.4 | 42.1 | 36.2 | 3725 Hz |
| m4f | pulse, a constant design | 32.1 | 56.2 | 37.2 | 1843 Hz |
| m33 | pulse, a constant design | 32.1 | 56.2 | 36.2 | 1568 Hz |
| m55 | pulse, a constant design | 32.1 | 56.2 | 37.2 | 1847 Hz |
| hexagon | saw, its loop chosen, at run time | 9.9 | 17.1 | 10.1 | 578 Hz |

On the M4 without an FPU no shape passes `tone` below 13 kHz, and in Hexagon's packets the one
loop for three shapes is over `tone`'s at every frequency, as section 10 says. No triangle was
counted above 440 Hz. The stop as it is worded is met on every Cortex-M with an FPU for a pulse
from about 1.8 kHz; what it was written to catch, an edge's search costing a frame that has no
edge, is not shown: at 440 Hz, where few frames have one, the shapes are the cheaper by 5 to 10
instructions. Q4.

**5. The chain O2 names is weighed without the figure the table is charged with, and its
decimator's sentence skips 28 to 30 kHz.** 4.5 lists against a table kernel that "its output
passes the amplitude, 1.42 times for a saw and 1.64 to 1.69 for a pulse (`bound`)", says of the
chain at twice the rate only that it is "not bounded by the amplitude as the oscillator's own
is; by how much is the battery's to measure and the card's to state", and that "a decimator of
the economy profile holds 70 dB from 30 kHz, by `profile.h`'s card." A reviewer ran the real
chains, the skeleton at 96 kHz into the library's `down2<float, 2>` and `iir_down2<float, 2>`.
*Lead (`twice`):* 2,000 designs a row from 20 Hz to 20 kHz, unit amplitude, the largest sample
after 1,024 output frames:

| Into | Saw | Pulse, width 0.5 | Pulse, width 0.05 to 0.95 | Triangle |
|---|--:|--:|--:|--:|
| `down2<float, 2>` | 1.1298 | 1.2303 | 1.3401 | 0.9996 |
| `iir_down2<float, 2>` | 1.3514 | 1.5437 | 1.7884 | 0.9995 |

and each decimator's gain for a tone at the higher rate: at 27,981 Hz -31.8 and -38.3 dB, at
28,976 Hz -46.5 and -51.7, at 29,529 Hz -60.5 and -62.0, at 30,000 Hz -80.3 and -77.6. A line
between 28 and 30 kHz folds to 18 to 20 kHz, inside the band the model measures, so the model's
row "two-point at 96 kHz", which stands in an ideal decimator, is not the chain's there: the
reviewer found the chain's largest line at a 9367 Hz saw -45.0 dB through `down2` and -51.5
through `iir_down2`, where the model's way has -53.5. The design's "22 to 24 dB" and "11 to 13"
under the base rate's kernels held at every tone the reviewer tried, the least 24.7 and 13.7. So
O2's chain is what it was said to be in lines. In amplitude the cheaper chain, through
`iir_down2`, passes it as far as the table kernel does, and that clause counts against neither
or both. `iir_down2<float, 2>` at its defaults is the nonlinear-phase variant, which 4.5 does
not say. Section 8 lists the missing figure; the comparison was not like for like without it:
Q5.

## Minor

| | Where | Finding |
|---|---|---|
| 6 | 4.8, 4.1 | **"`tone` bit for bit" is true only where the two take a frequency alike.** 4.8: "the free oscillator of that shape is `tone` bit for bit, a requirement and a pin". 4.1: "Outside a half either way it is clamped, and one that is not finite is 0." `tone` takes its frequency modulo 1 and rounds a tie up; the skeleton clamps at a half, rounds a tie away from zero and takes an infinity as Nyquist. Three reviewers. *Lead (`tone`):* no frame of 4,096 differs at 0.01, 0.25, 0.49999, -0.25 and -0.5; 4,095 differ at 0.5, 0.75, 1.25 and +infinity, 2,048 at -infinity, and 4,095 at -2^-33 ("skeleton's increment -1 tone's word 0"). The pin also stands on a checksum of 400 samples at 440 Hz; a reviewer compared every frame of 200,000 designs inside the shared range and none differs. Q6. |
| 7 | 8, 7.2 | **Section 8's list leaves out what the skeleton led to.** "The first four are the skeleton's", and four follow; 7.2 lists eight things the skeleton found, "each now in its section". Written as decided and not in the list: the state's fifth word; what the clamp is for, and that "the stage clamps only the frames something touched"; the part of a restarted frame after its restart held to the increment; the loop chosen by the shape once a call, counted free and under FM and not under sync; and a design set between calls as a bare change. A synced sine cut by the clamp by up to 0.45 of its amplitude is in 7.2 and in a stop's text and not among what the maintainer is given to settle. Two reviewers. Q7. |
| 8 | 4.6 | **A phase control out of range wraps, where S32 clamps, on no answer.** S32: "A control outside its range is clamped to it, and one that is not a number is taken as the range's lowest". 4.6: "A value outside [-1, 1) wraps into it, phase being periodic". S16's "which wraps" supports it; O7 answered only a frequency that is not a number. An infinite phase is unstated; the skeleton takes it as -1. Q8. |
| 9 | 4.1 | **A pulse's width that is not a number is undefined behaviour in the skeleton, and a negative amplitude is corrupted.** The design has a rule for a frequency that is not finite and none for a width; a reviewer's sanitizer build reports "nan is outside the range of representable values" at the width's conversion. The clamp takes the amplitude as not negative; `tone` takes a negative one. *Lead (`small`):* "amplitude -0.5: +0.5000 +0.4000 ... -0.3000 -0.5000 -0.5000 +0.4000" where +0.5 writes "... +0.3000 +0.4000 +0.0000 -0.4000". Q8. |
| 10 | 3.2 | **"Today's type, with today's members" is not true of the prototype's shape.** 3.2: "An `emit` or an `inject` of a generator with no control is today's type, with today's members, bits and cost." Under the second control audit's prototype every `emit` declares a `controls` and its `run` is a template over an unconstrained pack. The reviewer wrote a second shape, `run` from a base chosen by the generator's list, in which neither is so. *Lead (`shapes`):* as built "a controls member: no; run is one function: yes"; under the prototype and the reviewer's shape A "yes" and "no"; under shape B "no" and "yes"; 12 bytes, 4 of state and 1 of workspace in all four. The reviewer found identical instructions against today's in 57 of 57 builds for A and in 51 of 57 for B, the six at `-O0` gaining three constructor frames. Q9. |
| 11 | 3, 3.1 | **Of 3.1's five refusals the prototype has four, and its fourth is narrower than the words.** 3: "This section is that prototype's shape, said in full." *Lead (`shapes`):* under the prototype's three generator files a `controls` that is not a list gets "5 errors", none of them catenae's, a list of a plain port "compiles", and a `generate` of two arguments that is not `noexcept`, beside a list, "compiles", so a holder written before controls compiles around it; under either of the reviewer's shapes each of the five is "1 error" with its own message. |
| 12 | 3.2, 4.7 | **Two forms the design writes do not compile.** 3.2: "`constexpr auto voice = name<lead>(emit{fm_saw{design}}); voice.process(...)`". 4.7: "`emit{phasor<float>{...}}` is a chain of one stage". `named` and `emit` are stages. Two reviewers. *Lead (`snippets`):* "chain(name<lead>(emit{...})) called with process: compiles"; each as written "does not compile: ... has no member named ‘process’". |
| 13 | 4.7, 3.1 | **`phasor` has no design type, and the skeleton's is not the design's.** 4.7: "Its design is a frequency and a starting phase, as an oscillator's." CAT-STAGE-014 asks a `design_type`, `design()` and `set_design()`, and CAT-STAGE-015 its setters. The skeleton's `phasor` has a constructor alone, a plain port, no `controls`, and with a frequency control no `generate_held`; only the free oscillators are generators there. 4.1's `controls` and 4.7's control port were first built in this audit, by the contract reviewer, and work: `chain(emit{phasor})` runs in place into a plain buffer, and that buffer restarts a synced oscillator. Three reviewers. |
| 14 | 2.3, 9 | **2.3 and section 9 omit places the work changes.** `docs/contracts/control.md`'s table of holders has no row for `emit` and `inject`, which the control design left "with the generators' part". `emit.h`'s card says "interleaved audio or a spectrum", and an `emit` of `phasor` has control ports. `PLAN.md` and the generator page say the library's own generators "are test signals". The order: `PLAN.md`'s D61 row has the amendment "in that work's fourth pull request", and O9 puts it ahead of the units' stages and `svf`'s cutoff. The control design says "Brandt gives the band-limited step that is placed at that fraction"; O1 chose otherwise. And "The trial's `vco` is removed" reaches `trial/README.md`, three files of `trial/taptools/`, `NOTICE.md`, the CG row, `CLAUDE.md` and `docs/design/svf.md`, with T8 and T14, which are the `vco`'s, still open. *Lead:* by reading, each at the line the reviewer gives. |
| 15 | 2.2, 4.4, 4.8 | **Four attributions.** The two-point residual of the band-limited ramp is not in the paper 2.2 cites for it: DAFx-16 says "A two-point version of the polyBLAMP function can be found in [21]. However, due to its superior performance, this work focuses solely on the four-point method", [21] being Esqueda, Välimäki and Bilbao, "Aliasing reduction in soft-clipping algorithms", Proc. EUSIPCO 2015, pp. 2059-2063, whose Table 1 has the design's two expressions. Nam, Välimäki, Abel and Smith is cited for nothing. 4.8 cites nothing for a synced sine, and Brandt's paper speaks of it ("Hard-synced sine, finally, has no Cn continuity. This approach cannot synthesize it exactly"); La Pastina and D'Angelo, "A general antialiasing method for sine hard sync", Proc. DAFx20in22, 2022, is on that case. All seven records are correct, and the reviewer gives each its pages. *Lead:* the two quoted sentences and the table are in the papers' texts as quoted. |
| 16 | 4.4, 4.5 | **The perceptual measure, applied.** 4.4: "it is a line below the fundamental that nothing masks (the measure of Välimäki, Pekonen and Nam, which the audit is asked to apply)". The paper's measure is "whether there is any aliasing above the maximum of the masking thresholds of the desired harmonic components and the hearing threshold", and its Table VIII, a saw at 44.1 kHz, has the two-point polynomial free of audible aliasing to a fundamental of 2135 Hz and the four-point B-spline to 7845 Hz. The numerics reviewer implemented it (7855 Hz for the four-point at 44.1 kHz, 1947 for the two-point). At 48 kHz: the two-point kernel has nothing audible at 111, 440 and 1760 Hz, its first audible line at a fundamental of 2031 Hz, and at 7041 Hz five, all below the fundamental; the four-point kernel's first is at 8552 Hz. The design's "largest below the fundamental", -50.0 dB at 5755 Hz, is 8 dB under the fundamental's masking: the audible ones are smaller lines at 1.3 to 4.5 kHz. The direction of the claim holds; the measure is not the one named, and the design quotes neither of the paper's figures for the kernel O1 chose. *Lead:* the table's two rows are in the paper's text; the implementation was not run again. Q5. |
| 17 | 4.4, 4.8, 7.2 | **One seed's largest is written as a limit, and "the amplitude exactly" covers less than its sentence.** 4.8's four figures and 4.4's "0.996 of the old one over 20,000 pairs" are one seed's: over twelve seeds of `host_check`'s own sweeps the first are 0.0021 to 0.0073, 0.015 to 0.031, 0.095 to 0.122 and 0.38 to 0.44, and the second 0.992 to 1.00. 4.4's sweep is "every frequency to half the rate either way ... under sync, and under both", and in `host_check` the sync source runs at 0 to 0.4 of the rate forwards, no control is at exactly 1 or -1, and each design is one call. The evidence reviewer searched wider, 30,000 designs in each of 16 rows, and found nothing past the amplitude, not reaching finding 2's case, but in `float` a pulse within about 1e-8 of a width of 0 or 1, by one rounding. *Lead (`step1`):* the one rounding, "+1.192e-07", also at a width of 0.5 under sync. |
| 18 | 4.6, 7.2 | **"Within 1.50e-09 ... and 6.91e-06" is four frequencies' figure, not a bound.** 4.6: "the skeleton's synced oscillator is within 1.50e-09 of itself running free in `double` and 6.91e-06 in `float`". An edge after a restart is displaced by a word of phase, the phasor's 256 words in `float`, so the two samples at an edge move by about the amplitude times 2 over the increment in words, and 512 over it in `float`. Two reviewers. *Lead (`phasor`):* over 8,192 frames a saw at `host_check`'s 0.0146728515625 differs by 2.79e-08 in `double` where 2 over the increment is 3.17e-08, and at 440 Hz of 48 kHz by 5.10e-08; in `float` at 55 Hz by 7.72e-05 and a pulse by 8.97e-05. A triangle and a sine stay within 1.5e-09 in `double` and 3.9e-07 in `float`. |
| 19 | 4.6 | **Dividing a run into calls changes the sign of a zero.** After a restart the loops leave "something for the next frame" even where it is +0, and a call that begins there does not add it, so -0 is written where one call writes +0. The harness compares bits. *Lead (`small`):* a sine at a frequency of 0 and a phase of half a cycle, restarted in its second frame: "one call writes -0 +0 +0 -0, a frame a call -0 +0 -0 -0 <- the bits differ"; 200,000 runs at random find no other difference in any shape. The reviewer's change at three sites leaves none in 1,000,000 runs a format and moves no line of `host_check`. |
| 20 | 4.6 | **A sync source within a word below 0 is not below 0.** 4.6: "A cycle began between them if m' < 0 <= m". The conversion drops the fraction toward zero. *Lead (`small`):* from a reset, "the source at -1e-09 and then 0.25: the first is the word -2, and the oscillator is restarted", and at -4e-10 "the word 0, and the oscillator is not restarted". The test is to be said on the words, or the conversion of a phase rounds down. |
| 21 | 4.4, 4.8 | **In a type without sync a straight shape's leftover outlives a sine.** The sine's loop takes what the frame before left only in a type that has sync. *Lead (`small`):* "the saw leaves +0.125000 for its next frame; after 100000 frames of a sine the state still holds +0.125000", and the next straight design's first frame gets it. 4.4 has the old design's last edge added to the new design's first frame. |
| 22 | 6 | **"At most 0.99 of a q15 step" holds only at the model's increments.** Those have 14 significant bits, so the 32-by-16 division is exact. *Lead (`fixed`):* "2403 x 2^16 + 0xFFFF saw 1.64 pulse 1.67", "0x8000FFFF >> 4 saw 2.00 pulse 2.00", "440 Hz of 48 kHz saw 1.11". The figure is about 2 steps, the fraction's "within two of its own steps" showing through; a triangle is within 0.22. The fixed-point milestone starts from that. |
| 23 | 4.4, 4.5 | **The droop's figures are at harmonics, not at the frequencies named.** "-0.29, -1.18, -3.23 and -5.17 dB near 5, 10, 16 and 20 kHz ... a Limit on the card" are harmonics 11, 22, 36 and 45 of the 440 Hz saw. At exactly those frequencies sinc^2 is -0.31, -1.26, -3.30 and -5.28 dB, and 4.5's droop column at 16 kHz -3.30, -6.60 and -0.80 where the design has -3.23, -6.47 and -0.79. A Limit is the formula's value at a stated frequency. |
| 24 | 5 | **The software-double probe compares unlike images.** "17 routines and 3,936 bytes of `.text` where the constant design has none and 260" reproduces. The double routines are 1,928 bytes in both run-time images; the oscillator's also holds the edges' search, the probe's `main` and two library routines that its constant image, a saw alone, does not. "17" counts the names a pattern matches, three of them entries of one body. A design made at run time costs a `float` image about 1.9 KB of software double, for the oscillator and for `tone` alike. |
| 25 | glossary | **The words.** "Kernel" has a row, "The inner loop a stage runs, written once and shared by the stages over it", and the design gives it a second fixed sense, how an edge is band-limited (`oscillator_kernel`), with no row among the four 2.3 promises. And a time is counted in frames: the design has "exact to the sample in time", "exact to the sample" and a column "Samples an edge touches". |
| 26 | 4.1, 4.7 | **Three things the traits and the type do not refuse or check.** A `Control` with a bit no control has is refused only by accident of the skeleton's overloads, in words about something else; `oscillator` wants an assertion of its own. The traits cannot tell the order of `controls` from the order of `generate`'s views, both being spans of the format, so the battery needs a test that gives each control by name and sees which parameter moved; the reviewer wrote one. And the name matters: the skeleton's `sketch::control` is ambiguous with `catenae::control<Stage, Unit>()` under two using-directives, which the design's `oscillator_control` is not. |

## Notes

| | Where | Note |
|---|---|---|
| 27 | 4.1 | The reason for the kernel parameter, "a parameter added to a template breaks every partial specialization written over it, and an enumerator breaks nothing", is wrong in both halves: a partial specialization over three parameters goes on compiling and silently does not match a type of the new kernel; an added parameter breaks a template template parameter on Clang 18 and a redeclaration; an added enumerator breaks a `switch` that names every enumerator, which the warning sets ask for. The choice can stand on the silent mismatch. |
| 28 | 3.2 | "Nothing ahead of an `emit` that heads a chain delays it, so the rule of where a control may enter ... holds there": the rule as built is that every stage ahead is frame-synchronous and of ratio 1, and delay is not in it (`delay<32> \| name<dst>(inject{g})` forms, with a latency before it of 32). The conclusion holds, a head having nothing ahead. |
| 29 | the library | `stage_traits` accepts a stage that declares `controls = control_list<>` and no `run` of any kind. It is of the contract as built, not of this design; shape A's `emit` declares such a list. |
| 30 | 4.6 | "-39.2 dB where a restart on the frame has -30.1": that column is the shape sampled with no kernel at all. With the oscillator's own edges by the kernel and only the restart on the frame the saw has -32.3, so the fractional restart buys 6.9 dB, not 9.1. |
| 31 | 4.2 | "the half that rounding adds is lost for an odd product": the sum is a tie and rounds to even, so the result is a word too high, not unchanged (wrong for 99,980 of 200,000 odd products). The conclusion stands. |
| 32 | 7.1 | The FM table depends on the modulator's phase: with a cosine the 440 Hz row is -37.9 dB where the sine gives the design's -41.3. |
| 33 | 4.1 | "one that is not finite is 0": in the skeleton only a frequency that is not a number is 0; an infinity is Nyquist (finding 6). |
| 34 | 4.6 | "a sync source at or above Nyquist is not seen": the skeleton's own phasor designed at half the rate is 2^31 - 1 words a frame and restarts a synced saw 99 times in 200 frames. |
| 35 | 4.6, 4.7 | "restarts in the same frame as an oscillator of the phasor's design wraps": not in the first frame, the sync source being taken at 0 before any frame. |
| 36 | 3.1 | A design set after a reset and before any frame: the held frames run at the old design's increment. |
| 37 | 4.6 | Step 3's "rounded toward zero": in `float` the part after the restart is more than that in 4,652,450 of 49,922,495 restarts, by up to 371 words; in `double` never more, and a word less in 1,712. |
| 38 | 4.5 | The four-point kernel before its clamp reaches 1.0333 at its second frame, a turn reaching before the first frame, and its first sample is up to a twelfth of the amplitude; from the fourth frame on, the amplitude exactly. The skeleton's `oscillator4` has no sine and no sync, so 4.5's frame rows are like for like and its `.text` is not. |
| 39 | 2.2 | "Section 4.4 measures it and does not take it": the kernels are measured and chosen in 4.5. |
| 40 | 4.5 | "the same idea one order up": the paper's orders are 2, 3 and 4, and the cubic B-spline is two up. |
| 41 | 4.1, 7.3 | "writes the same bits", of the loop chosen by shape, rests on a checksum of 400 samples. It holds over every frame: 2,000 designs of 2,048 frames, free, under each control and under both, both formats, none differs. |
| 42 | 4.5 | "of which the decimator is 431.2 and 66.4": the chain less two free saw frames at 48 kHz. The chain's saw passes 117 edges, not 234, so the decimator's part is 0.58 instructions low. |
| 43 | 4.2 | "Rounding ... costs a saw 6.0": the cost is measured, and in that workload the rounding never acts, the control being above 2^-8, as 4.2's own rule predicts; the two workloads print one checksum on every key. |
| 44 | 4.6 | "the fraction's bits from 6 up change neither (`sync`)" is run for a saw only. For a triangle and a pulse it holds, to 0.1 dB. |
| 45 | 4.4 | "exactly 1 over six runs under FM to 17 kHz of deviation": one run has 16.8 kHz and the others 0.44 to 3.5; the 1 is a pulse's flat top; `bound`'s 400 frequencies stop at 0.45 of the rate. |
| 46 | 6 | "its lines in q31 and in q15 are the `double` kernel's to a tenth of a dB" is true of the largest line and of the power, not of the largest line below the fundamental (a triangle in q15, -149.9 against -211.3). |
| 47 | 7.3 | `tone` with a design made at run time counts 1.0 less a frame than with a constant: a difference near one instruction a frame is code layout. |
| 48 | 3.3 | Whether the oscillator's card fits a header comment's budget of 60 lines, which holds until the control work's third step raises it, and so applies if the header lands first by O9: not settled by the design. |
| 49 | 8 | Numbers with no command: the 56 and 96 bytes by subtraction; 4.2's 94 to 188 Hz and its three steps, which check by hand; 109 and 6.8 frames an edge; "a tenth of the amplitude" at 1 kHz; the phasor's 12 and 15 bits "by the author's arithmetic", which a reviewer makes 12.8 and 15.2 and another 2^-13.2 and 2^-15.3; "sixteen lines", whose command is the control design's. |

## What held

**The contract in C++.** The second control audit's prototype applies cleanly to the contract
as pull request 83 built it, and with 3.1's refusals written out it builds on GCC 13 and Clang
18 at C++17, 20 and 23, at both check levels, under the repository's warning sets as errors. The
repository's own seven generator and control test files, 58 tests, pass over it. A generator
with no control costs nothing: eight functions over `emit`, `inject` and chains, before against
after, from `-O0` to `-Os` and for the M4F, the M33 and the M55, have identical instructions and
equal sections in 57 of 57 builds. A control reaches an `emit` by its name or its type; any
division into calls gives the same bits; a flush runs held; `inject` at a block of 5 over 133
frames takes two controls in any order; `emit{a} | inject{b}` works, each named; a controlled
`emit` sits inside `steady`. `parallel`, `planar_section`, `oversample`, `agc`'s weighting,
`feeding`, `fed_by` and `steady` after its block stage each refuse with the built message, in 24
cases and 144 builds. The repository's harness passes over an `emit` of the skeleton's
oscillator with a frequency control, a sync source's phase and both, in four shapes, but for
finding 1. "A third control is then one more enumerator and no change to a type already
written": the same 136 symbols and 5,780 lines of disassembly. D49 holds of the skeleton's
state. `oscillator_design` with a setter for each member is an aggregate of 40 bytes and a
constant expression.

**The numerics.** 4.4's residuals equal a numerical convolution to 2.1e-12, and a turn on a
frame's boundary is a sixth of it. In exact rationals the kernel less its definition is exactly
0 and no sample passes 1, for a saw, pulses to a word of width, a triangle and a blend, at
small, wide and Nyquist increments, free and under sync with the restart unrounded. 4.5's rows
for no kernel, the two-point and the four-point at 48 and 96 kHz reproduce to 0.1 dB by FFT and
by the folded response, and the table kernels' lines exactly. 7.1's sync column reproduces
exactly, the restart rule equals the true event in 400,000 cases, and a frame has at most five
corrections. The FM table agrees with a reference of the reviewer's own, the Fourier series from
the jumps. 4.2's arithmetic and 4.7's phasor figures hold.

**The skeleton.** 190,263,426 samples free and under FM against a quadrature in long double:
within 7.590e-16 of the amplitude in `double`, and before the clamp nothing past it, at most one
rounding in `float`. The written output is never outside the amplitude and never not finite in
3,000,000 runs a format. In 1,000,000 runs a format: a reset, the held form after any frame
against the controls repeating, a frequency control that does not move against the type without
it, the channels, the loops chosen against the one loop, and a design set between calls, each
with no failure. The conversions agree with 4.2's rule on every one of the 2^32 `float` values.
The sine is `tone` inside the shared range. The phasor is never 1 in `float` over all 2^32
words. The four-point kernel is the shape through the cubic B-spline a frame late. The
sanitizers report nothing but finding 9.

**Conformance.** Section 1's rows against the control design; the sixteen lines of 8.3's grep;
no answer of O1 to O15 contradicted by the body; the sizes; `tone_f32`'s 42.04; T2, T3 and T7 as
cited; all seven citations' records; and the rule of the words for the synced pair, of which a
search of the design, its sketch, the control design and the contract pages finds no use of the
older two.

**The evidence.** `model.py` whole, `host_check` line for line, and every row of `table.py`.
The M4F, the M33, the M55 and Hexagon built from scratch and counted: all 42 scenarios' mean,
worst call, checksum and `.text` equal the committed files. The workloads are what they are said
to be. The README's tool versions are the machine's.

## Not checked

MSVC, for anything: the member template of shape A, the bases of shape B and "fires alone" are
where it may differ, and section 10's second stop stands untried. AppleClang, arm64 and
Hexagon's clang for the contract. The M4 without an FPU was not counted again. Section 10's
first, second and fourth stops cannot be tried on a sketch; for the fourth there are 20
checksums equal on five keys and one host's two compilers. The repository's whole battery over
the amended headers, beyond seven files. Whether a fixed-point oscillator needs saturation
inside once finding 2 is mended: a reviewer measured 7e-10 left in `double` at increments of 16
words or fewer, and the skeleton has no fixed-point path. A proof of finding 3's closed form as
a bound: it is derived for one case and two searches stay under it. The lead did not run finding
16's implementation, finding 24's symbols, or the notes. Stilson and Smith's own text. A
published source for the turn where the increment changes under FM. The minimum-phase kernels'
largest samples. Why the reviewer's two-point figure by the paper's measure is 1947 Hz at 44.1
kHz where the paper has 2135. `wscript`.

## What is the maintainer's

Each with the lead's recommendation. None is acted on in this change.

| | Choice | Recommended |
|---|---|---|
| Q1 | **Where a controlled generator rests** (1). | It rests where the control's conversion of its rest value puts it: `reset` takes the increment of `S(2f)` as a control would. The held form from a reset is then `generate` with that value repeating by construction, CAT-STAGE-021 and the harness's check stand as built, and a `phasor` with a frequency control does the same. The price is stated on the card: a controlled oscillator left alone is not the free oscillator of its design bit for bit, being up to a word from it in `double` and up to 64 words, 0.7 mHz at 48 kHz, in `float`. The other way states the held form in increments and gives the oscillator an exception in a contract decided this week. |
| Q2 | **The part of a restarted frame before its restart, and the third stop** (2). | An edge's fraction is held to 1, as the integer kernel holds its own: the edge is then at the frame's start at the earliest, which is where it is. 4.4's "exactly" becomes within the last rounding, with what stays at increments of 16 words or fewer measured after the change; `host_check` and the model's `bound` gain designs that begin on an edge and run backwards; the fixed-point sentence waits for that milestone. The stop stays as worded and is tried again on the mended skeleton before the design is decided. |
| Q3 | **A synced sine's restart** (3). It bears on O5. | The step and the slope, as designed: the slope is what buys up to 11 dB at low ratios. The card states the closed form as its Limit, sqrt(1 + (pi c)^2 / 9) - 1 of the amplitude before the clamp with every frequency within c of Nyquist, 0.45 at worst, and that a design of phase 0 passes nothing within half of Nyquist; 4.8's reason is rewritten. The other way corrects the step alone, for 0.14 at worst and the lines of 4.8's fifth column. |
| Q4 | **The sixth stop's words** (4). | The stop is reworded to what it was for: a frame no edge touches dearer than `tone`'s, which the counts do not show. What an edge costs is a number of its own on the card and in the guide, 63.0 instructions for a saw and 87.4 for a pulse on the M4F, with the frequency at which a shape passes `tone`. A triangle is counted at 7040 Hz. |
| Q5 | **Fewer aliases: what the card says, and what O1 and O2 stand on** (5, 16). | O1 and O2 stand: the two-point kernel, and the card naming twice the rate. The card's chain is `emit{oscillator} \| down2`, with the largest sample it leaves as a Limit (1.13 for a saw and 1.34 for a pulse) and `iir_down2` beside it as the cheaper, with its own (1.35 and 1.79) and its phase; the model's row is replaced by the chain's. 4.5 drops the amplitude from what it counts against a table. The card states the paper's figure for the kernel chosen, free of audible aliasing to a fundamental of about 2 kHz, and the four-point's, about 8 kHz, and the later kernel's part weighs the four-point polynomial beside the table with them. |
| Q6 | **A design's frequency at and past a half** (6). | `tone`'s conversion itself, one in the library: modulo 1, a tie rounded up, and 0 for what is not finite. The free sine is then `tone` at every design and the requirement needs no range. A control still clamps at Nyquist, by S32. The other way keeps 4.1's clamp and gives the requirement its WHEN, strictly inside a half. |
| Q7 | **What the skeleton led to, kept or changed** (7). | Each kept, and listed in section 8: the state's fifth word; the clamp on the frames something touched, kept for the straight shapes after Q2 for a design set between calls; the part after a restart held to the increment; the loop chosen by the shape once a call, with its rows under sync counted; a design set between calls as a bare change, its first frame cut by the clamp. |
| Q8 | **Values out of range or not numbers that O7 did not reach** (8, 9). | A phase control out of range wraps, as S16 has a phase, said in the body as that unit's rule beside S32; one that is not finite is the range's lowest. A design's width that is not a number is the range's lowest, as S32 has a control, so that the later width control and the design agree. A negative amplitude inverts the shape, as `tone`'s does. |
| Q9 | **The shape of `emit` and `inject`** (10, 11). | Shape B: `run` from a base chosen by the generator's list. 3.2's sentence is then true as written, no member is chosen by `enable_if`, which bears on the second stop, and a no-control `emit` has no `controls`. MSVC is the first thing its pull request's CI shows. Either way 3.1's five refusals are written as the reviewer's shapes have them. |
| Q10 | **Section 8's three that the audit tried** (24, 26, 43). | As the draft has them. The conversion drops its fraction: it agreed with 4.2's rule on every `float`. The design's members stay `double`, the card saying a design made at run time costs a `float` image about 1.9 KB. No enumerator for a union of controls, and an assertion that refuses a bit no control has. |
| Q11 | **The trial's `vco`, T8 and T14** (14). | T8 and T14 are decided, or said to be closed by this work, before the pull request that removes the `vco`: its figures and its `vco_params` are what they are about. |

The rest are corrections the design document owes without a choice: `phasor`'s design type, its
held form and its control port in the skeleton (13); the two forms as they compile (12); 2.3's
and section 9's rows, and the order O9 gave written into the plan's rows (14); the attributions
and the pages (15); the figures said as what they are, a largest found over stated seeds or a
derived value (17, 18, 22, 23); the zero's sign (19); the sync source's test on the words (20);
the leftover a sine leaves (21); the probe's sentence (24); the glossary's row and the frames
(25); the assertion, the order's test and the name (26); and the notes (27 to 49).

## What this does to the plan

The pull requests of section 9 stand, in their order. The first cannot start from 3.1 and 3.2 as
written: Q9 is chosen first, and Q1 before the generator page's sentence on the held form and
the harness's rest signal are written. The oscillator's cannot start from 4.4 and 4.6 as
written: the skeleton and the model are mended by Q2, `host_check` widened as finding 17 asks,
and the third stop tried again; Q3, Q6 and Q8 are decided before its card. Of section 10's
stops, the third is met by the skeleton as audited and the sixth as it is worded; both are
reported here, and the list is rewritten with the document (Q2, Q4). The counts stand as they
are, a triangle at 7040 Hz and the chosen loop under sync being added. Nothing here touches the
two milestones of `f6d0ffd`, but two findings bear on them: the fixed-point milestone starts
from about 2 q15 steps and not 0.99 (22), and from Q2's answer; and phase modulation's design
inherits Q8's rule for a phase. A response file says what was done for each finding once the
maintainer has chosen, and the decision follows that.
