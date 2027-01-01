<!-- Copyright 2026 Timothy Place -->

# The reading of a design, a caller's rows, and cuts of any order: a design

**Status: decided on 2026-12-31. It is D78 of `PLAN.md` section 1, numbered when it lands, and its
work is the rest of the milestone CE, all of it before C9 (Q28). It was written and audited that day
(`docs/audits/2026-12-31-filter-surface-design.md`: 37 findings, 4 major) and revised by every
finding (`docs/audits/2026-12-31-filter-surface-design-response.md`). The maintainer then answered
its 32 questions, 30 as recommended, one moot and one his own choice, and asked for it to be built.
Nothing in the library has changed for it.** It is one design for three pieces of work (FD2): a
public reading of a design's response and group delay at any frequency; a designer that takes a
caller's own rows; and low and high cuts of 6 to 48 dB an octave in both `biquad` and `svf` (issue
170).

Section 1 is what the maintainer settled before it was written, sections 2 to 5 the design, his
choices marked as (Q16), and section 6 the record of his answers. Where this document and
`PLAN.md` disagree, `PLAN.md` is right.

It was written over `c5ced9b9`. Each number comes from a throwaway sketch,
`docs/sketches/filter-surface/`, whose `README.md` files have every command. A name in parentheses
is the kept output a number is copied from: (`r/honest`) is `response/honest.txt`, `w/` is `rows/`,
`c/` is `cuts/` and `a/` is `audit/`. Frequencies are in cycles per sample unless said, and lengths
in frames. "M4F" is the Cortex-M4 with its FPU under QEMU, counted in instructions.

## 1. What the maintainer settled before the design, on 2026-12-31

| Row | What was settled |
|---|---|
| FD1 | catenae gets five pieces of work that let a library built on catenae write equalizers on its public surface. Steps 1 and 2 are a pull request each and are being built apart from this design: (1) issue 166, the FFT namespace check for another tree, the flush-to-zero check made public; (2) an FIR of any phase may state a negative latency. Both before 1.0. |
| FD2 | Steps 3 to 5 share ONE short design, audited, which he decides; then a pull request each: (3) read a design's response and delay at any frequency; (4) a designer that takes a caller's own rows, works out latency, tails and residue, and returns a status and does not stop the program; (5) low and high cuts of 6 to 48 dB an octave from one designer (issue 170). |
| FD3 | The cuts come in BOTH svf and biquad. His words: "I think choosing svf vs biquads should be a decision the user of the library makes when designing an application." So no page, card or default steers that choice: each family's card states what it costs and where it is accurate, side by side, and recommends neither. |
| FD4 | The formulas of bells that keep their shape near Nyquist are the companion library's; catenae runs their rows. |
| FD5 | A designer from a drawn curve to FIR taps is catenae's, later, designed when first needed. Not this work. |
| FD6 | Every addition is worded for any author. catenae needs no library built on it (docs/design/breakout.md, section 2, rule 7, as catenae's D77 words it in pull request 194): no header, requirement or test names cateq. Prose may say that companion libraries exist. |

Steps 1 and 2 are merged, pull requests 195 and 196, step 2 with the rule section 4.3 quotes.

## 2. The reading

### 2.1 What a reading is

A reading is the response of the words a design holds, taken as exact numbers. It is not the
spec's curve, and not the stage's output, since the stage rounds every product. In (`r/honest`)
the *stage* is the DFT of its impulse response of 2^21 frames in `float` under flush-to-zero, the
*reading* is of the design it holds, and the *spec* is the formula. At a corner of 20 Hz at 192
kHz, in `float`:

| Filter | Read at | Stage | Reading | Spec |
|---|---|---|---|---|
| `biquad` peaking, Q 10, +12 dB: gain | 20 Hz | 9.56 dB | 4.22 dB | 12.00 dB |
| its delay | 20 Hz | 7,682 | -4,304 | 45,656 |
| `biquad` high-pass, Q 0.7071: gain | 2 Hz | -18.82 dB | -40.93 dB | -40.00 dB |
| `svf` peaking, Q 10, +12 dB: gain | 20 Hz | 12.0228 dB | 12.0228 dB | 12.0000 dB |
| `svf` high-pass, Q 0.7071: gain | 2 Hz | -40.0008 dB | -40.0004 dB | -40.0004 dB |

With an impulse of 1e-3 the `biquad` peaking stage gives 5.42 dB: its answer changes with its
input's level, which no reading can state. The reader's card states the three apart, and a page
that sets the two families side by side draws the stage's measured output beside the reading. Such
a `float` biquad is still made, its Limit amended (Q3).

### 2.2 The surface

`catenae/response.h`, public, over a private kernel, `catenae/detail/response_kernel.h`:

```cpp
constexpr complex<R> response_at(const Design& design, R frequency) noexcept;
constexpr R          group_delay_at(const Design& design, R frequency) noexcept;
constexpr complex<R> in_series(complex<R> first, complex<R> second) noexcept;
response_at(controlled, at_control(c), frequency);    // and group_delay_at
```

`R` is `float` or `double`, the frequency's type, read in and returned. `complex<R>` is
`sample_format.h`'s. Decibels are the caller's line, with a floor and no square taken in `float`
(Q9). Two stages in a chain multiply by `in_series`, and their delays add. The reader's sums are
compensated (Q10).

| Design | How it is read (`r/checks`) |
|---|---|
| `biquad_design`, so a Butterworth's and the K-weighting's | its held rows and gain shift |
| `svf_design` | the denominator from the held `a1` and `a2`; the numerator's middle term exactly 0 where the row's own `m0 k + m1` is 0, in fixed point too |
| `ramped_biquad_design` | its goal |
| `gain_design` | its level at every frequency, a delay of 0 |
| `fir_design` | the taps' sum by Horner's rule; the delay from the taps (Q13) |
| `fft_fir_design`, in a header of its own | its bins, interpolated, within 1.06e-6 in `float` and 2.33e-15 in `double` of the taps' own sum, at any frequency, the cost on its card; the response alone (Q12) |
| `svf_controlled_design` | at a control of a type of its own, `at_control(c)` (Q14); two bare numbers do not compile |

**Two headers.** `fft_fir_design.h` reaches `fft.h`, so a header that reads it holds a transform
(CAT-ABI-002), and so would every file that includes it. So the FFT FIR's reading is
`catenae/fft_fir_response.h`, in the FFT namespace, and `response.h` includes nothing of a
transform. As audited, one header failed `scripts/check_fft_namespace.py`; split, it passes, here
and for a second tree by step 1's script (`a/README`).

A stage, a chain or a design not listed does not compile, by a message of the library's.

**A frequency.** Any finite one is read, folded onto 0 to 1/2, signed, so a `float` sweep whose
end rounds to 0.500000119 reads Nyquist. One that is not finite returns a response that is not a
number (Q11), where the sketch stops the program by a check.

**A zero on the unit circle** has the delay's limit: a mean of 64 reads 31.5 at its zeros
(`r/checks`). The sketch takes the limit where the numerator is at most `8 eps` of the quadratic's
terms, which in `float` also takes a zero beside the circle: a notch whose `b2` is one `float`
step under `b0` reads 9.52631 where the words' delay is -3.02e7, and a first-order high-pass reads
half a frame off at 1e-30 (`a/reading_edges`). The library's test is scaled to take the limit on
the circle alone, and where a product underflows. Not prototyped.

**The nominal latency** of a design is the reading's bits, the delay of the words it holds (Q2),
in the type its designer scans in: `double` for a biquad, its own type for an svf (Q8).

The reader compiles in `static_assert`s under g++ 13 and clang++-18 at C++17, 20 and 23.

### 2.3 Accuracy and cost

The reading in the design's real type against the same held words in `__float128` (`r/accuracy`):

| | Gain in the pass band | Delay, of 1 + its size |
|---|---|---|
| `float`, Q 0.5 to 10: `biquad`, `svf` | 2.17e-04 dB, 2.85e-04 dB | 1.16e-03, 2.89e-04 |
| `float`, Q 10 to 90: `biquad`, `svf` | 1.12e-03 dB, 1.56e-03 dB | 9.04e-03, 4.92e-03 |
| `double`, every Q | 3.03e-12 dB, 3.14e-12 dB | 4.45e-12 |

Where the gain is -20 to -60 dB, `float` is within 1.27e-02 dB.

One point on the M4F at `-O3`, with the text at `-Os` (`r/cost-m4f`). Each count holds the
measuring bracket's own 13 instructions; the M33 is within 3 (`r/cost-m33`):

| Reading | Instructions | Text | Software floating point or maths library linked |
|---|---|---|---|
| `biquad`, `float`: response, delay | 151, 183 | 728, 920 | none |
| `svf`, `float`: response, delay | 163, 194 | 856, 984 | none |
| `biquad` q31 read in `float` | 309 | 1,304 | four single-precision helpers |
| FIR, 63 taps: response, delay | 693, 1,787 | 472, 664 | none |
| FFT FIR, hop 64, hop 512 | 11,922, 92,249 | 920 | none |
| `biquad`, `double` | 7,226 | 4,056 | software double |

## 3. The mend, which comes first

Today each designer works out its latency by code of its own, so a public reader would state a
second delay at the same frequency: a design's nominal latency is the reading bit for bit in 100
of 1,080 `float` biquads and 380 of 847 q31 biquads (`r/mended-before`). The same work found two
defects in what ships:

- `biquad_design` reads its deviation on 1,025 uniform points. A low-pass at 20 Hz of 48 kHz
  states 0 where a search of 512 points to the octave finds 111.877. The search finds more than is
  stated in 778 of 1,170 `double` biquads, at worst 2.83e6 against 0.
- The `float` residue is a constant, 256 least normal values. Under flush-to-zero the output after
  the exact tail passes it in 29 of 60 one-section designs at corners of 1e-4 to 1e-3, by 6.06
  times at worst (`r/mended-after`).

`response/mend.patch` (8 files) gives one private scan, `src/latency_scan.h`, over the reader's
kernel: 65 points about each section's denominator's corner, more on its skirt, at its peak and
about its numerator's corner; DC and Nyquist; and each edge of the band, where the power gain is
at least 0.4921875 of its largest, by 24 bisections, one floor for every family (Q4, Q5).
`biquad_design` (the cookbook, Butterworth, K-weighting) reads the rows it holds, in `double`;
`svf_design` its held words in its own type (Q8). The `float` and `double` biquad residue becomes
the larger of 256 and a bound made from the held rows, once that bound is proved or run far wider
(Q6).

**As audited that scan was wrong where a section's poles are real and far apart**, which the
sketch's designs, of Q 0.0625 and over, did not reach. Of 384 cookbook designs at Q 0.5 to 0.001,
116 stated under 0.95 of a search, each at Q 0.03 or under, and a low-pass at 0.001 stated 0 where
the search reads 2,691 (`a/scan-audited`). `audit/scan_roots.patch` adds 65 points about each real
pole's and real zero's own corner and bisects the band's edges to DC and to Nyquist: 0 of the 384
state under 0.95, the least 0.9988 (`a/scan-roots`). The mend is that scan, measured on the host:

| | Measured |
|---|---|
| Nominal latency against the reading | the same bits in every design of every family and format measured, under either scan |
| The search finds more than stated | 171 of 1,170 `double` biquads and 154 of 1,080 `float`, by at most 1.76 % (`a/mended-roots`); the 20 Hz low-pass states 111.856 |
| The residue's bound | passed by 0 of 209 designs; above what is held by up to 2.24e8 times, and 4.09e16 full scales where 0 was held for eight equal sections (`a/residue_rows`) |
| Of 14,513 designs, moved by the scan as audited | nominal 8,348, none of a `double` biquad's; deviation 11,766; residue 1,117; a tail or a held word 0 (`r/moved`) |
| Moved again by the revised scan | 1,282 deviations, by at most 3.03 %, and nothing else (`a/moved-roots`) |
| Six images of the battery, 372 tests, the scan as audited | 10 fail, each on a stated latency, deviation or residue, none on an output (`r/failing`) |

One of the ten is the Limit CAT-BIQUAD-015, a `float` Butterworth's cycle above its residue, which
the bound covers.

Design time on the M4F, a row's largest call, the scan as audited (`r/design-time-m4f`): the
cookbook takes 0.052 of what it did (295,640,990 to 15,379,471) and in q31 0.185; the svf in
`float` 2.044 times (394,953 to 807,416), since the scan makes each run's next point again at
every step to stay inside 512 bytes of stack. The revised scan costs the host 1.008 times more for
the cookbook, 1.083 for the svf and 1.104 for a q31 Butterworth of order 8
(`a/design-time-roots`). The mend's pull request tunes the scan for the svf (Q7).

The mend writes again the tables that state such a number (five headers of `examples/`, four files
of `bench/`), the ten tests' pins, the two cards that state the 1,025 points (`biquad_design.h`,
`loudness_design.h`), and what cites CAT-BIQUAD-015, which states the 256 least normal values and
is withdrawn on Q6's condition.

## 4. A caller's rows

`rows/rows.patch`, over the mend, adds two aggregates of rows, on the design and on the stage. Its
third, of an FIR's taps, is section 4.5's.

```cpp
biquad_rows<Sections>{rows, reference_frequency, band}                // {b0, b1, b2, a1, a2}, in double
svf_rows<S, Sections>{rows, reference_frequency, band, ramp_frames}   // {g, k, m0, m1, m2}, in the designer's type
Design::from_rows(rows);                  // latency, tails and residue worked out
Design::from_rows(rows, stage_latency);   // the latency stated by an author who knows it
```

The entry is `from_rows()`, a named factory (Q16); the patch spells it `from_spec(rows)`, and no
number depends on the name. Each returns the design or a status. Default rows pass their input,
read at 0. `band` is a `latency_band { everywhere, passband }` (`catenae/latency_band.h`), its
default `everywhere` (Q15).

**A design that stops the program one call later.** As audited the entries make designs whose
exact tail is `SIZE_MAX`: a `double` row whose `a2` is one step under 1, and a `float` svf's rows
whose mixes are 1e30 and 1e-30. A chain sums tails under a check, so a chain that holds one stops
when its tail is asked for (`a/tail_stops`). So rows whose exact tail is not under a bound the
card states are `out_of_range`, and the svf's designer takes the mixes' scale out before it scans.
Neither is prototyped.

### 4.1 The latency

A measured latency is the mend's scan over the words the design holds. Of 120 designs from rows,
in four formats, every nominal is `group_delay_at(design, reference)` bit for bit (`w/circle`).

| Band | What it states against a dense search (`w/band`, 115 cuts and boosts) |
|---|---|
| `passband`, within 3 dB of the largest gain | under the search within 3 dB by at most 0.58 %; under the search over all points by up to 9.10 times on a cut and 4.55 times on a boost |
| `everywhere` | under the search over all points by at most 0.44 %, under either scan (`a/band-roots`) |

As audited the deviation depended on how first-order factors are paired into rows: two low and two
high shelves paired far apart stated 0.8375 of the search, and under the revised scan 0.9998
(`a/scan-roots`).

`everywhere` reads the points whose gain is at least a millionth of the largest (Q17). Fixed-point
words need the floor (`w/words`): a q31 low-pass at 0.05 holds a numerator of 21564312, 43128625 and
21564313, whose delay at Nyquist, where its gain is 0, is 2.156431e7 frames. With no floor that is
its deviation (`a/no_floor`), and with the floor 4.3346, or 4.3522 under the revised scan. A
nominal asked at that Nyquist is still 2.156431e7, which is true of the words, and the card says
so (Q18).

### 4.2 The low-frequency guard

The rows entry is to refuse rows whose words in the format are another filter. Two forms were
measured over the designs `from_spec(biquad_spec)` makes today (`w/guard`): form 1 holds each
row's pole corner to the format's lowest frequency, by the product of a real pair's tangents (1p)
or by each real pole alone (1s); form 2 compares the held words' gain with the rows' at DC,
Nyquist and each corner.

Of the 2,268 cookbook designs made in `float` and in `double`, 1p refuses 84 and 1s 407; of 1,652
in each fixed format, 44 and 343 or 352. Form 2 past 0.5 dB refuses 426 in `float`, past 3 dB 114,
and none in another format. Every design 1p refuses is a shelf with a gain, whose pole corner lies
past the format's end. 1p keeps `float` rows whose words are off: a bell of +6 dB at 1e-4, Q 2,
differs by 1.593 dB; and of 20,000 rows of two real poles, one far under the format's lowest
frequency, it keeps every one, the `float` design over 3 dB from the `double` one in 314 and 14.74
dB at worst (`a/guard_poles`). Form 2 keeps designs 51.869 dB off in `float`, and sees nothing in
q15. No form both refuses every such case and keeps every design made today. The guard is 1p,
which the patch compiles (Q19).

### 4.3 The tails, the round trip and the statuses

In `double` the tail search alone is short of the slowest pole's own decay in up to 57 of 300
designs with poles 1e-4 to 1e-7 inside the circle (`w/tail`). The larger of the two is never
short, and is `double`'s exact tail (Q21).

The rows of `from_spec()`'s own designs, given back as rows, return the same design bit for bit
(`w/roundtrip`): the cookbook in five formats, padded with an idle row, with the latency stated,
through `ramped_biquad_design`, Butterworths, the K-weighting, and svfs of 1, 2 and 4 sections.
The exceptions are the shelves 1p refuses: of the `double` design's rows 32 of 1,800 in `float`
and `double` and 22 of 1,420 in the fixed formats, and of a `float` design's own words 78 of
1,768.

| Rows (`w/status`, `a/odd_rows`) | Status |
|---|---|
| a word, the reference or a stated latency not finite; a band that names none | `invalid_argument` |
| a reference outside 0 to 1/2; a stated deviation below 0; poles on or outside the circle; a corner under the format's lowest; an svf's `g` or `k` out of range; an exact tail past the card's bound | `out_of_range` |
| `b0` of 5, a bell of +40 dB, or real poles at 0.999 and -0.999, whose gain is 500 | made in `float` and `double`, `out_of_range` in fixed point |
| a numerator of zeros | made in every format, stating its poles' latency |

By step 2's rule, which the table checks' pull request may tighten, every entry states a deviation
of -0, or a subnormal one on a thread that flushes to zero, as 0.

### 4.4 What a rows designer costs

The worst of eight designs of one row at `-O3` on the M4F, with the text the entry adds at `-Os`
and the software-double routines it links (`w/cost-m4f`): the entry over `biquad_rows<1>` in `float`
1,464,108 instructions, 29,724 bytes and 25 routines, and in q31 4,018,577; of `svf_rows` in
`float` 47,285, 11,340 and none of its own, and in q31 1,392,078 and 16;
`biquad_design<float>::from_table()` 107, 340 and none. A `float` path for biquad rows, a
prototype beside the library, costs 64,520 and 7,372 and links none of its own. Over the held
words of 1,870 `float` cookbook designs its nominal is at most 4.19 frames from the `double`
path's, and its tails are not the `double` path's: the tail search in `float` gives "without end"
where `double` gives a count in 432 (`w/float`). Four `float` biquad rows cost 6,400,475. Biquad
rows are in `double` alone in this work (Q20).

### 4.5 The FIR's taps, which are not this work

FIR taps wait for the later designer (Q29, FD5). As audited `fir_taps` is not a spec by the
contract: `fir_taps<4>{}` does not compile, it has no setters, it views the caller's taps where
`holds_view` is false of it, and its entry makes only a design held by value, 64 taps and not 256
(`a/taps_spec`). A mean of 64 in `float` and q15 reports {31.5, 2.2e-11} (`w/fir`).

## 5. The cuts

### 5.1 What both families gain

`cuts/cuts.patch` (7 files) is the prototype.

- **The order in the type.** `butterworth_design<S, Order>` and `butterworth<S, Ch, Order>` take
  every order from 1 to 16, as `(Order + 1) / 2` sections, an odd order's first-order section a
  plain row, `{b0, b1, 0, a1, 0}`, first. `svf` takes 1 to 4 sections, so 3 beside 1, 2 and 4
  (Q30), and `svf_rows` follows it.
- **The order in the spec.** `butterworth_spec` and `svf_spec` each have `order`, 0 for the type's
  own. An order from 1 to the type's makes a Butterworth of that order, the sections it does not
  need passing their input; one above the type's is `out_of_range`. The `biquad`'s idle row is the
  plain `{1, 0, 0, 0, 0}`, in fixed point `{2^30, 0, 0, 0, 0}`; the `svf`'s is `{g, 2, 1, 0, 0}`.
- **The same words.** `butterworth_spec` gains `response`, a
  `butterworth_response { lowpass, highpass }`, `svf_response`'s names for the two. The specs stay
  two (Q27).
- **Idle rows are not counted in a tail, and fixed-point scaling is the active rows' alone.**

Today's designs keep their bits: 4,064 designs made and 1,036 refused print the same bytes over
either tree (`c/same_bits`), and 339 tests of four battery images pass (`c/battery`). An order
asked in the spec has the tails of its own type in each of 656 designs (`c/tails`).

In `float` and `double` its output is its own type's in value **with contraction off**, as the
battery is built; a flushed tail's -0 can come out as +0, which the promise excepts (Q25). Under a
caller's contraction the two types are two programs. The `biquad`'s were the same in the sketch's
five builds (`c/idle_exact_*`) and differ in two more: at rest in `double` by 8.76e-13 under
`g++ -O3 -march=haswell -ffp-contract=fast`, and through a ramp in `float` by 8.7e-4 of full scale
under `clang++-18` with the same flags, today's ramp and `ahead` alike (`a/idle_exact_more`). The
`svf`'s differ by one last bit under `clang++-18 -mfma -ffp-contract=fast`
(`a/svf_last_bit_more`).

### 5.2 A change of order under signal

The largest amount, in full scales, by which the output from the change on passes the settled
level of either design, across parity, by the ramp's length in frames; 0 is a step
(`c/order_change_summary`, `c/svf_order_change`):

| | 0 | 1,024 | 4,800 | 48,000 |
|---|---|---|---|---|
| A constant of 0.5: `ramped_biquad`, `float`, today | 87.1 | 33.2 | 8.29 | 1.05 |
| `ramped_biquad`, q31, today | 0 | 4.94e-06 | 1.18e-05 | 3.5e-05 |
| `ahead`, `float` | 1.4e-05 | 1.63e-05 | 1.18e-04 | 5.16e-04 |
| two `biquad` stages and a host's fade, the new one run 4,800 frames ahead | 0.0244 | 0.0135 | 0.00446 | 0.000446 |
| `svf`, `float`, resonance 0 | 8.52e-06 | 8.52e-06 | 8.52e-06 | |
| A 50 Hz tone of 0.5: `ramped_biquad`, `float`, today | 29.4 | 3.69 | 0.749 | 0.182 |
| `ahead`, `float` | 0.084 | 0.206 | 0.208 | 0.182 |
| two stages and a fade, the new one run ahead | 0.004 | 0.004 | 0.001 | 0 |

On a tone no ramp is silent, since rows half way between two orders are no design: today's q31
ramp reads 0.083 to 0.207. The two programs' cuts and changes are not the same set.

In `float` and `double` the transposed section's two states hold products made by earlier frames'
rows, at another scale where a row gains or loses its second pole; `biquad` stepped reads 87.1
too. Fixed point's sections are direct form I, whose histories are signals.

`ahead` is the transposed section with each state's update reading the rows of the frame that
state is read in: `b1` and `a1` one frame ahead of `b0`, `b2` and `a2` two. In exact arithmetic
that is direct form I by the ramp's rows, with no history kept and nothing done at rest.
`cuts/ramped_ahead.patch` writes it into `ramped_biquad` for `float` and `double`. Under it an
order in the spec is its own type through two ramps in the sketch's five builds, and not in
section 5.1's two more:

| `ahead` in `ramped_biquad` | Measured |
|---|---|
| A stereo ramp frame on the M4F, orders 2 and 8 | 55.9 and 163.3, against 39.9 and 158.8 today; at rest 24.5 and 82.2 against 24.4 and 82.1 (`c/counts_m4f_variants`) |
| A design set at every buffer of 64 frames, a constant | at most 1.3e-4 over six cases, against 75.99 today (`a/every_buffer`) |
| What it moves | every `float` and `double` ramp's bits; a jump is three frames and no longer `biquad`'s; 16 of 76 tests of `catenae_tests_ramped_biquad` fail, each pinning today's ramp (`c/battery_variants`) |

So the `float` and `double` ramp becomes `ahead`, in a pull request of its own (Q23).

A first-order cut written as two poles, one cancelled, loses 56 dB of `float`'s accuracy at 20 Hz
(`c/accuracy20`), so the first-order row stays plain.

**The svf's idle sections in fixed point.** An order in the spec of four sections differs from its
own type by one of the last bit (`c/svf_last_bit_long`): in q15, one frame in about 2,050 of one
case of orders 2, 4, 5 and 6; in q31, 3 of 469,762,048 frames; in Q4.27, 5.
`cuts/svf_unrounded.patch` hands an idle section's input on unrounded: no frame differs, and a
type of two sections costs up to 19 % more in q31 (`c/counts_m4f_variants`). The difference is a
Limit, and the patch is not taken (Q24).

**With an order** (`c/meaning`) `q` is not read, and both specs say so (Q26); `resonance` scales
the sharpest pair's 1/Q:
at 0.5 every order but 1, which has no pair, is +3.010 dB at the corner. A response that is no cut
is then `unsupported`.

### 5.3 The two families side by side

The costs are of a high-pass at 1 kHz of 48 kHz, in instructions a stereo frame on the M4F
(`c/counts_m4f`); on the host a `float` order 8 at rest is 179.1 and 186.3 (`c/counts_host`).
Three numbers in a cell are orders 2, 4 and 8, each in its own type. Sections 2.1, 2.3, 4.4 and
5.2 hold the rest. The table recommends neither family (FD3), and the guide and the two families'
cards written before it are reread by that rule (Q32).

| | `biquad` | `svf` |
|---|---|---|
| Orders; a first-order cut | 1 to 16; a plain row, at a section's cost | 1 to 8; a section |
| At rest, `float` | 22.5, 38.8, 78.3 | 40.3, 61.8, 112.5 |
| At rest, q31 | 319.8, 571.9, 1,128.5 | 424.0, 859.8, 1,905.0 |
| At rest, q15 | 90.8, 145.0, 230.4 | 222.8, 434.7, 884.1 |
| Every frame a ramp frame, `float`, orders 2 and 8 | 39.9, 158.8 | 73.2, 312.9 |
| An order asked in the spec of four sections, `float`; its output against its own type's in fixed point | 78.3 at every order; the same | 112.5 at every order; one last bit apart at section 5.2's rate |
| `from_spec()` of a cut, order 4, `float`: largest of 20 calls, and the software double it links (`c/links_m4f`) | 25,261,490, before the mend; 52 routines | 60,656; none |
| `float` from the `double` stage, noise, high-pass at 20 Hz (`c/distance`) | -82.7, -79.2, -74.9 dB | -140.5, -133.1, -126.5 dB |
| the same at 5 kHz | -150.6, -149.2, -145.1 dB | -150.6, -150.6, -144.4 dB |
| q31 from the `double` stage, noise, at 20 Hz | -135.6, -134.0, -125.7 dB | -146.1, -139.3, -133.7 dB |
| the same, a low-pass at 20 Hz, order 6 | -113.0 dB | -139.3 dB |
| the same at 5 kHz | -189.7, -191.7, -186.7 dB | -175.9, -167.2, -163.5 dB |
| `float`, a low-pass at 0.0001, a tone at the corner: the formula has -3.01 dB; orders 2, 8, 16 (`a/ends`) | -2.94, -3.96, -9.83 dB | -3.01, -3.01 dB; no order 16 |
| the same, a tone at 0.0003: the formula has -19.14, -76.34, -152.68 dB | -19.10, -76.10, -109.19 dB | -19.14, -76.34 dB |
| `float`, a high-pass at 0.0001: what the output holds of a tone a decade under, where the formula has -40, -80, -160 dB | -40.1, -52.7, -53.9 dB | -40.0, -80.0, -114.9 dB |
| Corners made, `float`; q31 and Q4.27 | 0.0001 to 0.4999 in each; q31 at 0.0001 within 0.05 dB of the formula to order 16 | 0.0001 to 0.4999; 0.0001 to 0.49 |
| Corners made, q15 (`c/meaning`) | 0.001 to 0.499 | 0.0001 to 0.49; orders 6, 7 and 8 to 0.4897, 0.4889 and 0.4881 for a low-pass and 0.4895, 0.4890 and 0.4884 for a high-pass |

The ends of the range mirror at 0.4999. The cuts' designers were counted before the mend (section
3).

## 6. The maintainer's answers of 2026-12-31

The maintainer answered each question in an interview on 2026-12-31 and decided the design the
same day: it is to be built, in section 7's order, under the key CE. The last column is his
answer: thirty are the document's recommendation, Q22 is moot, and *Q28 is his own choice over the
recommendation*, which was the mend and the ramp alone. They reword D56 (Q23), D58 (Q8, Q30),
`PLAN.md` 3.3 (Q9) and FD2's count (Q31), each keeping its words until the pull request that
changes the header it describes.

| | The choice, and its options | What was measured | Chosen |
|---|---|---|---|
| Q1 | Whether the mend is made, and before 1.0. | Section 3's two defects | Made, before 1.0. |
| Q2 | Whose delay a design states: (a) its held words'; (b) a `float` design keeps the `double` design's. | (a): no `double` nominal moves; 129 of 1,440 `float` biquad nominals move by over a tenth, the largest 283,642.5 to 1,122, all at corners under 1e-3 (`r/moved`) | (a). |
| Q3 | A `float` biquad at a corner under about 1e-3, whose Limit is CAT-BIQUAD-DESIGN-011: amend it; add a refusal; or withdraw it. | 4.22 dB held where 12 was asked and the stage gives 9.56. A refusal by form 2 at 0.5 dB takes 426 of 2,268 `float` designs made today | Amended, with the measured numbers and a test that measures the stage. No refusal. |
| Q4 | The deviation's points: the scan, or 1,025 uniform points. | Section 3 | The scan, as the audit revised it. |
| Q5 | The deviation's band: one floor for every family, or each family's own. | One floor moves a Butterworth's deviation by up to 1.05 % in `double` and 37.3 % in `float`, the K-weighting's by 3.1e-4 (`r/moved`) | One floor, the band rule, for every family. |
| Q6 | The `float` and `double` biquad residue: the constant, or the larger of it and a bound from the rows. | Section 3; the bound is not proved | The larger, once the bound is proved or run over far more designs; CAT-BIQUAD-015 is then withdrawn. |
| Q7 | svf's designer at twice its instructions in `float`: accept; tune the scan; or keep svf's own walk. | Section 3 | Tuned in the mend's pull request, so that svf's `float` designer does not double. |
| Q8 | A designer reads a biquad's rows in `double` and an svf's in its own type; or both in `double`. | In its own type a `float` svf's nominal leaves D58's closed form by up to 0.33 %. In `double` its designer would link software double | As the patch has it. It rewords D58 by up to 0.33 % of a `float` svf's stated delay. |
| Q9 | The reader's shape: free functions or members; `response_at` and `group_delay_at`, or 3.3's `group_delay`; `catenae::complex<R>` or `std::complex`; decibels the caller's or a function. | No public header includes `<complex>`; a `float` reading links no maths library | Free functions, the `_at` names, `catenae::complex<R>`, decibels the caller's. `PLAN.md` 3.3's passage is reworded. |
| Q10 | The reader's sums: compensated or plain. | 151 against 96 instructions; 3.27e-06 dB against 3.86e-4 on merged first-order sections (`r/sums`) | Compensated. |
| Q11 | A frequency outside 0 to 1/2: fold, or refuse. One not finite: (a) a check that stops the program; (b) a response that is not a number; (c) read as 0. | Folded, a sweep's end 0.500000119 reads Nyquist. The sketch has (a); `check::argument_out_of_range` is worded for a stage's own function | Folded; and (b), a response that is not a number. |
| Q12 | `fft_fir_design`: read at any frequency; at its bins only; or left out. | Section 2.3 | At any frequency, its cost on its card; no group delay for it. |
| Q13 | An FIR design's group delay: from its taps, or its stated latency. | 1,787 instructions at 63 taps | From its taps. |
| Q14 | A controlled svf: `at_control(c)`, which mirrors the traits' type `control_at`; another spelling; or two bare numbers. | With the type, two bare numbers do not compile | `at_control(c)`. |
| Q15 | `band`: a default of `everywhere`, or a member that must be written. | Written, five short forms stop compiling (`w/braces`). `passband` by silence would state up to 9.10 times less | A default of `everywhere`. |
| Q16 | The rows entry's name: (a) `from_spec(rows)`, a template whose count is deduced; (b) the same by plain overloads; (c) a named factory, `from_rows(rows)`. | (b) makes 7 calls of `from_spec({})` ambiguous that compile today; (a) keeps them (`w/braces`). D64 has every `from_spec()` take a spec, and names `from_taps()` | (c). D64 stands as worded. |
| Q17 | `everywhere` over fixed-point words: a floor of a millionth of the largest gain, or none. | 4.3346 against 2.156e7. The floor was compared with others for the FIR alone | The floor, its number measured on biquad and svf rows before it lands. |
| Q18 | A nominal asked where the filter passes nothing: the words' delay, or a refusal. | The refusal also takes 62 of 120 designs, a notch at its centre among them (`w/circle-passes`) | The words' delay there; the card says so. |
| Q19 | The guard of biquad rows: 1p; 1s; form 2; or none. | Section 4.2: 1s refuses 407 of 2,268 designs made today; 1p keeps `float` rows 14.74 dB off | 1p, the lenient pole test, with Q3's Limit; the card states the worst cases it lets through, and that the reader lets an author check. |
| Q20 | A biquad's rows: in `double` alone, or in the format's own type too. | Section 4.4 | `double` alone in this work, the cost on the card with no steer; a `float` path is a design of its own. |
| Q21 | `double`'s exact tail: the larger of the search and the slowest pole's decay, or the search. | Section 4.3 | The larger of the two. |
| Q22 | A negative stated latency from taps, if Q29 keeps them. | This tree refuses one; step 2's branch accepts it | Moot by Q29. |
| Q23 | The `float` and `double` biquad ramp: (a) `ahead`; (b) today's, with a Limit and a host's fade on the card; (c) `ahead` only where a section changes kind, not prototyped. | A constant across parity: today 87.1, `ahead` 5.2e-4. A tone: `ahead` 0.08 to 0.21, as the fixed-point ramp; two stages and a fade 0.004, at twice the cost. (a) rewords requirements of D56 | (a), in a pull request of its own ahead of the cuts, before 1.0. It rewords D56's requirements; the card gives the cross-fade for a tone; `biquad` stepped across parity is a Limit. |
| Q24 | The fixed-point svf's idle sections: a Limit, or the unrounded hand-on. | Section 5.2 | A Limit, with its rates. |
| Q25 | What "the same output" means for an order in the spec. | A zero of the other sign in 1 of 2,752,512 `float` frames (`c/svf_last_bit`); section 5.1's builds | "The same values, with contraction off", the sign of a flushed tail's zero excepted and pinned by a test. |
| Q26 | `q` with an order: not read, or refused. | A type of one section reads `q` at order 0 and not at order 2 | Not read; both specs say so. |
| Q27 | Two specs in the same words, or one shared cut spec. | Not prototyped. A shared `double` corner would put a conversion in the svf's `float` designer | Two specs in the same words; each card lists what differs. |
| Q28 | Which pull requests stand before 1.0. | The mend moves stated numbers and Q23's (a) moves bits; the rest add surface | *His own choice:* all of it, the mend, the ramp, the reader, the rows and the cuts in both families. C9 waits for all of it. |
| Q29 | The taps entry: (a) not this work; (b) this work, designed to a spec's contract. | It fails four contracts of a spec (section 4.5). FD2's step 4 is rows; FD5 puts FIR design later | (a): FIR taps wait for the later designer. |
| Q30 | The svf's third section: (a) admitted, D58 reworded; (b) orders 5 and 6 asked in the spec of four sections. | In (b) an order 5 costs four sections' 112.5 instructions a frame | (a): D58 is reworded to 1, 2, 3 or 4. |
| Q31 | The count of pull requests: (a) three, as FD2 words it; (b) five, and one ahead of the cuts by Q23. | The mend moves 11,766 stated deviations and ten tests' pins and adds no surface | (b): five, and one more ahead of the cuts for Q23's ramp, six. |
| Q32 | Whether FD3 reaches text written before it. | The guide's A filter that moves argues for `svf`: "A sweep that goes low takes a `float` biquad where its coefficients nearly cancel" | It does, for the guide and the two families' cards, reread with the cuts' page: a measured sentence stays, one that says which to take goes. `PLAN.md`'s dated records keep their words. |

Two placements are this document's and no answer's: CAT-BIQUAD-DESIGN-011's amendment (Q3) is the
mend's pull request's, and `group_delay_at` at a frequency that is not finite returns a delay that
is not a number, as the response does (Q11). The two small pull requests the maintainer chose
beside the design are in CE's row of `PLAN.md`.

## 7. Pull requests

Six, in the maintainer's order (Q31), and C9 waits for all of them (Q28). Each writes its rows of
`CLAUDE.md` and `PLAN.md` under CE, its cards and the glossary's rows for its words, has ratchet
rows and a link gate for each probe set, and passes the source checks, the umbrella's and the FFT
namespace's among them.

1. **The mend** (Q1 to Q8). The reader's kernel, private; `src/latency_scan.h` as revised and tuned
   (Q7); the three designers over it, and a controlled fixed-point svf. CAT-BIQUAD-DESIGN-001
   reworded, CAT-BIQUAD-DESIGN-011 amended (Q3), CAT-BIQUAD-015 withdrawn once the bound is proved
   or run far wider (Q6). The ten tests pinned again from the battery's own output; section 3's
   tables; the notebooks that print a latency executed again; the design rows and probe sets
   recorded again from its Bench run. The whole battery and the outside project run under it.
2. **The ramp** (Q23). `ahead` in `ramped_biquad` for `float` and `double`, over
   `cuts/ramped_ahead.patch`. D56's requirements reworded; the tests that pin today's ramp pinned
   again from the battery's own output; the card's cross-fade for a tone; its ratchet rows
   recorded again from its Bench run.
3. **The reading** (Q9 to Q14). `catenae/response.h` and `catenae/fft_fir_response.h`, their calls
   of each other qualified; `requirements/response.sdoc`, its Limits `float`'s error to Q 90 and
   what a reading leaves out. A battery image, `catenae_tests_response`: each design against its
   held words in long double and against the stage's output, a zero beside the circle, compile-fail
   cases. The outside project reads a design through `response.h`, holding no transform, and lists
   the four names (CAT-OUTSIDE-006). Glossary: *reading*, apart from a line's *read*.
4. **The rows** (Q15 to Q21). `catenae/latency_band.h`, the two aggregates of rows and
   `from_rows()`; Q17's floor measured first. A battery image, `catenae_tests_rows`: the round trip,
   the statuses with section 4's tails and odd rows, real poles paired far, the guard, a stated
   deviation of -0. Glossary: *latency band*. The outside project makes a design from its own rows.
5. **The cuts in `biquad`** (Q25 to Q27). Orders 1 to 16, `butterworth_response`, the spec's
   `order`, the plain idle and first-order rows, with Limits for `biquad` stepped across parity and
   section 5.3's ends of the range. It changes one line of `tests/test_biquad_fixed.cpp`. A battery
   image, `catenae_tests_cuts`. Glossary: *cut*, *idle row*. Issue 170 stays open for band-pass and
   band-stop.
6. **The cuts in `svf`, with the page.** Three sections (Q30), the spec's `order`, the controlled
   design with it; Q24's Limit; compile-fail cases for the count of sections, whose message
   changes. With it the page: an example of both families' cuts, its C ABI section, its notebook,
   which draws each stage's measured output beside its reading and prints section 5.3's table, and
   the guide's page, by D53's rule, recommending neither family (FD3); and the guide and the two
   families' cards reread (Q32).

## 8. What would stop the work

- An output bit moves under the mend in the whole battery, or a mended nominal is not the reading
  bit for bit.
- The residue's bound is passed by any design in a wider run.
- The tuned scan leaves an svf design row past the ratchet's tolerance, or the patched core fails
  the stack limit or the M55's code.
- A `float` reading links software double or the maths library on an Arm key.
- A rows designer can stop the program, or makes a design that stops a chain asked for its tail,
  or the round trip fails outside the shelves the guard refuses.
- One of today's designs loses a bit under the cuts, or an order in the spec has another tail than
  its own type.
- `ahead` is not exact when idle in the battery's build, contraction off, on any leg.

## 9. What this design has not done

- A filter bank's and a crossover's band are not read, and their designers are not mended. A
  controlled fixed-point svf's latency is not mended in the patch, and the controlled svf with an
  order was made and not measured.
- Not prototyped: the reader's scaled test for a zero and its answer to a frequency that is not
  finite, the scan tuned for the svf, the bound on a rows design's tail, the svf's mixes taken out
  of scale, `from_rows()`, a shared cut spec and a `float` tail.
- The revised scan was measured on the host by `mended.cpp`, `moved.cpp`, five programs of `rows/`
  and the design rows. The battery images, the M4F's design time and stack, and every other output
  of `rows/` are of the scan as audited.
- The patches were not applied together: the cuts' is against the unmended tree, and none is over
  steps 1 and 2 as merged. The whole battery, the compile-fail and link cases, the C ABI, the
  examples and the notebooks were run over no patch, and the source checks fail over them as the
  audit records. GCC 13 alone built the patched core.
- The residue's bound is not proved. The deviation stated is above the search by up to 25.4 % (a
  notch at 0.2, Q 90), explained from one design. The q31 and Q4.27 last-bit rates rest on 3 and 5
  events. `ahead`'s exactness was measured on x86-64 alone, and no search for a patent on it was
  made.
