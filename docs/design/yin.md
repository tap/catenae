<!-- Copyright 2026 Timothy Place -->

# YIN, a pitch detector: its design

**Status: designed on 2026-12-26, and decided on 2026-12-27 with its three questions answered (Y10
to Y12): it is D75. No library code of the detector was to be written until the maintainer said
that a reading by someone qualified was done (Y2, section 2.2); on 2026-12-30 he said that the
detector is cleared (Y14), and its code may be written.** What did not wait is this document, its
model and the mend of the analyzer contract (Y6, section 12). It was read twice on 2026-12-26, by
three reviewers and then by two, and is revised by what each found:
`docs/audits/2026-12-26-yin-design.md`.

**On 2026-12-30 the maintainer moved the detector out of catenae (Y13): it goes with the pitch
shifters to `tap/catinuum`, a library for pitch and time, written on catenae's public surface as
catedyn and cat-af are, and this is that library's design, kept here with its sketch and its audit
until that library's first pull request takes it.** Nothing of the detector's design changes by the
move. Where it speaks of catenae's own header, card, requirements, battery, ratchet rows, probe set,
example, C ABI section, notebook, guide page and glossary rows for the detector, read catinuum's;
where it says CP or C9, read that the analyzer contract's mend alone was catenae's, which is done,
and that C9 does not wait for the detector. Y11's addition to CAT-STAGE-027's list (section 11.1) is
not made in catenae. Y2 held wherever the code was to be written, until Y14.

D73, as it first read, made a pitch detector catenae's, an analyzer beside `autocorrelation`, YIN the first, by a
design of its own, on issue 132. This is that design. `yin<S, Ch, Longest, Hop, Window>` reads a
signal inside a `tap` and says, every `Hop` frames and for each channel, the period of what it heard
and how far from periodic it was. It is steps 1 to 5 of de Cheveigné and Kawahara's method, with
step 5's place read by a sinc.

Section 1 is what the maintainer settled. An item marked (Y3) is a row of it, and one marked (N3) a
row of section 14, what this design decides that no answer covers. Where this document and `PLAN.md`
disagree, `PLAN.md` is right.

**How numbers are cited.** Each names the part of the sketch that prints it, as `rates`. The sketch,
`docs/sketches/yin/`, is throwaway: the detector whole over the library's public headers, a model of
the paper in `double` written from the papers alone, and the programs. Its `README.md` says what
each part shows, and `out/<part>.txt` keeps its output.

```sh
bash docs/sketches/yin/run.sh BUILD - rates          # one part, or several by name
bash docs/sketches/yin/run.sh BUILD PLUGIN.so count  # the counts; PLUGIN.so is bench/README.md's
```

Unless a line says otherwise the detector is the *usual* one, `yin<float, 1, 300, 120, 360>`, behind
section 7's chain by 4 at 48 kHz, its threshold 0.1 and its highest pitch 0.175 cycles per sample.
*Frames* are of the detector's input; at 12 kHz a frame is 83.3 µs. A pitch is *gross* when it lies
more than 316 cents from the true one either way, which is the paper's 20 % above and 17 % below, so
a little stricter than its count, and *none* when the detector gave no pitch. Signals are synthetic
(Y9). A `saw` and a `pulse` have those waves' partials, each at a phase drawn at random, unless a
line says *in phase*: then they are the waves themselves, as the notes that end, `quiet`'s, always
are. A *worst* figure is the worst of the results that part ran, and no bound. A number marked
(arithmetic) follows from the rates and is printed by nothing.

## 1. What was settled

The maintainer's: Y1 to Y9 on 2026-12-26, Y7 by precedent and not asked; Y10 to Y12 on 2026-12-27,
the answers to section 13's questions; Y13 and Y14 on 2026-12-30.

| Row | What was settled |
|---|---|
| Y1 | The detector knows nothing of the rate. A decimator the library has (by 4, 8 or 16; by 2 or 3 at low rates) brings it near 12 kHz, the host picking one of the chain types when it learns its rate. An analyzer has no backing. |
| Y2 | As for the partitioned FIR: the design, the model and the contract's mend go on, and no library code of the detector is written until the maintainer says that a reading by someone qualified is done, which includes looking up FR 2825505 at its register. |
| Y3 | Steps 1 to 5 of the paper, step 5's parabola replaced by a 16-point sinc read of the paper's own difference function (Boersma, equation 22). Step 6 is left out, and the card says so. |
| Y4 | A result is each channel's period, in fractional frames and 0 for no pitch, and its aperiodicity, the best dip's depth. An `rms_meter` beside it gives the level. |
| Y5 | The caller puts `sanitize`, the decimator and the low-pass in the chain. The card, the example, the guide and the C ABI show it and say what happens without each. A ready-made chain may come later. |
| Y6 | The analyzer contract's mend first, a small pull request of its own; then the detector; both before C9's freeze. |
| Y7 | `float` and `double` first; fixed point after a model the maintainer has read. |
| Y8 | The names are `yin`, `yin_spec` and `yin_design`. |
| Y9 | The evidence is synthetic signals and a synthetic room, no recorded database. |
| Y10 | A dip's depth, which step 4 compares, is read by the paper's own parabola. Only the place is read by the sinc. |
| Y11 | A spec's `lowest` and `highest` are 0 by default, the type's own range. CAT-STAGE-027's list gains "a bound of a search", and the card and the page tell a reader to give `highest`. |
| Y12 | The low-pass the pages show is at 0.2 cycles per sample of the detector's rate. |
| Y13 | *2026-12-30.* The detector is not catenae's. It goes with the pitch shifters to `tap/catinuum`, a library for pitch and time, on catenae's public surface, and this design is that library's, taken as written by its first pull request. Y2 holds wherever the code is written (until Y14), and of Y6 only the mend was catenae's, which is done; C9 does not wait for the detector. Y11's addition to CAT-STAGE-027's list is not made in catenae. |
| Y14 | *2026-12-30.* The detector is cleared: the maintainer's word, which ends Y2's wait, and its code may be written, in catinuum. The partitioned FIR's wait is its own and is not changed by it. |

## 2. Scope and sources

### 2.1 Scope

In it: the analyzer, its spec and its design; the chain a caller puts ahead of it, shown and
measured; the battery, the harness, the C ABI's section, the example, the notebook and the guide's
page.

Not in it: a pitch shifter, a library's (D73); more than one pitch at a time; a decision that a
sound is voiced beyond a dip's depth against the threshold; a tracker over results (step 6, a
median, a held note); a note's name or its cents, which a caller makes from the period with a
logarithm; a range that follows the rate inside one type (Y1).

### 2.2 Sources

Read:

- A. de Cheveigné and H. Kawahara, "YIN, a fundamental frequency estimator for speech and music",
  *J. Acoust. Soc. Am.* 111(4), April 2002, pp. 1917-1930. "The paper" below. The method, its
  threshold of 0.1 and its rule that the window is no shorter than the longest period.
- P. Boersma, "Accurate short-term analysis of the fundamental frequency and the harmonics-to-noise
  ratio of a sampled sound", *Proc. Institute of Phonetic Sciences* 17, University of Amsterdam,
  1993, pp. 97-110, equation 22: the read in the lag domain, a sinc under a raised cosine.
- J. B. Allen and D. A. Berkley, "Image method for efficiently simulating small-room acoustics",
  *J. Acoust. Soc. Am.* 65(4), April 1979, pp. 943-950, equations 10 and 12 and Appendix B: the
  synthetic room.

Used by the sketch and not read: C. F. Eyring's formula of 1930, which sets the room's walls, so the
time measured is quoted and not the one asked for; and G. E. Peterson and H. L. Barney's mean
formants of 1952, at which the `vowel` has its peaks. Neither is in the library.

The authors' own program was not opened. Nothing is carried from DspTap or TapTools, so `NOTICE.md`
gains nothing. TapTools at `a2b2260` (`tune.h`) was read as a host's need: 55 Hz to 2 kHz, a result
every 256 frames at 48 kHz.

Patents that a search found, among others, each with the status Google Patents listed on 2026-12-26:

| Number | Title | Date | Listed |
|---|---|---|---|
| FR 2825505 B1 | Method for extracting the basic frequency of a sound signal by means of a device implementing a self-correlation algorithm | granted 2003-09-05 | Expired - Fee Related |
| WO 2002/097793 A1 | Method for extracting the fundamental frequency of a sound signal | published 2002-12-05 | Ceased |
| US 7,660,718 B2 | Pitch detection of speech signals | granted 2010-02-09 | Active |
| US 8,775,179 B2 | Speech-based speaker recognition systems and methods | granted 2014-07-08 | Active - Reinstated |
| US 9,026,435 B2 | Method for estimating a fundamental frequency of a speech signal | granted 2015-05-05 | Active |
| US 9,147,385 B2 | Continuous score-coded pitch correction | granted 2015-09-29 | Active |
| US 9,905,250 B2 | Voice detection method | granted 2018-02-27 | Active |
| US 10,460,711 B2 | Crowd sourced technique for pitch track generation | granted 2019-10-29 | Active |

No library code was to be written until the maintainer said that a reading by someone qualified was
done, which included looking up FR 2825505 at its register (Y2). On 2026-12-30 the maintainer said
that the detector is cleared (Y14).

## 3. The type and its card

```cpp
template <typename S, std::size_t Ch, std::size_t Longest, std::size_t Hop, std::size_t Window>
class yin;
```

`Longest` is the longest period, in frames. `Hop` and `Window` are the analyzer's own. The usual
detector's 300, 120 and 360 are 40 Hz, 10 ms and 30 ms at 12 kHz.

| Refused where the type is formed | Why |
|---|---|
| `S` not `float` or `double` | Y7 |
| `Window` not a whole number of `Hop`, or `Hop` 0 | the window is summed by hops |
| `Longest` under 3 | no lag is left to search |
| `Window` under `Longest` | the paper's rule: a shorter window can be wrong over part of a period |

It has an analyzer's members (`PLAN.md` 6.2); the one surface for parameters (`PLAN.md` 3.3,
CAT-STAGE-014), a `design_type`, a constructor from one, and `design()` and `set_design()`, both
`noexcept`; and `from_spec()` (CAT-STAGE-017, D64's name). `rests_at_zero` is true. So
`tap{detector}` deduces its channels, `stage<yin<...>>()` finds the tap, and
`apply_design<yin<...>>()` sets the design (CAT-TAP-004 to 006), as `check` does.

The result is `std::array<yin_result<S>, Ch>` (Y4):

| Member | Meaning |
|---|---|
| `period` | Frames of the detector's input, fractional, greater than 1 and less than `Longest` + 1; 0 for no pitch. It can lie a little outside the range asked for (section 4). |
| `aperiodicity` | On [0, 1]. With a pitch, the depth of the dip taken, below the threshold; with none, the least depth found, 1 where there was no dip. |

At rest, before the first result, both read 0, and `results_ready` is what tells that from a pitch
(N4). The state is one ring of past frames a channel, a set of sums for each hop of the window and
one for the hop so far, and one curve the channels share: `Ch` (2 (`Longest` + 13) + (`Window` /
`Hop` + 1) (`Longest` + 10) + 2) + `Longest` + 10 values and 16 bytes. The usual detector's is 8,728
bytes, 16,200 in stereo and 17,440 in `double`; its configuration is 12 bytes, and the sinc's rows
are 2,048 bytes of constants (`check`).

The card, in the fields the library's analyzers have. Its paragraph, ahead of the table, says the
method (steps 1 to 5 of the paper, the place by a sinc, and that step 6 is left out) and what is
assumed of the caller: an input band-limited well under its own Nyquist and finite, which section
7's chain makes of most inputs.

| Field | |
|---|---|
| Ports | `port<S, Ch>` in, none out |
| Configured | by a `yin_design<S, Longest>`, the lags searched and the threshold; set between calls, whole at the next result. Give the highest pitch: at 0 the search starts at 2 frames (Y11) |
| Results | every `Hop` frames, over the last `Window` and the `Longest` + 9 before them; a call that ends several hops leaves the last alone to read |
| Result | each channel's period, 0 for no pitch and up to a lag outside the design's lags, and aperiodicity, at (`Window` - 1 + period) / 2 frames before the last frame read |
| State | past frames, each hop's sums and the hop so far, one curve, the latest result; rests at zero; no workspace |
| Formats | `float`, `double` |
| Cost | by the lags and the frames, not by the range searched; the search in the call that ends a hop |
| Contraction | pinned with it off; under a caller's flags a fused multiply-add can move a sum by an ULP, and a result with it |
| Limits | section 9's |

**A caller who wants every result** passes at most one hop of the detector's frames in a call, `Hop`
times the factor of the host's: 480 at the usual detector by 4. In calls of 512 frames 25 of 400
results are gone before the call returns, in calls of 1024, 211 of 398 (`check`). `results_ready`
times `Hop` is where the latest result ended, counted from reset in the detector's frames, so a
caller who knows how many frames the detector was given, the chain's output count, knows how old a
result is when a call returns.

## 4. The spec and the design

```cpp
template <typename S>
struct yin_spec {
    S lowest    = S(0);   // the lowest pitch searched for, in cycles per sample; 0: 1 / Longest
    S highest   = S(0);   // the highest; 0: the shortest lag the search has, 2 frames
    S threshold = S(0.1); // the depth a dip must be under
};
```

with a `with_` setter for each member (CAT-STAGE-015). The pitches are in cycles per sample *of the
detector's input*, so a caller writes `cycles_per_sample(2100.0f, 12000.0f)` with the rate the
decimator leaves, and the detector learns no rate (Y1).

`yin_design<S, Longest>::from_spec()` is `constexpr` and works in `S` alone, so a `float` detector
designed at run time links no software double (`count`: 0 routines on the M4F and the M33, whose
units have no double). It holds the shortest lag, floor(1 / `highest`), the longest, ceil(1 /
`lowest`), and the threshold.

| Asked for | Answer |
|---|---|
| a pitch below 0, any member not a number, a threshold not inside (0, 1), `lowest` above `highest` where both are given | `invalid_argument` |
| lags that are not 2 <= shortest < longest <= `Longest` | `out_of_range` |

A quotient within four times the format's epsilon of a whole lag, relative, is that lag, so 1 /
`Longest` is a pitch the type has: checked for every `Longest` from 20 to 1019 in both formats
(`check`).

The range bounds the *search*. It does not lower the cost: a dip's depth at any lag needs the sums
of all the shorter ones, and the sums run to the type's `Longest` whatever `lowest` is, so that a
design set later finds its window full. It does not say that a tone lies outside it, and **`highest`
at 0 does not mean that every tone is read**: a clean sine is read right to 0.221 cycles per sample,
2650 Hz at 12 kHz, with either `highest`, and above that often as a fraction of itself (section 9).

**A result can lie outside the range.** The lags are rounded outward to whole ones and the place is
read between lags, so a period is greater than the shortest lag less 1 and less than the longest
plus 1. A sine is read to 20.50 frames where `lowest` is 1/20, 43 cents under it, and to 100.50, 9
cents, where it is 1/100; and from 9.52 frames, 85 cents over, where `highest` is 1/10 (`check`).

**The defaults.** `yin_spec{}` searches as far as the type goes, at the paper's threshold, and makes
a design in every type. A conventional frequency at 48 kHz, CAT-STAGE-027's rule, could not: 40 Hz
there is a lag of 1,200, which a type of 300 refuses. So these are zeros (Y11), and the card and
the page say to give `highest`.

## 5. The method, step by step

`x` is the input, `W` is `Window`, and the newest frame of a hop's end is `x[n]`.

| Step | The paper | Here |
|---|---|---|
| 1, 2 | The difference function, equation 6: d(k), the sum of (x[j] - x[j+k])^2 over a window of W at the instant analysed; every frame | The same sum with the window's last frame the newest, each frame against the past, so nothing waits for a frame to come. A result each `Hop`. |
| 3 | d'(k) = d(k) / ((1 / k) (d(1) + ... + d(k))), equation 8 | The same |
| 4 | The smallest lag whose d' has a minimum under the threshold; with none, the global minimum | The first half. With none, the period is 0 and the aperiodicity the least depth (Y4). |
| 4, whether the dip is a sound's | Nothing said of rounding | No pitch where the running sum of equation 8 there is not above a floor (section 6, N12) |
| 5, a dip's depth | The ordinate of a parabola through d' at the minimum and its neighbours, used in step 4's choice | The same, held at 0 or more (Y10) |
| 5, its place | The abscissa of a parabola at the corresponding minimum of d, not of d', which would be biased | d again, by a sinc over 16 lags and not a parabola (Y3) |
| 6 | The best estimate near each instant, then a search again near it | Left out (Y3) |

**The place.** From the lag step 4 chose, the search walks to d's own minimum, which is there or at
a longer lag, since the mean that divides d' pulls it to shorter ones; it goes no further than the
design's longest lag. It then halves its step five times over reads 1/32 of a lag apart, and ends
with a parabola through three of those, held within half such a step: 12 reads of 16 products. A
read is equation 22's: a sinc under a raised cosine over 8 lags on each side, from a constant table
of 32 rows. It is not Boersma's use of it in three ways. His is a read of an autocorrelation, and
this one is of d. He first brings the lags to half a sample by upsampling in the frequency domain,
and takes up to 500 of them a side; here the lags are whole, the low-pass ahead stands in for that,
and there are 8 a side. And each row is divided by its own sum, at most 1.63e-4 from 1 (`check`),
which he does not do; a constant then reads as itself, and no accuracy moves by more than 0.01 cent
(`read`, N6). A read near lag 0 takes d at a lag below 0 as its mirror. d over a window that stands
still is not even in the lag, so that is an approximation, exact for a steady tone over whole
periods and reached only by periods under 8 frames. The sums run 9 lags past `Longest` so that no
read passes the end.

**The read has a corner at each whole lag**, where equation 22's taper changes length. The last
parabola is taken across it, so by a whole lag the period is a few thousandths of a frame from where
the read is least (section 6).

**Why a sinc.** The paper finds a parabola accurate unless the signal is strong above about a
quarter of the sampling rate. By the model, worst over 24 pitches from 800 to 2000 Hz, clean, in
cents (`read`):

| | Parabola | 8 lags | 16 lags | 24 lags |
|---|---|---|---|---|
| sine | 4.42 | 2.28 | 0.34 | 0.11 |
| sawtooth | 4.75 | 1.94 | 0.35 | 0.18 |
| pulse | 6.41 | 1.62 | 0.36 | 0.24 |

**What the paper reports is not claimed here.** Its gross errors on speech fall from 10.0 % at step
1 to 0.77 % at step 5 and 0.50 % at step 6, with a prefilter of its own (a 1 ms average) and a
window of 25 ms (its Table I). Nothing here ran its database (Y9).

## 6. Numerics

**No sum is subtracted from.** Each frame's term is added at every lag to the hop so far; at a hop's
end the window's hops are added again, oldest first. So a loud frame leaves no rounding behind it:
after 120,000 frames of 1e38, of infinity or of NaN, a result 720 frames on is a fresh detector's,
bit for bit (`check`). Four frames are added in a pass over the lags, with the bits of one at a
time, so every split of the input gives the same bits, by section 7's chains as well (`check`).

**The floor.** The dip step 4 takes is a pitch only where the running sum of d is a sound's: above
64 e^2 E + 128 `Window` m for each lag it holds, to the lag after the dip, where e is the format's
epsilon, m its smallest normal value and E the window's sum of squares, which the sums hold at lag 0
in the place of d(0), so it costs a multiply and an add a frame and no memory. The first term is
what the input's own last bits can put at a lag: a difference of 8 epsilon of its rms. The second is
what underflow can lose. Where the sum is not above it there is no pitch, and no longer dip is
looked for: one that passed could be at a multiple of its lag. Without the floor, section 7's chain
gives confident wrong pitches, at an aperiodicity of 0, in two cases (`quiet`):

- **A constant.** The recursive filters end in a cycle of a few units in the last place. Of 200
  constants from 1e-6 to 1 either way, 60 to 76 by factor read as a pitch in every result at the end
  of a second, 0.1 by 4 as 1500 Hz.
- **A note that ends in digital silence.** The filters decay until their squares underflow at the
  short lags and not yet at the long. By 4, of 3216 sawtooths 89, and of as many sines 90, gave a
  pitch from a window wholly after the end, up to 49.0 ms after it.

With it no constant does at any factor, for which a sixteenth of it is enough, and no ended note by
2, 4, 8 or 16. By 3 a few still do, and neither from rounding nor from underflow: it is the ring of
that chain's own filters, a limit (section 9). What the floor costs is a tone far under a constant:
at each of 11 periods from 5.8 to 290 frames, by 0.1 dB, a sine is read as itself to 120.0 dB under
one and has no pitch from 120.5 (`check`), and through the chain one that fades goes from its own
pitch to none at every factor (`quiet`).

A `dc_blocker` ahead of the chain ends both cases too, the notes tried by 4 (`quiet`). The floor is
taken instead because it leaves Y5's chain its three stages, asks nothing of the caller, and holds
for a detector used alone.

It is of the detector's own input. What the chain takes away can leave last bits that pass it: a
tone at the input's own Nyquist over a constant 80 to 200 dB under it was given a pitch by 3 in 30
draws of 200, and by no other factor (`quiet`).

**A sum that is not finite, or is under the floor**, gives no pitch and aperiodicity 1: silence, a
constant, and a window with a NaN, an infinity or an overflow in it. The last result a bad sample
takes ends at most 668 frames after it (arithmetic), and the first right one 669 to 788, by its
place in a hop (`check`). Any input gives a finite result in section 3's ranges.

**Levels.** In `float` a tone reads right from 1e-18 to 1e16, whether the thread flushes subnormals
or keeps them. A sine alone is read to 357.8 dB under 1 and has no pitch from 358.3; near there it
is read up to 20.2 cents out where they are flushed (`check`).

**Against the model**, which searches the read for its least on a grid of 1/64 of a lag and then by
golden section (`agree`, every result from rest on). The two never part on whether there is a pitch,
in 24,820 results, and the aperiodicity differs by at most 1.2e-15. The period:

| | Results with a pitch | Worst, frames |
|---|---|---|
| tones clean, in noise and gliding, behind the chain | 3,868 | 2.9e-3 |
| periods within 0.02 of a whole lag, clean and at 20 dB, behind the chain | 11,151 | 5.5e-3 |
| a sine with noise over the detector's whole band, given to the detector itself | 2,761 | 0.93 once, else under 1e-2 |

The second row is the read's corner; its worst is 0.40 cents. The third is a window that is still
partly the silence before the tone, where d has two lows within a lag of each other and of nearly
one depth, and the detector's halving takes the one and the model's search the other. So CAT-YIN-006
states the steps and pins their bits, and the distance from the least is a limit (section 9).
`float` differs from `double` by at most 0.013 cents and 6.9e-7, and never parts from it (`agree`).

**What it links**: no maths library, and in a `float` detector no `double` at run time. The rows are
made in a constant expression in `double` and pinned by fingerprint, as the library's other constant
tables are.

## 7. The chain ahead of it

```cpp
sanitize<float, 1>{} | iir_down_by<float, 1, Factor, economy>{} | butterworth<float, 1, 2>{low_pass}
                     | tap{detector}
```

The low-pass is second order at 0.2 cycles per sample of the detector's rate, 2.4 kHz at 12 kHz
(Y12). The detector's design gives `highest` as 0.175 cycles per sample, 2100 Hz at 12 kHz (Y11). The
host picks the chain when it learns its rate:

| Rate, Hz | Factor | Detector's rate, Hz | Lowest pitch, Hz | Hop, ms |
|---|---|---|---|---|
| 22,050; 24,000 | 2 | 11,025; 12,000 | 36.75; 40 | 10.9; 10 |
| 32,000 | 3 | 10,667 | 35.6 | 11.25 |
| 44,100; 48,000 | 4 | 11,025; 12,000 | 36.75; 40 | 10.9; 10 |
| 88,200; 96,000 | 8 | 11,025; 12,000 | 36.75; 40 | 10.9; 10 |
| 176,400; 192,000 | 16 | 11,025; 12,000 | 36.75; 40 | 10.9; 10 |

(The last three columns are arithmetic.) A rate below 22.05 kHz wants a type of its own, with no
decimator or another `Longest`; none was measured.

The period times the factor is the host's frames, which is what a control of `unit::frames` takes, a
`feedback_delay`'s time for one. The chain writes the decimated audio, which most callers ignore, to
an output that holds `max_outputs_for(n)`.

**What each part is for**, the words Y5 asks of the card and the pages:

- **Without `sanitize`** a single NaN or infinity stays in the recursive filters' states, and the
  detector gives no pitch from then until a reset: 250 results of 250. With it, none of the 250 is
  touched. A finite spike of 100 costs three results, 30 ms, either way (`bad`). `sanitize` passes
  every finite sample, so it does not make the chain safe from all of them: one sample at the
  largest value a float has costs 7 results, but two running of 3e38, or four of 2e38, overflow the
  recursive filters, and there is no pitch until a reset. Runs of 64 at 1e38 do not (`bad`).
- **Without the decimator** the lags are the rate's: 40 Hz at 48 kHz is 1,200 of them, four times
  the sums on four times the frames (arithmetic).
- **Without the low-pass** bright sounds are misread. At 48 kHz a pulse train, clean, gives 8 with
  no pitch and 2 gross of 24 from 41 to 200 Hz, 13 gross of 24 from 200 to 800 Hz and 14 of 24
  above; a sawtooth's worst error is 8.32 cents where with it, over forty times the results, it is
  0.46 (`rates`).
- **An `rms_meter`** (Y4) goes in a tap beside the detector's. At the detector's `Hop` and `Window`,
  just before it, it reads the level over the last `Window` frames the detector heard; a result also
  compares those with the `Longest` + 9 before them, which the meter does not hold (N9). It moves no
  bit of the pitch and takes 32 bytes (`check`). It reads a constant as the level it is, so it is
  not what tells silence from sound; the detector's own floor is (section 6).

## 8. Accuracy, and a result's age

Steady tones from 41 to 2000 Hz: a sine, a sawtooth and a pulse train at each of the nine rates, 96
pitches a band, a quarter of them with the partials in phase, and the last ten results of each.
Worst error in cents, and the rms of all, over 25,920 results a cell (`rates`):

| | None, gross | 41 to 200 Hz | 200 to 800 Hz | 800 to 2000 Hz |
|---|---|---|---|---|
| clean | 0, 0 | 0.24 (0.03) | 0.49 (0.06) | 0.72 (0.16) |
| white noise 20 dB under | 0, 0 | 6.69 (0.45) | 2.07 (0.23) | 1.52 (0.26) |

The worst grows with the results looked at, so it is no bound. The 6.69 is a low sine at 22.05 kHz,
where the noise, white to half the rate, is densest under the low-pass.

**The instant a result describes** is (`Window` - 1 + period) / 2 frames before the last frame it
read, the middle of the two stretches it compares, and the chain's delay ahead of that.
`latency_before<T>()` gives the chain's: 2.17, 2.40, 2.56, 2.77 and 2.83 frames by 2, 3, 4, 8 and
16, each within 1.9 (`rates`). By 4 at 48 kHz that is 15.7 ms at 1 kHz, 19.7 ms at 110 Hz and 27.4
ms at 41 Hz (arithmetic). It then stands for a hop.

**A pitch that moves** is read well for its own instant, and late for the caller's (`moving`, four
draws of the partials' phases a row, 48 kHz). A vibrato of 5.5 Hz and 50 cents either way, a sine's
or a sawtooth's, is within 3.01 cents of the pitch at the described instant, and 18 to 25 cents rms
from the pitch when the result comes. Glides:

| Octaves a second | Sine: none; worst, cents | Sawtooth | Pulse train |
|---|---|---|---|
| 1 | 0; 1.22 | 0; 1.38 | 0; 1.92 |
| 3 | 0; 3.72 | 0; 4.98 | 620 of 1016; 1.95 |
| 6 | 0; 9.28 | 247 of 480; 4.60 | 444 of 480; 4.77 |
| 12 | 46 of 216; 22.54 | 216 of 216 | 216 of 216 |

A sound with strong high partials loses results sooner, since a high partial moves by more of its
own period while the window lasts. A pulse train is the extreme of that, and a vibrato takes its
results too (section 9).

**A new note**, a sawtooth's, reads within 5 cents, and stays there, 20.5 to 37.0 ms after it starts
at the median of each of 50 jumps, and 45.1 ms after at worst (`change`).

TapTools' range in a type of its own, `yin<float, 1, 219, 64, 256>`, a result every 256 frames at 48
kHz: no miss, no gross error, 0.68 cents at worst clean and 3.36 at 20 dB, over 960 results a cell;
a new note in 25.4 ms, 29.5 at worst; its chain 8,116 bytes (`taptools`).

## 9. Limits

Each is a requirement of kind Limit and a line of the card. The test named is in
`tests/test_yin_limits.cpp`, over the signals of the sketch's part.

| Limit | Measured | Test |
|---|---|---|
| **Rooms.** Reverberation fills the window with other notes. At 1 m in a synthetic room of 6 x 4.5 x 3 m, a sung sawtooth gives no pitch in 7.2 %, 20.2 %, 47.6 % and 71.3 % of results at a measured 0.26, 0.38, 0.63 and 1.00 s; dry, in none. Its rms error at 0.38 s is 18.6 cents. | `rooms` | `ARoomTakesResults` |
| In a room a vowel can be read high: at 0.38 s, 14.6 % of the sung vowel's pitches are over 316 cents high. A line of notes is read low: 3.7 % for a sawtooth. | `rooms` | `AVowelInARoomReadsHigh`, `ALineInARoomReadsLow` |
| **A change of note.** While both notes are in the window, their common fundamental can be read, up to 29.1 ms after the change. It is read often where its period is at most `threshold` x `Window`, 36 frames, a common fundamental from 333 Hz at 12 kHz: from 880 to 1320 Hz and back in 240 changes of 240, from 667 to 1000 Hz in 135. Above 36 frames it is read now and then: of 1200 changes, 4 between 440 and 660 Hz, 2 between 293 and 440, 5 between 220 and 330. | `change` | `AChangeOfNoteReadsTheCommonFundamental` |
| A whole tone reads a pitch between the two, for up to 22.8 ms: in 87 changes of 240 below 1000 Hz and in 240 below 1320 and 1760. A minor third does below 1760 Hz, in 4 of 240, to 24.9 ms. | `change` | `AWholeToneReadsBetween` |
| Just after a change another pitch altogether can be read, such as a fraction of either note: in at most 20 of 240 changes, a major sixth below 1320 Hz, and 0 to 2 where both notes are under 440 Hz, the last 4.6 ms after the change. The aperiodicity of each of these three is under the threshold, so nothing marks it. | `change` | `AChangeOfNoteCanReadAnotherPitch` |
| **The end of a note** can do the same: ended by zeros, 2 to 11 notes of 3216, by factor and sound, read a pitch that is not theirs, most an octave low, the last 7.9 ms after the end. | `quiet` | `ANotesEndCanReadAnotherPitch` |
| **By 3 the chain's own ring** can then be read, at periods of 5.97 to 6.41 frames and an aperiodicity from 0.071, from a window wholly after the end: after 63 sawtooths of 3216 and 55 sines, the last 415 frames after the end, 38.9 ms. By the other factors, after none. | `quiet` | `TheRingByThreeHasAPitch` |
| **A vibrato on a sound of many strong partials** has none for much of its swing: a pulse train of partials to 20 kHz, 50 cents either way at 5.5 Hz, in 72.1 % of results about 82 Hz and 62.9 % about 110 Hz; from 220 Hz up none is missed. A sawtooth loses none. | `moving` | `AVibratoOnAPulseTrain` |
| **Noise under a tone.** At 4 dB over white noise to 24 kHz every result is right; at 2 dB 1 of 200 is wrong for a sawtooth; at 0 dB, for a sawtooth, 66 are wrong and 40 have no pitch; at -3 dB none has a pitch. | `limits` | `NoiseUnderATone` |
| **Noise of a narrow band is given a pitch**: through a resonance of Q 20 at 200, 500 and 1000 Hz, 559, 439 and 498 results of 2000. White, pink and brown noise, and Q 5, none of 2000. | `limits` | `NarrowNoiseHasAPitch` |
| **A strong second partial reads an octave high**: from 15.0 to 16.0 dB over the first and third, by pitch. | `limits` | `AStrongSecondPartialReadsAnOctaveHigh` |
| **A weak first partial**, 40 dB under where a sawtooth has it: from 800 to 2000 Hz, clean, 7.3 to 19.6 % of results are gross, by rate; none below 800 Hz. | `rates` | `AWeakFundamentalAbove800Hz` |
| **Stretched partials** read sharp: at 110 Hz with an inharmonicity B of 1e-4, 4e-4 and 1e-3, by 9.9, 18.4 and 25.7 cents, the aperiodicity 0.011 to 0.055. | `limits` | `StretchedPartialsReadSharp` |
| **A tone above 0.221 cycles per sample**, 2650 Hz at 12 kHz, is read as a fraction of itself at an aperiodicity under the threshold and often near 0: always with `highest` at 0.175, and with it at 0 from 0.222 to 0.226, 0.275 to 0.307 and 0.361 to 0.483. Through the chain by 4 at 0.175, 3, 4 and 5 kHz read as 1500, 2000 and 1000 Hz. | `above` | `AToneAboveTheRange`, `AHighToneWithNoHighest` |
| **A tone below the lowest** has no pitch, at 39 to 20 Hz. | `limits` | `AToneBelowTheRangeHasNone` |
| **A fast glide loses results** (section 8): at 12 octaves a second a sawtooth and a pulse train have none, and a sine has none in 21 % of them and reads within 22.6 cents; at 3 a pulse train has none in 61 %. | `moving` | `AFastGlideLosesResults` |
| **Without the low-pass** and **after a NaN without `sanitize`** (section 7). | `rates`, `bad` | `WithoutTheLowPass`, `ANaNWithoutSanitize` |
| **Finite samples near the largest a float has**, two or more running, leave the chain with no pitch until a reset, `sanitize` or not (section 7). | `bad` | `HugeSamplesNeedAReset` |
| **A tone far under a constant**, from 120.5 dB, has none (section 6). | `check` | `AToneFarUnderAConstantHasNone` |
| **The period's distance from where the read is least**: under 1e-2 frames behind the chain, for steady tones clean and at 20 dB, the most of it by a whole lag (section 6). | `agree` | `ThePeriodAgainstADenseSearch` |
| **A level** outside section 6's; and by 3, what the chain takes away can leave last bits that are given a pitch (section 6). An `rms_meter` beside the detector shows either. | `check`, `quiet` | `LevelsFloatReads`, `WhatTheChainRemovesByThree` |

What a caller can do, each measured:

- **Raise the threshold in a room.** At 0.2, the sung sawtooth at 0.38 s has no pitch in 2.5 % and
  not 20.2 %. The vowel then reads high in 36.1 % and not 14.6 % (`thresholds`), and noise at Q 20
  is given a pitch 1691 times of 2000 at 1000 Hz and not 498 (`limits`). So the default stays the
  paper's.
- **Wait for two results that agree**, in calls short enough to see each (section 3). That removes a
  whole tone's wrong pitch, which below 1320 and 1760 Hz never came twice running within 50 cents.
  It does not remove a common fundamental, which came two or three times running in 80 of 80 changes
  at 1320 Hz and a fifth (`agreeing`).

## 10. Costs

Instructions, `float`, the whole chain in calls of 48 frames at the full rate, over whole hops once
the window and its lags are full (`count`). The search is in the call that ends a hop (N3), so a
callback must hold its worst call. The worst seen is in noise that comes again every 299 frames of
the detector's input, 218 for the smaller type: many dips are read before a long one is taken. It is
no bound.

| | M4F | M33 | M55 |
|---|---|---|---|
| By 4, noise, no pitch: a frame, -O3 | 392.7 | 392.2 | 206.4 |
| The same, a sawtooth at 220 Hz | 382.9 | 382.4 | 196.5 |
| By 4, the worst call of 48 frames, noise that comes again | 33,329 | 33,374 | 21,526 |
| The same, a sawtooth at 41 Hz | 31,921 | 31,966 | 20,117 |
| The chain with no detector, a frame | 39.8 | 38.7 | 39.8 |
| By 2; by 16, noise, a frame | 742.0; 205.4 | 742.2; 204.3 | 349.5; 88.0 |
| Their worst calls, noise that comes again | 48,770; 25,427 | 48,813; 25,452 | 29,609; 16,700 |
| By 4, noise, -Os: a frame | 461.7 | 461.1 | 442.4 |
| By 4, the worst call, -Os | 39,256 | 39,262 | 37,735 |
| `yin<float, 1, 219, 64, 256>`, noise: a frame; the worst call | 328.8; 27,301 | 328.3; 27,313 | 175.9; 17,162 |

By 4 the worst call is 1.8 times 48 of its mean frames on the M4F (33,329 against 48 x 396.0). The
state and workspace of the chain are 9,304 to 9,624 bytes by factor, 9,468 by 4 (`rates`), so a host
that holds one of the five sets aside 9,624, and 32 more with the `rms_meter`.

A stereo detector doubles the detector's part and gives each side its own pitch. One pitch of a
stereo sound is a `mix` to mono ahead of it.

**Fixed point** (Y7) is a later part, after a model the maintainer has read. The model's questions
are known: how wide a sum of squared differences must be in each format, what an exact sum costs on
a core with no 64-bit accumulate, d' as a ratio of two such sums with no division at every lag, and
where the sinc read rounds.

## 11. The requirements, and the harness

### 11.1 Drafts

`requirements/yin.sdoc`. The limits are section 9's rows, CAT-YIN-020 on, in its order, a row with
several tests being as many requirements. A bound given here in frames or cents is the worst the
sketch's part printed, with margin; the battery's own run sets it.

| Draft | WHEN | THEN |
|---|---|---|
| CAT-YIN-001 The type | A `yin<S, Ch, Longest, Hop, Window>` is formed. | It is an analyzer of `port<S, Ch>` with a result every `Hop` frames over the last `Window`; and each of section 3's four refusals fails to compile with a message of its own. |
| CAT-YIN-002 A design from a spec | `yin_design<S, Longest>::from_spec(spec)` is called. | The shortest lag is floor(1 / `highest`), 2 where `highest` is 0; the longest ceil(1 / `lowest`), `Longest` where `lowest` is 0; a quotient within four times the format's epsilon of a whole lag, relative, is that lag. |
| CAT-YIN-003 What is refused | A member is below 0 or not a number, the threshold is not inside (0, 1), or `lowest` is above `highest` and `highest` is not 0; or the lags are not 2 <= shortest < longest <= `Longest`. | `invalid_argument`; or `out_of_range`. |
| CAT-YIN-004 The difference function | A hop completes. | At each lag k to `Longest` + 9 it holds the sum over the last `Window` frames of the square of a frame less the frame k before it, each frame's term added in order within its hop and the hops oldest first; and at lag 0 the sum of the window's squares, made the same way. |
| CAT-YIN-005 The dip taken | A result is made. | d' is 1 at a lag where the running sum of d is 0. Of the lags of the design's range that are minima of d' and lie under 1, it takes the first whose depth, a parabola's through d' there, is under the threshold. |
| CAT-YIN-006 The period | A dip is taken. | The period is found from that dip by section 5's steps over the 16-weight rows, the walk to d's own minimum, which stops at the design's longest lag, the five halvings and the last parabola: bit for bit what a model that takes the same steps finds. How far it can lie from where the read is least is a Limit. |
| CAT-YIN-007 The aperiodicity | A result is made. | It is the depth of the dip taken; with none under the threshold, the least depth of the range's minima, 1 with no minimum. |
| CAT-YIN-008 No pitch | No minimum of the range is under the threshold; or the running sum to the lag after the dip taken, or the sum over every lag, is not above section 6's floor for the lags it holds, or that sum is not finite. | The period is 0; and in all but the first the aperiodicity is 1. So behind section 7's chain at each of its factors, a constant held for a second, and digital silence once the `Window` + `Longest` + 9 frames a result rests on hold no other, have no pitch. |
| CAT-YIN-009 Any input | The input is any bits at all. | Each result is finite, the period 0, or greater than the design's shortest lag less 1 and less than its longest plus 1, the aperiodicity on [0, 1], and under the threshold where there is a pitch. |
| CAT-YIN-010 What a result rests on | A result is made. | It is a function of the design and the last `Window` + `Longest` + 9 frames alone, bit for bit, whatever came before. |
| CAT-YIN-011 Any split | The same input is given in calls of any lengths. | The results are the same bits (CAT-ANALYZER-006 of the mend). |
| CAT-YIN-012 Channels | `Ch` is above 1. | Each channel's result is a detector of one channel's, bit for bit. |
| CAT-YIN-013 A design set between calls | `set_design()` is called at any place in a hop. | The next result is that of a detector which had the design from its reset. |
| CAT-YIN-014 At rest | No result has completed since reset. | `results_ready` is 0, and the period and the aperiodicity read 0. |
| CAT-YIN-015 The instant | The input's pitch moves. | The period is that of (`Window` - 1 + period) / 2 frames before the last frame read: within 2.5 cents for a sine, a saw or a pulse gliding at 1 octave a second. |
| CAT-YIN-016 The rows | The sinc's rows are made. | They are equation 22's weights at 32 places a lag, each row divided by its sum, and their fingerprint is pinned. |
| CAT-YIN-017 Pins | The battery's signals are run. | The results' fingerprints are the ones pinned, the same on every leg, with contraction off. |
| CAT-YIN-018 What it links | A `float` detector is designed at run time. | The image has no routine of software double and none of the maths library. |
| CAT-YIN-019 Steady tones | Section 7's chain at its nine rates, section 8's tones. | None missed, none gross, and within 1 cent clean and 8 cents over noise at 20 dB: the worst seen with margin (section 8). |

CAT-STAGE-027's two sentences on the defaults' values change with it (Y11), and its last, on a spec
being an aggregate, stays. The two become: "A frequency, a time and a rate among the defaults are a
conventional value at 48 kHz: 1 kHz, 1/48 of a cycle per sample; 10 ms, 480 frames. A member whose
zero means none (a ramp, a fade, a glide, a hold, a knee, a gain in dB, a bound of a search, which
is then the type's own) is zero."

### 11.2 The harness and the pages

- **The battery**, an image of its own, `catenae_tests_yin`: `tests/test_yin.cpp` (the mend's four
  generic checks of an analyzer; the promises; the detector against the model written again in
  `double` in `tests/yin_support.h`; the designs, `yin_spec{}` among them, in `test_designs.cpp`)
  and `tests/test_yin_limits.cpp`. The rooms and the nine rates run on the hosted legs alone, one
  room on each. Four compile-fail cases, `yin_*`.
- **The pins** are "[ pin yin ]" lines, the same under GCC 13 and Clang 18.
- **The ratchet**: `bench/icount/yin_main.cpp`, the detector alone in noise (`yin_f32`) and on a
  tone (`yin_tone_f32`), the chain by 4 (`pitch_f32`), and `callmax_pitch_f32`, the worst call in
  section 10's noise that comes again.
- **The probe set** `yin`, the chain by 4 with a design made at run time, and
  `link_gate.YinImageHasNoSoftwareDouble`.
- **The example**, `examples/pitch.h` and `.cpp`: section 7's chain at the five factors, a host that
  picks one from its rate, an `rms_meter` beside the detector, and the period printed as hertz.
- **The C ABI's section**, `capi/pitch.cpp`: the chain at each factor, its period, aperiodicity and
  level by `R` rows; the chain by 4 without `sanitize` and without the low-pass, for the notebook;
  and the detector alone, made from numbers.
- **The notebook**, `notebooks/pitch.ipynb`: d' and the dip taken for one window; the error by pitch
  with and without the low-pass; a sung line in a room and dry; a change of note, with the common
  fundamental.
- **The guide's page**, Pitch, after Loudness and true peak (D53).
- **The glossary**: *lag*, *period* and *aperiodicity*.

## 12. Pull requests

1. **The analyzer contract's mend** (Y6). It does not wait. What an analyzer may not declare, a hop
   of at least 1, any split and a reset over any bytes (CAT-ANALYZER-004 to 007); a tap's reset in
   place (CAT-TAP-007); the generic checks of an analyzer, offered to an author outside
   (CAT-OUTSIDE-004). It is done, pull request 176.
2. **The detector in `float` and `double`**, once Y2's reading is done: the header, the
   requirements, the battery, the ratchet and the probe set.
3. **The pages**: the example, the C ABI's section, the notebook, the guide's page, the glossary.
4. **Fixed point**, after its model and the maintainer's reading of it.

The sketch goes with the last.

## 13. The questions, as they were answered

Each as it was put to the maintainer, who took (a) of all three on 2026-12-27 (Y10 to Y12).

**1. A dip's depth: by the paper's parabola, or by the sinc too?** Y3 replaces "step 5's parabola",
and the paper has two of them: on d for the place, on d' for the depth that step 4 compares.

- **(a) The parabola for the depth. Chosen.** It is the paper's, it reads three values already
  at hand at each dip, and the worst call seen is a third of (b)'s. And between 1320 Hz and a fourth
  below, just or equal, the sinc reads the notes' common fundamental in 240 changes of 240, to 28.4
  ms after the change. The parabola does in none: 9 or 10 of the 240 read another wrong pitch, to
  4.0 ms (`change`, `sinc`).
- **(b) The sinc for both.** It reads a weak first partial better: 40 dB down, clean, from 800 to
  2000 Hz, 40 to 79 results of 960 are gross by rate where the parabola has 70 to 188, and at 20, 30
  and 40 dB down 0, 0 and 2 tones of 48 where it has 3, 6 and 7 (`sinc`, `rates`, `limits`). With
  `highest` at 0 it reads a clean sine right to 0.450 cycles per sample and not 0.221 (`sinc`). By
  the model a pulse at 12 dB over noise has none gross of 72 and not 3 (`depth`). Other changes of
  note, noise, a strong second partial and stretched partials hardly move (`sinc`). It costs a
  search of 12 reads of 16 products at every dip up to the one taken: in noise, where every lag is
  searched, the worst call of 48 frames is 96,774 instructions on the M4F at -O3 and not 31,890, and
  a frame 505.5 and not 392.7; in a sawtooth at 41 Hz, which has few dips, 34,559 and not 31,921
  (`count`). A search of those dips alone that a parabola puts near the threshold was not tried.
  Taking (b) later moves every pin.

**2. The spec's defaults: zeros that mean the type's own range?** CAT-STAGE-027 says that a
frequency among the defaults is a conventional value at 48 kHz, and that a member whose zero means
none is zero, naming a ramp, a fade, a glide, a hold, a knee and a gain. No conventional lowest
pitch makes a design in every type (section 4). `svf_control_range`, whose zero is the spec's own
corner, is the nearest precedent, and it is not a spec.

Neither answer makes the detector read above 0.221 cycles per sample throughout (section 9). Below
it the two differ only where the first partial is weak, and above it as follows, a sine through the
chain by 4 at 48 kHz (`above`):

| Tone, Hz | 2800 | 3000 | 3200 | 3400 | 3600 | 3800 | 4000 | 4400 | 4800 | 5000 |
|---|---|---|---|---|---|---|---|---|---|---|
| read with `highest` 0 | 2800 | 3000 | 3201 | 1700 | 1200 | 3802 | 4000 | 1466 | 2400 | 1000 |
| read with 0.175 | 1400 | 1500 | 1067 | 1700 | 1200 | 760 | 2000 | 1466 | 2400 | 1000 |

- **(a) Zeros, and the requirement's list gains "a bound of a search". Chosen**, for the design
  it makes in every type and not for what it reads: with a first partial 40 dB down, clean, 7 of 24
  above 800 Hz are gross at 48 kHz and not (b)'s 3 (`unbounded`). The card and the page then say to
  give `highest`, as section 7's chain does.
- **(b) `lowest` zero, `highest` 0.175**, what every table here ran at. It has those fewer gross
  errors; the other 37 of 45 rows are the same. No tone above 0.221 is then read as itself, and it
  is as wrong at 3400 Hz as (a). It is no conventional frequency at 48 kHz either, so the
  requirement changes all the same, and a type whose `Longest` is under 6 refuses it.

Had question 1 been answered (b), a sine would be read right with `highest` 0 to 0.450, 5400 Hz at
12 kHz, and (a) here would gain by it.

**3. The low-pass's cutoff the pages show: 0.2 or 0.225?** Over three seeds, 41 to 2000 Hz, clean
and in noise, gross and none of all (`cutoff`):

| Cutoff | 0.175 | 0.2 | 0.225 | 0.25 | 0.3 |
|---|---|---|---|---|---|
| 44.1 kHz | 61, 32 | 50, 24 | 56, 15 | 66, 11 | 108, 4 |
| 48 kHz | 42, 22 | 35, 14 | 40, 7 | 41, 3 | 71, 4 |
| 192 kHz | 44, 5 | 29, 0 | 27, 0 | 27, 0 | 27, 0 |

Fourth order, at 48 kHz, is worse at the same cutoff up to 0.25, and at its best, 40 and 6 at 0.275,
is level with second order at 0.225.

- **(a) 0.2. Chosen**: the fewest gross errors at 44.1 and 48 kHz, two more than (b) at 192,
  and a missed result does less harm than a wrong one.
- **(b) 0.225**: fewer bad results in all, by 3 at 44.1 kHz and by 2 at 48 and at 192, but 6 more of
  them wrong at 44.1 kHz and 5 more at 48.

## 14. What this design decides that no answer covers

- **N1.** One header, `catenae/yin.h`, with the spec, the design, the result and the analyzer, the
  designer being a few lines and `constexpr`; the kernel and the rows in
  `catenae/detail/yin_kernel.h`.
- **N2.** All five arguments are written, with no defaults: each is a count of frames whose sense is
  the caller's rate.
- **N3.** The whole search is in the call that ends the hop, as `stft`'s transform is. Spreading it
  would make a result later than its hop and was not measured.
- **N4.** The result at rest is all zeros (section 3).
- **N5.** Each channel has a pitch of its own; the channels share one curve, used only inside a
  call.
- **N6.** The sinc's rows are divided by their sums (section 5).
- **N7.** No member says a result's age (section 8 has the formula).
- **N8.** Nothing in the detector holds, smooths or votes on results. A wrong pitch at a change of
  note is a limit, with section 9's remedies on the page.
- **N9.** The `rms_meter` of Y4 stands just before the detector (section 7).
- **N10.** The threshold's default is the paper's 0.1, for rooms too.
- **N11.** The milestone is CP, after CV and before C9; `PLAN.md` section 10 has its row. *Since
  Y13, CP is the analyzer contract's mend alone, and the detector is catinuum's first pull request.*
- **N12.** A dip whose running sum is within a floor is no pitch, and ends the search (section 6). The
  paper, which does not speak of rounding, has no such rule. The detector has it, and not the
  caller's chain.
- **N13.** `lowest` above `highest`, both given, is `invalid_argument`. Rounding outward would take
  some of them for a range of a lag or two.

## 15. What would stop the work

- Y2's reading has not been said to be done, or the maintainer says that the work does not go on.
- A result's bits differ between two keys, or by a split of the input.
- A `float` detector's image links software double.
- A row of the ratchet more than 5 % above the same workload in `count` once built by the bench.
- A promise or a limit of section 11 cannot be held by the library's detector where the sketch held
  it.

## 16. What was not done

- **No recording** (Y9): no speech, no instrument, no measured room. A piano's decay, two notes held
  together, a consonant and breath are not measured. The rooms are one box with one absorption at
  all frequencies.
- The cause of the vowel's high readings in a room was not looked into.
- Hexagon, the M4 without a floating-point unit and the host were not counted, and none of the
  counts is the ratchet's build. MSVC and AppleClang have built nothing, and nothing was built at
  C++20 or 23.
- A rate below 22.05 kHz, and a detector with no decimator.
- A search spread over calls, and a `yin` in fixed point.
- A period was not given to a `feedback_delay`.
