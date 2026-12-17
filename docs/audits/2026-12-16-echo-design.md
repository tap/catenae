<!-- Copyright 2026 Timothy Place -->

# Audit of the design of the echo

2026-12-16. The design of the echo, `docs/design/echo.md`, was drafted today over a throwaway
sketch, from the maintainer's answers of the same day (its E1 to E16). It is a delay with feedback
whose time scrubs as a tape loop's does. By E16 it is audited before the maintainer decides it, by
the method of the earlier design audits. This is that audit, of the document and its sketch
`docs/sketches/echo/` at `084bdb5`.

Five independent reviewers each read it through one lens:
- the stage in C++;
- the numerics;
- the behaviour, the sketch tried against the design's words and against TapTools' delay;
- conformance with the library, the plan, the answers and the sources;
- the evidence and the counts.

Each was told that the sketch and its checks were the author's and proved little by agreeing with
the author. Each was required to verify a claim before reporting it. The lead, who wrote the design,
then re-ran what stands behind every major finding.

The lead's program is `docs/sketches/echo/audit/lead.cpp`. A line quoted below as *lead:* is its
output, and its section is named. The reviewers' programs were under the session's scratch directory
and do not survive it.

| Written | The command |
|---|---|
| *lead (`stall`)*, (`tail`), (`residue`), (`fold`), (`clamp`), (`longest`), (`parity`), (`subnormal`) | `lead SECTION`, the target `lead` of `docs/sketches/echo/CMakeLists.txt`, built on the host as its README builds `measure` |

Nothing of the design is built, so nothing here is a defect of the library. Every finding is of the
design or its sketch. The document is not revised in this change: the choices in the last section
are the maintainer's, and it is revised by them.

## Result

43 findings. The mechanism held where it was tried hardest.

**The stage against a model.** The stage reviewer wrote a model in `long double` again from sections
3 and 4. Over 81 scenarios it agrees with the sketch:
- to 2e-15 in `double` and 1.4e-6 in `float`, at rest, in ramps and under a control;
- to 6e-7 in `double` and 2e-5 in `float` in glides.

**Splits and chunks.** The output is bit for bit under any split: calls of 64 frames, irregular calls
with calls of zero frames and in place, and calls of 1000 frames. It is bit for bit under each chunk
tried too, the controlled form and a turned-back glide included.

**The glide.**
- Its characteristic polynomial is (z - (1 - a))^2.
- From rest it does not overshoot over a grid of glides from 1 to 2^24 frames and jumps from 1 to
  95,967 frames, both ways and in both formats (the numerics reviewer).
- Its path is smooth. The largest change of speed in a frame is 0.0046, on the first frame, with no
  step at the end (the behaviour reviewer).

**The evidence.** Every mean, worst call and checksum of the 70 counts reproduced from clean builds on
all five keys. Every number `measure` prints that the design quotes reproduced too, apart from two
statements of 4.2 (finding 28).

What does not stand is in five places.

**The glide.**
- A lengthening glide over about 19,000 frames or more never ends.
- The `float` controlled form's hold reads past its line once the longest passes 2^24.
- A glide to the longest with a fraction steps at its end.
- 4.2's constant for the largest speed is wrong, and the rule against reversing built on it is false.

**The tail and the residue.** Both are reckoned as if the loop stage held no memory and the line
never passed full scale. At short times with the default loop the output outlasts the tail 11.4
times, and with feedback 0.9 a full-scale input leaves 8 times the residue after it.

**The read.** 4.4's measurement cannot see a fold. Its "27.9 dB whatever its playing speed" is false
past a speed of about 2.5.

**The comparison with TapTools.** E14's `float` tolerance holds only at the one time measured, where
the trial's own read point is exact. At most times the trial's arithmetic in `float` departs from
itself.

**The words.** The design has no section saying what the decision rewords, and one of those rows,
`unit::frames` with no fixed-point format, contradicts CAT-UNIT-001 and 002.

## Major

### The glide

**1. A lengthening glide over about 19,000 frames or more never ends, in either format.**
- **What the design says.** 4.1: "A glide ends on the frame where |e| and |v| are both under 2^-20
  frames". The Q0.32 fraction is "the sketch's answer" to a stall.
- **What the sketch does.** `to_q32` truncates a step's fraction. For a lengthening glide the step is
  positive, so a speed under 2^-32 frames a frame moves nothing. Near the end v is about a·e, so the
  glide stops where a·|e| falls under 2^-32: about G·7e-11 frames short, which passes 2^-20 from
  G ≈ 19,000. A shortening glide's negative step is floored, which rounds its magnitude up, so it
  always ends.
- **Found by** the stage and numerics reviewers. The numerics reviewer found the first glide that
  does not end at 19,000 frames, and from 19,600 none ends in either format. `measure 2` had no
  lengthening glide longer than 4800 frames.
- *Lead (`stall`):* "double 4800 -> 9600 glide 14400: ended after 57345 frames"; "double 4800 ->
  9600 glide 20000: still gliding after 2800000 frames, P - T = -9.767e-07, speed 1.621e-10"; "float
  4800 -> 9600 glide 48000: still gliding after 3920000 frames, P - T = -2.345e-06, speed
  1.607e-10"; "double 9600 -> 4800 glide 96000: ended after 281953 frames".
- **Correction.** The step is one signed Q32.32 word, rounded away from zero in both directions, and
  added to the position as an integer, with no clamp (finding 15). A glide then moves at least
  2^-32 frames a frame while its speed is not zero and reaches its end. The battery adds
  lengthening glides up to 2^24 frames in both formats.

**2. The `float` controlled form reads past its line when the longest passes 2^24.**
- **What the design says.** 7.2 and N5: a control is held to the least time and the longest on every
  frame.
- **What the sketch does.** It holds the control in `S`: `min(t, float(longest))`. Above 2^24,
  `float(longest)` can round up, past the longest, and the read point's whole frames with it.
- **Found by** the stage reviewer (ASan reports a read out of bounds in `read_at` under a control of
  +inf) and the behaviour reviewer.
- *Lead (`clamp`):* "longest 16777219: float(longest) 16777220.0, a control of +inf held to
  16777220.0, whole frames 16777220, past the longest by 1".
- **Correction.** The control is held in `S` to the range below 2^24 and then held again in integers
  after its conversion, so no read passes the line. The battery runs the controlled form at a
  longest past 2^24 under ASan.

**3. A glide to the longest with a fraction steps by the fraction at its end.**
- **What the design says.** The spec accepts a time of `longest_frames` with any fraction. 4.3 says
  the read is held to the longest.
- **What the sketch does.** `held_read` holds a moving read at (longest, 0). When the glide ends, the
  read at rest uses the design's weights unheld, at longest + fraction. The read time steps by the
  fraction on that frame.
- **Found by** the stage reviewer ("frame 653") and the behaviour reviewer (0.5 and 0.9 frames, at
  frame 1856 of theirs).
- *Lead (`longest`):* "900 -> 1000.75 frames over 200, longest 1000: the largest change of the read
  time's step 0.7500, on frame 653; the time at rest 1000.7500".
- **Correction.** The designer refuses a time past the longest, its fraction counted. 3.1 lists the
  refusal and the battery pins it.

**4. The largest speed is 6.6384/e = 2.4421 times the jump over the glide, not 2.4418, and the rule
against reversing fails.**
- **What the design says.** 4.2's table heads the speed "2.4418 jump / glide". 4.3: "a glide of
  `glide_frames` at least 2.4418 times a lengthening jump never reverses".
- **What is so.** The continuous system's largest speed is w·e^-1 with w·t = 6.6384 at 1 %, so the
  constant is 6.6384/e = 2.44211. The measured row "2.4421 (2.4418)" shows it.
- **The rule, discretely.** A glide of ceil(2.4418 · 4800) = 11,721 frames over a jump of 4800
  reaches a largest speed of 1.000098 in `double` and 1.000116 in `float`, and reverses. Over
  frames 1743 to 1791 its speed passes 1 by up to 1e-4. A jump of 2 over 5 frames reaches 1.080.
- **Found by** the conformance reviewer, and by the stage and behaviour reviewers for the rule.
- **Correction.** The constant is 2.4421 in 4.2 and 4.3. The rule is stated with a margin measured on
  the stage (the behaviour reviewer's 2.443 holds over their sweep), and as a bound on the pitch
  ratio, 1 - 2.4421 · jump / glide. Keeping a halving of the time within an octave needs a glide of
  4.88 times the jump, and the card says so.

### The tail and the residue

**5. The tail ignores the loop stage's memory and latency. At short times the default loop outlasts
it 11.4 times.**
- **What the design says.** 3.4 and E11: the tail is `(longest + 1)(repeats + 1) + reach`, the loop
  stage's gain being at most 1 an assumption of use. "A DC blocker or a low-pass meets it."
- **What the stage does.** Each repeat passes through the loop stage, so its period is the time plus
  the loop's delay, and the loop's own memory spreads it. A DC blocker at R = 0.999 rings for about
  13,800 frames. With negative feedback its low frequencies decay far more slowly than the
  feedback says.
- **Found by** the numerics reviewer (a one-pole low-pass at b = 0.999, time 33, feedback 0.99:
  15 times the tail) and the conformance reviewer (a loop stage that is a pure delay of 1000 frames).
- *Lead (`tail`):* "DC blocker time 33 fb -0.5: last above 1e-6 at 8194, tail_frames() 716 (11.44
  times)"; "time 100 fb -0.5: ... 8381, tail_frames() 2123 (3.95 times)"; "time 400 fb -0.5: ...
  9201, tail_frames() 8423 (1.09 times)"; "time 4800 fb +0.5: ... 96000, tail_frames() 100823 (0.95
  times)"; "loop of 1000 time 4800 fb +0.5: last above 1e-6 at 115000, tail_frames() 100823 (1.14
  times)".
- **Why it matters.** CAT-STAGE-019 promises the output within the residue after `tail_frames()`
  zeros, at any design the battery tries. At the times of chorus and flanging, the echo's default
  stage breaks it, and E11's sentence on a DC blocker and a low-pass is false.
- **Correction.** Q1. E11's wording goes back to the maintainer with it.

**6. The residue assumes the line within full scale. With feedback 0.9 a full-scale input leaves 8
times it.**
- **What the design says.** 3.4: "The residue is 1e-6, the level the tail falls to."
- **What is so.** The glossary's residue is the largest output after the tail, whatever input within
  full scale came before. The line is not held to full scale: a full-scale input in phase with each
  repeat builds it to 1/(1 - |feedback|), and the tail counts its repeats from 1.
- **Found by** the conformance reviewer (8.21e-6 at feedback 0.9 and 8.38e-6 at -0.9) and the numerics
  reviewer (4.42e-5 at 0.99, a line of 53.2).
- *Lead (`residue`):* "fb 0.50: the output's peak 1.999; after tail_frames() 100823 zeros the
  largest output 1.16e-06"; "fb 0.90: the output's peak 9.876; after tail_frames() 638535 zeros the
  largest output 8.05e-06"; "fb 0.99: the output's peak 62.209; after tail_frames() 6606178 zeros
  the largest output 5e-05".
- **Correction.** The repeats are counted from the line's largest level:
  `ceil(log(1e-6 (1 - |feedback|)) / log |feedback|)`. The residue stays 1e-6, and the battery drives
  a full-scale input in phase with the repeats at feedback 0.5, 0.9 and 0.99. This goes with Q1.

### The read

**7. 4.4's measurement cannot see a fold, and its "27.9 dB whatever its playing speed" is false.**
- **What the design says.** 4.4: "a tone at 0.2 cycles a sample ... is read 27.9 dB clean by
  Hermite whatever its playing speed", and the speeds whose output passes Nyquist are left out.
- **What the measurement does.** It compares each output with the tone read exactly at the moving
  point. That reference is sampled at the same points, so it aliases exactly as the output does, and
  a folded tone measures clean.
- **Found by** the numerics reviewer. At a speed of 2.6 the tone at 0.2 should be at 0.52 and lands
  at 0.48 with all its power, yet measures 27.8 dB. At 13.2, the speed section 4.2's glide over 480
  frames reaches, everything above 0.038 cycles a sample folds.
- *Lead (`fold`):* "tone 0.20 played at 1.96: would be 0.393 cycles a sample, lands at 0.393 with
  99.9 % of the output's power"; "played at 2.60: would be 0.520 ..., lands at 0.480 with 100.0 %";
  "played at 13.20: would be 2.640 ..., lands at 0.360 with 47.0 %".
- **Correction.** The Limit E9 asks for is stated as a band: at a playing speed s, a tone above 0.5/s
  cycles a sample folds. The largest speed of a glide is 1 + 2.4421 · jump / glide (finding 4), so
  the card states the band for a jump and a glide. The table keeps the read's error below the fold
  and adds the folded power against a band-limited reference. The truncated read's row is added too
  (finding 24).

### The comparison with TapTools

**8. E14's `float` tolerance holds only at a time the trial's own read point holds exactly.**
- **What the design says.** 8.3: the tolerance is "1e-5 in `float` and 1e-13 in `double`, relative to
  full scale, over a feedback to 0.9", from `measure 1` at 4800.375 frames.
- **What the trial does.** It computes its read point as `pos = S(write) - d` in the sample's format.
  In `float` that rounds wherever `d` has bits finer than `pos` can hold, which is most times under
  4096 frames. The read point jitters by up to 1.22e-4 frames, and the jitter is carried round the
  loop. 4800.375 has three bits of fraction, so there it is exact.
- **Found by** the behaviour and evidence reviewers, and by the conformance reviewer at feedback 0.99
  (1.395e-5 in `float` at full scale, at the exact time). At 37.31 ms (1790.88 frames) the
  difference is 126 to 252 times the tolerance. The `float` trial departs from the trial in `double`
  by 1.259e-3 there, and the `float` echo departs from it by 4.66e-6: the departure is the trial's.
- *Lead (`parity`):* "float 4800.3750000 frames, fb 0.9, mix 0.5: largest difference 1.729e-06";
  "float 100.5999908 frames, fb 0.9, mix 0.5: largest difference 2.283e-03, the output's peak 1.706";
  "double 100.5999840 frames, ...: largest difference 3.073e-12".
- **In `double` too** the bound is 3e-12 at that time, not 1e-13.
- **Correction.** Q2.

### The words

**9. The design has no section saying what the decision rewords, and `unit::frames` as drafted
contradicts CAT-UNIT-001 and 002.**
- **What is missing.** The backing's and the oscillator's designs each had such a section. The echo
  rewords:
  - D61's row and its four units, CAT-UNIT-001 ("In fixed point each has a format of its own") and
    CAT-UNIT-002 (a control's format is the unit's own in fixed point), the card of `unit.h` and
    the table of units on `docs/contracts/control.md`;
  - PLAN.md section 13, where `delay_line`'s time at signal rate waits on the echo (D66's Q4);
  - the glossary: *unit*, a third sense of *mix* beside the stage and the matrix, *holder* (the echo
    holds its loop stage), and *chunk*, here a stage's own and not a chain's;
  - the refusal lists of D61, D65 and D66, which gain the loop stage as a new holder that refuses
    a control, a key and a backing;
  - the C ABI, which has no kind of row for a chain with both a backing and a control (D45);
  - the trial's removal (finding 10).
- **The fixed-point message.** 7.1 says a fixed-point stage with a `unit::frames` control fails
  "with the unit's message". It fails with `format_traits<void>` incomplete (the conformance
  reviewer's `frames_fixed.cpp`).
- **Found by** the conformance reviewer.
- **Correction.** The section is written. The unit's fixed-point format is Q5.

## Minor

**10. With the delay gone, nothing is left of `trial/`.** TapTools' `svf` and `vco` have already gone,
so PR 1's removal of the delay is the whole directory:
- `CATENAE_BUILD_TRIAL`;
- the trial's directories in `scripts/check_detail.py`;
- the step of `style.yml`;
- its rows in `NOTICE.md`;
- CLAUDE.md's paragraph.

T1 to T14 need a home, since D61, D62 and D66 cite them (the conformance reviewer). Q6.

**11. Subnormals are not stated.** With the host's flush-to-zero off, the DC blocker's state settles
on a subnormal and stays there. Its output is subnormal from frame 77,376, and a call costs 45 times
its normal time (20,430 against 453 ns) until a reset (the behaviour reviewer). TapTools flushes
below 1e-15 (`flush_small`). The library states the host's setting as AOU-008.
- *Lead (`subnormal`):* "flush-to-zero off: the first subnormal output in call 1154; after 20000
  calls the DC blocker's y1 6.782e-43"; "flush-to-zero on : the first subnormal output in call -1;
  ... y1 0".

Q3.

**12. A NaN poisons the output even at a feedback of 0 and a mix of 0.** By N7 the arithmetic is the
same at every value. With a feedback of 0 the line is still written as `x + 0·shaped`, and the DC
blocker's state holds the NaN, so a NaN input leaves the output NaN until a reset. At a mix of 0 the
output is `x + 0·read`, NaN too (the numerics reviewer, at feedback 0 and mix 0.5: 469,767 NaN of
480,000 frames). N7 had not said so at a feedback of 0. Q4.

**13. The fixed-point message of `unit::frames`** is finding 9's and goes with Q5.

**14. The pull's rounding toward zero does nothing in `double`.** It is computed in `double`, so
`(1 - d)^2 / 4` is not rounded down.
- An exact check in `__float128` finds complex poles at 99,774 of the glides from 1 to 200,000
  frames (the stage reviewer), and 8,153,462 of those up to 2^24 (the numerics reviewer). In
  `float` there are none.
- The stage reviewer measured an overshoot of up to 1.6e-10 frames in `double` and 2.5e-8 in
  `float` over 5940 glides. The numerics reviewer, over its grid from rest, found none.
- The claim "cannot overshoot" is stated as a bound of the step's resolution. The rounding is
  checked exactly, by the sign of the residual through `fma`, or dropped with the claim.

**15. The step's conversion is asymmetric.**
- `to_q32` clamps at 2^32 - 256, `float`'s largest below 2^32, in both formats.
- A negative step of -1e-10 adds -5.96e-8 frames (2^-24); a positive step of 2e-10 adds nothing.
- A shortening glide of 1 frame over 2^24 frames reaches 1 % at 0.64 of its glide in `double`, 0.67
  in `float` (the numerics reviewer).
- Finding 1's correction is the fix.

**16. The tail wraps a 32-bit `size_t`.** At feedback 0.99 and a longest of 4.8M frames the tail is
6,604,801,378 frames and wraps to 2,309,834,082. At 0.999 and 480,000 it is 6,628,813,812 frames
and wraps to 2,333,846,516, measured under QEMU on the M33 (the behaviour and numerics reviewers).
It saturates at `SIZE_MAX`, and the card says so.

**17. A `glide_frames` of 0 is a choice of the draft's that section 10 does not list.** Set to 0 in
the middle of a glide with the time unchanged, the sketch reads one more moving frame and then jumps
(the stage reviewer). It is listed as N13: the read jumps on the frame the design is set.

**18. `glide_frames` is not the frames to 1 %.** The measured count is `glide_frames + 1` in `double`
(481, 4801, 48,001) and + 3 in `float` at 48,000. The first frame does not move, its speed being 0
(the evidence reviewer). 3.1 and 4.2 state it as measured, and the battery pins it.

**19. A truncated read accepts any fraction, NaN included.** The designer replaces it by 0 before
its checks, and `measure 1`'s truncated row depends on that (the stage reviewer). The designer
refuses a fraction that is not finite or not in [0, 1) at every read.

**20. The loop stage is given no workspace.** A loop stage that needs one does not compile (the stage
reviewer). The echo's workspace holds the loop stage's, and the battery runs such a stage.

**21. The controlled state has no field for `run_held`.** CAT-STAGE-021 repeats the last control, and
the state holds none (the conformance reviewer).

**22. The claim about chunks holds only above each chunk's least time.** Two chunks give the same
bits at a time both accept (the stage reviewer). 3.3 says so.

**23. The hold to the range is needed only by the control and by rounding.** The behaviour reviewer
showed that a glide cannot carry past its range. Its poles being real and positive, the position is
a weighted average of its start and its targets, with weights that are not negative. Over 10
million frames of random retargets in `float` the read stayed in 33.158962 to 9600.972.

4.3's "a glide turned back by a new time can carry past the range" is false. N5's hold stays, for
the control and for a rounding (finding 14).

**24. The truncated read's moving error is not given, and the moving read is measured in `double`
alone.**
- Truncated at a moving point gives 28.8, 14.9 and 3.1 dB at 0.01, 0.05 and 0.2 cycles a sample, at
  any speed (the behaviour reviewer).
- 4.4's table runs only in `double` (the evidence reviewer), and the card's Limit applies to `float`
  too.

**25. The mix's errors are sampled.** Over every `float` x the power's error is 3.60e-7 (1.56e-6 dB)
at x = 0.4937, not 3.03e-7. Over 2^26 random x in `double` it is 6.7e-16, not 4.4e-16 (the numerics
reviewer). The cosine is monotone.

**26. No command prints the seven-coefficient row.** `fit_mix.py` stops at six coefficients. Its
`fit(6)` gives the sketch's seven `double` coefficients bit for bit, at 2.220e-16, which is
`double`'s floor of evaluation and not the fit's (the conformance and evidence reviewers).

**27. "Bit for bit at a mix of 0" compares only the dry path.** Both stages output their input there.
The wet rows, 1.490e-7 to 2.384e-6, are the evidence (the evidence reviewer).

**28. Two statements of 4.2 are contradicted by `measure 2`.**
- "Up to 347 frames later" is 348.
- "At most 0.0207 frames over a jump of 4800" holds for the glide over 4800 frames. The 4800-frame
  jump over 48,000 frames parts by 0.124752. The departure is stated per glide (the evidence
  reviewer).

**29. 4.1's stall figure is not reproducible.** "Some 2e-4 frames short" is from a form the sketch no
longer holds. A reconstruction stalls 6.0e-4 frames short when shortening and 1.7e-4 when
lengthening (the evidence reviewer). It is stated with the reconstruction or removed.

**30. The trial's checksum differs in two groups, not by key.**
- M4, M4F and M33 give `a06584ea68b4dc47`.
- M55 and Hexagon give `81934d637e23e353`, as x86-64 does.
- `sinf(pi/4)` is `3f3504f4` on the M4F and `3f3504f3` on the M55 and the host, both with newlib
  (the evidence reviewer).

**31. The `.text` table does not reproduce to the byte, and its Hexagon control row measures the
driver.**
- Means, worst calls and checksums reproduced on every key, but some sizes did not: + 64 bytes on
  the M4's glide image, + 8 on three of the M55's images and + 32 on three of Hexagon's.
- On Hexagon only the controlled images keep the driver's `double` `sin`, about 9.2 KB. That is the
  whole of their 9,248-byte jump.
- The table states its provenance, and the driver is made the same in every image (the evidence
  reviewer).

**32. 8.1's attributions do not isolate what they name.**
- "The DC blocker is 14.2 of the difference" holds on the M4F alone. On Hexagon the row with no loop
  stage, a copy stage, costs 4.0 more than the blocker's.
- The trial's row is not D66's (683.2 against 323.2 on the M4F) because it runs at mix 50 and
  feedback 0.5. On Hexagon both count 28,939.63, since clang calls `cosf` and `sinf` every frame
  ahead of the mix's tests (the evidence reviewer's four variants count 5,787,926 packets each).

**33. *Reach* has three senses:** D66's reach (1 or 2), the echo's `line_reach` (0, 1 or 2) and the
least time's extra frame (0 or 1). E10's "the chunk plus the read's reach" reads as one of them (the
conformance reviewer).

**34. The workspace is D50's, not D54's** (section 3.2).

**35. N10 cites `svf` wrongly.** `svf`'s controlled form has a design of its own,
`svf_controlled_design`. N10 says the echo's is the same type, "as `svf`'s is".

**36. PR 1 lacks the mix's generator and its CTest check, and no row of PLAN.md section 10 holds
the work** (the conformance reviewer).

**37. Limits without tests.** E9 is unmeasured (finding 7). The reversal (4), the control's
resolution of 2^-7 frames, a loop stage's latency and a gain above 1 have no test named in 8.3.

## Notes

38. A least time of 33 frames puts a flanger's first notch at or below 727 Hz. At `Chunk` 8 the
least is 9 frames, whose first notch is at 2.67 kHz, and the stage is cheaper there on four of the
five keys. The guide can name `Chunk` 8 for a flanger, and the ratchet count the `svf` loop at 8
(the behaviour reviewer).

39. The DC blocker depends on the rate. At R = 0.999 a repeat loses 0.16 dB at 40 Hz at 48 kHz,
2.00 dB at 192 kHz, and 5.23 dB at 20 Hz at 192 kHz (the behaviour reviewer). Q7.

40. The controlled echo is TapTools' `process(in, time_ms)`. Under an LFO the two agree to 2.079e-12
in `double` with Hermite and 1.192e-7 in `float` truncated. Hermite in `float` gives 6e-4 to 1.4e-3,
the trial's rounding (finding 8). The battery's model can cover the controlled form (Q2).

41. `count.py` copies its Hexagon binaries into a fixed `/tmp/catenae-icount-echo`, which concurrent
runs share.

42. Of the sources, Smith's moving read (`rptr += 1 - g`) and his DC blocker, unnormalized, check.
Dattorro, Ogata, Lawson and Rice-Usow were not read by any reviewer.

43. A glide's path is smooth as 4.2 says. Halving peaks at 2.2211 on frame 724. Doubling reverses
over frames 132 to 2160, peaking at -1.4422. A knob turned a call at a time moves the speed by at
most 1e-4 a frame, 0.0011 in steps of 16. TapTools' ramp of 20 ms steps the speed from 1 to 3.5
(the behaviour reviewer).

## What held

- **The model.** Agreement over 81 scenarios, as above, with the refusals and the sizes: state 112
  bytes, configuration 88 and workspace 512 on x86-64; state 104 on the M4.
- **Splits and chunks**, bit for bit, as above.
- **The glide's mathematics.** The characteristic polynomial; real poles in `float` at every glide
  to 2^24; no overshoot from rest over the numerics reviewer's grid; settling at 1.000 of the glide
  when lengthening; `float`'s drift 3.4 % at 2^24, inside 4.2's 3.8 %; exact negative steps.
- **The control.** NaN is held to the least and +inf to the longest. The ramps' last frames are
  exact.
- **The reads.** Hermite's gain is at most 1 at every fraction. The truncated read matches the trial
  to 1.6e-7 down to 32 frames, and Hermite at the dyadic 34.25 frames to 2.3e-6.
- **Feedback paths.** A ping-pong mix of {0 1; 1 0} puts the left at 4800 frames, the right at 9600
  at 0.5 and the left at 14,400 at 0.25. An `svf` low-pass at 0.1 of Nyquist in the loop takes a
  tone at 0.25 cycles a sample down 23 to 24 dB a repeat, and one at 240 Hz 3.1 dB.
- **`measure`.** Every number the design quotes from sections 1 to 8 reproduced, apart from finding
  28. That covers the parity rows, the glide rows, the SNR range, 4.4's table, the mix's errors, the
  NaN (first at frame 640, the last finite at 10,237), the tails, the chunks and the sizes.
- **`fit_mix.py`.** The rows for 2 to 4 coefficients, and the `float` coefficients.
- **The counts.** All 70 means, worst calls and checksums on five keys, and `table.py`'s tables 1, 2,
  3 and 5. The workloads measure what they claim:
  - the glides are still gliding at the end of all 200 calls;
  - the ramp has 7200 frames left;
  - the control is made outside the markers.
- **The derived numbers.** 6.6384, 13.8 semitones, 2.22, 15 ms, 0.15, 1.44, 0.69 ms, 1.37 s, 2^-7,
  7.6 Hz and 30.6 Hz, 6.3 and 8.3 times, 68.9, 14.2, 23.2, 2.6e-5, 1.1e-4 and 3.8 %. The bound
  "2.3e-9" holds; it is 2.24e-9.
- **The record.** E1 to E16 are each in the design. The design keeps D24, D49, D61, D64 and D66's
  forms and is clean of D64's retired words.

## Not checked

- MSVC and AppleClang.
- Dattorro, Ogata, Lawson and Rice-Usow (note 42).
- A loop stage in fixed point, which E15 leaves to a later part.
- The lead did not re-run:
  - the stage reviewer's model and the overshoot of finding 14;
  - the numerics reviewer's exact pole counts;
  - the evidence reviewer's sizes and variant counts (30 to 32);
  - the notes.

## What is the maintainer's

Each choice comes with the lead's recommendation. None is acted on in this change. The draft put no
question of its own (its section 9), so they are numbered from Q1.

| | Choice | Recommended |
|---|---|---|
| Q1 | **The tail with a loop stage that holds memory** (5, 6, and E11's sentence on a DC blocker and a low-pass). | `tail_frames()` is a bound for any loop stage whose gain is at most 1: each repeat's period counts the loop stage's own tail, `(longest + 1 + loop tail)(repeats + 1) + reach`, with the repeats counted from the line's largest level (6). With the default loop at 4800 frames this is about four times the output's real tail. `practical_tail_frames()` is the present formula with the repeats so counted. Its card states the times and feedbacks at which it was measured to cover the default loop, and that a loop stage's memory lengthens the output past it. E11's sentence is reworded to what was measured. The other way keeps one tail of the time alone. Short times with a loop that holds memory then become a Limit the battery cannot try, since CAT-STAGE-019 promises silence after the tail at every design it tries. |
| Q2 | **The comparison with TapTools' delay** (8, note 40). | The battery's model carries the trial's arithmetic in `double`, whatever the format compared with it. The echo in `double` is compared at any time to a bound relative to the output's peak, over a feedback to 0.99. The echo in `float` is compared with the same model, at the tolerance the revision measures over times with and without bits finer than the trial's read point holds. The model covers the controlled form under an LFO too. The tolerances are measured again, and `measure 1` runs at such times. The other way carries the trial's `float` rounding of its read point into a `float` model, so both formats compare like with like at any time, and the card says the trial jitters. |
| Q3 | **Subnormals** (11). | Stated, as the library's other recursive stages state them. Under the host's flush-to-zero (AOU-008) the DC blocker's state falls to 0. With it off, the residue and the cost are stated per setting, and the battery runs the residue under both. The other way flushes in the loop, as TapTools' `flush_small` does at 1e-15: a compare a frame a channel, which changes no bit the E14 comparison can see. |
| Q4 | **A NaN** (12, N7). | N7 stands: one arithmetic at every value. The card states that a non-finite input leaves the output non-finite until a reset, at any mix and any feedback, 0 included, and the battery pins it. The other way follows TapTools: the dry signal alone at a mix of 0, the read alone at 1 and nothing written back at a feedback of 0. That is a test on each call, and three outputs whose bits differ from the ramp's arithmetic at its ends. |
| Q5 | **`unit::frames` in fixed point** (9, 13). | CAT-UNIT-001 and 002 are reworded so that a unit may have no fixed-point format until the part that needs it chooses one. A fixed-point stage that names such a control is then refused in the unit's own words, by a `static_assert` that a compile-fail case pins. The fixed-point part (E15) chooses the format with the read point's arithmetic. The other way chooses it now: Q23.8 in an `int32_t`, 8,388,607 frames (2.9 minutes at 48 kHz) to 1/256 of a frame. |
| Q6 | **The trial** (10). | `trial/` goes whole in PR 1, with its build option, its check directories, its style step and its rows in `NOTICE.md`. T1 to T14 move to a page of their own, `docs/trial.md`, beside `docs/fit.md`, which D61, D62 and D66 then cite. The other way keeps `trial/` as an empty harness for a later kernel of TapTools'. |
| Q7 | **The default loop's pole at rates above 48 kHz** (note 39, N6). | N6 stands: R = 0.999 at every rate, the echo needing no rate (E5). The card states the corner (7.6 Hz at 48 kHz, 30.6 Hz at 192 kHz) and the loss a repeat at 20 and 40 Hz at 48 and 192 kHz. A host at a high rate names a loop stage of its own. The other way gives `echo_dc_blocker` a design holding R, made from a corner as a fraction of the rate. |

The rest are corrections the design document owes without a choice:
- the glide's end (1, 15), the controlled form's hold (2), and a time past the longest (3);
- the constant and the reversal (4);
- the fold as a band (7) and the truncated read moving, in both formats (24);
- the section of rewords (9);
- the pull's rounding (14), the tail's wrap (16), `glide_frames` of 0 and its count (17, 18);
- the truncated read's fraction (19), the loop's workspace (20) and the held control (21);
- the words (22, 23, 33 to 35);
- the evidence (25 to 32);
- PR 1's contents (36) and the limits' tests (37);
- the notes (38 to 43).

## What this does to the plan

The pull requests of section 11 stand as the draft orders them.

The first, the echo in `float` and `double`, cannot start from sections 3.4, 4 and 8.3 as written:
- the sketch rounds the step away from zero and is counted again (1, 15);
- its controlled form holds the control in integers (2);
- its designer refuses a time past the longest and a fraction not in [0, 1) (3, 19);
- Q1 to Q4 are chosen, and the tail, the comparison and the NaN are measured again by them.

Section 4.4 is measured again with a band-limited reference before the card's Limit is written (7).
The section of rewords is written, and Q5 and Q6 chosen, before CAT-UNIT-001 and 002 or `trial/`
change.

Nothing here touches `delay_line`, D66's contract, the oscillator's later parts, the key or the MIDI
queue.
