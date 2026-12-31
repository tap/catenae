<!-- Copyright 2026 Timothy Place -->

# The reading and the mend: a sketch

Throwaway evidence for the filter surface's design: the reader of a design's response and group
delay, revised by its review, and a patch by which the library's recursive designers take their
latency and deviation from that one reader. Nothing here is library code, and nothing is copied
from it unread. Frequencies are in cycles per sample unless said, lengths in frames.

Every number below is printed by the command beside it, into the file named, which is kept here.

## 1. What is here

| File | What it is |
|---|---|
| `response_kernel.h` | The reader's kernel: a point of the unit circle held as the tangent's two words, a section as two quadratics in `s = j tan(pi f)`, their response, power and delay. It would be `catenae/detail/response_kernel.h`. |
| `response.h` | The public overloads `response_at(design, f)` and `group_delay_at(design, f)` for `biquad_design`, `svf_design`, `ramped_biquad_design`, `gain_design`, `fir_design`, `fft_fir_design` and `svf_controlled_design`, and `in_series`. It would be `catenae/response.h`. |
| `mend.patch` | The mend, against the worktree's tree (`git apply --check` passes on it at `c5ced9b9`): the two headers above, `src/latency_scan.h`, and the edits to `biquad_design.h`, `loudness_design.h`, `src/biquad_design.cpp`, `src/loudness_design.cpp` and `src/svf_design.cpp`. |
| `pins/CMakeLists.txt` | A project of its own that builds six images of the library's batteries over a tree it is given. |
| `build.sh` | Builds one host program over the unpatched copy (`before`) or the patched one (`after`). |
| `checks.cpp` → `checks.txt` | The review's findings, each as a line: the svf's middle term, a zero on the circle, the fold, `gain_design`, the FIR designs, the FFT FIR from its bins, a controlled svf, a ramped design. |
| `constant.cpp` | The reader in constant expressions. It compiles or it does not. |
| `accuracy.cpp` → `accuracy.txt`, `accuracy-plain.txt` | The `float` and `double` reading against the same held words in `__float128`, over the review's designs; the second file with plain sums. |
| `sums.cpp` → `sums.txt` | Compensated sums against plain ones on merged first-order sections and on an all-pass of two real poles. |
| `honest.cpp` → `honest.txt` | What a reading is: the stage's own output, the reading and the spec's curve, at 20 Hz of 192 kHz and of 48 kHz. |
| `moved.cpp`, `moved.py` → `moved-before.txt.gz`, `moved-after.txt.gz`, `moved.txt` | Every stated number of 14,513 designs before and after the mend, and what moved. |
| `mended.cpp` → `mended-before.txt`, `mended-after.txt` | Each stated number against the reader and against a dense search; the `float` residue against the stage's own output after its tail. |
| `failing.py` → `failing-before.txt`, `failing.txt`, `runs/` | The batteries before and after the mend: every failing test with its first failure. `runs/` holds the images' whole output. |
| `design_time.py`, `design-targets.txt` → `design-time*.txt`, `design-time*.json` | The ratchet's design rows before and after, on the host and on the M4F. |
| `cost.cpp`, `cost.sh` → `cost-m4f.txt`, `cost-m33.txt` | One point's instructions, the text it adds and what it links, on the M4F and the M33. |

## 2. The build copy

No file of the library is edited in the worktree. Two copies of the tree are made outside it, one
of them patched, and deleted when the work is done.

```sh
W=/tmp/claude-0/s/726186548417/scratchpad/next/w-design
S=$W/docs/sketches/filter-surface/response
B=/tmp/claude-0/s/726186548417/scratchpad/next/fs-build-response
G=/tmp/catenae-sketch-multiband/host-g++-boundary/_deps/googletest-src   # GoogleTest at catenae's pin
mkdir -p $B/before $B/after $B/bin $B/runs $B/reader/catenae/detail
git -C $W archive HEAD | tar -x -C $B/before
git -C $W archive HEAD | tar -x -C $B/after
(cd $B/after && patch -p1 < $S/mend.patch)
cp $S/response.h $B/reader/catenae/ && cp $S/response_kernel.h $B/reader/catenae/detail/
cp -r $S/pins $B/pins
for t in before after; do
  nice -n 10 cmake -S $B/pins -B $B/b-$t -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_ROOT=$B/$t \
      -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$G
  nice -n 10 ninja -C $B/b-$t -j2 catenae catenae_trap_handler pins_biquad pins_surface pins_ramped \
      pins_svf pins_svf_control pins_loudness
done
```

The unpatched copy has no reader, so a program over it finds the two headers in `$B/reader`.
`./build.sh TREE PROGRAM [flags]` compiles `PROGRAM.cpp` with `g++ -std=gnu++17 -O2
-ffp-contract=off -Wall -Wextra -Wconversion -Wdouble-promotion` against that tree's core and
writes `$B/bin/PROGRAM-TREE`.

The cross cores, for `cost.sh` (the M33's with `arm-cortex-m33-mps2.cmake` into `b-m33-before` and
without `-DCATENAE_M4_FPU=ON`):

```sh
nice -n 10 cmake -S $B/before -B $B/b-m4f-before -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
    -DCATENAE_BUILD_EXAMPLES=OFF -DCMAKE_TOOLCHAIN_FILE=$B/before/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
nice -n 10 ninja -C $B/b-m4f-before -j2 catenae catenae_trap_handler
```

The counting plugin for QEMU is `/tmp/claude-0/s/726186548417/scratchpad/cq3/bench/plug/libinsncount.so`,
built by an earlier sketch from the tree's `bench/plug`.

## 3. The reader, revised

What the review found, and what each line of `checks.txt` shows.
`./build.sh after checks && $B/bin/checks-after > checks.txt` (under a second).

**The svf's middle term.** A row's numerator in `s` is `(m0 + m2) g a2`, `m0 h + m1 a2`, `m0 a1`.
The middle term is now exactly 0 where the row's own `m0 k + m1` is 0: in `float` and `double` by
comparing `m0 * k` with `-m1`, in the fixed formats by the row's own rounded product
(`shift_right(m0 * k + 2^25, 26) != -m1`). A high-pass's delay at DC and near it, and a notch's at
its centre, are then the biquad's in every format, where the first sketch read a huge or wrong
value:

    float  fc 0.02  high-pass delay at 0: 11.2391 (biquad 11.2391); at 1e-6: 11.2391 (11.2391); at fc/10: 11.3506 (11.3506)
    q15    fc 0.002 high-pass delay at 0: 112.538 (biquad 112.538); at 1e-6: 112.538 (112.538); at fc/10: 113.652 (113.652)
    q15    fc 0.002 notch delay at its centre: 112.542 (biquad 112.542); a part in 1000 above: 112.43 (112.43)

`checks.txt` has the rows for `float`, `double`, q31, Q4.27 and q15 at corners 0.02 and 0.002.

**A zero on the unit circle.** The numerator's delay takes its limit where the numerator's
magnitude is at most `8 eps` of the quadratic's own terms at the point, a relative threshold, and
at DC and Nyquist takes the one-sided form. A mean of 64 reads 31.5 at its zeros, a comb of 16
reads 8, `(1 + z^-1)^2 / 4` reads 1 at Nyquist, a notch reads a finite delay at its centre.

**The fold.** `response_folded(f)` is the frequency less its nearest whole number of cycles,
signed, so any finite frequency is read: 0.6 as 0.4's conjugate, -0.02 as 0.02's conjugate, 3.25
as 0.25, and a `float` of 2^24 or more, which holds no fraction, as 0. A sweep's last point,
0.500000119 in `float`, reads Nyquist and does not trap. A frequency that is not finite fails
`check::argument_out_of_range` at the boundary level: `./build.sh after checks -DNOT_FINITE`, then
`$B/bin/checks-after` ends with status 132, the handler's trap, after its ordinary lines. A
designer reads its reference through `response_point_of`, which checks nothing, so a designer
links no handler for it.

**`gain_design` answers.** Its level, or the level times 2^-27 in fixed point, at every frequency,
and a delay of 0; the frequency is still checked.

**FIR designs, by their sum.** The response is the taps' sum by Horner's rule; the delay is
`Re(S1 / S0)` over the taps, and at a zero of the response the next ratio. 63 `float` taps read
1.0000001 at DC and a delay of 31.

**`fft_fir_design` at any frequency, from its bins.** The design holds its spectrum and not its
taps. The reader interpolates the bins: `H(f) = (1/N) sum_k X_k (1 - u_k^N) / (1 - u_k)`, each
`u_k` read at its own point `f - k/N`, with no subtraction from 1. Against the taps' own sum, over
997 frequencies and at and beside the bins, for 101 taps at a hop of 128:

    largest |dH| from the taps' own sum, double 1.99e-15, float 1.06e-06   (997 frequencies)
    largest |dH| from the taps' own sum, double 2.33e-15, float 2.43e-07   (at and beside its bins)

Its real cost is section 6's: 11,922 instructions a point on the M4F at a hop of 64 and 92,249 at
512, about 180 a bin. No group delay is offered for it here.

**A controlled svf.** `response_at(design, at_control(c), f)`: the control is a `held_control<T>`,
a type of its own, so two adjacent bare numbers of unlike units do not compile
(`./build.sh after checks -DSWAPPED` fails with one error, as meant).

**Constant expressions, and other compilers.** `constant.cpp` reads a table design, a folded
frequency and a gain in `static_assert`s:

```sh
for std in 17 20 23; do for c in g++ clang++-18; do
  $c -std=c++$std -fsyntax-only -I$B/after/include -I$B/b-after/catenae/generated/include constant.cpp; done; done
```

All six compile. `checks.cpp` under `clang++-18 -Wall -Wextra -Wconversion -Wdouble-promotion
-Wshadow` at each standard leaves four warnings, all in `checks.cpp`'s own `long double` reference.

### Accuracy

`./build.sh after accuracy -w && $B/bin/accuracy-after > accuracy.txt` (about 20 s): the reading in
the design's own real type against the same held words in `__float128`, over the review's designs.

| | gain, pass band | delay, of `1 + |delay|` | gain at -20 to -60 dB |
|---|---|---|---|
| `float`, Q 0.5 to 10, biquads | 2.17e-04 dB | 1.16e-03 | 7.82e-03 dB (both kinds) |
| `float`, Q 0.5 to 10, svfs | 2.85e-04 dB | 2.89e-04 | |
| `float`, Q 0.0625 to 0.5 | 1.08e-05 dB and 1.21e-05 dB | | 1.03e-03 dB |
| `float`, Q 10 to 90, biquads | 1.12e-03 dB | 9.04e-03 | 1.27e-02 dB |
| `float`, Q 10 to 90, svfs | 1.56e-03 dB | 4.92e-03 | |
| `double`, every Q | 3.03e-12 dB and 3.14e-12 dB | 4.45e-12 | 2.41e-11 dB |

### Compensated sums or plain

A biquad row's three sums (`b0 + b1 + b2`, `b0 - b1 + b2` and the denominator's) are added with
what each addition rounded away. `SKETCH_RESPONSE_PLAIN_SUMS` adds them left to right.

```sh
./build.sh after sums -w && $B/bin/sums-after                                   # as written
./build.sh after sums -w -DSKETCH_RESPONSE_PLAIN_SUMS && $B/bin/sums-after      # plain
```

| `float` rows | compensated | plain |
|---|---|---|
| two real poles and two real zeros, 126,639 points: worst gain | 3.27e-06 dB | 3.86e-04 dB |
| points over 3e-4 dB | 0 | 27 |
| worst delay, of `1 + |delay|` | 2.32e-04 | 8.95e-03 |
| an all-pass of two real poles, one near DC, 80,000 points: worst from 0 dB | 1.61e-06 dB | 7.5e-04 dB |
| the review's biquads, Q 0.0625 to 0.5 (`accuracy-plain.txt`) | 1.08e-05 dB | 9.89e-05 dB |

The cost, section 6: on the M4F 151 instructions a point against 96 at `-O3` and 249 against 144
at `-Os`, and 128 bytes of text. The sketch keeps the compensated sums. An svf's row has no sum of
three, and its cost is the same either way.

## 4. What a reading is (L1)

`./build.sh after honest && $B/bin/honest-after > honest.txt` (1.5 s). For each filter, three
things at each frequency: the *stage*, the DFT of its own impulse response of 2^21 frames, in
`float`, flush-to-zero on; the *reading* of the design the stage holds, in `float` and in
`double`; and the *spec's curve*, the formula at the numbers asked for. Impulse of height 1.

At 20 Hz of 192 kHz:

| filter, in `float` | at | stage | reading | spec |
|---|---|---|---|---|
| biquad peaking, Q 10, +12 dB: gain | 20 Hz | 9.56 dB | 4.22 dB | 12.00 dB |
| its delay | 20 Hz | 7,682 | -4,304 | 45,656 |
| biquad high-pass, Q 0.7071: gain | 2 Hz | -18.82 dB | -40.93 dB | -40.00 dB |
| biquad low-pass, Q 0.7071: gain | 2 Hz | -0.916 dB | -0.928 dB | -0.0004 dB |
| its delay | 2 Hz | 1,964 | 1,961 | 2,182 |
| svf peaking, Q 10, +12 dB: gain | 20 Hz | 12.0228 dB | 12.0228 dB | 12.0000 dB |
| its delay | 20 Hz | 45,855.84 | 45,855.72 | 45,655.57 |
| svf high-pass, Q 0.7071: gain | 2 Hz | -40.0008 dB | -40.0004 dB | -40.0004 dB |

At 20 Hz of 48 kHz the biquad peaking section reads 12.0076 dB where the stage gives 11.9968 and
the spec 12; its high-pass at 2 Hz gives -33.71 dB where the reading says -40.02; the svf is within
0.004 dB of both everywhere. `honest.txt` has every row, and each again with an impulse of 1e-3,
where the biquad peaking section at 192 kHz gives 5.42 dB: the stage's own answer depends on its
input's level.

So a reading is three things apart:

1. It is **the response of the words the design holds**, taken as exact numbers. The `float` and
   the `double` reading of one design agree to the table of section 3. It is not the spec's curve:
   a `float` biquad at 20 Hz of 192 kHz holds rows that are another filter (4.22 dB where 12 was
   asked for).
2. It is **not the stage's output**. The stage rounds every product, and a `float` biquad near DC
   departs from its own rows by what that arithmetic does: 5 dB here, 22 dB on a high-pass's
   skirt, and by an amount that changes with the input's level. No reading of a design can state
   that; a measurement of the stage can.
3. For an svf the three agree at these corners, to 0.03 dB and 1 % of the delay at 192 kHz.

## 5. The mend

### What the patch does

One private scan, `src/latency_scan.h`, reads sections through the reader's kernel and returns a
design's `stage_latency`: the delay at a reference point, and its largest departure over the band.
Its points are the ones svf's designer used, generalised to any section: 65 points to a section, 8
to the octave four octaves either side of its denominator's corner; 9 on the skirt, spaced by its
damping; its peak and the peak's mirror; 9 about its numerator's corner; DC and Nyquist; and where
the band begins and ends, each edge found by 24 bisections. The band is where the power gain is at
least 0.4921875 of its largest, or every frequency for an all-pass, a notch or a design whose
reference asks for it. The scan holds its points' positions in `float` and reads in the design's
real type; no function of it uses more than 512 bytes of stack on the M4F's build.

- **`biquad_design`** (the cookbook, Butterworth, K-weighting): `from_double()` rounds the rows to
  the format, then reads *the rows it holds*, in `double`, at the spec's reference. Its own 1,025
  uniform points, `cascade_group_delay` and `cascade_magnitude` are gone.
- **Its `float` and `double` residue** is `max(256, K)` least normal values, `K` a bound made from
  the held rows: section by section, the sum of magnitudes of the response to what each rounding
  can inject. The constant 256 is the floor.
- **`svf_design`**: its own numerator, power gain, delay, landmarks and walk are gone; it builds
  sections from its held words (`g`, `a1`, `a2`, the mixes) and calls the same scan. A fixed-point
  svf reads its integer words.

After it a design's nominal latency is `group_delay_at(design, reference)` bit for bit, in every
family and format measured (`mended-after.txt`; before it, 100 of 1,080 `float` biquads and 144 of
1,048 `float` svfs).

Not mended: a controlled fixed-point svf still takes each point's latency from the `float` design
(`fixed_numbers_at`), and the crossover's and the filter bank's designers, which have delays of
their own, are not touched.

### The deviation, against a dense search

`./build.sh before mended && $B/bin/mended-before > mended-before.txt`, the same with `after`
(15 s each). The search is 512 points to the octave over the band.

| `double` | before | after | searched |
|---|---|---|---|
| low-pass at 20 Hz of 48 kHz, Q 0.7071: deviation | 0 | 111.856 | 111.877 |
| a peaking section there, Q 4, +6 dB | 83.5859 | 2,220.36 | 2,222.72 |
| biquads whose search finds over 1e-3 more than stated, of 1,170 | 778, at worst stated 0 against 2.83e6 | 197, at most 1.88 % more | |
| the same, `float`, of 1,080 | 712 | 176, at most 2.88 % more | |

After the mend the stated deviation is also above the search's by up to 25.4 % (a notch at 0.2,
Q 90: 96.27 against 76.54). One case was looked at: the scan's bisected band edge stands closer to
the notch than any of the search's points. That reading is by inspection of one design.

### The `float` residue

In `mended.cpp` each design is run to silence under flush-to-zero and its output after the exact
tail compared with what it states.

| run | above 256 least normals | above the mended residue | the mended residue is at most |
|---|---|---|---|
| one section, 1e-4 to 1e-3 of the rate, Q 0.3 to 4, 60 designs | 29 (6.06 times at worst) | 0 (3.97e-4 of it) | 1.83e7 times what is held |
| one section, 0.3 to 0.4999, Q 0.3 to 90, 60 | 0 | 0 (0.021 of it) | 4.61e4 times |
| Butterworth of order 8, 2e-3 to 0.4999, 60 | 0 | 0 (2.12e-3 of it) | 4.59e6 times |
| Butterworth of order 16, 11 | 4 (4.44 times) | 0 (1.29e-5 of it) | 2.24e8 times |

The bound is never passed in these runs and is loose by up to eight orders.

### What moves

`./build.sh before moved && ./build.sh after moved`, `$B/bin/moved-before > moved-before.txt`, the
same for `after`, `gzip -9 moved-before.txt moved-after.txt`, then `python3 moved.py
moved-before.txt.gz moved-after.txt.gz > moved.txt`. 14,513 designs: the cookbook's nine responses, Butterworths of
order 2, 4 and 8 and K-weighting in `float`, `double`, q15, q31 and Q4.27; svfs of one section in
the five formats, of two in `float`, of four in `float`, `double` and q31; controlled svfs in
`float` and q31.

| over all 14,513 | moved |
|---|---|
| nominal latency | 8,348 |
| deviation | 11,766 |
| exact tail | 0 |
| practical tail | 0 |
| residue | 1,117 |
| held words (a hash of every row and derived word) | 0 |

By family (`moved.txt` has each, with the largest move and a count by size):

- **`float` biquads, 1,440**: nominal 1,305 moved. The largest, a band-pass at 1.01e-4, Q 90:
  283,642.5 to 1,122. By corner, moved by more than a tenth of `1 + |old|`: 73 of 120 at 1.01e-4,
  54 at 1.04e-4, 2 at 4.17e-4, none from 1e-3 up, where the largest part is 0.96 % at 1e-3,
  0.11 % at 3e-3 and under 1e-4 from 0.01 up. This is section 4's first point: the held rows are
  another filter at the lowest corners, and the design now states that filter's delay. Deviation
  1,421 moved (a low-pass at 1.01e-4, Q 0.0625: 0 to 12,245.1). Residue 1,082 moved, the largest
  3.009e-36 to 8.655e-29.
- **`double` biquads, 1,560**: nominal 0 moved. Deviation 1,401 moved, 669 by more than a tenth (a
  low-pass at 1.01e-5, Q 0.0625: 0 to 127,529).
- **Butterworth, `double`**: nominal 0; every deviation moved, by at most 1.05 % (22.5005 to
  22.6747 at 0.49), the band now its -3.07 dB band and not 0 to the cutoff. In `float` at 1.01e-4
  the nominal moves by 12.6 % (order 8: 8,077.24 to 9,091.33).
- **K-weighting**: `double` deviation by at most 3.1e-4 (9.09394 to 9.09676 at 192 kHz); `float`
  nominal by at most 1.93e-05.
- **q31 and Q4.27 biquads, 1,135 each**: nominal 638 moved, by at most 0.84 %. q15: 357, by at
  most 8.81e-05.
- **`float` svfs of one section, 1,616**: nominal 1,410 moved, 58 by more than 1e-3 and none by a
  tenth, the largest part 3.3 % (283,642.5 to 287,719 the largest move); deviation 1,494 moved, at
  most 2.25 %.
- **`double` svfs, 1,774**: nominal 0; deviation 205 moved by at most 1.19e-07.
- **q31 and Q4.27 svfs**: nominal by at most 4.17e-4; q15 by at most 1.82e-4. The 16 controlled svfs of
  `moved.cpp`, whose ranges begin at 0.001, by at most 1.2e-6; the battery's controlled low-pass with a
  range from a lower corner by 1.07e-4 (3167.204 to 3167.544, below).

### The batteries

```sh
for t in before after; do for i in biquad surface ramped svf svf_control loudness; do
  nice -n 10 $(find $B/b-$t -name pins_$i -type f) > $B/runs/$t-$i.txt 2>&1; done; done
python3 failing.py $B/runs/before-*.txt > failing-before.txt     # runs/ here holds the same output,
python3 failing.py $B/runs/after-*.txt > failing.txt             # after-svf.txt gzipped
```

The six images hold `test_biquad_design.cpp`, `test_biquad.cpp`, `test_biquad_fixed.cpp`;
`test_designs.cpp`; `test_ramped_biquad.cpp`, `test_ramped_biquad_fixed.cpp`; `test_svf.cpp`,
`test_svf_design.cpp`, `test_svf_fixed.cpp`; `test_svf_control.cpp`; `test_loudness.cpp`. Before
the mend all 372 tests pass. After it 362 pass and 10 fail, each for a stated number and none for
an output:

| Test | Line | Old | New |
|---|---|---|---|
| `biquad_design_formats/0.TheTailsAreTheDecayTheyState` | `test_biquad_design.cpp:488` | residue 3.00926554e-36, the constant | 1.0069275e-35, 5.95672543e-36, 1.11409651e-35 |
| `biquad_design.TheDeviationIsReadOverThePassband` | `test_biquad_design.cpp:265` | the test's own search 3.22306, within 1 % | 3.27943 |
| `biquad.ATableDesignIsWhatMakeGives` | `test_biquad.cpp:84` | the example table's deviation, within an ulp | not within an ulp |
| `biquad.SomeFloatButterworthsCycleAboveTheirResidue` | `test_biquad.cpp:399` | the cycle 1.85, 1.54 and 7.55 times the residue | 5.27e-07, 1.46e-05 and 3.32e-07 times it |
| `biquad_fixed.TheExampleTablesAreWhatMakeGives` | `test_biquad_fixed.cpp:1372` | deviation 2.5069404 | 2.5065434 |
| `biquad_fixed.TheFixedPointExampleTablesAreWhatMakeGives` | `test_biquad_fixed.cpp:1398`, `:1400` | residue 3.009e-36; deviation 444.234 | 3.078e-32; 544.886 and 544.387 |
| `k_weighting.ExampleTableIsTheStandards` | `test_loudness.cpp:124` and after | nominal -1.3067275, deviation 2.2938800, residue 3.009e-36 | -1.3067269, 2.2938945, 1.285e-32 |
| `svf_design_formats/0.TheNominalLatencyIsTheGroupDelayAtItsReference` | `test_svf_design.cpp:907` | within 2e-6 of the test's closed form | 129 designs apart, up to 3.34e-3 |
| `svf_design.AFloatDesignsDeviationIsTheDoubleDesigns` | `test_svf_design.cpp:1094` | within 5e-4 of the `double` design's | 1.2025e-3 at worst |
| `svf_control_formats/0.WhatAControlledDesignReportsIsTheLargestOverItsPoints` | `test_svf_control.cpp:1617` | 3167.204, pinned within 0.0005 | 3167.544 |

The fourth is a Limit that states a cycle above the residue. With the mended residue the cycle is
under it, so the Limit as worded no longer holds. The eighth and ninth are the `float` svf reading
its own held `a1` and `a2` in `float`: its stated delay leaves the closed form by up to 0.33 %.

**No output bit moves.** The patch changes no header a stage runs and no word a design holds (0
of 14,513, above). Every output test of the six images passes after it: `test_ramped_biquad*.cpp`
(76), `test_svf_fixed.cpp` with its fingerprints, `test_svf.cpp`, and `test_biquad.cpp`'s and
`test_biquad_fixed.cpp`'s but the ones above. The ratchet's design rows print the same checksum
before and after (below). The rest of the battery, the C ABI's and the notebooks were not run.

### Design time

```sh
for t in before after; do
  nice -n 10 cmake -S $B/$t -B $B/bench-$t -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_BENCH=ON \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF
  nice -n 10 ninja -C $B/bench-$t -j2 $(cat design-targets.txt)      # 25 rows: the recursive designers' and ppm's
  nice -n 10 python3 $B/$t/scripts/icount.py --key host --build-dir $B/bench-$t/bench \
      --prefix catenae_icount_callmax_design --report-only --record design-time-$t.json > design-time-$t.txt
done
python3 design_time.py design-time-before.json design-time-after.json > design-time.txt
```

On the host (valgrind), instructions for a row's largest call:

| row | before | after | ratio |
|---|---|---|---|
| `callmax_design_cookbook` | 10,741,358 | 730,748 | 0.068 |
| `callmax_design_butterworth_2` / `_4` / `_8` / `_16` | 1,469,061 / 2,174,590 / 3,915,297 / 8,453,758 | 170,471 / 292,162 / 933,234 / 3,482,362 | 0.116 / 0.134 / 0.238 / 0.412 |
| `callmax_design_k_weighting` | 4,497,694 | 431,757 | 0.096 |
| `callmax_design_q31_cookbook` | 12,598,172 | 2,582,687 | 0.205 |
| `callmax_design_q31_butterworth_4` / `_16` | 2,934,877 / 15,327,104 | 1,056,937 / 10,392,407 | 0.360 / 0.678 |
| `callmax_design_svf` | 379,850 | 781,936 | 2.059 |
| `callmax_design_svf_double` | 388,803 | 779,336 | 2.004 |
| `callmax_design_svf_ranged` | 2,566,337 | 5,251,061 | 2.046 |
| `callmax_design_svf_q31` | 328,694,914 | 329,844,008 | 1.003 |
| `callmax_design_ppm` | 9,360,130 | 9,360,130 | 1.000 |

`design-time.txt` has all 25 rows, each with the same checksum before and after. On the M4F (eight
rows; the bench configured with the M4F toolchain file and `-DCATENAE_M4_FPU=ON` into
`bench-m4f-before` and `bench-m4f-after`, counted with `--key m4f --plugin` the plugin above;
`design-time-m4f.txt`):

| row, M4F | before | after | ratio |
|---|---|---|---|
| `callmax_design_cookbook` | 295,640,990 | 15,379,471 | 0.052 |
| `callmax_design_butterworth_4` | 65,903,978 | 7,025,378 | 0.107 |
| `callmax_design_k_weighting` | 131,117,386 | 9,836,758 | 0.075 |
| `callmax_design_q31_cookbook` | 343,891,915 | 63,449,356 | 0.185 |
| `callmax_design_svf` | 394,953 | 807,416 | 2.044 |
| `callmax_design_svf_double` | 11,603,481 | 12,103,401 | 1.043 |
| `callmax_design_svf_q31` | 325,675,722 | 326,854,410 | 1.004 |
| `callmax_design_svf_ranged` | 2,628,630 | 5,389,469 | 2.050 |

A biquad's designer becomes 5 to 20 times cheaper: its 1,025 points in software double are replaced
by some 90 a section. A `float` svf's designer doubles: the scan generalised to any section walks
four runs a section and makes each run's next point again at every step, to stay inside 512 bytes
of stack; svf's own walk held its points. The scan was not tuned.

### What would be regenerated

Tables that state a recursive design's latency, deviation or residue and would be written again
(found by `grep -rnE "from_table\(" examples bench` and the failing tests above):

- `examples/lowpass_table.h` (the low-pass at 0.1 in `float`, q31 and q15);
- `examples/loudness.h` (K-weighting at 48 kHz in `float` and q31);
- `examples/fixed_point.h` (the 20 Hz high-pass, `rumble` and `rumble_q31`);
- `examples/filter_sweep.h` (the sweep's two svf designs) and `examples/lfo_sweep.h` (the
  controlled design and its range's numbers): their checks passed after the mend at their
  tolerances, and their stated numbers still differ in the last places;
- `bench/icount/recursive_main.cpp`, `bench/icount/loudness_main.cpp`,
  `bench/icount/svf_control_main.cpp` and `bench/probe/recursive_fixed_probe.cpp`, which hold
  tables of their own;
- pinned numbers in tests: the ten above, with `requirements/biquad.sdoc`'s Limit on the cycle
  above the residue and the requirements that state the 1,025 points and the 256 least normals
  (`requirements/biquad_design.sdoc`, the header comments of `biquad_design.h` and
  `loudness_design.h`).

No file under `capi/` states such a number itself: its sections take the examples' tables. What
the C ABI's latency entries return, and what the notebooks print of them, moves with the designs;
neither battery was run. `examples/three_bands_tables.h` and `examples/third_octaves_tables.h` are
the crossover's and the bank's, whose designers the patch does not touch.

## 6. One point's cost, and what it links

`./cost.sh m4f > cost-m4f.txt` and `./cost.sh m33 > cost-m33.txt` (40 s each): `cost.cpp` built
with `arm-none-eabi-g++` at `-O3` and at `-Os`, run under `qemu-system-arm` with the counting
plugin, the bracket's own 13 instructions included; the text is what the case adds to an image
that does nothing, at `-Os`.

| M4F | `-O3` | `-Os` | text | links of software floating point or the maths library |
|---|---|---|---|---|
| the point alone, `float` | 49 | 82 | 344 | none |
| biquad `float`, response | 151 | 249 | 728 | none |
| the same, plain sums | 96 | 144 | 600 | none |
| biquad `float`, delay | 183 | 281 | 920 | none |
| the same, plain sums | 127 | 178 | 792 | none |
| svf `float`, response | 163 | 258 | 856 | none |
| svf `float`, delay | 194 | 283 | 984 | none |
| biquad q31 read in `float`, response | 309 | 371 | 1,304 | `__aeabi_fadd`, `__aeabi_frsub`, `__aeabi_fsub`, `__aeabi_l2f` |
| svf q31 read in `float`, response | 236 | 301 | 1,368 | the same four |
| svf q31 read in `float`, delay | 267 | 322 | 1,496 | the same four |
| gain `float` | 22 | 24 | 64 | none |
| FIR `float`, 63 taps, response | 693 | 591 | 472 | none |
| FIR `float`, 63 taps, delay | 1,787 | 1,703 | 664 | none |
| FFT FIR `float`, hop 64, response | 11,922 | 16,843 | 920 | none |
| FFT FIR `float`, hop 512, response | 92,249 | 129,109 | 920 | none |
| biquad `double`, response | 7,226 | 7,389 | 4,056 | software double |
| `float` rows read in `double` | 7,049 | 7,219 | 4,056 | software double |

The M33's counts are within 2 instructions of these at `-O3` and equal at `-Os` but the FFT FIR's
(`cost-m33.txt`). A `float` design read in `float` links no software double and no maths library on
either core. A fixed-point design read in `float` links four single-precision helpers, for the
64-bit integer made a `float`.

## 7. Not run, and doubted

- The whole battery, the C ABI's battery, the notebooks, the examples' programs and the bench's
  other rows were not built over the patched tree. Six images of the battery were.
- The patched core was built by GCC 13 on the host and by `arm-none-eabi-g++` for the M4F, under
  the library's warning sets as errors. Clang, MSVC, the M33, the M55 and Hexagon did not build
  it. The reader's two headers alone were compiled by clang++-18 at C++17, 20 and 23.
- The scan's stack was first 696 bytes on the M4F and failed `-Wstack-usage=512`; it was split and
  its walk made smaller, which is why it recomputes points. Its cost on svf's designer is that
  choice's and could be brought down.
- The mended residue's bound was checked by running designs, 191 of them, not proved.
- "The stated deviation above the search by 25.4 %" was explained from one design.
- Design time on the M4F was counted for eight rows, not the 25.
- A controlled fixed-point svf's latency still comes from the `float` design.
- `fft_fir_design` has a response and no group delay here.
- Issue 170 was not read.

## 8. What the measurements support, choice by choice

These are the maintainer's.

1. **Whether the mend reads the held words.** It makes one delay at one frequency true bit for
   bit. Its price is that a `float` biquad's stated latency at corners under 1e-3 becomes its held
   rows' delay and not the spec's: 129 of 1,440 move by more than a tenth, and section 4 shows that
   neither number is the stage's at such a corner. The other reading keeps the `double` design's
   delay for `float` and states two delays again.
2. **The deviation's points.** The scan finds what a dense search finds to 2.9 % in every family
   measured; the 1,025 points miss it in 778 of 1,170 `double` biquads. The scan also costs a
   twentieth of the old design time for a biquad.
3. **The band.** One floor, 0.4921875 of the largest power gain, moves Butterworth's deviations by
   up to 1.05 % and K-weighting's by 3.1e-4. Keeping each family's own band keeps those numbers.
4. **The `float` residue.** The constant fails in 29 of 60 low designs and 4 of 11 Butterworths of
   order 16; the bound made from the rows never fails here and is loose by up to 2.2e8. The Limit
   on a cycle above the residue would be reworded or withdrawn.
5. **Compensated sums.** 55 instructions a point at `-O3`, 105 at `-Os` and 128 bytes on the M4F
   take the merged first-order case from 3.9e-4 dB to 3.3e-6 dB.
6. **Any finite frequency, folded**, or a refusal above 1/2. Folding makes a sweep's rounded end
   read Nyquist; a refusal would trap there.
7. **`fft_fir_design`'s reading.** It is exact to 1e-6 in `float` and costs about 180
   instructions a bin a point. Offered, left out, or offered with that cost on its card.
8. **The FIR's delay from its taps**, 1,787 instructions at 63 taps, or the design's stated
   latency returned.
9. **A controlled svf by `at_control(c)`**, a type of its own, against two bare numbers.
10. **svf's designer at twice its instructions** in `float` as the scan stands, or a scan tuned
    before it lands.
11. **A biquad read in `double` by its designer** (as its designer already works) and an svf in
    its own type, as the patch has them.
