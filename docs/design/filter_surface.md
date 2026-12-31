<!-- Copyright 2026 Timothy Place -->

# The reading of a design, a caller's rows, and cuts of any order: a design

**Status: written on 2026-12-31. Not yet audited, and not decided. Nothing in the library has
changed for it.** It is one design for three pieces of work (FD2): a public reading of a design's
response and group delay at any frequency; a designer that takes a caller's own rows; and low and
high cuts of 6 to 48 dB an octave in both `biquad` and `svf` (issue 170). Section 1 is what the
maintainer settled. Everything after it is a proposal, and section 6 lists each choice that is
his, with what was measured and a recommendation that is this document's own.

It is written over `c5ced9b9`. Each number comes from a throwaway sketch,
`docs/sketches/filter-surface/`, whose three directories each have a `README.md` with every
command: `response/` (the reader, and the mend), `rows/` and `cuts/`. A name in parentheses is the
kept output a number is copied from: (`r/honest`) is `response/honest.txt`, `w/` is `rows/` and
`c/` is `cuts/`. Frequencies are in cycles per sample unless said, and lengths in frames. "M4F" is
the Cortex-M4 with its FPU under QEMU, counted in instructions. Where this document and `PLAN.md`
disagree, `PLAN.md` is right.

## 1. What the maintainer settled on 2026-12-31

| Row | What was settled |
|---|---|
| FD1 | catenae gets five pieces of work that let a library built on catenae write equalizers on its public surface. Steps 1 and 2 are a pull request each and are being built apart from this design: (1) issue 166, the FFT namespace check for another tree, the flush-to-zero check made public; (2) an FIR of any phase may state a negative latency. Both before 1.0. |
| FD2 | Steps 3 to 5 share ONE short design, audited, which he decides; then a pull request each: (3) read a design's response and delay at any frequency; (4) a designer that takes a caller's own rows, works out latency, tails and residue, and returns a status and does not stop the program; (5) low and high cuts of 6 to 48 dB an octave from one designer (issue 170). |
| FD3 | The cuts come in BOTH svf and biquad. His words: "I think choosing svf vs biquads should be a decision the user of the library makes when designing an application." So no page, card or default steers that choice: each family's card states what it costs and where it is accurate, side by side, and recommends neither. |
| FD4 | The formulas of bells that keep their shape near Nyquist are the companion library's; catenae runs their rows. |
| FD5 | A designer from a drawn curve to FIR taps is catenae's, later, designed when first needed. Not this work. |
| FD6 | Every addition is worded for any author. catenae needs no library built on it (docs/design/breakout.md, section 2, rule 7, as catenae's D77 words it in pull request 194): no header, requirement or test names cateq. Prose may say that companion libraries exist. |

Nothing else in this document is his.

## 2. The reading

### 2.1 What a reading is

A reading is the response of the words a design holds, taken as exact numbers. It is not the
spec's curve. It is not the stage's output either, since the stage rounds every product. In
(`r/honest`) the *stage* is the DFT of its own impulse response of 2^21 frames in `float` under
flush-to-zero, the *reading* is of the design that stage holds, and the *spec* is the formula at
the numbers asked for. At a corner of 20 Hz at 192 kHz, in `float`:

| Filter | Read at | Stage | Reading | Spec |
|---|---|---|---|---|
| `biquad` peaking, Q 10, +12 dB: gain | 20 Hz | 9.56 dB | 4.22 dB | 12.00 dB |
| its delay | 20 Hz | 7,682 | -4,304 | 45,656 |
| `biquad` high-pass, Q 0.7071: gain | 2 Hz | -18.82 dB | -40.93 dB | -40.00 dB |
| `svf` peaking, Q 10, +12 dB: gain | 20 Hz | 12.0228 dB | 12.0228 dB | 12.0000 dB |
| its delay | 20 Hz | 45,855.84 | 45,855.72 | 45,655.57 |
| `svf` high-pass, Q 0.7071: gain | 2 Hz | -40.0008 dB | -40.0004 dB | -40.0004 dB |

The `float` and the `double` reading of each design agree to every digit printed. With an impulse
of 1e-3 the `biquad` peaking stage gives 5.42 dB: the stage's own answer changes with its input's
level, which no reading of a design can state. At 20 Hz of 48 kHz the same `biquad` section reads
12.0076 dB where the stage gives 11.9968.

The reader's card states the three apart, and any figure or page that sets the two families side by
side draws the stage's measured output beside the reading.

### 2.2 The surface

`catenae/response.h`, public, over a private kernel, `catenae/detail/response_kernel.h`:

```cpp
constexpr complex<R> response_at(const Design& design, R frequency) noexcept;
constexpr R          group_delay_at(const Design& design, R frequency) noexcept;
constexpr complex<R> in_series(complex<R> first, complex<R> second) noexcept;
response_at(controlled, at_control(c), frequency);    // and group_delay_at
```

`R` is `float` or `double`, the frequency's type, which is the type read in and returned.
`complex<R>` is `sample_format.h`'s. Decibels are the caller's line, shown in the example with a
floor. Two stages in a chain multiply by `in_series`, and their delays add.

| Design | How it is read | Shown by (`r/checks`) |
|---|---|---|
| `biquad_design`, so a Butterworth's and the K-weighting's | its held rows and gain shift | |
| `svf_design` | the denominator from the held `a1` and `a2`; the numerator's middle term exactly 0 where the row's own `m0 k + m1` is 0, in fixed point too | q15 high-pass, corner 0.002, delay at 0: 112.538, the `biquad`'s 112.538 |
| `ramped_biquad_design` | its goal | |
| `gain_design` | its level at every frequency, a delay of 0 | |
| `fir_design` | the taps' sum by Horner's rule; the delay from the taps | |
| `fft_fir_design` | its bins, interpolated; the response alone | within 1.06e-6 in `float` and 1.99e-15 in `double` of the taps' own sum |
| `svf_controlled_design` | at a control of a type of its own, `at_control(c)` | two bare numbers do not compile |

A filter bank's and a crossover's band are not read: they wait until something asks.

**A frequency.** Any finite one is read, folded onto 0 to 1/2, signed, so a `float` sweep whose
end rounds to 0.500000119 reads Nyquist. One that is not finite fails
`check::argument_out_of_range` at the boundary level. A designer reads through an entry that checks
nothing, so it links no handler for it.

**A zero on the unit circle** has the delay's limit, taken where the numerator is at most `8 eps`
of the quadratic's own terms. A mean of 64 reads 31.5 at its zeros, a comb of 16 reads 8, and a
notch reads a finite delay at its centre (`r/checks`).

**Constant expressions.** The reader compiles in `static_assert`s under g++ 13 and clang++-18 at
C++17, 20 and 23 (`constant.cpp`).

### 2.3 Accuracy and cost

The reading in the design's real type against the same held words in `__float128`
(`r/accuracy`):

| | Gain in the pass band | Delay, of 1 + its size | Gain at -20 to -60 dB |
|---|---|---|---|
| `float`, Q 0.5 to 10: `biquad`, `svf` | 2.17e-04 dB, 2.85e-04 dB | 1.16e-03, 2.89e-04 | 7.82e-03 dB |
| `double`, every Q | 3.03e-12 dB, 3.14e-12 dB | 4.45e-12 | 2.41e-11 dB |

One point on the M4F (`r/cost-m4f`; the M33 is within 2 instructions at `-O3`, `r/cost-m33`):

| Reading | `-O3` | `-Os` | Text at `-Os` | Software floating point or maths library linked |
|---|---|---|---|---|
| `biquad`, `float`: response, delay | 151, 183 | 249, 281 | 728, 920 | none |
| the response with plain sums | 96 | 144 | 600 | none |
| `svf`, `float`: response, delay | 163, 194 | 258, 283 | 856, 984 | none |
| `biquad` q31 read in `float` | 309 | 371 | 1,304 | four single-precision helpers |
| `gain`, `float` | 22 | 24 | 64 | none |
| FIR, 63 taps: response, delay | 693, 1,787 | 591, 1,703 | 472, 664 | none |
| FFT FIR, hop 64, hop 512 | 11,922, 92,249 | 16,843, 129,109 | 920 | none |
| `biquad`, `double` | 7,226 | 7,389 | 4,056 | software double |

## 3. The mend, which comes first

Today each designer works out its latency by code of its own, so a public reader would state a
second delay at the same frequency: before the mend a design's nominal latency is the reading bit
for bit in 100 of 1,080 `float` biquads, 144 of 1,048 `float` svfs and 380 of 847 q31 biquads
(`r/mended-before`). The same work found two defects in what ships:

- `biquad_design` reads its deviation on 1,025 uniform points. A low-pass at 20 Hz of 48 kHz
  states 0 where a search of 512 points to the octave finds 111.877. The search finds more than is
  stated in 778 of 1,170 `double` biquads, at worst 2.83e6 against 0.
- The `float` residue is a constant, 256 least normal values. Under flush-to-zero the output after
  the exact tail passes it in 29 of 60 one-section designs at corners of 1e-4 to 1e-3, by 6.06
  times at worst, and in 4 of 11 Butterworths of order 16 (`r/mended-after`).

`response/mend.patch` (8 files) gives one private scan, `src/latency_scan.h`, over the reader's
kernel. Its points are those svf's designer used, for any section: 65 about each section's
denominator's corner, more on its skirt, at its peak and about its numerator's corner; DC and
Nyquist; and each edge of the band, by 24 bisections. The band is where the power gain is at least
0.4921875 of its largest. `biquad_design` (the cookbook, Butterworth, K-weighting) reads the rows
it holds, in `double`. `svf_design` reads its held words in its own type. The `float` and `double`
biquad residue becomes the larger of 256 and a bound made from the held rows.

After it (`r/mended-after`, `r/moved`, `r/failing`):

| | Measured |
|---|---|
| Nominal latency against the reading | the same bits in every design of every family and format measured |
| The 20 Hz low-pass's deviation | 111.856 |
| The search finds more than stated | 197 of 1,170 `double` biquads, by at most 1.88 %; `float`, 176 of 1,080, at most 2.88 % |
| The stated is above the search | by up to 25.4 % (a notch at 0.2, Q 90), explained from one design |
| The residue's bound | passed by 0 of 191 designs run; above what is held by up to 2.24e8 times |
| Of 14,513 designs, moved | nominal 8,348, none of a `double` biquad's 1,560; deviation 11,766; residue 1,117; exact tail 0; practical tail 0; held words 0 |
| `float` biquads' nominal, 1,440 | 1,305 moved; 129 by more than a tenth, every one at a corner under 1e-3; the largest 283,642.5 to 1,122 |
| `float` svfs of one section, 1,616 | nominal by at most 3.3 %, deviation by at most 2.25 % |
| Six images of the battery, 372 tests | 362 pass; 10 fail, each on a stated latency, deviation or residue, none on an output |

One of the ten is the Limit CAT-BIQUAD-015, a `float` Butterworth's cycle above its residue: with
the bound the cycle is under it. Design time, a row's largest call (`r/design-time-m4f`,
`r/design-time`):

| Row | M4F before | M4F after | Ratio | Host ratio |
|---|---|---|---|---|
| `callmax_design_cookbook` | 295,640,990 | 15,379,471 | 0.052 | 0.068 |
| `callmax_design_q31_cookbook` | 343,891,915 | 63,449,356 | 0.185 | 0.205 |
| `callmax_design_svf` | 394,953 | 807,416 | 2.044 | 2.059 |
| `callmax_design_svf_q31` | 325,675,722 | 326,854,410 | 1.004 | 1.003 |

Every row's checksum is the same before and after. The svf's designer doubles in `float` because
the scan makes each run's next point again at every step, to stay inside 512 bytes of stack. It
was not tuned.

The mend writes again the tables that state such a number (`examples/lowpass_table.h`,
`loudness.h`, `fixed_point.h`, `filter_sweep.h`, `lfo_sweep.h`, and those in four files of
`bench/`), the ten tests' pins, and the requirements that state the 1,025 points and the 256 least
normals.

## 4. A caller's rows

`rows/rows.patch`, over the mend, adds three specs that the existing `from_spec()` takes, on the
design and on the stage. `from_table()` is not touched.

```cpp
biquad_rows<Sections>{rows, reference_frequency, band}                // {b0, b1, b2, a1, a2}, in double
svf_rows<S, Sections>{rows, reference_frequency, band, ramp_frames}   // {g, k, m0, m1, m2}, in the designer's type
fir_taps<Taps>{taps, reference_frequency, band}                       // h[0] first
Design::from_spec(rows);                  // latency, tails and residue worked out
Design::from_spec(rows, stage_latency);   // the latency stated by an author who knows it
```

Each returns the design or a status and has no check that stops the program. A default spec is
rows that pass their input, read at 0. `band` is a `latency_band { everywhere, passband }`
(`catenae/latency_band.h`).

### 4.1 The latency

A measured latency is the mend's scan over the words the design holds. Of 120 designs from rows,
in four formats, every nominal is `group_delay_at(design, reference)` bit for bit (`w/circle`). A
notch of Q 1 at 0.01 read at its centre reports 31.85194, the rows' own limit, and `(1 + z^-2) / 2`
read at its zero reports {1, 3.3e-16}.

| Band | What it states against a dense search (`w/band`, 115 cuts and boosts) |
|---|---|
| `passband`, within 3 dB of the largest gain | under the search within 3 dB by at most 0.58 %; under the search over all points by up to 9.10 times on a cut and 4.55 times on a boost |
| `everywhere` | under the search over all points by at most 0.44 % |

`everywhere` reads the points whose gain is at least a millionth of the largest. The floor is
needed for fixed-point words (`w/words`): a q31 low-pass at 0.05 holds a numerator of 21564312,
43128625 and 21564313, whose delay at Nyquist, where its gain is 0, is 2.156431e7 frames. With no
floor its deviation is 2.156e7, and with the floor 4.3346. A nominal asked at that Nyquist is still
2.156431e7, which is true of the words.

### 4.2 The low-frequency guard

The rows entry is to refuse, with a status, rows whose words in the format are another filter
(section 2.1). Two forms were measured over the designs `from_spec(biquad_spec)` makes today
(`w/guard`): form 1 holds each row's pole corner to the format's lowest frequency, by the product of
a real pair's tangents (1p) or by each real pole alone (1s); form 2 compares the held words' gain
with the rows' at DC, Nyquist and each corner.

| Of today's designs, refused | f64 | f32 | q31, Q4.27 | q15 |
|---|---|---|---|---|
| cookbook made | 2,268 | 2,268 | 1,652 | 1,652 |
| 1p | 84 | 84 | 44 | 44 |
| 1s | 407 | 407 | 343 | 352 |
| form 2 past 0.5 dB | 0 | 426 | 0 | 0 |
| form 2 past 3 dB | 0 | 114 | 0 | 0 |
| Butterworths, of 55: 1p, 1s, form 2 past 0.5 dB | 0, 0, 0 | 0, 0, 9 | 0, 0, 0 | 0, 0, 0 |

Every design 1p refuses is a shelf with a gain, whose pole corner lies past the format's end. 1p
refuses each case tried below the format's lowest frequency and keeps `float` cases at or above it
whose words are off: a bell of +6 dB at 1e-4, Q 2, differs by 1.593 dB over 2,000 frequencies. Form
2 keeps designs whose difference there reaches 51.869 dB in `float`, and sees nothing in q15.
Neither form both refuses every such case and keeps every design made today. The patch compiles 1p.

### 4.3 The tails, the round trip and the statuses

In `double` the tail search alone is short of the slowest pole's own decay (`w/tail`, 300 random
pairs a decade): in 41, 57, 9 and 8 designs with poles 1e-4 to 1e-7 inside the circle, down to
0.000207 of it. The larger of the search and the pole's decay is never short.

The rows of `from_spec()`'s own designs, given back as rows, return the same rows, gain shift,
latency, both tails and residue bit for bit (`w/roundtrip`): the cookbook in five formats, padded
with an idle row, with the latency stated, through `ramped_biquad_design`, Butterworths, the
K-weighting, and svfs of 1, 2 and 4 sections. The exceptions are the shelves 1p
refuses, 32 of 1,800 in `float` and `double` and 22 of 1,420 in the fixed formats.

| Rows (`w/status`) | Status |
|---|---|
| a word, the reference or a stated latency not finite; a band that names none | `invalid_argument` |
| a reference outside 0 to 1/2; a stated deviation below 0; poles on or outside the circle; a corner under the format's lowest; an svf's `g` or `k` out of range | `out_of_range` |
| `b0` of 5, or a bell of +40 dB | made in `float` and `double`, `out_of_range` in fixed point |

### 4.4 What a rows designer costs

The worst of eight designs at `-O3` on the M4F, the text the entry adds at `-Os`, and the
software-double routines it links (`w/cost-m4f`):

| Entry | Instructions | Text | Software double |
|---|---|---|---|
| `biquad_design<float>::from_table(rows, numbers)` | 107 | 340 | 0 |
| `from_spec(biquad_spec)`, `float`, on the mended tree | 1,184,179 | 37,076 | 25 |
| `from_spec(biquad_rows<1>)`, `float` | 1,464,108 | 29,724 | 25 |
| `from_spec(biquad_rows<1>)`, q31 | 4,018,577 | 39,196 | 25 |
| a `float` path for biquad rows, a prototype beside the library | 64,520 | 7,372 | 0 of its own |
| `from_spec(svf_spec<float>)`, on the mended tree | 45,860 | 17,352 | 0 |
| `from_spec(svf_rows<float, 1>)` | 47,285 | 11,340 | 0 of its own |
| `from_spec(svf_rows<q31, 1>)` | 1,392,078 | 21,852 | 16 |

Over the held words of 1,870 `float` cookbook designs (`w/float`) the `float` path's nominal is
the `double` path's bits in 940 and at most 4.19 frames from it. Its tails are not the `double`
path's: the tail search run in `float` gives "without end" where `double` gives a count in 432,
and elsewhere an exact tail from 0.963 to 217 times the `double` path's. A `float` path needs a
tail made another way. None was prototyped for the fixed formats.

### 4.5 The FIR's taps

`fir_taps` makes a design held by value in three forms (`w/fir`): stated; measured, on the points
`i / 2048` that `band` admits; and linear phase, where the taps must be symmetric or
antisymmetric once rounded and the latency is the type's. A mean of 64 reports {31.5, 2.2e-11}
and a comb `(1 + z^-8) / 2` {4, 1.4e-11}, also when read at a zero. On this tree a table's
nominal is not below 0, so `(1 - 0.999 z^-1) / 2` read at 0, whose delay is -999, is
`out_of_range`. Step 2 (FD1) changes that.

## 5. The cuts

### 5.1 What both families gain

`cuts/cuts.patch` (7 files) is the prototype.

- **The order in the type.** `butterworth_design<S, Order>` and `butterworth<S, Ch, Order>` take
  every order from 1 to 16, as `(Order + 1) / 2` sections, an odd order's first-order section a
  plain row, `{b0, b1, 0, a1, 0}`, first. `svf` takes 1 to 4 sections, so 3 beside 1, 2 and 4, and
  `svf_rows` follows it.
- **The order in the spec.** `butterworth_spec` and `svf_spec` each have `order`, 0 for the type's
  own. An order from 1 to the type's makes a Butterworth of that order, the sections it does not
  need passing their input; one above the type's is `out_of_range`. The `biquad`'s idle row is the
  plain `{1, 0, 0, 0, 0}`, in fixed point `{2^30, 0, 0, 0, 0}`; the `svf`'s is `{g, 2, 1, 0, 0}`.
- **The same words.** `butterworth_spec` gains `response`, a
  `butterworth_response { lowpass, highpass }`, `svf_response`'s names for the two. Both specs say
  the order's rule in one sentence, and each card says how the other family is asked.
- **Idle rows are not counted in a tail, and fixed-point scaling is the active rows' alone.**

Today's designs keep their bits: 4,064 designs made and 1,036 refused print the same bytes over
either tree (`c/same_bits`), and 339 tests of four battery images pass (`c/battery`). An order
asked in the spec of the largest type has the tails of its own type, exact and practical: none
differs of the 656 designs tried in each of five formats and both families (`c/tails`). In `float`
and `double` its output is the type's own in value: the `biquad`'s in five builds with and without
fused multiply-adds (`c/idle_exact_*`), the `svf`'s in one (`c/svf_last_bit`). A flushed tail's -0
can come out as +0.

### 5.2 A change of order under signal

The largest amount, in full scales, by which the output from the change on passes the settled
level of either design, over each program's cases; 0 frames is a step.

| A constant of 0.5, across parity | 0 | 64 | 1,024 | 4,800 | 48,000 |
|---|---|---|---|---|---|
| `ramped_biquad`, `float`, today | 87.1 | 82.1 | 33.2 | 8.29 | 1.05 |
| `ramped_biquad`, q31, today | 0 | 1.25e-06 | 4.94e-06 | 1.18e-05 | 3.5e-05 |
| `ahead`, `float` | 1.4e-05 | 1.51e-05 | 1.63e-05 | 1.18e-04 | 5.16e-04 |
| two `biquad` stages and a host's fade, the new one reset | 0.499 | 0.423 | 0.118 | 0.0383 | 0.00383 |
| the same, the new one run 4,800 frames ahead | 0.0244 | 0.0244 | 0.0135 | 0.00446 | 0.000446 |
| `svf`, `float` | 1.01e-05 | 9.48e-06 | 8.52e-06 | 8.52e-06 | |
| `svf`, q31 and Q4.27 | 0 | 0 | 0 | 3.26e-08 | |

On a 50 Hz tone of 0.5 no form is silent, since rows half way between two orders are no design.
Across parity, from a step to 4,800 frames: today's `float` ramp 29.4 to 0.749; today's q31 ramp
0.083 to 0.207 and `ahead` 0.084 to 0.208; the `svf` at resonance 0, 0.0965 to 0.0016. The `svf`'s
largest is 0.643, a jump within one parity at resonance 0.9.

The `biquad` rows are of (`c/order_change_summary`), the `svf` rows of (`c/svf_order_change`); the
two programs' cuts and changes are not the same set.

In `float` and `double` the transposed section's two states hold products made by earlier frames'
rows, at another scale where a row gains or loses its second pole. `biquad` stepped is the same
at a step, 87.1. Fixed point's sections are direct form I, whose histories are signals.

`ahead` is the transposed section with each state's update reading the rows of the frame that
state is read in: `b1` and `a1` one frame ahead of `b0`, `b2` and `a2` two. In exact arithmetic
that is direct form I by the ramp's rows, with no history kept and nothing done at rest.
`cuts/ramped_ahead.patch` writes it into `ramped_biquad` for `float` and `double`:

| `ahead` in `ramped_biquad` | Measured |
|---|---|
| An order in the spec against its own type, through two ramps | 0 frames differ in value, in five builds (`c/idle_exact_ramped_ahead_*`) |
| Cost of a stereo ramp frame on the M4F, orders 2 and 8 | 55.9 and 163.3, against 39.9 and 158.8 today; at rest 24.5 and 82.2 against 24.4 and 82.1 (`c/counts_m4f_variants`) |
| A design set while a ramp runs, a constant | 0.00162 in `float`, against 45.4 today (`c/restart_ramped_ahead`, `c/restart`) |
| What it moves | every `float` and `double` ramp's bits; a jump is three frames and no longer `biquad`'s; 16 of 76 tests of `catenae_tests_ramped_biquad` fail, each pinning today's ramp (`c/battery_variants`) |
| Accuracy of a 20 Hz high-pass in `float`, through a change | -77.6 to -103.9 dB from `double`, as the other forms (`c/accuracy20`) |

Its exactness when idle is of how the frame is written, which a test must hold: the sketch's
author reports two earlier writings that differed under `clang++-18 -mfma -ffp-contract=fast`,
whose output was not kept. A first-order cut written as two poles,
one cancelled, loses 56 dB of `float`'s accuracy at 20 Hz (-81.4 dB against -137.9,
`c/accuracy20`), so the first-order row stays plain in every form.

**The svf's idle sections in fixed point.** An order in the spec of four sections differs from its
own type by one of the last bit (`c/svf_last_bit_long`, 2^25 frames a case): in q15, one frame in
about 2,050 of one case of orders 2, 4, 5 and 6; in q31, 3 of 469,762,048 frames; in Q4.27, 5.
`cuts/svf_unrounded.patch` hands an idle section's input on unrounded: 0 of 28,000,000 frames
differ (`c/svf_last_bit_unrounded`), and a type of two sections costs up to 19 % more in q31
(859.8 to 1,020.2, `c/counts_m4f_variants`).

**With an order** (`c/meaning`) `q` is not read, and `resonance` scales the sharpest pair's 1/Q:
at 0 every order is -3.010 dB at the corner, at 0.5 +3.010 dB. A response that is no cut is then
`unsupported`.

### 5.3 The two families side by side

The costs are of a high-pass at 1 kHz of 48 kHz, in instructions a stereo frame on the M4F. Three
numbers in a cell are orders 2, 4 and 8, each in its own type. The table states what was measured
and recommends neither family.

| | `biquad` | `svf` |
|---|---|---|
| Rows a caller gives | `{b0, b1, b2, a1, a2}`, in `double` | `{g, k, m0, m1, m2}`, in the designer's type |
| Orders | 1 to 16, `(Order + 1) / 2` sections | 1 to 8, in 1 to 4 sections |
| A first-order cut | a plain row, at a section's cost | a section |
| At rest, `float` | 22.5, 38.8, 78.3 | 40.3, 61.8, 112.5 |
| At rest, q31 | 319.8, 571.9, 1,128.5 | 424.0, 859.8, 1,905.0 |
| At rest, q15 | 90.8, 145.0, 230.4 | 222.8, 434.7, 884.1 |
| Every frame a ramp frame, `float`, orders 2 and 8 | 39.9, 158.8 | 73.2, 312.9 |
| An order asked in the spec of four sections, `float` | 78.3 at every order | 112.5 at every order |
| Its output against its own type's, fixed point | the same | differs by one last bit at section 5.2's rate |
| `from_spec()` of a cut, order 4, `float`: largest of 20 calls | 25,261,490, before the mend | 60,656 |
| What that designer links of software double and double maths | 52 routines | none |
| The same, q31 | 30,750,057; 60 routines | 9,787,355; 21 routines |
| `float` from the `double` stage, noise, high-pass at 20 Hz | -82.7, -79.2, -74.9 dB | -140.5, -133.1, -126.5 dB |
| the same at 1 kHz | -132.2, -129.1, -123.9 dB | -151.1, -151.6, -146.2 dB |
| the same at 5 kHz | -150.6, -149.2, -145.1 dB | -150.6, -150.6, -144.4 dB |
| q31 from the `double` stage, noise, at 20 Hz | -135.6, -134.0, -125.7 dB | -146.1, -139.3, -133.7 dB |
| the same at 5 kHz | -189.7, -191.7, -186.7 dB | -175.9, -167.2, -163.5 dB |
| Corners made, `float` | 0.0001 to 0.4999 | 0.0001 to 0.4999 |
| Corners made, q31 and Q4.27 | 0.0001 to 0.4999 | 0.0001 to 0.49 |
| Corners made, q15 | 0.001 to 0.499 | 0.0001 to 0.49; orders 6, 7 and 8 to 0.4897, 0.4889 and 0.4881 for a low-pass |
| A change of order across parity, a constant, `float`, at a step and over 1,024 frames | 87.1, 33.2 | 1.01e-05, 8.52e-06 |
| The same in q31 | 0, 4.94e-06 | 0, 0 |
| A peaking section at 20 Hz of 192 kHz, `float`: stage, reading, spec | 9.56, 4.22, 12.00 dB | 12.0228, 12.0228, 12.0000 dB |
| One point of the reading, `float`, `-O3` | 151 | 163 |
| A design from one row of the caller's, `float`: instructions, text, software double | 1,464,108; 29,724; 25 routines | 47,285; 11,340; none of its own |

The rows, the costs and the order in the spec are of (`c/counts_m4f`), the designers' links
(`c/links_m4f`), the distances (`c/distance`), the corners (`c/meaning`), the last bit
(`c/svf_last_bit_long`), the change of order section 5.2's, and the last three rows (`r/honest`),
(`r/cost-m4f`) and (`w/cost-m4f`). The cuts' designers were counted before the mend, which takes a
biquad designer's time to between 0.052 and 0.185 of what it was on the M4F (section 3).

## 6. Questions for the maintainer

Each recommendation is this document's. What sections 2 to 5 propose and no question covers
stands or falls with the design.

| | The choice, and its options | What was measured | Recommended |
|---|---|---|---|
| Q1 | Is the mend made, and before 1.0? | Section 3's two defects; 778 of 1,170 `double` biquads state less deviation than a search finds (`r/mended-before`) | Yes, before 1.0: the freeze would otherwise fix those numbers. |
| Q2 | Whose delay a design states: (a) its held words'; (b) a `float` design keeps the `double` design's. | (a): one delay at one frequency, bit for bit; no `double` nominal moves; 129 of 1,440 `float` biquad nominals move by over a tenth, all under a corner of 1e-3 (`r/moved`), where neither number is the stage's (`r/honest`) | (a) |
| Q3 | A `float` biquad at a corner under about 1e-3: a Limit on its card; a refusal; or nothing said. | 4.22 dB held where 12 was asked and the stage gives 9.56 (`r/honest`). A refusal by form 2 at 0.5 dB takes 426 of 2,268 `float` designs made today (`w/guard`) | A Limit with those numbers, pinned by a test that measures the stage. No refusal. |
| Q4 | The deviation's points: the scan, or 1,025 uniform points. | Section 3: within 2.88 % of a search, against 0 stated for 2.83e6 | The scan. |
| Q5 | The deviation's band: one floor for every family, or each family's own. | One floor moves Butterworth's deviations by up to 1.05 % and K-weighting's by 3.1e-4 (`r/moved`) | One floor. |
| Q6 | The `float` and `double` biquad residue: the constant, or the larger of it and a bound from the rows. | The constant is passed by 6.06 times; the bound by 0 of 191, loose by up to 2.24e8 times, not proved (`r/mended-after`) | The bound, proved or run far wider before it lands; CAT-BIQUAD-015 withdrawn. |
| Q7 | svf's designer at twice its instructions in `float`: accept; tune the scan first; or keep svf's own walk over the shared kernel. | 394,953 to 807,416 on the M4F (`r/design-time-m4f`) | Tune it in the mend's pull request. |
| Q8 | The type a designer reads in: a biquad's rows in `double` and an svf's in its own type; or both in `double`. | In its own type a `float` svf's nominal leaves the closed form by up to 0.33 % (`r/runs/after-svf.txt.gz`) and its deviation the `double` design's by 1.2e-3 (`r/failing`). In `double` its designer would link software double, which it does not today (`c/links_m4f`) | As the patch has it; the two tests state what was measured. |
| Q9 | The reader's shape: free functions or members; `catenae::complex<R>`, `std::complex` or a new type; decibels the caller's or a function; `in_series` or the caller's product. | A `float` reading links no software double and no maths library (`r/cost-m4f`); no public header includes `<complex>` | Free functions, `catenae::complex<R>`, decibels the caller's, `in_series`. |
| Q10 | The reader's sums: compensated or plain. | 151 against 96 instructions, 728 against 600 bytes (`r/cost-m4f`). Plain: 3.86e-4 dB on merged first-order sections, 27 of 126,639 points over 3e-4 dB; compensated 3.27e-06 dB, 0 points (`r/sums`) | Compensated. |
| Q11 | A frequency outside 0 to 1/2: fold any finite one; refuse above 1/2; or refuse above 1, which catches hertz passed for cycles per sample. | Folded, a sweep's end 0.500000119 reads Nyquist (`r/checks`). A refusal is a check that stops the program | Fold. |
| Q12 | `fft_fir_design`: read at any frequency with its cost on its card; at its bins only; or left out. | 11,922 instructions a point at hop 64 and 92,249 at 512 (`r/cost-m4f`); within 1.06e-6 in `float` (`r/checks`) | At any frequency, the cost stated; no group delay, since it states a latency. |
| Q13 | An FIR design's group delay: from its taps, or its stated latency returned. | 1,787 instructions at 63 taps (`r/cost-m4f`) | From its taps: a reading is of held words. |
| Q14 | A controlled svf: `at_control(c)`, a type of its own, or two bare numbers. | With the type, two bare numbers do not compile (`checks.cpp` with `-DSWAPPED`); without it, numbers of unlike units swap in silence | `at_control(c)`. |
| Q15 | `band`: a default of `everywhere`, or a member that must be written. | Written: `biquad_rows<1>{}`, `{rows}` and three more short forms stop compiling (`w/braces`). `passband` by silence would state up to 9.10 times less | A default of `everywhere`. |
| Q16 | The rows entry against `from_spec({})`: a template whose count is deduced; or plain overloads. | Plain overloads make 7 calls ambiguous that compile today; the template keeps all 7 and takes no bare-brace rows (`w/braces`) | The template. |
| Q17 | `everywhere` over fixed-point words: a floor of a millionth of the largest gain, or none. | 4.3346 against 2.156e7 (`w/words`). The floor was compared with others for the FIR alone (`w/fir`); without the band's bisected edges it is under `passband` in 3 of 115 (`w/band`) | The floor, with the edges, its number measured on biquad and svf rows before it lands. |
| Q18 | A nominal asked where the filter passes nothing: the words' delay, or a refusal. | The refusal also takes 62 of 120 designs, a notch at its centre among them (`w/circle-passes`) | The words' delay; the card says so. |
| Q19 | The guard of biquad rows: 1p, 1s, form 2, or none. | Section 4.2 | 1p, with Q3's Limit; the card names the shelves that do not come back. |
| Q20 | The type a biquad's rows are given in: `double` alone; or the format's own too, by a `float` path. | Section 4.4: 1,464,108 instructions, 29,724 bytes and 25 routines against the prototype's 64,520, 7,372 and none; the `float` path's tails are not the `double` path's | `double` alone in this pull request, its cost on the card beside `from_table()`'s 107 instructions; a `float` path is a design of its own, for its tails. |
| Q21 | `double`'s exact tail: the larger of the search and the slowest pole's decay, or the search. | The search is short in up to 57 of 300; the larger never (`w/tail`). Under flush-to-zero the output at that tail is 8.2e-302, under the residue reported (`w/decay`) | The larger; the card says "to its residue". |
| Q22 | A negative stated latency from taps. | This tree refuses one; `claude/negative-fir-latency` was read to accept it | The taps follow step 2 once it lands. |
| Q23 | The `float` and `double` biquad ramp: (a) `ahead`; (b) today's, with a Limit and a host's fade on the card; (c) `ahead` only in a ramp that changes a section's kind, not prototyped. | Section 5.2. (a) rewords requirements D56 decided: a ramp's frames, its swell, a jump | (a), the one form measured both quiet and exact when idle, in a pull request of its own ahead of the cuts, before 1.0. `biquad` stepped across parity is a Limit in every case. |
| Q24 | The fixed-point svf's idle sections: one Limit for the three formats, or the unrounded hand-on. | Section 5.2 | The Limit, with its rates. |
| Q25 | What "the same output" means for an order in the spec. | A zero of the other sign in 1 of 2,752,512 `float` frames and 116 `double` (`c/svf_last_bit`) | "The same values"; the sign of a zero in a flushed tail excepted, and pinned. |
| Q26 | `q` with an order: not read, or refused. | A type of one section reads `q` at order 0 and not at order 2 (`c/meaning`) | Not read; both specs say so. |
| Q27 | Two specs in the same words, or one shared cut spec. | The shared spec was not prototyped. `butterworth_spec::cutoff` is a `double` and `svf_spec::frequency` the designer's type; a shared `double` would put a conversion in the svf's `float` designer, which links none | Two specs; each card lists what differs. |
| Q28 | Which pull requests stand before 1.0. | The mend moves stated numbers and (a) of Q23 moves bits; the rest add surface | The mend and Q23's before 1.0; the other four on either side. |

## 7. Pull requests

In order. The names of images, rows and probe sets are proposals, and requirement numbers begin
at each document's next free one.

1. **The mend** (before 1.0, Q1). The reader's kernel, private; `src/latency_scan.h`; the three
   designers over it, and a controlled fixed-point svf. CAT-BIQUAD-DESIGN-001 and 004 reworded,
   new ones from CAT-BIQUAD-DESIGN-013, CAT-SVF-DESIGN-032, CAT-K-WEIGHTING-003 and
   CAT-SVF-CONTROLLED-DESIGN-011, and CAT-BIQUAD-015 by Q6. The ten tests pinned again from the
   battery's own output; section 3's tables written again; the cards of `biquad_design.h`,
   `loudness_design.h` and `svf_design.h`; the notebooks that print a latency executed again; the
   ratchet's design rows and the designers' probe sets recorded again from its Bench run.
2. **The reading.** `catenae/response.h`, in the umbrella. A new document,
   `requirements/response.sdoc`, CAT-RESPONSE- from 001, its Limits `float`'s error and what a
   reading leaves out (section 2.1). A battery image, `catenae_tests_response`: each design
   against its held words in long double and against the stage's own output, section 2.2's cases,
   constant expressions, compile-fail cases. Ratchet rows for a point of each family; a probe set,
   `response`, with its link gate; the glossary's row for *reading*. No page of its own.
3. **The rows.** `catenae/latency_band.h` and the three specs. A new document,
   `requirements/latency_band.sdoc`, CAT-LATENCY-BAND- from 001; CAT-BIQUAD-DESIGN-,
   CAT-SVF-DESIGN-, CAT-FIR-DESIGN- from 006; the stages' entries from CAT-BIQUAD-021,
   CAT-RAMPED-BIQUAD-021 and CAT-SVF-042. A battery image, `catenae_tests_rows`: the round trip,
   the statuses, zeros on the circle, the guard, the tails, with compile-fail cases. A
   `callmax_design_` row for each entry, in the designers' probe sets too. The outside project
   makes a design from rows of its own (FD6).
4. **The cuts in `biquad`**, and ahead of it Q23's pull request, if (a). Orders 1 to 16,
   `butterworth_response`, the spec's `order`, the plain idle and first-order rows.
   CAT-BIQUAD-DESIGN- and CAT-BIQUAD-, with a Limit for `biquad` stepped across parity. A battery
   image, `catenae_tests_cuts`, the main image being near the M55's code; fingerprints of odd
   orders; ratchet rows at orders 1, 3 and 8 in `float`, q31 and q15, and a design row; a probe
   set, `cuts`. It answers issue 170's first two needs.
5. **The cuts in `svf`.** Three sections, the spec's `order`, the controlled design with it.
   CAT-SVF-DESIGN-, CAT-SVF- with Q24's Limit, CAT-SVF-CONTROLLED-DESIGN-; tests in
   `catenae_tests_svf`; ratchet rows beside the fourth's. With it the page: an example of both
   families' cuts, its C ABI section, its notebook, which draws each stage's measured output
   beside its reading and prints section 5.3's table, and the guide's page, by D53's rule,
   recommending neither family (FD3).

## 8. What would stop the work

- If any output bit moves under the mend in the whole battery, of which six images were run.
- If the residue's bound is passed by any design in a wider run: Q6 returns to the maintainer.
- If the tuned scan leaves an svf design row past the ratchet's tolerance, or the patched core
  fails the stack limit or the M55's code on a leg not yet built: the counts go to the maintainer
  before the mend lands.
- If a `float` reading links software double or the maths library on an Arm key, or a mended
  design's nominal is not the reading bit for bit.
- If a rows designer can stop the program on any input, or the round trip fails outside the
  shelves the guard refuses.
- If one of today's designs loses a bit under the cuts, or an order in the spec has another tail
  than its own type.
- If `ahead` is not exact when idle on a leg with a fused multiply-add (the M4F, the M33, the M55,
  arm64, Hexagon): Q23 returns to the maintainer.
- If step 2 lands with another rule for a negative latency than the one read, section 4.5 follows
  it.

## 9. What this design has not done

- A designer from a drawn curve to FIR taps (FD5), and the formulas of bells near Nyquist (FD4).
- Band-pass and band-stop Butterworths, issue 170's third need.
- A filter bank's and a crossover's band are not read, and their designers are not mended.
- The partitioned FIR, which is held, has no entry here.
- `fft_fir_design` has no group delay and no taps entry.
- A controlled fixed-point svf's latency is not mended in the patch, and the controlled svf with
  an order was made and not measured.
- Q23's (c), a shared cut spec, a `float` path for the fixed formats and a `float` tail were not
  prototyped. Idle sections not run at rest were counted (26.7 at orders 1 and 2 of four sections
  against 78.3, `c/table`) and not designed.
- The three patches were not applied together: the cuts' is against the unmended tree.
- The whole battery, the compile-fail and link cases, the C ABI, the examples, the notebooks, the
  ratchet's other rows and the source checks were run over no patch. No test of the rows is in an
  image.
- GCC 13 built the mended core on the host and for the M4F, and the rows' for the M33 too. Clang,
  MSVC, the M55, Hexagon, the audit level and the sanitizers built none of it.
- The residue's bound is not proved. The 25.4 % was explained from one design. The M4F's design
  time is of eight rows. The q31 and Q4.27 last-bit rates rest on 3 and 5 events.
- `ahead`'s exactness was measured on x86-64 alone, and its restart at three points of a ramp. No
  search for a patent on it was made.
- The guide's page, its example and its figures are not drafted.
