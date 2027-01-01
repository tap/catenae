<!-- Copyright 2026 Timothy Place -->

# The rows: a sketch (lead.md L2, L5 to L8)

Throwaway evidence. `rows.patch` gives `biquad`, `svf` and the FIR an entry that takes a caller's
own rows or taps through the existing `from_spec()`. It is applied over the mend
(`../response/mend.patch`), in a copy of the tree, never in the worktree. The programs beside it
measure what the lead's questions ask; each output file is kept beside its program. Nothing here is
library code and nothing is to be copied unread.

Frequencies are in cycles per sample and lengths in frames. `min_frequency<S>` is 1e-5 in `double`,
1e-4 in `float`, q31 and Q4.27, and 1e-3 in q15.

## 1. The copy and its builds

```sh
W=/tmp/claude-0/s/726186548417/scratchpad/next/w-design
S=$W/docs/sketches/filter-surface
B=/tmp/claude-0/s/726186548417/scratchpad/next/fs-build-rows
mkdir -p $B/mend $B/tree $B/bin $B/gen $B/pins
git -C $W archive HEAD | tar -x -C $B/mend                       # c5ced9b9, the worktree's HEAD
(cd $B/mend && patch -p1 -s < $S/response/mend.patch)           # the mend
cp -a $B/mend/. $B/tree/
(cd $B/tree && patch -p1 -s < $S/rows/rows.patch)               # the rows, over the mend
cp $S/response/pins/CMakeLists.txt $B/pins/

# the host core and the six battery images (GoogleTest from a checkout already on the machine)
cmake -S $B/pins -B $B/b-tree -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_ROOT=$B/tree \
  -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=/tmp/catenae-sketch-multiband/host-g++-boundary/_deps/googletest-src
nice -n 10 ninja -C $B/b-tree -j2 catenae catenae_trap_handler

# the two cross cores, for cost.sh
cmake -S $B/tree -B $B/b-m4f -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
  -DCATENAE_BUILD_EXAMPLES=OFF -DCMAKE_TOOLCHAIN_FILE=$B/tree/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake -S $B/tree -B $B/b-m33 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
  -DCATENAE_BUILD_EXAMPLES=OFF -DCMAKE_TOOLCHAIN_FILE=$B/tree/cmake/arm-cortex-m33-mps2.cmake
nice -n 10 ninja -C $B/b-m4f -j2 catenae catenae_trap_handler
nice -n 10 ninja -C $B/b-m33 -j2 catenae catenae_trap_handler
```

`rows.patch` was written by `cd $B && diff -ruN mend tree`, so its paths begin `mend/` and `tree/`
and it applies with `patch -p1` in the mended tree. Applied over a fresh copy of the mended tree it
gives, file for file, the tree every program here ran on (`diff -r`). The patched core builds with
the library's own warnings as errors under GCC 13 on the host and under `arm-none-eabi-g++` for the
M4F and the M33; the patched headers and the three sources the patch changes most pass
`clang++-18 -fsyntax-only -Wall -Wextra` at C++17, and a file that calls each entry at C++17, 20
and 23. clang-tidy, the layout check and the naming check were not run over the patch. The copy was
deleted when the sketch was done.

`./build.sh SOURCE [flags]` builds a host program over the patched copy into `$B/bin/SOURCE`
(`OUT=name` renames it): `g++ -std=gnu++17 -O2 -ffp-contract=off` with the library's static core.

## 2. What the patch adds

| File | What |
|---|---|
| `include/catenae/latency_band.h` (new) | `latency_band { everywhere, passband }`; the band member's two shapes; the macros that choose the entry's form |
| `include/catenae/biquad_design.h`, `src/biquad_design.cpp` | `biquad_rows<Sections>`; `biquad_design::from_spec(rows)` and `from_spec(rows, stage_latency)`; the checks, the guard, the pole's decay, idle rows |
| `include/catenae/biquad.h`, `ramped_biquad.h` | the same two entries on the stages and on `ramped_biquad_design` (with its `ramp_frames`) |
| `include/catenae/svf_design.h`, `svf.h`, `src/svf_design.cpp` | `svf_rows<S, Sections>`; `svf_design::from_spec(rows)` and `from_spec(rows, stage_latency)`, and on the stage |
| `include/catenae/fir_design.h`, `src/fir_taps_latency.cpp` (new) | `fir_taps<Taps>`; `fir_design::from_spec(taps)` and `from_spec(taps, stage_latency)` |
| `src/latency_scan.h` | `scanned_latency_above()`: the mend's scan with the fraction of the largest power a point must reach as an argument |

`from_table()` is not touched anywhere. A spec of rows is an aggregate with a `with_<member>()`
for each member:

```cpp
biquad_rows<Sections>{rows, reference_frequency, band}             // rows in double, {b0, b1, b2, a1, a2}
svf_rows<S, Sections>{rows, reference_frequency, band, ramp_frames} // rows in the designer's type, {g, k, m0, m1, m2}
fir_taps<Taps>{taps, reference_frequency, band}                    // a span of double, h[0] first
```

`biquad_rows<N>{}` is N rows of `{1, 0, 0, 0, 0}` and `svf_rows<S, N>{}` N rows of
`{1, 2, 1, 0, 0}`, each a design that passes its input, read at 0 everywhere, so the rule that a
spec's defaults make a design holds.

The rows of a biquad are given in double whatever the format (L7 is section 6). An svf's rows are
in the designer's type, `float` for `float` and for the three fixed formats, as its spec is.

**One reader.** A measured latency is `scanned_latency_above()` over the words the design holds, the
mend's sections and the mend's delay; the stated form stores what it is given. `circle.cpp` asks
`group_delay_at(design, reference)` of every design and compares bits with the nominal the design
reports.

**The band.** `latency_band::passband` is the mend's rule, points within 3 dB of the largest gain.
`latency_band::everywhere` is every point whose gain is at least a millionth of the largest
(`k_rows_floor`, 1e-12 of the largest power), not every point: see `words.txt` in section 3.

**The guard, as compiled.** Form 1 by the product rule (section 4's 1p): `out_of_range` unless
every row's `sqrt((1 + a1 + a2) / (1 - a1 + a2))` is at least `tan(pi min_frequency<S>)` less a
part in 1,024, and its product with that tangent at most 1. `-DSKETCH_ROWS_GUARD=0` compiles none,
`=2` form 2 alone, `=3` both.

**Idle rows.** Trailing biquad rows that are exactly `{1, 0, 0, 0, 0}`, and trailing svf rows of
`{g, 2, 1, 0, 0}` for any g, are idle: not scanned, not counted in a tail or a residue, held in
fixed point as `{2^30, 0, 0, 0, 0}`. This is the cuts' sketch's rule (`from_double`'s `active`
argument and its `less_idle`, the same lines as `../cuts/cuts.patch`). The cuts' patch is against
the unmended tree and is not applied here. The counts an svf takes are one constant,
`detail::k_svf_has_sections<Sections>`, which `svf_design` and `svf_rows` both ask;
`-DSKETCH_SVF_SECTIONS_TO_4` makes it 1 to 4, as the cuts' patch does.

**Sketch macros.**

| Macro | Effect |
|---|---|
| `SKETCH_ROWS_BAND_WRITTEN` | the band member has no default: its type has no default constructor |
| `SKETCH_ROWS_PLAIN_OVERLOADS` | the rows entries are plain overloads, not templates whose arguments are deduced |
| `SKETCH_ROWS_GUARD=0, 1, 2, 3` | the low-frequency guard: none, form 1 (the default), form 2, both |
| `SKETCH_ROWS_APART_DB` | form 2's bound in dB (0.5) |
| `SKETCH_ROWS_REFERENCE_PASSES=1` | `out_of_range` where the reference is outside the band read |
| `SKETCH_SVF_SECTIONS_TO_4` | `svf_rows<S, 3>` and `svf_design<S, 3>` exist |

## 3. The latency of rows (task 1)

```sh
cd $S/rows
./build.sh circle && $B/bin/circle > circle.txt
OUT=circle-passes ./build.sh circle -DSKETCH_ROWS_REFERENCE_PASSES=1 && $B/bin/circle-passes > circle-passes.txt
./build.sh words && $B/bin/words > words.txt
./build.sh band && $B/bin/band > band.txt
./braces.sh > braces.txt
```

`circle.cpp` prints, for 120 designs from rows (biquad and svf; f64, f32, q31, q15): the latency
reported, whether the reader's delay at the reference is the same bits, the given rows' limit there
in long double, and a dense search's deviation. `words.cpp` prints the Q2.30 words of some
fixed-point low-passes and their delay at Nyquist. `band.cpp` prints, for 115 cuts and boosts, the
deviation each band states beside a dense search over all points and over those within 3 dB.
`braces.sh` compiles each of 28 calls alone under each form of the entry.

What they print:

- All 120 nominals are the reader's delay at the reference, the same bits; none differs.
- A notch read at its centre gives the limit: Q 1 at 0.01 reports {31.85194, 31.83623} where the
  rows' limit is 31.85194; at 1/8 the same holds. (1 + z^-2) / 2 read at its zero 1/4, a grid
  point of the scan, reports {1, 3.3e-16}. No 1e16 appears.
- One large number remains, and it is true of the words. A fixed-point low-pass's Q2.30 numerator
  keeps b0 - b1 + b2 = 0 exactly, but b0 and b2 can differ by one (`words.txt`: 21564312, 43128625,
  21564313 at 0.05), so one zero is at z = -1 and the other a part in b0 beside the circle. The
  words' delay at Nyquist is then 2.156431e7 frames, where their gain is 0; at 0.01 it is
  -1.014e6. Read "everywhere" with no floor, the q31 low-pass's deviation was 2.156e7; with the
  floor of a millionth of the largest gain it is 4.3346. A caller who asks for the nominal *at*
  Nyquist of that low-pass still gets 2.156431e7 (two lines of `circle.txt`, q31 and q15).
  `SKETCH_ROWS_REFERENCE_PASSES=1` refuses a reference outside the band read; it then refuses 62 of
  the 120, every read at a zero among them, the notch at its centre too (`circle-passes.txt`).
- The band (`band.txt`): what "passband" states is under the dense search over all points by up to
  9.10 times on a cut and 4.55 times on a boost (a matched bell of -12 dB: 5.69 against 51.39; a
  low shelf of +18 dB: 7.16 against 32.5). "everywhere" is under the dense search over all points
  by at most 0.44 %, and "passband" under the dense search within 3 dB by at most 0.58 %, the
  scan's point set. "everywhere" is less than "passband" in 3 of the 115 (a low shelf at 0.01 of
  -18 dB: 32.5261 against 32.5508), since the passband scan adds its bisected edge points.
- The two shapes of the member (`braces.txt`). With a default of everywhere, `biquad_rows<1>{}`,
  `{rows}`, `{rows, 0.0}` and `{}.with_band(...)` all compile. With a member that must be written
  none of those four compiles, and neither does the stated-latency call with `biquad_rows<1>{rows}`,
  though that form does not read the band.

## 4. The low-frequency guard and double's exact tail (task 2)

```sh
OUT=guard ./build.sh guard -DSKETCH_ROWS_GUARD=0 && $B/bin/guard > guard.txt     # 3 s
OUT=tail ./build.sh tail -DSKETCH_ROWS_GUARD=0 && $B/bin/tail > tail.txt          # 65 s
OUT=decay ./build.sh decay -DSKETCH_ROWS_GUARD=0 && ($B/bin/decay; $B/bin/decay ieee) > decay.txt   # two minutes
```

`guard.cpp` compiles no guard, so every design is made, and asks both forms of each. Form 1 in two
readings of "real poles apart": **1p**, every row by tan^2(pi f) = (1 + a1 + a2) / (1 - a1 + a2),
which for two real poles is the product of their tangents; **1s**, each real pole by its own
tangent. Form 2: the held words' gain against the rows' at DC, at Nyquist and at each row's corner
(points where the rows pass under a 1,000th of their largest gain are skipped), against bounds of
0.1, 0.25, 0.5, 1 and 3 dB. Beside them "dense": the largest difference of the two gains over 2,000
frequencies, which neither form computes. Part A is the review's cases; part B every design
`from_spec()` makes today over a grid (nine responses, 14 frequencies from the format's lowest, six
Qs, gains to +/-24 dB; Butterworths of orders 2 to 16; the K-weighting at eight rates), its rows
the double design's.

Part B, of the designs `from_spec()` makes today, how many each form refuses:

| Format | Cookbook made | 1p | 1s | form 2 past 0.1 / 0.25 / 0.5 / 1 / 3 dB | Butterworths (55): 1p, 1s, form 2 past 0.1 / 0.5 dB |
|---|---|---|---|---|---|
| f64 | 2268 | 84 | 407 | 0 / 0 / 0 / 0 / 0 | 0, 0, 0 / 0 |
| f32 | 2268 | 84 | 407 | 638 / 522 / 426 / 294 / 114 | 0, 0, 15 / 9 |
| q31 | 1652 | 44 | 343 | 2 / 0 / 0 / 0 / 0 | 0, 0, 0 / 0 |
| Q4.27 | 1652 | 44 | 343 | 2 / 0 / 0 / 0 / 0 | 0, 0, 0 / 0 |
| q15 | 1652 | 44 | 352 | 0 / 0 / 0 / 0 / 0 | 0, 0, 0 / 0 |

No K-weighting is refused by either form. Every design 1p refuses is a shelf with a gain, whose
pole corner is f0 / sqrt(A) for a low shelf and f0 sqrt(A) for a high one, past the format's ends
by up to a factor of 2 at +/-24 dB: `biquad_spec` bounds the frequency and not the gain. Form 2's
largest difference among today's float designs is 20.756 dB (a band-pass at 1e-4, Q 40) and
2.453 dB among float Butterworths (cutoff 1e-4). Among designs form 2 keeps, the dense difference
reaches 51.869 dB in f32 and 5.301 dB in q31: its three kinds of points do not see a narrow feature
that moved.

Part A, the review's cases (the lines of `guard.txt` that begin `A`):

- 1p refuses every case below the format's lowest frequency: f32 bells and shelves at 5e-5 and
  4e-5, low-passes at 9e-5, 5e-5 and 3e-5, 10 Hz at 192 kHz (corner 5.21e-5), q31 at 1e-5 and
  5e-6, q15 below 1e-3.
- 1p keeps cases at or above it whose words are off: an f32 bell of +6 dB at 1e-4, Q 2 (form 2
  1.339 dB, dense 1.593); a matched bell at 10 Hz at 96 kHz and at 20 Hz at 192 kHz (1.160, dense
  1.185).
- Form 2 at 0.5 dB keeps an f32 bell at 5e-5, Q 0.71 (0.136, dense 0.811), 10 Hz at 192 kHz
  (0.082, dense 0.567), a q31 bell at 1e-5 (0.021, dense 0.299), and every q15 case: q15's limit
  is the joints' noise, which no comparison of responses sees.
- One-pole blockers and smoothers with a pole to 1 - 3e-7 are kept by 1p in f32 and q31 and
  refused by 1s from 1 - 1e-4.
- Three f32 cases are not made with no guard at all, unstable once rounded.

So neither form both refuses all of the review's cases and keeps every design `from_spec()` makes
today, in any of the five formats: in float, the review's cases from 1e-4 to 5e-4 have the error
`from_spec(biquad_spec)` has today at the same frequencies.

The patch compiles 1p. `roundtrip.txt` (section 5) counts what that costs the round trip.

**Double's exact tail.** `tail.cpp`: 300 random complex pairs a decade, angle and 1 - r near 1e-d,
in double with no guard. The search alone is under 0.99 of the slowest pole's own decay in 0, 0,
41, 57, 9 and 8 designs at d = 2 to 7 (least ratios 0.569, 0.0094, 0.000424 and 0.000207 from
d = 4); with the larger of the search and the pole's decay, none is (least ratio 1). The search
gives "without end" for 155, 289 and 287 at d = 5, 6 and 7. Form 1 keeps 300, 300, 89 and then
none, and of the 41 short at d = 4 keeps 2. The review's low-pass at 2e-8, Q 0.7071: the search's
tail is 363,330,508 frames, where an impulse's output is still 8.2e-15; the rows design's is
15,959,969,577. `decay.cpp` runs that impulse to the rows design's tail: the envelope follows the
pole's decay to 6.65e9 frames (5.3e-255 there) and by 7.98e9 frames holds, at 8.2e-302 with
flush-to-zero set and, without it, at 1.4e-317 from 9.3e9 frames. With flush-to-zero the output at
the tail is above double's smallest normal value, 2.2e-308, and falls no further; it is under the
residue the design reports, float's smallest positive value.

## 5. The round trip, the statuses and the braces (task 4)

```sh
./build.sh roundtrip && $B/bin/roundtrip > roundtrip.txt      # 42 s
./build.sh status && $B/bin/status > status.txt
./build.sh three -DSKETCH_SVF_SECTIONS_TO_4 && $B/bin/three > three.txt
```

`roundtrip.cpp` gives the rows of `from_spec()`'s own designs back as rows, at the spec's reference
and band, and counts the numbers that do not come back the same bits: rows and gain shift, latency,
exact tail, practical tail, residue. For a biquad the rows given are the double design's.

- Biquad cookbook, of the specs made in each format (1800 in f64 and f32, 1420 in the fixed
  formats): every design the rows entry makes has the same rows, gain shift, latency, practical
  tail, exact tail and residue as the spec's, bit for bit. The rows entry refuses 32 (f64, f32) and
  22 (q31, q15, Q4.27) that the spec makes, all shelves with a gain at an end of the range, by the
  guard. No exact tail came back longer over this grid: the pole's decay is the larger only below
  the frequencies the guard admits.
- Float designs given their own float words: 1690 the same, 78 refused, the same shelves.
- Padded with an idle row (`biquad_design<S, 2>` of one row and `{1, 0, 0, 0, 0}`), with the
  latency stated as the measured one, and through `ramped_biquad_design`: the same numbers in every
  format, no exception.
- Butterworths of orders 4, 8 and 16 and the K-weighting (read at 997 Hz over the passband, as its
  designer reads it): the same, no exception.
- svf, 1, 2 and 4 sections in f32, f64 and q31, one in q15 and Q4.27, ten responses with morph
  apart: the same rows and numbers for every design made, no exception, the stated form too.
- `three.txt`: `svf_rows<S, 3>` of a two-section low-pass and one idle row reports the two-section
  design's latency, tails and residue in all five formats.

`status.cpp` (`status.txt`), the same in f64, f32, q31 and q15 unless said:

| Rows | Status |
|---|---|
| a word, the reference or a stated latency that is not finite; a band that names none | `invalid_argument` |
| a reference outside 0 to 1/2; a stated deviation below 0 | `out_of_range` |
| poles on or outside the circle; a pole at 1 - 1e-12; a low-pass a tenth under the format's lowest frequency | `out_of_range` |
| b0 = 5 or a bell of +40 dB | made in f64 and f32, `out_of_range` in q31 and q15 |
| b0 = 1e39 | made in f64, `out_of_range` elsewhere |
| svf: g of 0, 1e-9 or 1e6; k of 0, -0.5 or 100; a ramp of 2^24 + 1 frames | `out_of_range` |
| svf: a mix of 40, or mixes that sum past the word | made in f64 and f32, `out_of_range` in q31 and q15 |
| a stated nominal of -3.5 with a deviation of 2 | made (the FIR's stated form refuses a nominal below 0, section 7) |

**`from_spec({})`** (`braces.txt`). With plain overloads, seven calls that compile on the mended
tree become ambiguous: `biquad_design<float>::from_spec({})`, `biquad<float, 2>::from_spec({})`,
`ramped_biquad_design<float>::from_spec({}, 480)`, `ramped_biquad<float, 2>::from_spec({}, 480)`,
`svf_design<float, 1>::from_spec({})`, `svf_design<float, 2>::from_spec({})` and
`svf<float, 2, 2>::from_spec({})`. Two forms keep all seven compiling:

- the entry as a template whose count (and, for svf, format) is deduced from the spec, which the
  patch compiles. Its cost: `from_spec({rows, 0.0, latency_band::passband})` with bare braces does
  not compile; the rows spec's type must be written.
- plain overloads with a band that must be written, since `{}` then makes no rows spec. Its cost is
  section 3's last item.

A count or a format that does not match the design's, and `svf_rows<float, 3>`, are refused by a
`static_assert`. In the tree `from_spec({})` is written 24 times; one is on a type the patch
changes, `docs/sketches/steady/refusals/40_design_of_a_stage_no_design_makes.cpp:13`.

## 6. The type a biquad's rows are given in (task 3, L7)

```sh
python3 float_tail.py $B/tree $B/gen                      # float_tail.h, from the library's recursive_tail.h
./build.sh cost_rows && $B/bin/cost_rows > $B/gen/cost_rows.h && cp $B/gen/cost_rows.h cost_rows.h
./build.sh float && $B/bin/float > float.txt
./cost.sh m4f > cost-m4f.txt 2>&1                          # QEMU's counting plugin; a few minutes
./cost.sh m33 > cost-m33.txt 2>&1
```

Two choices are costed. **Rows in double alone** is what the patch compiles: the designer's double
path, as `from_spec(biquad_spec)` runs it. **Rows in the format's own type with a float path** is
`float_path.h`, a prototype beside the library: float words as the stage holds them, every step in
float, the design then made by `from_table()`.

What of biquad's designer is in double today, and what a float path does in its place:

| Step | Today | In the prototype |
|---|---|---|
| finite, stable, the guard | double | the signs of 1 + a1 + a2, 1 - a1 + a2 and 1 - a2 in float (`response_sum3`) |
| rounding to the format | double to float, or to Q2.30 with the zeros kept | none: the words are given. For a fixed format, float rows have 24 bits where a Q2.30 word has 31; not prototyped |
| latency | the scan over `s_section<double>` | the same scan over `s_section<float>`, which svf's float designer already runs |
| the two tails | a search over powers of the transition matrix, its elements double | the same search with every double a float (`float_tail.py`), a stand-in |
| the pole's decay | `log1p`, `expm1` in double | `log1pf`, `expm1f` |
| residue | a bound from `sqrt` and `hypot` in double | the same bound in float |

`cost.sh`: the worst of eight designs, instructions at -O3; the text the entry adds at -Os to a
program that prints nothing; the count of software-double routines it links.

| Entry | M4F insn | M4F text | M33 insn | M33 text | software double |
|---|---|---|---|---|---|
| `biquad_design<float>::from_table(rows, numbers)` | 107 | 340 | 107 | 340 | 0 |
| `from_spec(biquad_spec)`, float, today's | 1,184,179 | 37,076 | 1,183,582 | 37,060 | 25 |
| `from_spec(biquad_rows<1>)`, float | 1,464,108 | 29,724 | 1,463,288 | 29,756 | 25 |
| `from_spec(biquad_rows<1>, stated)`, float | 846,850 | 20,668 | 847,119 | 20,648 | 23 |
| the float path, one row | 64,520 | 7,372 | 63,690 | 7,348 | 0 of its own |
| the float path, one row, stated | 18,922 | 7,380 | 19,165 | 7,360 | 0 of its own |
| `from_spec(biquad_rows<4>)`, float | 6,400,475 | 30,148 | 6,379,567 | 30,088 | 25 |
| the float path, four rows | 321,418 | 7,556 | 320,656 | 7,436 | 0 |
| `from_spec(biquad_rows<1>)`, q31 | 4,018,577 | 39,196 | 4,013,261 | 39,204 | 25 |
| `from_spec(svf_spec<float>)`, today's | 45,860 | 17,352 | 44,928 | 17,248 | 0 |
| `from_spec(svf_rows<float, 1>)` | 47,285 | 11,340 | 46,211 | 11,332 | 0 of its own |
| `from_spec(svf_rows<q31, 1>)` | 1,392,078 | 21,852 | 1,397,532 | 21,796 | 16 |

Every entry makes all eight. The -Os counts and the routines' names are in the two files. The one
`__aeabi_d2f` the files show for the float path at one row and for svf's float rows is
`cost.cpp`'s own, the reference it narrows from double; the float path at four rows, which narrows
nothing, links none. The text columns are of the whole entry, the maths library's routines among
them.

Whether the float path's numbers are the double path's (`float.txt`: the held words of 1,870 float
cookbook designs and 26 float Butterworths, each given to both paths):

- Both paths make every one; neither refuses what the other makes.
- The nominal latency is the same bits in 940 of the 1,870 cookbook designs. Its largest difference
  is 4.19 frames, on a narrow band-pass read at its centre, where the deviation is thousands of
  frames; the deviation differs by at most 6.1e-4 of itself.
- The tails are not the double path's. The float search gives "without end" where the double
  search gives a count in 432 of the 1,870 (306 of the 485 below f = 0.001) and in 5 of the 26
  Butterworths. Where both give a count, the float path's practical tail runs from 0.119 to 203
  times the double path's and its exact tail from 0.963 to 217 times. A tail under the double
  path's is short. So a float path needs a tail made another way, such as the bound svf's float
  designer has, whose numbers would again not be the double path's.
- The residue is from 0.914 to 1.078 of the double path's.

What was not prototyped: a float path for the fixed formats, a float tail by a bound, and rows in
`float` handed to the double path (which is the double path's cost with one widening).

## 7. The FIR's entry (task 5)

```sh
./build.sh fir && $B/bin/fir > fir.txt
```

`fir_taps<Taps>` is taken by `fir_design::from_spec()` beside the four window specs. The existing
`from_spec(const Spec&)` is a template; the taps overload is the more specialised, and
`fir_design::from_spec({})` compiled in neither tree.

- **Stated**, `fir_design<S, Taps, fir_phase::any>::from_spec(taps, stage_latency)`: each tap
  rounded once to the coefficient, the latency stored as given, the reference and the band unread.
- **Measured**, `fir_design<S, Taps, fir_phase::any>::from_spec(taps)`: the reader's `fir_delay`
  at the reference, and its largest departure over the points i / 2048, i from 0 to 1024, whose
  gain is at least a millionth of the largest ("everywhere") or within 3 dB of it ("passband").
- **Linear phase**, `fir_design<S, Taps>::from_spec(taps)`: the taps symmetric or antisymmetric
  once rounded, or `invalid_argument`; the latency is the type's, (Taps - 1) / 2, with no sum.

The sketch's entry makes a design held by value only (512 bytes: 64 taps in float and q15, not in
double); the table form would follow `from_spec(spec, table, workspace)`.

`fir.cpp` prints, per set of taps in f64, f32 and q15: both measured bands with the reader's delay
at the reference beside the nominal, the deviation the same points give at six floors (none, a
millionth, 1e-4, 1e-3, 1e-2 of the peak's gain, -3 dB), the given taps' delay over 20,001 points in
long double, and the stated and linear forms.

- Every measured nominal is the reader's delay at the reference, the same bits (no line says
  otherwise).
- The mean of 64 (f32, q15), whose 32 zeros are all grid points: {31.5, 2.2e-11} everywhere and
  {31.5, 5.3e-14} over the passband, read at 0 or at its zero 1/64. The floor changes nothing here:
  with no floor at all the deviation is still 2.2e-11, the reader's limit at each zero being 31.5.
- The comb (1 + z^-8) / 2: {4, 1.4e-11}, read at 0 or at its zero 1/16; (1 + z^-2) / 2 at its zero
  1/4: {1, 7.7e-12}.
- Where the floor matters: the low-pass times 0.9^n (no linear phase) has a deviation of 38.32
  with a floor of a millionth, 33.19 at 1e-3, 15.03 at 1e-2 and 2.24 within 3 dB.
  (1 - 0.999 z^-1) / 2 read at 1/2: 999.5 everywhere, 96.08 at 1e-3, 2.16 at 1e-2, 0.00026 within
  3 dB.
- (1 - 0.999 z^-1) / 2 read at 0 has a delay of -999 frames there, and the entry gives
  `out_of_range`: on this tree a table's nominal is not below 0.
- Statuses: a NaN tap `invalid_argument` in all three forms; a tap of 1e39 `out_of_range` in
  float; taps all 0 `out_of_range` measured and made when stated; a reference that is not finite
  or a band that names none `invalid_argument`; a reference of 0.6, a stated deviation of -1 or a
  stated nominal of -2 `out_of_range`. A tap of 1.5 is made in q15, whose coefficient is Q1.14.

**`fft_fir_design::from_table()` and a negative latency.** Read, and not built or run, in the
worktree `/tmp/claude-0/s/726186548417/scratchpad/next/w-latency` (branch
`claude/negative-fir-latency`, at 172920b4). There `fir_design::from_table(taps, latency)` and
`fft_fir_design::from_table(spectrum, latency)` both check `detail::fir_latency_ok(latency)`, which
is "nominal finite, of either sign; deviation finite and not below 0", and store
`detail::fir_latency_stated(latency)`: so on that branch `fft_fir_design::from_table()` already
states a negative nominal. On this tree both check `latency.nominal >= 0.0f`. The sketch's taps
entry follows this tree, with a comment where the refusal would go. Whether the stages and the
chain carry a negative latency on that branch was not read.

## 8. The batteries (task 6)

```sh
./battery.sh > battery.txt 2>&1        # builds the six images, runs them, writes failing.txt
```

The six images the patch touches, over the patched copy: `pins_biquad` 69 pass and 6 fail,
`pins_surface` 7 pass, `pins_ramped` 76 pass, `pins_svf` 114 pass and 2 fail, `pins_svf_control` 64
pass and 1 fail, `pins_loudness` 32 pass and 1 fail: 362 pass, 10 fail. The ten failing tests, and
the count of failed expectations in each, are the mend's own (`../response/failing.txt`), which
`battery.sh` compares; `failing.txt` lists them with each one's first failure. The rows add no
failure and mend none. No test of the rows was added to an image: the programs above are their
tests.

Not run: the other images of the battery, the compile-fail cases, the link tests, the audit level,
any leg but the host under GCC 13 (the cross cores were built for the M4F and the M33, and only
`cost.cpp` run on them), waf, the ratchet and the ceilings.

## 9. What is doubted

- The grids are grids. `roundtrip.cpp`'s "no exception" is over ten frequencies, four Qs and five
  gains a response; `guard.cpp`'s counts are of its own grid and move with it.
- "Dense" in `guard.cpp` is 2,000 frequencies; a feature narrower than its step can be missed.
- `everywhere`'s floor, a millionth of the largest gain, is a number chosen here. It was not
  measured against others for biquad and svf rows, only for the FIR (`fir.txt`).
- The float path's tail is a stand-in, and its cost is the stand-in's.
- The guard's margin, a part in 1,024 under the tangent, was chosen so that a design made at
  exactly `min_frequency<S>` round-trips; nothing else supports it.
- The -O3 counts are of eight designs; the worst design of another set could be costlier.
- The patch was not read by anyone else, and its header comments are not held to the budgets.
