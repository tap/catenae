# Second audit of the design of `agc`

<!-- Copyright 2026 Timothy Place -->

The decision this record calls D56 is D59 since 2026-12-06: `ramped_biquad`'s row, the
stages by 3's and the state-variable filter's reached `main` first as D56, D57 and D58. The
record is left as it was written.

2026-12-06. The design of `agc<S, Ch, Weighting>` in its second form (`docs/designs/agc.md`
at `576c75e`, with PLAN.md's D56 and section 3.5, the response to the first audit and the
model in `docs/sketches/agc/`) was read by five independent reviewers, each through one lens,
none given the author's reasoning, and each required to verify a claim before reporting it.
The maintainer had asked for this audit when he accepted the first one's proposal 1 ("change
the method before anything is built, and audit again"). The lead then reproduced the findings
of the method in programs of his own, and those programs are now sections of the model, so
each number below that is the lead's is printed by `docs/sketches/agc/measure.sh` at the
commit that adds this file. Paths under the session's scratch directory do not survive it.

This file is the record. What was done about it is `2026-12-06-agc-design-second-response.md`.

## Result

39 findings. The second form should not be built either, but for a narrower reason than the
first: its arithmetic is sound and its surface compiles, and what is wrong is the one step
the author added past what the first audit proposed, and several numbers that were measured
on a signal too kind to the method.

| Severity | Count | Meaning |
|---|---:|---|
| major | 9 | the design is wrong, would not pass its own checks as written, or would misbehave for a user |
| minor | 27 | a real point with a small fix or a narrow reach |
| note | 3 | recorded so the record is whole; no action owed |

The five that matter most:

1. **The author's gate is worse than the one the first audit proposed** (finding 2). The
   second form stops the slow mean as well as the gain while the envelope is under the gate
   (the design's "C"). The first audit's remedy lets the mean run and holds only the gain
   ("B"). Inside the gate's window B is nearer the target on every row measured, and after
   a short loud sound in a pause the next sentence begins 6 dB lower under C than under B.
2. **The speech the numbers came from had one level for every syllable** (finding 3). With
   the levels spread by 5 dB the gain moves 3 to 4 dB within a sentence at the example's
   times, not 0.2 to 0.3 dB.
3. **The times are of frames on which the gain moves** (finding 4). In speech that is under
   half of them, so from rest a quiet talker is reached in 10 to 30 s, not 5 to 7.
4. **Silence is read** (finding 1). After a passage the envelope takes thousands of frames
   to fall to the gate, and over those the frames of silence move the mean and the gain.
   Requirement 011 and two rows of the battery fail a correct stage.
5. **Two things are written as settled that are the maintainer's** (findings 16 and 22):
   that a gate of this form, with no published source, may stand as the stage's own, and
   that no fixed-point `agc` compiles in the first pull request, which D47 does not allow
   as it reads.

What the lead ran, on GCC 13.3, contraction off. B and C are the two gates; "proposed" is
the example's microphone (target -20 dB, limits +24 and -12 dB, gate -50 dB, integration
9600 frames, gate time 480, attack 12000, release 150000) at 48 kHz:

```
docs/sketches/agc/measure.sh pause
       C  -10 dB: the gain's step taken on  4420 frames of silence, the gain +0.0292 dB, the mean   -2.000 dB
       C  -20 dB: the gain's step taken on  3315 frames of silence, the gain +0.0165 dB, the mean   -1.500 dB

docs/sketches/agc/measure.sh speech        (the syllables' levels spread by 5 dB)
proposed B  talker  -26 noise  -56: syllables out  -20.86 dB, P.56 level out  -21.64 dB, rise a pause  0.00 mean  0.00 max, movement within a sentence  4.15 dB
proposed C  talker  -26 noise  -56: syllables out  -21.69 dB, P.56 level out  -22.47 dB, rise a pause  0.00 mean  0.00 max, movement within a sentence  3.66 dB

docs/sketches/agc/measure.sh window        (the most gain 60 dB, so the limit is out of reach)
wide     B  talker  -40 noise  -76: syllables out  -21.70 dB, P.56 level out  -22.47 dB, ...
wide     C  talker  -40 noise  -76: syllables out  -23.31 dB, P.56 level out  -24.07 dB, ...
wide     B  talker  -48 noise  -76: syllables out  -24.68 dB, P.56 level out  -25.46 dB, ...
wide     C  talker  -48 noise  -76: syllables out  -25.53 dB, P.56 level out  -26.32 dB, ...

docs/sketches/agc/measure.sh start
  B  steady noise at  -36 dB: within 3 dB after   5.2 s, 1 dB after   8.6 s; the gain's step taken on 1.00 of the frames
  B  speech       at  -36 dB: within 3 dB after   9.8 s, 1 dB after  12.8 s; the gain's step taken on 0.43 of the frames
  B  speech       at  -44 dB: within 3 dB after  29.4 s, not within 1 dB in 120 s; the gain's step taken on 0.25 of the frames

docs/sketches/agc/measure.sh cough
  B: the talker resumes 2.22 s after the burst; the gain before it +15.67 dB, at its end  +4.87, lowest  -0.15 (0.25 s after the burst),  +6.16 and  +7.79 at 2 and 6 s after the talker resumes
  C: the talker resumes 2.22 s after the burst; the gain before it +14.75 dB, at its end  +4.35, lowest  -3.93 (2.54 s after the burst),  +0.02 and  +2.18 at 2 and 6 s after the talker resumes
```

The reviewers' own numbers for the same things differ from these in the second decimal or
the first, their signals being their own; none differs in what it shows.

## Reviewers

| Lens | What it did | Findings |
|---|---|---:|
| 1. The method as arithmetic | Section 4 written again in C++ in `float` and `double` on glibc; `model.txt` reproduced; the bounds of sections 5 and 6 and of requirements 013 to 016 attacked at their edges and with random designs | 10 |
| 2. What a user hears | A model of both gates driven by speech-like signals with syllables of unequal level, white, pink, ventilation and babble noise, reverberant tails, a cough, K-weighted materials and the example's limiter | 8 |
| 3. The sources | Every cited document read again as text; each quotation checked; ITU-T P.56's method B written out and run on the model's output and on three recordings of the Open Speech Repository; G.169's tests at its own levels | 8 |
| 4. Fit with the library | A prototype of the revised surface against the real headers: clean under `tools/warnings/gcc.txt` and `clang.txt` with `-Werror` at C++17, 20 and 23, the generic harness's four functions passed in every configuration, each compile-fail case tried | 8 |
| 5. Requirements, plan and response | Section 10 exported through StrictDoc 0.33.0 and read against `conventions.md`; section 11 by mutation; section 12 against the commits it follows; the response read against the design row by row | 11 |

Where two lenses found one thing it is one finding below, with both named. "Lead" after the
lenses means the lead reproduced it.

## Findings

### The method

**1. Major. After a passage, frames of silence are read.** (Lenses 1, 5; lead.) Section 4
says "digital silence is never read, whatever the gate" and requirement 011 that in silence
"no frame of it is read". A frame is read while the envelope is at or above the gate, and
after a passage the envelope falls to the gate over `gate_frames` x ln(level over gate)
frames: 4420 at 40 dB over, with the example's 10 ms. Over those the frames of silence are
read: under C the mean falls 2.000 dB and the gain rises 0.029 dB. A correct stage fails
requirement 011, the battery's silence row and its hold-across-calls row.

**2. Major. C is the wrong gate.** (Lenses 2, 3; lead.) Section 13's D-B proposes C over the
first audit's B on one row of one signal. Measured more widely:

- Inside the gate's window, with the limit out of reach, B's syllables come out 0.7 to
  1.6 dB nearer the target than C's at every talker level from 30 to 2 dB above the gate
  (`[window]`). On K-weighted dialogue lens 2 measured C 2.28 LU under the target and B 0.06.
- A 150 ms sound at -6 dB half a second into a pause (`[cough]`). Under either gate the
  gain falls some 10 to 11 dB during the sound and the release must bring it back. Under B the
  mean and the gain finish falling together, a quarter second after the sound. Under C the
  envelope drops under the gate before the attack has finished, the unfinished fall is
  frozen with the mean still high, and the next sentence pays it: the gain goes on down to
  -3.9 dB a third of a second after the talker resumes. Two seconds after he resumes it is
  at +6.2 dB under B and 0.0 dB under C, against some +15 dB before the sound.
- C's principle is cited to P.56 and BS.1770 (section 4, section 14). P.56's method B counts
  200 ms after each fall as active and so includes the gaps between words; C has no hangover
  and leaves them out. BS.1771's momentary loudness, which the mean is cited as, runs on
  every frame: that is B's mean, not C's.
- D-B's argument for C, that B's level is right "because two of its errors cancel", is true
  (lens 2 confirmed it) and is an argument about the times, not the gate: B's two errors are
  both visible in section 5's grid and the example's times were chosen where they meet.

B is what the maintainer accepted in the first audit's proposal 1. C was the author's
addition.

**3. Major. With syllables of unequal level the gain moves by dB within a sentence.**
(Lens 2; lead.) Section 5's "Movement within a sentence", 0.13 to 0.30 dB, is of a signal
whose syllables all have one level. With their levels spread by a standard deviation of
5 dB, the gain moves 3.0 to 4.2 dB within a sentence under B and 2.7 to 3.7 under C at the
example's times (`[speech]`). The stage at those times is a slow compressor of syllables.
Only an attack of seconds brings the movement under 2 dB (`[times]`), and then an onset is
over the target for seconds.

**4. Major. The times are of frames on which the gain moves, not of seconds.** (Lens 2;
lead.) The attack and the release run only on frames that are read. On steady noise that is
every frame and section 5's "From rest" (5.2 and 6.5 s) is right. On speech it is 0.43 of
the frames for a talker 14 dB above the gate and 0.25 at 6 dB above, and the same start
takes 9.8 s and 29.4 s to come within 3 dB (`[start]`). Limit 6, requirement 038 and D-D's
argument all quote the steady signal.

**5. Major. The gate's window is misstated.** (Lenses 2, 3; lead.) Section 5 says a talker
"less than about 10 dB above the gate is under-leveled" and the gate belongs "at least 2 dB
above the room". Its rows for talkers at -48 and -52 dB are the +24 dB limit, not the gate:
with the limit out of reach, a talker 10 dB above the gate comes out 1.0 dB under one 30 dB
above it, 6 dB above 1.8 dB under, 2 dB above 4.0 dB under (B, `[window]`). On three
recordings lens 3 put 1 dB of loss nearer 20 dB above the gate, which is about P.56's own
margin of 15.9 dB. And "2 dB above the room" holds for white noise alone: pink noise raises
the gain 0.3 dB a pause at 2 dB under the gate, and babble 0.4 dB at 4 dB under and 1.4 dB
at 2 dB under, their envelopes peaking 3 to 5 dB over their mean. A room within 15 to 25 dB
of the quietest talker has no place for the gate, not "within 12 dB".

**6. Major. The programme's offsets hold for one input level and no weighting.** (Lens 2;
lead in part.) Section 2 says "up to 1.6 dB apart over four kinds". Fed 7 and 14 dB louder,
the same four materials come out 1.2 and 4.0 dB apart under B (`[materials]`): the
dialogue's own room noise reaches the gate and is leveled. Lens 2, K-weighted and with other
materials, measured 2.05 to 3.47 LU, and a quiet scene just above the gate raised 11 dB in a
minute. That last is what a leveler is for, and the design does not say it of a programme.

**7. Minor. In `double` the gain rests short of the gain asked for.** (Lens 1; lead.) Step 4
zeroes the carry under 2^-64. In `double` the carry near arrival is smaller than that, so it
is thrown away each frame and the gain stops 8e-15 Np short; without that line it arrives
exactly and no subnormal carry appears. Requirement 013's "within 1e-9 dB" hid it.

**8. Minor. The carry when the bound bites.** (Lens 1.) The compensated sum is formed
correctly. When the clamp stops a step, `e` is left holding the step that was refused;
setting it to 0 there is cleaner and changes no number the model prints. With a gain asked
for that is not 0 and is under 2^-64 in magnitude, the gain's own rest puts it past `d`, by
at most 2^-64 Np.

**9. Minor. The `float` mean's bound.** (Lens 1.) "Within 2.6e-7 dB x `integration_frames`"
is not a bound at short times, where the `float` logarithm and the gain's own ulp are about
3e-6 dB, and is passed at 2^18 frames, 0.06839 dB against 0.06816. It holds from a few
thousand frames to 2^17.

**10. Minor. Very long times in `float`.** (Lens 1.) The `float` gain arrives exactly up to
releases of 2^24 frames and stops one or two ulps short beyond. `make()` accepts a time of
1e40 frames, whose step is subnormal in `float`.

**11. Minor. The rests make a floor `make()` does not know.** (Lens 1.) An envelope under
2^-64 is 0, so a gate under -192.7 dB reads nothing, and `make()` accepts gates to -200 dB.
Near that floor the mean can be 0 on a frame that is read and the level then asks for the
most gain.

**12. Minor. A frame that is not finite, under `-ffinite-math-only`.** (Lens 4.) With that
option, or `-ffast-math`, GCC folds the test of step 2 away and one NaN latches the envelope.
`sanitize` reads the exponent's bits for this reason. The stage should do the same or the
assumption be written down (`docs/assumptions.md`).

**13. Minor. `exp` on every frame.** (Lens 4.) Taking `exp(g)` only when the gain moved,
and keeping its value, takes a frame that is not read from 72 instructions to 32 in the
prototype (the compressor's frame is 134, a frame read here 165).

**14. Minor. An onset through the example's limiter.** (Lens 2; not reproduced.) With the
limiter of section 3's example after the stage, the output stays 8 to 9 dB over the target
for 300 ms after a 20 dB onset: the limiter holds the ceiling, not the target.

**15. Note.** The model's `agc::run` has no rests under 2^-64; its `[settle]` does. (Lens 1.)

### The sources

**16. Major. What is the stage's own is more than section 14 says.** (Lens 3.) Section 14
lists four things with no source. There are three more: gating a slow mean's gain on a
one-pole envelope at a fixed threshold; a mean in the linear domain ahead of a branching
smoother in the log domain; and a compensated sum inside a recursion. The nearest published
designs are named in section 14 as not read (Stone and others 1999; Reiss and McPherson,
ch. 6; Zölzer); Mansbridge, Finn and Reiss (AES 132nd Convention, 2012) describe a
"hysteresis loudness gate" and were not read either. The plan asks for published literature,
cited. Whether a gate of the stage's own may stand on a model and a battery is the
maintainer's, and the design should put it to him and not list it in a table.

**17. Minor. G.169's test A.** (Lens 3.) Section 14 cites test A "as the form of the
battery's pause row"; section 11 has no row that names it. At the Recommendation's own
levels the example fails it: its noise stands above a gate at -50 dB and is leveled, +31 dB
in 10 s; with the gate at -40 dB the gain moves 0.00 dB. Clause 7.2's "may include a fixed
or adaptive threshold" is in the clause on echo and is permissive.

**18. Minor. The rate of rise.** (Lens 3.) "A 36 dB range meets [10 dB a second] from a
release of 3.07 s" is stricter than clause 7.1.2, which counts the second that holds the
first adjustments after a reset to unity: from unity the most rise is 24 dB and the release
needed is 1.86 s. Appendix I.3.2 of the same Recommendation argues against a slow start,
which D-D does not weigh.

**19. Minor. A quotation given to the wrong equation.** (Lens 3; lead.) "Produces the
intended release time constant" is said in the paper of its equation 15 against 14, the
decoupled forms. The design gives it to equation 16. The paper's Conclusion is the place to
quote for branching, and it recommends equation 17, the smooth decoupled form, first.

**20. Minor. By P.56 the output is lower than "syllables out".** (Lens 3; lead.) The active
speech level of the model's output is 0.8 to 1.0 dB under the level of its syllables
(`[speech]`), since the method counts the gaps. G.169's clause 7.6 asks for an active level
within 1 dB: lens 3 found it met on 12 of 12 cases with the talker at -24 dB, 10 of 12 at
-30 and none at -36.

**21. Note.** Cite "P.56 (03/93)". "The level is 2.0 dB short of a step at one time
constant" holds for a rise of 20 dB or more. (Lens 3.)

### The surface and the contracts

**22. Major. "No fixed-point `agc` compiles" against D47.** (Lens 5.) D47: "From C1 every
stage is a template on its sample format and CI instantiates its contract, not its
arithmetic, for `q31`", in `tests/q31_traits.cpp`. Section 9 has the stage assert that S is
`float` or `double` until the third pull request, to keep the first from fixing an
`agc_numbers<int32_t>` the integers then contradict (the first audit's finding 16). That is
a reason, and it is against a decision as written; D55 made the same exception for the
generators in so many words. It is not among section 13's decisions.

**23. Minor. D-C's trait is false for the unweighted stage.** (Lens 4.) The proposal asks
for `(design, weighting_type)` "of a type that names a `weighting_type`". The unweighted
stage names one too, `unweighted`.

**24. Minor. `make()`'s forms.** (Lens 4; lead.) As plain members with asserting bodies,
`make(spec, weights)` and `make(spec, weighting)` are ambiguous when the second argument is
written in braces, and the class cannot be instantiated explicitly. The lead tried the
remedy: the four forms as constrained templates and one catch-all template whose body
asserts with the library's message
(`g++ -std=c++17 -Wall -Wextra -Werror docs/sketches/agc/make_forms.cpp`, and `-DBAD1`,
`-DBAD2` for the two wrong calls; GCC 13.3 and Clang 18.1, C++17, 20 and 23).

**25. Minor. The compile-fail cases.** (Lens 4.) The input-port case has two defects (a
weighting of two channels fails the output port too): `mix<float, 2, 1>` has one. The
format's assertion fires twice unless it is `agc_design`'s alone. A weighting that is not a
stage gives 21 errors unless the checks hang from a helper specialised on `is_stage`.
`agc<float, 0>` trips `port.h`'s own assertion before the stage's.

**26. Minor. The 512 bytes.** (Lens 4.) Held to 512 bytes with its weighting, the stage
refuses weightings the library holds by value elsewhere: `mix<float, 11, 11>` is 488 bytes
and the stage around it 564. `oversample` and `planar_section` are exempt whatever they
hold; `named` follows what it holds, as the design does.

**27. Minor. Requirement 023's sizes.** (Lens 4.) "And nothing else" is false: there is
padding, and a weighting with no workspace still costs 4 bytes. The prototype's weighted
stages are 96 and 112 bytes, not section 3's 104 and 120.

**28. Minor. Small things of the fit.** (Lens 4.) `one_or_apart` is private to `gain`. The
audit level's third check needs a fixture weighting that writes short. `dynamics_level_ok`
answers `invalid_argument` for a level that is not finite and `out_of_range` beyond 200 dB,
which the status table should follow. "Rounded" for q31 to Q4.27 should say half up.

### The requirements, the battery and the work

**29. Major. The limits are not one list.** (Lens 5.) Section 8 says the seven limits are
"one list, the same in PLAN.md 3.5, on the card and as the requirements of kind Limit".
Limit 7 has no Limit requirement; limit 1 has two; section 2's "six things it is not"
include one that is no limit ("not a filter of the audio") and omit two that are. The
materials' offsets have neither a requirement nor a battery row. The tone's bias is promised
for the card and measured nowhere. The response's "six pairs of times" are five.

**30. Minor. Choices written as settled.** (Lens 5.) Beside finding 22: the refusal of
`float` times above 2^18 frames; PLAN.md 3.5, which says it "is what is decided" and states
the carry, the gated mean and unity, all open; "a high-pass `biquad` for a microphone",
dropped from D56's row, which was the maintainer's own example; `agc_spec{}` as a stage that
does nothing; and the new names (`unweighted`, `gate_frames`, `integration_frames`,
`detector_port`).

**31. Minor. Requirement 035's bound.** (Lens 5; lead.) "At most the distance between the
limits" against section 5's own 38.0 dB over with limits 36 dB apart: the overshoot is the
gain held less what the new level asks for before the limit stops it.

**32. Minor. Requirements 013 to 016.** (Lenses 1, 5.) 013 and 014 count release times
alone, and the mean needs its own. 014's bound has no room for the gain's ulp (finding 9).
015 is true only of whole times, and a time of 0 misses the gain asked for by rounding in
16% of frames. 016's tolerance should follow the gain's ulp.

**33. Minor. Requirements that cannot be read alone.** (Lens 5.) "At the example's times",
"by the model", and 021, which names no times. 001 does not fix the order of its
multiplication.

**34. Minor. The gate's edge cannot be constructed.** (Lens 1.) No constant power settles
one ulp from the gate: a `float` envelope stalls short of a power within about 2^-24 x
`gate_frames` of it. The row needs a design whose steps are 1.

**35. Minor. Mutations no row catches.** (Lens 5.) The bound of the step removed (it never
binds in the battery's signals); the rests; the envelope moving on a frame that is not
finite; the reference applied to the target and not the gate; and no analytic row for the
integration or the gate time.

**36. Minor. The trace and the site.** (Lens 5.) StrictDoc 0.33.0 reads a `scope=file`
marker only in a file's first comment. `scripts/build_site.sh` and `docs.yml` run
`catenae_tests` alone, so an image of its own shows no results on the requirements' page.

**37. Minor. The work plan's files.** (Lens 5.) `docs/reference.md` lists no headers, so its
row is wrong. `wscript` builds one image from a glob and needs no change for the battery.
Missing: `tests/q31_traits.cpp` (finding 22), `tests/capi/test_capi.cpp` and
`tests/CMakeLists.txt` in the second pull request, and glossary rows for *carry* and *gain
asked for*.

**38. Minor. The response overstates.** (Lens 5.) Of the first audit's findings: 3 (the
spread, finding 6 here), 7 (no row keeps test A's form), 30 (not one list), 31 (not readable
alone) and 32 (silence).

**39. Note.** The 44 drafted requirements export through StrictDoc; every one is cited by a
row and every row cites one; a card with seven limits is 54 of its 60 lines. (Lens 5.)

## Checked and found sound

- `model.txt` reproduces. The gain is always between where it was and the gain asked for;
  no subnormal is held; there is no cycle. (Lens 1.)
- The first audit's finding 1 is gone under either gate: the gain's rise across a pause is
  0.00 dB on every speech row, 0.03 dB at most after a loud passage. Reverberant tails add
  at most 1.19 dB. Chatter at the gate is not audible in the gain. (Lens 2.)
- Every other quotation is verbatim or accurate. BS.1771-1's Table 5 is the mean at 19200
  frames and 48 kHz. Kahan's citation. G.169's scope, its clauses 5.2 and 7.1.2. (Lens 3.)
- The revised surface compiles clean under the strict sets at three standards and passes
  the harness; `named`'s precedent for `is_chain`. (Lens 4.)

## Not checked

Listening. Recordings beyond lens 3's three. 5.1 end to end. The audit level, MSVC, the
bare-metal legs and waf for the prototype. newlib's and MSVC's `log` and `exp`. The four
unread sources of finding 16. The integer arithmetic, which is not designed.

## What the lead proposes

1. **Return to B**, the gate accepted on 2026-12-06, and withdraw C and D-B (findings 1, 2).
   No new decision is asked: C was never accepted.
2. **Measure on the harder signals and say what they show** (findings 3 to 6, 20): syllables
   of unequal level, P.56's level beside the syllables', the window with the limit out of
   reach and with three kinds of room, the start on speech, the cough, the materials at
   three input levels. The model is rewritten so; the design's section 5 follows it.
3. **Fix what needs no decision** (findings 7 to 13, 17 to 21, 23 to 25, 27 to 29, 31 to
   38).
4. **Put to the maintainer**, each with a proposal: the gate as the stage's own, or the
   four sources read first (16); the fixed-point contract in the first pull request (22);
   what `float` refuses (9, 10, 30); the 512 bytes (26); the example's times, given finding
   3; where the gain rests, given finding 4; and the names and the microphone's weighting
   (30).
5. **No third audit of the whole.** The method is now the one the first audit measured and
   the second measured again from another side. What remains is the integer arithmetic,
   which has its own audit ahead of the third pull request.
