# Audit of the design of `agc`

<!-- Copyright 2026 Timothy Place -->

The decision this record calls D56 is D59 since 2026-12-06: `ramped_biquad`'s row, the
stages by 3's and the state-variable filter's reached `main` first as D56, D57 and D58. The
record is left as it was written.

2026-12-05. The design of `agc<S, Ch, Weighting>` (`docs/designs/agc.md`, with PLAN.md's D56
and section 3.5) at `59049b4` was read by six independent reviewers, each through one lens,
none given the author's reasoning, and each required to verify a claim before reporting it
(by an executable model, by building a prototype against the library, by reading the cited
document). The lead then wrote a model of the design's section 4 again from the document,
re-ran the measurement behind each major finding of the method, built a program against the
library for one, and read the passages of the two documents the citation findings turn on.
This file is the record. The design is not changed by it: what follows from each finding is
the maintainer's to decide, and the last section says what the lead proposes. Paths under
the session's scratch directory do not survive it; the commands and outputs quoted here are
the record.

## Result

38 findings. The design as written should not be built: its method does not do what its
section 2 says of either use, with its own example numbers.

| Severity | Count | Meaning |
|---|---:|---|
| major | 12 | the design is wrong, would not build or pass its own checks as written, or would misbehave for a user |
| minor | 22 | a real point with a small fix or a narrow reach |
| note | 4 | recorded so the record is whole; no action owed |

The five that matter most:

1. **The gain does not hold in a pause** (finding 1). The gate tests the same slow mean
   that sets the level, so after a passage the gain rises until that mean has decayed to
   the gate: 2.4 dB after a passage 30 dB above the gate, with the example's numbers, in
   every pause.
2. **A programme does not come out at one loudness** (finding 3). A signal that fluctuates
   settles below the target by an amount that depends on the material, 2 to 4 LU apart,
   because the gain falls faster than it rises.
3. **In `float` the gain stops short of the gain asked for** (finding 5), by 0.08 dB at the
   example's release and by several dB at releases `make()` accepts.
4. **What the maintainer accepted as O1 rested on a description of ITU-T G.169 that the
   document does not bear out** (finding 7). It is put to him again.
5. **Fixed point changes what the first pull request fixes** (findings 8 and 9): K-weighting
   cannot be made in q15 at 44.1 kHz or above, so the detector's copy must be wider than the
   audio there, which changes D56's sentence about `Weighting`.

What the lead ran, on GCC 13.3, contraction off. The model is section 4 written again from
the document, in double unless said, with section 3's microphone numbers at 48 kHz (target
-20 dB, limits +24 and -12 dB, gate -50 dB, integration 2400, attack 4800, release 96000
frames):

```
g++ -std=c++17 -O2 -ffp-contract=off lead.cpp -o lead && ./lead
pause  passage   -10 dB  as designed               : gain -10.0000 ->  -5.7551 dB (+4.2449), moved on 22358 frames
pause  passage   -10 dB  gate on min(slow, 5 ms mean): gain -10.0000 ->  -9.9532 dB (+0.0468), moved on 2236 frames
pause  passage   -20 dB  as designed               : gain  +0.0000 ->  +2.4000 dB (+2.4000), moved on 16833 frames
pause  passage   -20 dB  gate on min(slow, 5 ms mean): gain  +0.0000 ->  +0.0265 dB (+0.0265), moved on 1682 frames
pause  passage   -30 dB  as designed               : gain +10.0000 -> +11.0373 dB (+1.0373), moved on 11300 frames
pause  passage   -30 dB  gate on min(slow, 5 ms mean): gain +10.0000 -> +10.0120 dB (+0.0120), moved on 1129 frames
pause  passage   -40 dB  as designed               : gain +20.0000 -> +20.1884 dB (+0.1884), moved on 5754 frames
pause  passage   -40 dB  gate on min(slow, 5 ms mean): gain +20.0000 -> +20.0031 dB (+0.0031), moved on 576 frames
stall  release      4800 frames: float  +23.9924 dB, double  +24.0000 dB
stall  release     96000 frames: float  +23.9234 dB, double  +24.0000 dB
stall  release    480000 frames: float  +23.3278 dB, double  +24.0000 dB
stall  release   2880000 frames: float  +20.2671 dB, double  +24.0000 dB
nan    after 0.1 s at -40 dB: gain +1.0266 dB; after 40 s of NaN frames: mean unchanged, gain +20.6315 dB
013    rise 1.7989e-05 Np against the bound 7.1955e-06 Np
009    held +20.000000 dB, applied to the first loud frame +19.999963 dB

g++ -std=c++17 -O2 -ffp-contract=off am.cpp -o am && ./am
noise at -30 dB, steady         : output -20.10 dB against a -20 dB target
noise at -30 dB, 100% AM at 2 Hz: output -22.09 dB against a -20 dB target
noise at -30 dB, 100% AM at 4 Hz: output -21.87 dB against a -20 dB target

g++ -std=c++17 -O2 -fno-exceptions -fno-rtti -ffp-contract=off -Iinclude -Ibuild/generated/include q15k.cpp build/libcatenae.a -o q15k && ./q15k
k_weighting_design at  32000 Hz: q15 made, q31 made
k_weighting_design at  44100 Hz: q15 refused, q31 made
k_weighting_design at  48000 Hz: q15 refused, q31 made
k_weighting_design at  96000 Hz: q15 refused, q31 made
```

"Pause" is a square wave at the passage's level for 60 s, then 10 s of white noise at
-60 dB. Each of these numbers agrees with the reviewer's own to the digits both give.

## Reviewers

| Lens | What it did | Findings |
|---|---|---:|
| 1. The method as arithmetic | A C++ model of sections 4 and 5 on glibc's libm, float and double; counterexamples at the bounds; random designs | 10 |
| 2. Fit with the library | A prototype of sections 3 to 6 against the real headers: clean under `tools/warnings/gcc.txt` and `clang.txt` with `-Werror` at C++17 and 20, the generic harness's four functions passed, fourteen probes | 10 |
| 3. The sources | Every cited document fetched and read whole as text, G.169's 30 pages included; each quotation checked; three small models | 8 |
| 4. Fixed point | Integer prototypes of section 8 against `detail/log_domain.h`, `dynamics_kernel.h`, `biquad.h` and `loudness_design.h` | 6 |
| 5. Requirements, battery and work plan | Section 9 against `conventions.md`, `catenae.sgra` and `check_requirements.py`; section 10 by mutation; section 11 against the commits that added the dynamics stages, their fixed point, their example and their probes | 11 |
| 6. What a user hears | A numpy model driven by synthetic speech over room noise, level steps, music and effects at 48 kHz; BS.1770 meters modelled; nine experiments | 9 |

Where two lenses found one thing it is one finding below, with both named.

## Findings

Each is cited by its number. "Lead" after the lenses means the lead reproduced it.

### The method

**1. Major. The gain rises in every pause before the gate holds it.** (Lenses 1, 3, 5, 6;
lead.) Section 2 says "the gain holds in a pause"; section 10's rows say "the gain's bits
unchanged" and, of G.169's noise test, "here the same bits". After a passage the mean falls
to the gate at 4.34 dB an integration time, and until it crosses the gain is asked to rise
and its release runs: about D² x integration / (8.69 x release) dB, D the passage's level
above the gate in dB. The table above is the measurement. Over synthetic speech at -20 dB
on room noise at -56 dB (lens 6) the gain rose 2.5 dB in a sentence pause on average and
3.1 at worst, 1.2 dB in a gap between words, the noise stepped up by as much, and the next
word began that much high. It does not accumulate: the attack takes it back. Both battery
rows fail a correct implementation, requirement 003's WHEN is on the mean and its test on
the signal, and O3's reason for leaving out a hold ("the gate holds the gain in a pause")
is the thing that is false. Measured remedies: a gate tested on the smaller of the slow
mean and a fast one (5 ms: the rise falls to 0.003 to 0.05 dB, lead; 0.02 dB a pause on
speech, lens 6; 20 ms: 0.45 dB), at one more coefficient and one more word of state. A
hold-off counted from when the gain last fell did not help (still 2.9 to 3.0 dB at 0.5 to
2 s, lens 6; not reproduced).

**2. Major. A gate fixed in dB cannot serve a talker whose level moves by 20 dB.** (Lens 6;
lens 3 for G.169.) Section 2's first use is "a talker near or far". With noise at -56 dB a
gate at -34 dB holds well for a talker at -26 dB and gives a talker at -46 dB no gain at
all; a gate at -50 dB serves the far talker and gives finding 1's rises for the near one;
noise 4 dB above the gate is raised 10 dB on average. G.169's noise tests B and C use noise
at the level of speech, which no test of level passes (finding 7). Requirement 010 owns the
behaviour as a limit; what the card owes is the window in which the gate works. G.169's
clause 7.2 allows "a fixed or adaptive threshold".

**3. Major. A fluctuating signal settles below the target, by an amount that depends on
the material; a programme does not come out at one loudness.** (Lenses 1, 3, 6; lead.) The
gain falls 20 times faster than it rises in the example, so it rides the peaks of the
level. Noise fully modulated at 4 Hz settles 1.9 dB low, at 2 Hz 2.1 dB (lead, above).
Speech-like bursts measured by ITU-T P.56's active level came out 2.1 to 4.8 dB under the
target over four ratios of speech to noise (lens 3). With the K-weighted programme numbers, material fed at
one loudness came out at -23.2 LUFS (pink noise), -25.4 (a pad and drums), -25.8
(dialogue), -26.8 (door slams) (lens 6). A detector as slow as a loudness meter's makes
finding 1 fatal instead: at 400 ms of integration the gain rose 13 dB after a passage 30 dB
above the gate. Music of 24.5 LU of loudness range came out at 2.3. Section 4's paragraph
on bias speaks of tones only, and requirement 002 of steady power only. Neither section 2's
"at one loudness" nor requirement 010 says this.

**4. Major. An onset overshoots by far more than the example's limiter can make good.**
(Lens 6.) Requirement 009 states that nothing looks ahead and not what it costs. Noise
stepping from -46 to -26 dB with the gain at +24 dB: 17.4 dB over the target, 214 ms to
within 3 dB. A 1 kHz tone from -46 to -6 dB: a peak of +21 dBFS, above full scale for 92 ms.
A cut from quiet dialogue to a loud effect: momentary loudness -5.5 LUFS against -23. The
limiter after it holds the ceiling by clamping tens of milliseconds of signal. Not
reproduced by the lead.

**5. Major. In `float` the gain stops short of the gain asked for, and `make()` accepts the
designs that do it worst.** (Lenses 1, 2, 5; lead.) Section 4 says "Settled ... g is d".
The recursion stalls once its step is under half an ulp of the gain, so the error grows
with the release, and a leveler's release is long: 0.08 dB at the example's 96000 frames,
0.67 dB at 480000, 3.7 dB at 2880000 (above). The coefficient and its complement are
rounded apart, so from some states it settles above `max_gain` (worst +1.09 dB over,
lens 1). Section 5 refuses only a coefficient that rounds to 1. Requirements 002, 007 and
008 each owe one number and there is no one number.

**6. Major. A frame that is not read does not hold the gain.** (Lenses 1, 2, 5; lead.) Step
2 freezes the mean when a frame's power is not finite; step 3 still runs on the frozen
mean. With a `biquad` weighting one NaN poisons the filter, every later frame is unread,
and the gain runs to the gain the frozen level asks for: +2.1 dB to +23.5 dB in 40 s
(lens 2's prototype). Section 10's row and requirement 011 say the gain is held. A finite
float sample above about 1.84e19 also has an infinite square.

### The sources

**7. Major. G.169 does not say what O1 says it says.** (Lens 3; the lead read clauses 1 and
7.2.) O1 as accepted: the hold "is what G.169's clause 7.2 names and its clause 7.3 asks
for", and "a gain that holds passes test A".

- Clause 7.2 is headed "Echo". Its threshold sentence is about echo: such a design "would
  probably be effective in preventing ALC gain changes in response to the level of the
  residual echo signal". It contrasts it with designs that "discriminate between speech and
  non-speech signals".
- Clause 7.3 has tests A, B and C. B and C put in noise at -28 to -13 dBm0, the level of
  speech; the design's gain moved 9 to 22 dB against the 1 dB allowed (lens 3's model).
- Test A's noise is 21 dB under the Recommendation's target; the example's gate is 30 dB
  under its own, so that noise is above the gate and the gain moved 33 dB. With the gate
  above the noise, finding 1 still moved it 2.85 dB.
- The scope, clause 1: "This Recommendation does not apply to subscriber-based level
  control devices". That is the microphone. It says nothing of programmes.
- Pages 15 to 23, which the design says were not read: clause 7.6 measures the output by
  ITU-T P.56's active speech level, within 1 dB of the target on speech at four ratios of
  speech to noise (finding 3); clause 7.7 names the "long hangover" and what it costs.

Every quotation in the design is verbatim or an accurate paraphrase (the reviewer's table);
what was wrong is what was built on them.

**8. Minor. O2's reason for not using the decoupled form is wrong.** (Lens 3.) "The
decoupled form's `max` assumes a reduction that rests at 0" is true of the paper's equation
14 and of the library's one-sided `to_rest`, not of equation 17, which follows a value both
ways. The paper's own reason for branching is knowledge of the time constants, which
requirement 013 needs, and it carries a caveat the design omits: branching "may yield
discontinuities in the slope of the gain curve".

**9. Minor. Step 2's mean sits where the paper objects.** (Lens 3.) Section 3.2 of the
paper prefers the detector in the log domain after the gain computer; step 3 is there, step
2 is before it in the linear domain, which the paper says gives "a lag in the attack
trajectory". The paper never puts its RMS detector ahead of a second smoother. And the
1 - 1/e point is the power's: the level is 2.0 dB short of a step at one time constant.

**10. Minor. Sources that give a method, missed.** (Lens 3; the lead read the first.)

- ITU-R BS.1771-1, Annex 2: momentary loudness is BS.1770's equation 2 "through a
  first-order IIR ... low-pass filter with a 400 ms time-constant" before the logarithm.
  That is steps 1 and 2 with K-weighting, published.
- ITU-T P.56, method B: a threshold on a 30 ms envelope with a 200 ms hangover. A published
  gate on level with a hold.
- Stone and others (1999), which Moore's review says gives a digital implementation of a
  slow AGC with a hold timer. Not read.
- Reiss and McPherson, ch. 6: "not retrieved" in the design, and cited by `expander.h` for
  its hold.
- ANSI S3.22, as Moore quotes it: an attack time is the time to within 3 dB after a step, a
  release time to within 4 dB. A published definition for the battery's step row.
- The TI reports' method is a detector of voice from the envelope's variation with an
  estimated noise floor, and SPRAAL1 states the fixed gate's failure: "any change in noise
  floor level would cause the VAD to output erroneous result".

**11. Minor. G.169's numbers, read closely.** (Lens 3.) Its 10 dB/s is "the maximum total
increase in gain ... over a one-second interval", so a 36 dB range needs a release of
3.07 s, not the 3.6 s of the first-order bound; its clause 7.4.1 limits the fall too, which
the example's attack exceeds; its clause 5.2 asks for "restricted gain or loss", so a
minimum gain has a source in kind; and O4 has better support than it quotes: the gain
"should ideally be reset to unity gain at the start of a call". The example's own bound on
its rise is 18 dB/s (lens 6).

### Fixed point

**12. Major. In q15 the mean has no resolution as section 8 writes it.** (Lens 4.) The
level formula leaves the mean in raw squared units, an LSB of 2^-30 of full scale squared
in q15, and the floored one-pole has a dead band of about its time constant in LSBs: at an
integration of 48000 frames a steady -50 dBFS never moves the mean off 0. The formula also
omits the shift it applies to the squares (6.02 dB low in q31). With the squares
left-justified the error is 0.000 dB at -70 dBFS at every time tried.

**13. Major. The weighting "in the audio's own format" cannot be K-weighting in q15, and
saturates in q15 and q31.** (Lenses 2, 4; lead.) `k_weighting_design<q15>::make` refuses
44.1, 48 and 96 kHz (above). O5 calls this a noise floor to be measured in the third pull
request; it is a refusal. And a `biquad`'s output saturates: BS.1770's own 997 Hz tone at
full scale is under-read by 0.22 dB, a 10 kHz sine by 2.5 dB, a 5 kHz square by 4.0 dB, and
the output passes the target by as much. The remedy, a detector's copy in Q4.27 with
`Weighting` over `port<q4_27, Ch>`, changes D56's "any ... stage over `port<S, Ch>`" and
the assertion and compile-fail case the first pull request would pin.

**14. Minor. The floored gain stalls short when it rises, and a leveler that only cuts
never returns to unity.** (Lens 4.) A rising gain stops about its time constant in LSBs of
Q8.24 short: 0.03 dB at a release of 96000 frames, 1.0 dB at 2.88 million. A falling one
arrives. A step that moves at least one LSB toward its target reached it from both sides.

**15. Minor. The power step's widths do not add up.** (Lens 4.) A q31 square times a Q2.14
weight needs up to 78 bits; with the meters' shift the product overflows a signed 64-bit
integer for every channel count. The least shift is 2 + ceil(log2 Ch), or a pre-shift of
16 + ceil(log2 Ch).

**16. Minor. Deferring the arithmetic hides what the first pull request fixes.** (Lenses 2,
4, 5.) `detail::dynamics_value_t<q31>` is `std::int32_t` today, so `agc_numbers<int32_t,
Ch>` is the primary template with an int32 gate and int32 weights, which section 8
contradicts (a 64-bit gate, Q2.14 weights, no complements). The design does not say what
`agc_design<q31, Ch>::make()` or the q31 state is in the first pull request. Statuses are
missing for a gate past the mean's range and for weights that round to 0.

**17. Note.** A mean of 0 must not reach `log2_q8_24`, whose contract is v >= 1; section 8
should give silence the family's -32 bits. (Lens 4.)

### The surface and the contracts

**18. Minor. Section 3's surface cannot be written as it stands.** (Lens 2.) `weighting()`
is declared for every `Weighting` and section 6 says the unweighted stage has no member to
return; `struct state;` cannot also be `no_workspace`'s kind of alias; "unweighted only"
names no mechanism, and as a plain member `make(spec)` fails inside `detail/made.h` for a
weighted stage; and no overload takes weights without a weighting, so step 1's advice
(weights of 1 / Ch) does not compile unweighted.

**19. Minor. A weighted `agc` is not constructible from its design.** (Lens 2.) The stage
contract says a stage that names a `design_type` "is constructible from one"
(CAT-STAGE-014); `tests/test_designs.cpp`'s trait fails for `agc<float, 2, biquad<float, 2,
2>>`. It would be the first such stage.

**20. Minor. The 512 bytes of a configuration.** (Lens 2.) A chain is exempt; an `agc` that
holds one is not unless `is_chain` follows the weighting, as `planar_section` and
`oversample` have it. A chain of two Butterworths in double as the weighting does not
compile. The design is silent.

**21. Minor. A const `Weighting` is accepted** as a distinct type that cannot be assigned.
(Lens 2.) `named`, `steady` and `parallel` refuse one through `detail::held_t`.

**22. Minor. `make()`'s table is silent on what rounding to S does.** (Lenses 1, 2, 4.) A
weight of 1e39 is infinite in float and 1e-50 is 0, so a design can pass in double and read
no frame; the status of a target less reference that overflows is unnamed; and whether
`from_table` enforces 200 dB is unsaid (the family's `valid_numbers` checks finiteness and
sign only).

**23. Minor. Requirement 013's bound is false in reachable states.** (Lenses 1, 5; lead.)
After `set_design()` leaves the gain beyond new limits the rise is 2.5 times the bound
(above), and in float rounding passes it in half of 200,000 random designs, by up to 0.9%.

**24. Minor. Requirement 007 has no bound beside the gate.** (Lens 1.) The gate is a
discontinuity: a power 1e-5 above it left the float gain at 0 dB and the double at +24 dB.

**25. Minor. Requirement 009 contradicts the step order.** (Lenses 1, 5; lead.) "Its first
frame is multiplied by the gain held before it"; section 7 says a frame's gain includes
that frame's power, and it does (above; with integration and attack 0 the first frame gets
-12 dB against a held +20).

**26. Minor. Summing the channels' powers moves the target and the gate with the channel
count.** (Lens 6.) One signal in two channels settles each at -23.1 dBFS against -20.1 from
the mono stage; noise that the mono gate holds passes the stereo one. Section 4 says the
3.01 dB and not this.

**27. Note.** Deriving from `one_to_one_immediate` costs nothing if the design is the first
member (104 and 120 bytes either way); `agc k{design, weighting}` deduces on GCC, though the
design says there is no guide; `weights_type` is an array of `double` where
`loudness_meter`'s is of its reading type; `Block` on the unweighted stage only makes
distinct types; `stage_traits<W>::opted_in` on a non-stage fires eleven other assertions
first; "`parallel` refuses" a recursive filter is true of `align::by_type` only. (Lens 2.)

### The requirements, the battery and the work

**28. Major. The first pull request as listed fails `scripts/check_requirements.py`.**
(Lenses 2, 5.) The sizes test cites no requirement, which the script fails;
`agc_fixed_point_run.cpp` has nothing to cite, requirement 012 covering only `Weighting` and
`Block` (the precedent, `47fdcca`, carried the sentence in CAT-COMPRESSOR-005 and had a
second case for `make()`); and `test_designs.cpp` is given CAT-STAGE-015 alone where its
siblings are in the 014 and 017 tests too.

**29. Major. The work plan omits what earlier comparable changes needed.** (Lens 5.)

- `README.md` names every stage and is at its budget: `python3 scripts/check_budgets.py`
  prints `README.md: 1000 of 1000 words`.
- No float probe. The link-stage gate rejects a software-double routine in a named probe
  image; `13a7395` added `bench/probe/dynamics_probe.cpp`, a call in `designers_probe.cpp`
  and rows in `bench/ceilings.json` for the dynamics. The plan has a probe for q31 only.
- Section 7 has no Arithmetic row; `compressor.h` states where `logf` and `expf` run on the
  M4F, M33 and M55, corrected once from disassembly (`e053d3d`).
- "in `catenae_tests` beside the dynamics'": that image passed the M55's 2 MB of code at
  the audit level by 900 bytes (`a2c317f`), and the analyzers were moved out for room.
- On the emulated legs `compressor_f32` costs about 3,560 instructions a frame on the
  soft-float M4; the battery's rows at the example's times need millions of frames a case.
  No `CATENAE_TEST_EMULATED` plan.
- The second pull request lacks `examples/CMakeLists.txt`, `wscript`'s example list, and the
  test that the example's tables are `make()`'s.

**30. Major. The limits have drifted between the design and PLAN.md.** (Lenses 1, 5.)
Section 7 says "section 9's four"; section 9 has three. PLAN 3.5's four are others: two of
them (not a loudness normalizer; the powers add) have no requirement and no test, and
requirement 011 is not in PLAN. Section 1 lists O3 to O5 as open; D56 says one thing is.

**31. Minor. The requirements are not in the form the pilot documents have.** (Lenses 2,
5.) Three cite "section 4's" or "the card's" of a file the plan deletes, where `gain.sdoc`
carries its equations; none has the TITLE the grammar requires; 002, 005, 007, 008 and 010
owe a number ("512 compiles, 516 does not"); 001, 005, 006, 011 and 012 are several
promises each.

**32. Minor. Behaviour with no requirement.** (Lens 5.) At g = 0 the output is the input
bit for bit; a time of 0 is instant; a gate below -192.7 dB lets the gain rise in silence;
`weighting()` changed between calls; a weighting that is not in place; `holds_view` passed
on; the audit level's checks on `run`'s buffers; `Ch` >= 1.

**33. Minor. What the battery would not catch.** (Lens 5.) Weights ignored (the K-weighted
row is stereo, where BS.1770's weights are 1 and 1); a weighting reading samples the gain
has written (no row is in place with a weighting); `>` for `>=` at the gate; attack and
release swapped in stage and model alike (no analytic 1 - 1/e row); the hold across calls
(the harness feeds full scale, never gated); the reference ignored, unless 008's bound is
under 0.69 dB.

**34. Minor. The compile-fail cases.** (Lens 5.) A case has one defect and one `// Expect:`
line; `agc_weighting_port.cpp` is given two. Section 6 has seven conditions and three
cases. And `up2` does not reach the frame-synchronous assertion: a 1:1 stage that works in
blocks (`fft_fir`) does.

**35. Minor. Order, and what becomes of the document.** (Lens 5.) The third pull request
changes the second's example, ratchet file and probe, so "the first is the only one the
others wait for" is not so. Removing the design leaves PLAN 3.5 and D56 pointing at it, and
neither later pull request lists `PLAN.md` or `CLAUDE.md`. Section 12's unchecked
quotations and open decisions have no home afterwards. The guide's page quotes bench
numbers, so within the second the order is workloads, the CI run, the records, the page.

### The examples and the words

**36. Minor. The examples' numbers.** (Lens 6.) Unity is the wrong place to start for a far
talker: at -46 dB the output is first within 3 dB of the target after 10.9 s. The
detector's high-pass leaves rumble and DC in the audio, raised by the whole gain (rumble at
-30 dBFS out at -11 dBFS, peaks over full scale): the microphone example should high-pass
the audio ahead of the stage. And an attack of 100 ms makes it a compressor at the rate of
phrases, 4.9 dB of gain movement within a sentence.

**37. Note.** The design and PLAN write LKFS where the library writes LUFS; "gate" already
has four senses in the library, which the glossary's row must tell apart; `reference_db` is
redundant with the target and the gate, a convenience; the TI documents are headed "White
Paper"; `docs/designs/` is in neither CLAUDE.md's list of homes nor PLAN 11.1. (Lenses 3,
5, 6.)

**38. Note.** Step 3 on a constant gain asked for ends in a cycle of period 2 in about 1 in
80 random designs, in float and in double, so "until the gain is still" needs a tolerance.
(Lens 1.)

## Checked and found sound

- The prototype of sections 3 to 6 builds clean under the strict sets at C++17, 20 and 23
  and passes `reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold` and
  `chunking_is_bit_exact`, unweighted, high-passed and K-weighted, at `Block` 1, 7 and 64,
  alone and in a chain with a `limiter`; in place it writes the same bits. (Lens 2.)
- Every name the design takes from the library exists as cited, and `agc_scalars_of` must
  live in `src/dynamics_design.cpp` as it says. `constexpr` and `CATENAE_CONSTINIT`
  configurations from tables work; a table out of range does not initialise a constant.
  (Lens 2.)
- The static line: square waves settle on clamp(target - L) within 0.001 dB in double. The
  3.01 dB of two channels. `exp(0)` is exactly 1; with both limits 0 the output is the
  input on every frame. The mean reaches 0 in 44 integration times from full scale. The
  step response has no overshoot. No drift over a minute of speech. (Lenses 1, 6.)
- Requirement 008 on a steady signal: a 997 Hz tone reads -23.01 LUFS; pink noise -23.35
  momentary. (Lens 6.)
- Every quotation of the paper, G.169, BS.1770, Tech 3341, Moore and the TI reports is
  verbatim or accurate; equation and section numbers of the paper are right; step 3 is its
  equation 16. (Lens 3.)
- Fixed point: the two-halves product is exact against 128 bits over 2e7 cases; the level
  by leading zeros is within 6e-8 bit; refusing +24.08 dB matches the compressor's make-up;
  with the mean left-justified all three formats follow the double stage within 0.018 dB.
  (Lens 4.)

## Not checked

Real recordings and reverberant tails, which lengthen finding 1's rise; listening; 5.1's
weights end to end; the audit level, MSVC, the bare-metal legs and waf for the prototype;
the M55 image's size and the emulated legs' times with the battery added; newlib's and
MSVC's libm; StrictDoc on a drafted document; the C ABI's manifest for a configuration of
two parts; Stone and others (1999), Reiss and McPherson, Zölzer and Lyons.

## What the lead proposes

Nothing below is done. Each is the maintainer's.

1. **Change the method before anything is built** (findings 1 to 4, 6). The design's
   section 4 is revised and audited again, not patched in its wording:
   - the gate tested on a fast mean as well as the slow one (finding 1's measured remedy),
     a time of the spec;
   - step 3 skipped when the frame was not read (finding 6);
   - the bias on fluctuating signals, the onset's overshoot and the gate's window stated
     as numbers on the card and pinned, with the example's numbers chosen against them
     (findings 2 to 4, 36).
2. **Decide what the programme use is** (finding 3). Either the stage is offered for a
   programme as a leveler with its offsets by material stated, or that use waits for a
   method that earns "one loudness" (a gate relative to the running level, as BS.1770's
   relative gate is). The first is honest and small; the second is a different stage.
3. **Put O1 again** (findings 7, 10, 11). Proposed: the detector cites ITU-R BS.1771-1
   Annex 2 where it is K-weighted and the compressor paper's equation 10 otherwise; the gate
   cites ITU-T P.56's method B for a threshold with a hangover, if finding 1's remedy is
   taken in that form; G.169 is cited for its scope as it is, for the maximum gain and the
   rate of rise, and for test A alone of its noise tests, with B and C named as not met.
4. **Decide the `float` gain** (finding 5): refuse in `make()` a release beyond a stated
   settling error in S, or hold the gain in double in the float stage, which needs a word
   on what `float` accumulates in.
5. **Decide the fixed-point detector now** (findings 12, 13, 16): a copy in Q4.27 and
   `Weighting` over that port in fixed point, so D56's sentence and the first pull
   request's assertions are right from the start.
6. **Then rewrite sections 3 and 9 to 11** from the findings that need no decision (14, 15,
   18 to 35): the surface as it can be written, the requirements in the pilot's form with
   their numbers, the battery's missing rows, and the work plan's missing files.
