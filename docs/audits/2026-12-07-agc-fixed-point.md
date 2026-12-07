# Audit of the integer method of `agc`

<!-- Copyright 2026 Timothy Place -->

2026-12-07. The integer method proposed for `agc<S, Ch, Weighting>` in q15, q31 and Q4.27
(`docs/designs/agc.md` at `73cdb81`: section 9 from "The integer method, as proposed" to
section 10, and section 13's four open choices, F-A to F-D), with its model
(`docs/sketches/agc/fixed_model.cpp`, `fixed_measure.sh`, `fixed_model.txt`), was read by four
independent reviewers, each through one lens, none given the author's reasoning, and each
required to verify a claim before reporting it. The maintainer had asked for this audit before
the third pull request is built. The lead then reproduced the findings of the method in
sections of the model, `rest`, `floor`, `edges`, `bounds`, `exp2`, `highpass` and
`workspace`, so each number below that is the lead's is printed by
`docs/sketches/agc/fixed_measure.sh` at the commit that adds this file. Those sections add an
alternative where a finding proposes one (the power floored once), and change nothing the
audit read. Paths under the session's scratch directory do not survive it.

This file is the record. What was done about it is `2026-12-07-agc-fixed-point-response.md`.

## Result

28 findings. The method is sound and can be built once the findings are taken up and F-A to
F-D decided: one reviewer's own reading of section 9 agreed with the model bit for bit on
108 million frames of 1800 random designs, with no undefined behaviour; another's stage moved
on the frames `agc<double>` moved on in 86 runs, its gain within 7.4e-6 dB, nearer double
than `float` is; a third built it in the library's headers, where it passed the generic
harness and matched the model bit for bit. What is wrong is at its edges, in what the design
says of it, and in one recommendation.

| Severity | Count | Meaning |
|---|---:|---|
| major | 3 | the design is wrong, would not pass its own checks as written, or would misbehave for a user |
| minor | 15 | a real point with a small fix or a narrow reach |
| note | 10 | recorded so the record is whole; no action owed |

The five that matter most:

1. **Requirement 012's fixed-point form is false** (finding 1). Its means clause, "1.02 tau ln
   v", is exceeded at any mean under about 10^12 units, and its gain clause, carried from
   `float`, by 277 frames at the least gate. Both have bounds that hold, proven and measured.
2. **The outline of the requirements in fixed point is wrong in kind** (finding 14). Three of
   the float requirements it would carry are false of the integers as worded, eight that need
   a fixed-point form are not named, and two are missing. One rule mends most of it: in fixed
   point a time is the time its step runs.
3. **F-A's recommendation rests on a misreading** (finding 15). D-F, as chosen, refuses a step
   that is 0 or subnormal; so does every format of the dynamics family and the model itself.
   Holding a step at 1 would make fixed point the one path that runs a time it was not asked.
4. **The power is floored a channel at a time** (finding 2). Sixteen channels each under one
   unit, summed above a gate `make()` accepts, never open it.
5. **`make()`'s edges are not the integers'** (findings 8 to 11). A gate of half a unit is made
   at one, 3 dB above what was asked; a gate above the power's range is not refused, and from
   +36 dB its conversion is undefined; a weight a little under 4 rounds to 65536, which a
   uint16 holds as 0; and nothing says what `from_table()` refuses, where a target that is not
   checked overflows.

What the lead ran, on GCC 13.3, contraction off:

```text
docs/sketches/agc/fixed_measure.sh rest
  tau  480, v       2:     721 frames, 2.1670 of tau ln v; the float card's    4392, tau_q (ln v + 1) + 3     816
  tau  480, v   1e+06:    6910 frames, 1.0420 of tau ln v; the float card's   10690, tau_q (ln v + 1) + 3    7114
  tau  480, v 4.5e+10:   12053 frames, 1.0237 of tau ln v; the float card's   15833, tau_q (ln v + 1) + 3   12257
  gate 45035996274 units: frames past the float card's bound at worst   -1, past tau_q ln(q / (gate - 1))   +0
  gate          45 units: frames past the float card's bound at worst   +5, past tau_q ln(q / (gate - 1))   -5
  gate          10 units: frames past the float card's bound at worst  +24, past tau_q ln(q / (gate - 1))  -26
  gate           1 units: frames past the float card's bound at worst +277, past tau_q (ln q + 1) + 3    -205

docs/sketches/agc/fixed_measure.sh floor
  Ch 16 at -150 dB each (-138.0 dB summed), gate -140 dB (3 units): the gain moved on      0 frames a channel at a time,
        469762 once, double's 470666; the mean over the last 8 s against double's    -inf dB and -0.52 dB

docs/sketches/agc/fixed_measure.sh bounds
  releases 149990 to 150010 in quarters: at worst +1.34e-04 dB by the time asked (at 150007.75), +2.07e-08 by tau_q (at 149990.00)

docs/sketches/agc/fixed_measure.sh highpass
  noise at +6 dB RMS, clipped at the converter : in q31 32970 samples at the word, its error  -24.9 dB; in Q4.27 at most
        1.423 full scales, its error -140.3 dB
```

tau_q is the time a step in Q0.32 runs, -1 / ln(1 - a / 2^32). The reviewers' own numbers for
the same things differ from these in the last digit or two, their signals being their own;
none differs in what it shows.

## Reviewers

| Lens | What it did | Findings |
|---|---|---:|
| 1. The method as integer arithmetic | Section 9 written again from its table and compared with the model on 1800 random designs over 1 to 16 channels and every format, designs set between frames, 108 million frames under UBSan; the power's widths, the one-pole and the gain's step against 128-bit arithmetic, the log and the exp over their domains, and `make()`'s edges attacked | 15 |
| 2. What a user hears | Section 9 written again as a stage and run beside the library's `agc<double>` and `agc<float>` on speech-like signals, rooms, a cough, onsets, a redesign, long releases and K-weighted programme in four materials at four levels; both of F-C's strips through the library's limiter | 5 |
| 3. Fit with the library | A prototype in the library's headers with F-D (a)'s numbers: clean under the strict warning sets at C++17, 20 and 23 on GCC and Clang and at the audit level, the generic harness in six configurations, bit for bit with the model, the library's scripts and clang-tidy; linked, gated and counted on the M4F and M33 under QEMU | 12 |
| 4. Requirements, plan, choices and the record | Section 9's outline read against each of CAT-AGC-001 to 041 and DESIGN-001 to 005 with programs over the model; section 12 against what the first two pull requests did; F-A to F-D against D-F, the family and the plan; every quoted number run again | 15 |

Where two lenses found one thing it is one finding below, with each named. "Lead" after the
lenses means the lead reproduced it in the model.

## Findings

### The method

**1. Major. Requirement 012's fixed-point form is false in both its clauses.** (Lenses 1, 4;
lead.) Section 9 carries 012 as "the means exactly 0 within 1.02 tau ln v frames" and the
float card's gain clause, ceil(gate_frames ln(q / gate)). In silence a mean with its carry,
Y = y 2^32 + r, falls by a y each frame, and its last units each take about tau / y frames, so
it reaches 0 after about tau (ln v + 0.58): 2.17 tau ln v from 2 units, 1.04 from 10^6, 1.024
from 4.5e10 (`rest`); no constant times tau ln v is a bound. The gain clause is passed by 5
frames at a gate of 45 units, 24 at 10, 277 at 1 (`rest`; lens 4: from -140 dB down). Both
have bounds that hold, from Y' <= rho Y + a with rho = 1 - a / 2^32: each mean is 0 within
tau_q (ln v + 1) + 3 frames, v in units, which the float card's tau (44.5 + ln v), v in full
scale squared, contains while tau_q is near tau; and the gain moves on at most
tau_q ln(q / (gate - 1)) frames at a gate of 2 units or more, tau_q (ln q + 1) + 3 at one
unit. Neither is passed on any row of `rest`.

**2. Minor. The power is floored a channel at a time.** (Lens 1; lead.) Each channel's
product is shifted and floored before the sum, so a channel under one unit adds nothing.
Sixteen channels of noise in Q4.27 at -150 dB each, -138 dB summed, under a gate at -140 dB
that `make()` accepts (3 units), never move the gain; double's moves on 470666 frames. At
-145 dB each the mean reads 2.13 dB low (`floor`). Summing the two halves of every product
first and shifting once is floor(sum / 2^s) exactly while s <= 32, costs a shift less a
channel, and moves on 469762 frames, the mean 0.52 dB low.

**3. Minor. Near the power's least unit the level is coarse, and only the gate's rounding is
stated.** (Lens 2; lead.) Floored once, a mean of u units reads low by at most one unit a
frame. Lens 2 measured the settled gain on steady noise against `agc<double>`'s, averaged over
30 s, within 0.001 dB at -130 dB and one channel, 0.011 at -140 and 0.33 at -150 (at worst
0.006, 0.055 and 0.35); the model's mean at -150 dB reads 0.33 dB low at two channels and 0.13
at one (`floor`). It reaches a caller whose target is at or below about -106 dB at one
channel, 3 dB higher for each doubling of channels. The card should state it as a bound in
units, beside the gate's.

**4. Minor. Nothing bounds the channel count.** (Lens 1.) `port` takes any Ch of 1 or more.
p < 2^62 holds at every Ch, but s = 16 + ceil(log2 Ch) passes 32 at 65537 channels, where the
power's shift by 32 - s is negative; summed once (finding 2), the low half's sum leaves 64
bits there too. The least gate rises 3 dB a doubling, -108.4 dB at 65536. A `static_assert`
on Ch <= 65536, or a smaller bound stated, settles it.

**5. Minor. A Q4.27 input has no headroom for the weighting.** (Lenses 1, 3.) "Four bits of
headroom hold K-weighting's shelf" is true of a q15 or q31 input, whose copy is within full
scale. A Q4.27 input is its own copy: above about 10 full scales K-weighting in Q4.27
under-reads a high frequency, by 0.27 dB at 11 full scales and 10 kHz, 1.6 at 14 and 2.5 at
16 (lens 3, `biquad<q4_27, 1, 2>` of `k_weighting_design` at 48 kHz against double, either
overflow; lens 1 the same within 0.1 dB). The card should state it as a limit of kind Limit.

**6. Note. "The gain moves on the same frames as double's" is measured, not guaranteed.**
(Lenses 1, 2, 4.) Lenses 1 and 4 compared frame by frame on the model's signals and found no
difference. Lens 2 found one frame more in q15 and one fewer in q31 on K-weighted dialogue,
and at the gate's edge a copy rounded half up reads the two signs of one amplitude as
different powers (50 of 100 frames), at worst 5.3e-5 dB of gain. The battery should record
the counts it measures and pin none, and test the gate's edge in the integer's own units.

**7. Note. The model's arithmetic is not yet the library's.** (Lens 1.) It shifts signed
values right with `>>`, which the library writes as `shift_right` (`scripts/check_shifts.py`);
k (d - g) must be widened to 64 bits before the product, as the model does; and at a time of 0
the integer keeps its carry where `float` drops it, one unit of Q8.24 at most.

### What `make()` refuses, and the limits

**8. Minor. The least gate is misstated by 3 dB.** (Lenses 1, 3, 4; lead.) Rounded to
nearest, half a unit rounds to one, so `make()` accepts gates down to -159.55 dB less the
reference at one channel, -156.54 at two and -147.50 at sixteen, not the -156.5, -153.5 and
-144.5 section 9 quotes (those are one unit), and makes a gate between half a unit and one at
one unit, up to 3.01 dB above what was asked (`edges`). "At least 1" in the method's table
reads as a clamp, the table of refusals as a refusal. Refusing below one whole unit before
rounding makes the quoted figures true, and the worst rounding then is 1.76 dB, a gate of
1.4999 units made at 1.

**9. Minor. No upper bound on the gate.** (Lenses 1, 3, 4; lead.) The power is below 2^62,
so a gate of 2^62 units or more never opens: +30.10 dB less the reference at one channel,
+33.11 at two, +42.14 at sixteen (`edges`). Section 9 has no row for it; the model refuses
it silently; `float` makes gates to +200 dB; and from 2^64 units, +36.12 dB at one channel,
the conversion of the gate to uint64 is undefined. Either refusing it or holding it at 2^62,
a gate no power reaches, is consistent; the table must say which.

**10. Minor. A weight's refusals test the value, not the word.** (Lenses 1, 3, 4; lead.) A
weight from 4 - 2^-15 up to 4 rounds to 65536 in Q2.14, passes "4 or more", and a uint16
holds it as 0, so that channel drops out of the level (`edges`). A weight of exactly 2^-15
rounds to 0 under `nearbyint`, which rounds half to even, and is refused, though section 9
refuses only below 2^-15; the family rounds half away from 0 (`llround`,
CAT-DYNAMICS-DESIGN-004). Each refusal should be worded on the rounded word, and the rule of
rounding named. The most gain is refused on its word already (`edges`: 24.0823995 dB rounds
to 4 bits and is refused), which the table should say.

**11. Minor. What `from_table()` refuses in fixed point is not said.** (Lenses 1, 3, 4.)
CAT-AGC-DESIGN-005 is in `float`'s terms. Unchecked, a target near the int32's end overflows
target - L (lens 1, UBSan at the model's line 284), a most gain of 4 bits or more leaves
`exp2_q4_27`'s domain, and a gate of 0 lets the log see 0. The family checks each fixed field
(`valid_fixed`, `dynamics_design.h`); lens 3's prototype checked the target with
`fixed_level`, the most gain in [0, 4 bits), the least in [-`k_dynamics_fixed_bound`, 0], the
gate in [1, 2^62) and the weights not all 0, and passed the harness. The model never reads its
own `ok`, so its `limits` row measures no status.

**12. Minor. The limits are quoted at points, not as bounds.** (Lenses 1, 4; lead.) "Within
0.004 dB from -130 dB up" is 0.0048 dB at one channel and 0.0096 at two; "0.5 dB at -150" is
0.97 dB at two channels (`edges`). The bound of a gate of u units rounded to nearest is
-10 log10(1 - 1 / (2u)) dB, which no sweep passes (`edges`; the lenses wrote
10 log10(1 + 1 / (2u)), the bound of rounding up alone). The gain applied is within half a
unit of Q4.27, not the "0.014 dB at -120, 0.5 at -150": from -150 dB down that is up to
-2.56 and +5.44 dB, and 6.02 dB in the last band before 0 (`exp2`; lens 1). `exp2_q4_27` is
within 3.24e-6 dB of the gain over every value from -40 dB to the most (`exp2`), not 1.9e-6.
And a weight between 2^-15 and 2^-14 is rounded by up to 3 dB (lens 4), which is not stated.

**13. Minor. The clipping limit understates what clips, and leaves Q4.27 out.** (Lens 2; lens
4's note on its form.) In q15 and q31 a leveler's output clips where `agc<double>` writes past
the word: after a step from -46 to -6 dB RMS, 7695 samples in runs up to 74, up to 22.7 dB
past the word, the last 0.27 s after the step; in section 5's cough, 4495 of 7200 samples.
In Q4.27 an input above full scale saturates at 16: 459, 1718 and 3863 samples after steps to
0, +6 and +12 dB RMS. The card should bound it (every format saturates at its word, past which
the excess is at most the most gain over the input's peak, for as long as an onset's
overshoot lasts), and state the Q4.27 promise (within full scale in, never 16 out) as its own
requirement of kind Promise, apart from the limit (`conventions.md`).

### The requirements

**14. Major. The outline of the requirements in fixed point misclassifies them.** (Lenses 1,
4; lead for 015 to 017.) Section 9 says each requirement that names arithmetic gets a
fixed-point form and the rest stand. Of those it would carry as they stand, three are false
of the integers as worded: 009, the output "multiplied by exp(g)", where it is `exp2_q4_27`
of bits, rounded half up and saturated; 015, "within 1e-6 of the distance", which is 3.5e-6
toward 0.1 dB (one unit of Q8.24) and 7.6e-5 at a release of 2.88 million frames; 017, "within
1e-5 dB", passed by 1.34e-4 dB at a release of 150007.75 (`bounds`). Against tau_q, the time
the step runs, 015 holds within one unit of Q8.24 and 017 within 2.1e-8 dB, and 016 within one
unit of the power (`bounds`). Eight that need a fixed-point form are not named: 004, 013, 016,
018, 024, 039's WHEN, DESIGN-001 and DESIGN-005. The fixed-point forms of 021 and 022 are
missing, and 033 to 038 and 041 are not said either way. And the float requirements whose THEN
is false in fixed point need their WHEN narrowed to `float` and `double`: 001 to 006, 009,
012, DESIGN-001, 003 and 005.

### The choices

**15. Major. F-A's recommendation misreads D-F and goes against the family's rule.** (Lenses
3, 4; lens 1 in part.) F-A (a) is recommended so that fixed point, "like `float` under D-F,
refuses no time for being long". D-F's chosen option says "`make()` still refuses a step that
is 0 or subnormal in S", as CAT-AGC-DESIGN-003 does; the family refuses "a time constant whose
coefficient rounds to 1 in S" in every format (`pole_q0_31`); and the model refuses a step of
0. Lens 3 measured `agc<float>` made at a release of 1e37 frames and refused at 1e38, the
compressor in q31 made at 4e9 and refused at 5e9. Under (a), fixed point alone would run a
time it was not asked, a release of 10^12 frames 99.6% short, and section 9 would treat
"rounds to 0" two ways, refusing a weight and a gate and holding a step. (b) is the rule the
library keeps. F-A also mixes measures: "49% at 8.5e9" is that time's actual error, beside
"up to tau / 2^33" for the others, which at 8.5e9 is 99%. Under (a) the step held would be
2^32 - 1 in the field, not 1 (lens 1).

**16. Minor. F-B leaves out its costs and an option.** (Lens 4; lead.) (a)'s reason, "a gate
is where the caller puts it", fails at its own bound: a gate there is made up to 3.01 dB
above it (finding 8). Neither option keeps 012 as carried (finding 1). And a third option is
missing: refuse below one whole unit (finding 8), or round the gate up, which never opens
below the gate asked.

**17. Minor. F-C (a) is right, but leaves out the high-pass, the family's precedent and its
rows.** (Lenses 2, 4; lead.) The microphone's strip high-passes its audio ahead of the
leveler. Written as F-C (a) reads, the high-pass stays in q31 ahead of the conversion and
saturates at its word wherever its input reaches full scale: on noise clipped at the
converter 32970 samples of 96000, its error against double -24.9 dB, where in Q4.27 after the
conversion it reaches 1.42 full scales and its error is -140.3 dB (`highpass`; lens 2, on a
clipped talker, -26.4 dB in the strip against -80.9). (a) should read
`convert<q31, q4_27, 1> | biquad<q4_27, 1, 1> | agc<q4_27, 1> | limiter<q4_27, 1, 48> |
convert<q4_27, q31, 1>`. Lens 2 measured (a) so within -77 dB of the `float` strip, and (b)
as hard clipping 3 to 7 dB louder than it while it lasts; neither passes the ceiling. F-C
leaves out that the dynamics example already runs a q31 compressor with 6 dB of make-up into
a q31 limiter (`examples/dynamics_tables.h`), saturating as (b) would; and under (a) the
ratchet's and the probe's `agc_q31` rows of section 12 are of `agc<q4_27>`.

**18. Note. F-D (a) is the consistent choice, its precedent only in part.** (Lenses 3, 4.) The
family's fixed-point numbers keep the float names (`attack`, `release`) for a coefficient, so
three spellings would stand for the one quantity; a missing option keeps the float names and
holds the step itself in a uint32, 0 for 2^32. Q0.32 in place of the family's Q0.31 is right
(the bit halves a time's error at the same cost) and its reason is not written. F-D (a)'s
member order differs from `float`'s and gains nothing: in `float`'s order the struct is the
same 48 bytes.

### The surface and the work

**19. Minor. The first pull request's fixed-point workspace holds tags, not samples.** (Lens
3; lead.) Its weighted copy is `std::array<agc_detector_sample_t<S>, Block * Ch>`, and in
fixed point that is the empty tag `q4_27`: `agc<q31, 2, biquad<q4_27, 2, 2>>`'s workspace is
129 bytes, its copy 128 bytes for 128 samples, where `float`'s is 516 (`workspace`). Section
9 replaces the state and says nothing of the workspace. The copy should be `storage_t` of the
detector's sample, and the card's Workspace row and CAT-AGC-024 carry the size.

**20. Minor. A weighting that does not run in place cannot run in fixed point.** (Lens 3.)
Section 8 says a weighting "need not run in place: it is run from the input into the
workspace". In fixed point the input is in S's word and the weighting reads Q4.27, so the copy
must exist before the weighting runs, and with one block the weighting can only run over it in
place. `mix`, `convert`, `resample`, `fft_fir` and seven other stages do not; `agc<float, 2,
mix<float, 2, 2>>` compiles today. A second block (1024 bytes at two channels and 64 frames)
or a `static_assert` with one message settles it; the Workspace row and CAT-AGC-011 say which.
For S = q4_27 the input is the copy and neither is needed.

**21. Minor. Section 12's third pull request leaves things out.** (Lens 4.) The compile-fail
case `agc_fixed_point_run.cpp` and its control, the only citation of 031, which section 9
withdraws, so the trace fails until they go; the glossary's *carry* row; the Leveling page's
"Fixed point does not run yet", which D53's agent rewrites; the fixed probe set and its link
gate, as `dynamics_fixed` has, and the fixed designer's row; the C ABI's rows and the
notebook's section, as `capi/dynamics.cpp` has q31 rows; which image the battery goes in,
given the M55's 2 MB; `CLAUDE.md`; and PLAN.md's D59, "Nothing is open".

**22. Note. The cost on Cortex-M.** (Lens 3.) Neither image has a library call for 64-bit
arithmetic, a software double or the maths library, and the link-stage gate passes. Per stereo
frame over 64-frame calls (QEMU, M4F and M33 within 2): `agc<q31, 2>` 160 instructions under
the gate and 392 while the gain moves, `compressor<q31, 2>` 261. Of the 392: `log2_q8_24` 75,
the gain's step 71, `exp2_q4_27` 68, the two one-poles 44, `leading_zeros` twice 44. The second
`leading_zeros` is inside `log2_q8_24`, over 32 bits the 64-bit search has already
normalised; an entry for a normalised word would save 22.

**23. Note. Sizes against the C ABI.** (Lens 3.) The state of `agc<q31, 2>` is 40 bytes,
alignment 8 (the first pull request's 20, 4), its configuration 48 (`float`'s 40); weighted by
two stereo sections, state 136, configuration 128, workspace 516. Each within the ABI's
capacity and its alignment of 16. The leveling section's readers write `applied` into a
`float`; in fixed point it is Q4.27 and wants 2^-27.

**24. Note. The fixed-point `run` in one function scored 29 against clang-tidy's cognitive
complexity ceiling of 25** (lens 3); with the weighting in a function of its own it is clean.

**25. Note. The copy is `convert<S, q4_27>`'s bits.** (Lens 3.) Of a million copies each in
q31 and q15 none differs from the conversion, so the stage can name it so.

**26. Note. `reset` asserts too.** (Lens 4.) Section 9 says `run`, `make()` and `from_table()`
each assert in the first pull request; `agc.h` and CAT-AGC-031 add `reset`.

**27. Note. The sketch's README.** (Lens 4.) "Rest" is used in two senses; "the same digits
under any library" overstates where a signal calls `pow` or `sin`; the widths row says 1 to 16
channels and runs six counts; the synthetic speech's paragraph follows the fixed model's
table; the double reference has none of the float equations' rests under 2^-64.

**28. Note. q31's output beside double is not quoted.** (Lens 1.) Section 9 quotes q15's on the
microphone's steps and Q4.27's on the programme's; q31's is 282.84 of its LSB on the first
(-137.6 dB of full scale) and 666.49 on the second (-130.2 dB, about Q4.27's).

## Checked and found sound

- The method bit for bit: the model against an independent reading of section 9 on 108 million
  frames, 48 million of them moving the gain, designs set between frames, under UBSan; 15.5
  million frames at the edges. The power below 2^62 at every channel count, its two halves
  exact while s <= 32. The complement forms equal 128-bit arithmetic; the gain's step never
  passes what it moves toward and always arrives. `log2_q8_24` within 6.04e-8 bits over every
  mantissa, `exp2_q4_27` monotone, the gain applied at g = 0 the input bit for bit. (Lens 1.)
- What is heard: the gain moved on `agc<double>`'s frames in 86 runs, within 7.4e-6 dB;
  syllables' level out to 0.001 dB; a design set mid-stream equal to four decimals; K-weighted
  stereo in four materials at four levels in three formats, integrated loudness to 1e-4 LU.
  (Lens 2.)
- The surface: clean at C++17, 20 and 23 under GCC and Clang at both check levels; the harness
  in six configurations; `check_shifts.py`, `check_naming.py`, `check_layout.py` and
  clang-tidy; rest as CAT-AGC-008 says, with `reset` and not `rests_at_zero`; the most gain's
  bound the family's; F-C (a)'s strip forms, 872 bytes of state. (Lens 3.)
- The record: `fixed_measure.sh` reproduces bit for bit; every quoted number appears as quoted
  but those of findings 12 and 15; the first audit's findings 12, 13, 14, 15 and 17 and the
  second's 22 met; 007, 008, 010, 011, 019, 020, 023, 025 to 030 and 032 stand. (Lens 4.)

## Not checked

Listening, and recordings. Hexagon, MSVC and the M55. Instruction counts on the M4 without an
FPU. `make()`'s cost and stack on a target. The stage in the CMake and waf builds, the trace
and a C ABI section built for it. K-weighting in Q4.27 at rates other than 48 kHz. q15
strips, the programme's strip through a fixed-point limiter, more than two channels with
unequal weights. Requirements 033 to 038 and 041 in fixed point.

## What the lead proposes

1. **Fix what needs no decision** (findings 1 to 14, 17, 19 to 21), in the design and the
   model: 012 with the bounds of finding 1; the power floored once; Ch bounded; the Q4.27
   input's headroom stated; `make()`'s refusals worded on the rounded word, half away from 0,
   with the gate's top and the table's checks; the limits as bounds; the clipping bounded and
   its promise apart; the requirements outlined again, with the rule that in fixed point a time
   is the time its step runs; F-C (a) written with the high-pass after the conversion and the
   family's precedent; the workspace a block of words; the weighting in place, or a second
   block; section 12 completed.
2. **Put F-A again**, with (b), the rule D-F and the family keep, recommended.
3. **Put F-B again**, with the costs and the third option, and F-C and F-D with what findings
   17 and 18 add.
4. **No second audit of the method.** What remains after the fixes is the third pull request's
   own battery, against the bounds stated here.
