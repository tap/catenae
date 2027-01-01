<!-- Copyright 2026 Timothy Place -->

# The cuts: order in the type and in the spec, both families

Throwaway evidence for the filter-surface design (FD3; the lead's L8, L9 and L10). It is a patch over the
library and programs that measure it, run over a copy of the tree. Nothing here is library code, and nothing is
copied from it unread. Every number below is printed by the command given with it, and the output file is kept
beside the program. Lengths are in frames; a frequency is in cycles per sample unless it is given in Hz, and
then the rate is 48 kHz.

What is the maintainer's is FD1 to FD6. Everything this directory proposes is a proposal: section 7 lists the
choices it leaves, each with what was measured.

Measured on 2026-12-31 over the worktree at `c5ced9b9`, with g++ 13.3.0, clang 18.1.3, arm-none-eabi-gcc
13.2.1, QEMU 8.2.2 (`mps2-an386`, the M4F) and valgrind 3.22.0.

## 1. What is here

| File | What it is |
|---|---|
| `cuts.patch` | The prototype, against the worktree: seven files (`git apply --check cuts.patch` passes at `c5ced9b9`). |
| `ramped_ahead.patch` | On top of it, optional: `ramped_biquad`'s float and double ramp with each state reading its rows ahead (section 4). |
| `svf_unrounded.patch` | On top of it, optional: a fixed-point `svf` whose idle sections hand their input on unrounded (section 5). |
| `build.sh`, `cfg/` | One program over a tree's headers and its two designers, by the library's flags. |
| `cuts_support.h`, `candidates.h` | The programs' helpers; the candidate forms of the biquad's ramp. |
| `same_bits.cpp`, `same_bits.sh` | Today's designs keep their bits. |
| `tails.cpp` | The tails of an order asked in the spec against the order in its own type. |
| `order_change.cpp`, `summarize.py` | The biquad's change of order under signal, every form. |
| `idle_exact.cpp` | An order asked in the spec against its own type, bit for bit, under five compilers' contraction. |
| `accuracy20.cpp` | Float against double at a 20 Hz high-pass, at rest and through a change of order. |
| `restart.cpp` | A design set while a ramp runs. |
| `svf_order_change.cpp` | The svf's change of order under signal, every format. |
| `svf_last_bit.cpp` | An svf with idle sections against the exact type, the last bit and the sign of a zero. |
| `meaning.cpp` | What `q` and `resonance` mean with an order; the corners each format makes; what the spec refuses. |
| `distance.cpp` | Each format's distance from the double stage. |
| `bench/` | The counted workloads (`cut_main.cpp`, `design_main.cpp`), the link probes (`link_probe.cpp`) and `cuts.cmake`. |
| `count.py`, `links.sh`, `table.py`, `neutral.py` | The counts, what a designer links, and the tables made from the outputs. |
| `*.txt`, `neutral.md` | The outputs. |

## 2. The copy, and every build

`W` is the worktree, `B` a build directory outside it, `D` this directory. The copy is not committed.

```sh
W=/path/to/worktree; D=$W/docs/sketches/filter-surface/cuts; B=/path/to/fs-build-cuts
mkdir -p $B/tree $B/orig $B/out
git -C $W archive HEAD | tar -x -C $B/tree          # the patched copy
git -C $W archive HEAD | tar -x -C $B/orig          # today's tree, for what a designer links today
(cd $B/tree && patch -p1 < $D/cuts.patch)

# The two optional variants, each a copy of the patched headers with one more patch (the sources are shared):
for v in tree2:svf_unrounded tree3:ramped_ahead; do
    mkdir -p $B/${v%%:*} && cp -r $B/tree/include $B/${v%%:*}/include && ln -s ../tree/src $B/${v%%:*}/src
    (cd $B/${v%%:*} && patch -p1 < $D/${v##*:}.patch)
done

# The bench's workloads and link probes join the copy's bench, and one test image the copy's tests:
echo "include($D/bench/cuts.cmake)" >> $B/tree/bench/CMakeLists.txt
echo "include($D/bench/cuts.cmake)" >> $B/orig/bench/CMakeLists.txt
cat >> $B/tree/tests/CMakeLists.txt <<'END'
catenae_add_test_image(fs_cuts_biquad
    SOURCES
        test_biquad.cpp
        test_biquad_design.cpp
        test_biquad_fixed.cpp
        test_designs.cpp)
target_include_directories(fs_cuts_biquad PRIVATE support fixtures ../examples)
END
```

A program of this directory is built and run as `$D/build.sh TREE $B/out/NAME $D/NAME.cpp [flags]` and then
`$B/out/NAME > NAME.txt`. `build.sh` compiles the tree's two designers and its handler with contraction off, as
the library's build does, and the program with `-std=c++17 -O2 -fno-exceptions -fno-rtti -ffp-contract=off`;
`CXX=` names another compiler and `CONTRACT=` another contraction for the program alone (empty: the compiler's
own default). Each program finishes in about a minute or less.

The battery, on the host (GoogleTest at the library's pin, fetched by CMake or given with
`-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=`):

```sh
cmake -S $B/tree -B $B/bh-tests -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_CAPI=OFF
nice -n 10 ninja -C $B/bh-tests -j2 catenae_tests_svf catenae_tests_svf_control catenae_tests_ramped_biquad fs_cuts_biquad
for t in catenae_tests_svf catenae_tests_svf_control catenae_tests_ramped_biquad fs_cuts_biquad; do $B/bh-tests/tests/$t; done
```

The counts, on the M4F under QEMU and on the host under callgrind. `PLUGIN` is the instruction-count plugin
the library's bench uses (`tools/qemu_insn_plugin/`, built as `bench/README.md` says):

```sh
M="-DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_BENCH=ON -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_CAPI=OFF"
cmake -S $B/tree -B $B/bm4f -G Ninja -DCMAKE_TOOLCHAIN_FILE=$B/tree/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON $M
cmake -S $B/tree -B $B/bhost -G Ninja $M
nice -n 10 ninja -C $B/bm4f -j2 cuts_table cuts_candidates cuts_design cuts_links
nice -n 10 ninja -C $B/bhost -j2 cuts_table cuts_candidates cuts_design
python3 $D/count.py m4f $B/bm4f $B/tree $PLUGIN > counts_m4f.txt
python3 $D/count.py host $B/bhost $B/tree > counts_host.txt
python3 $D/table.py > table.txt          # the costs as rows of orders, and the candidates'
python3 $D/neutral.py > neutral.md       # section 6's tables

# What a designer links, over the patched copy and over today's tree:
cmake -S $B/orig -B $B/bm4f-orig -G Ninja -DCMAKE_TOOLCHAIN_FILE=$B/orig/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON $M -DCUTS_TODAY=ON
nice -n 10 ninja -C $B/bm4f-orig -j2 cuts_links
$D/links.sh $B/tree $B/bm4f $B/bm4f-orig > links_m4f.txt
```

The two variants. Their counts and batteries are made with both patches over the copy, which are then taken
out again; the programs are built over a variant's own copy:

```sh
(cd $B/tree && patch -p1 < $D/ramped_ahead.patch && patch -p1 < $D/svf_unrounded.patch)
nice -n 10 ninja -C $B/bm4f -j2 cuts_table cuts_candidates
python3 $D/count.py m4f $B/bm4f $B/tree $PLUGIN 'cut_0_[12]_float_[28]_0|cut_1_[01]_q(31|15)_' > counts_m4f_variants.txt
nice -n 10 ninja -C $B/bh-tests -j2 catenae_tests_svf catenae_tests_svf_control catenae_tests_ramped_biquad
for t in catenae_tests_svf catenae_tests_svf_control catenae_tests_ramped_biquad; do $B/bh-tests/tests/$t; done   # battery_variants.txt
(cd $B/tree && patch -R -p1 < $D/svf_unrounded.patch && patch -R -p1 < $D/ramped_ahead.patch)

$D/build.sh $B/tree3 $B/out/oc_ahead $D/order_change.cpp && $B/out/oc_ahead > $B/out/oc_ahead.txt
python3 $D/summarize.py $B/out/oc_ahead.txt > order_change_ramped_ahead_summary.txt
$D/build.sh $B/tree  $B/out/restart $D/restart.cpp && $B/out/restart > restart.txt
$D/build.sh $B/tree3 $B/out/restart_ahead $D/restart.cpp && $B/out/restart_ahead > restart_ramped_ahead.txt
$D/build.sh $B/tree2 $B/out/svf_last_bit_unrounded $D/svf_last_bit.cpp && $B/out/svf_last_bit_unrounded 2000000 > svf_last_bit_unrounded.txt
```

`battery.txt` and `battery_variants.txt` are each image's exit status and GoogleTest's own summary lines, and
the second lists the tests that failed.

A cut's workload (`bench/cut_main.cpp`) is a high-pass at 1 kHz of 48 kHz over 100 calls of 64 stereo frames;
its line is the instructions of those calls divided by 6,400, and a checksum of the output. A designer's
workload (`bench/design_main.cpp`) is one `from_spec()` at each of 20 corners from 0.002 to 0.45.

## 3. The patch (part 1)

`cuts.patch` changes `include/catenae/biquad.h`, `biquad_design.h`, `svf_design.h`,
`svf_controlled_design.h`, `src/biquad_design.cpp`, `src/svf_design.cpp` and one call in
`tests/test_biquad_fixed.cpp` (the designer's helper takes one more argument).

- **Order in the type, both families.** `butterworth_design<S, Order>` and `butterworth<S, Ch, Order>` take
  every order from 1 to 16, as `(Order + 1) / 2` sections; an odd order's first-order section is a plain row,
  `{b0, b1, 0, a1, 0}`, first in the cascade. `svf_design<S, Sections>` and `svf<S, Ch, Sections>` take 1 to 4
  sections, so 3 beside 1, 2 and 4; with the spec's order they make orders 1 to 8.
- **The spec's order.** `butterworth_spec` and `svf_spec` each have `order`, 0 for the type's own. An order from
  1 to the type's makes a Butterworth of that order, the sections it does not need passing their input; an
  order above the type's is `out_of_range`. The biquad's idle row is the plain `{1, 0, 0, 0, 0}`, in fixed
  point `{2^30, 0, 0, 0, 0}`, scaled by nothing; the svf's is `{g, 2, 1, 0, 0}`.
- **The same words.** `butterworth_spec` gains `response`, a `butterworth_response { lowpass, highpass }`,
  `svf_response`'s names for the same two. Both specs say the order's rule in the same sentence. What still
  differs is in section 7.
- **Idle rows are not counted in a tail.** The biquad's searches run over the active rows and the frame a
  section they add for an idle row is taken back; the svf's numbers are made over the active sections.
- **The scaling is the active rows' alone**, so an order asked of a larger type holds the words of its own type
  in fixed point too.

The patch is a prototype. It writes no requirement, no card, no compile-fail case and no test of its own, and
`svf.h`'s opening comment still says "one, two or four sections".

**Today's designs keep their bits.** `$D/same_bits.sh $W $B/tree $B/out > same_bits.txt`: the two outputs are
the same bytes, 6,060 lines each (5,020 of bits, 1,040 of refusals; the program counts 4,064 designs made and
1,036 refused over either tree), SHA-256 `ee026f07a02ab9fd3afda490388930a2edbb841653b731843376e72325262e63`.

**The battery over the patched copy** (the commands of section 2; `battery.txt`): `catenae_tests_svf` 116
tests passed, `catenae_tests_svf_control` 65, `catenae_tests_ramped_biquad` 76, and `fs_cuts_biquad`
(`test_biquad.cpp`, `test_biquad_design.cpp`, `test_biquad_fixed.cpp`, `test_designs.cpp`) 82: 339 tests, none
failed. The main image itself was not built: the four files of it the patch touches are an image of their own.

**The tails** (`$D/build.sh $B/tree $B/out/tails $D/tails.cpp && $B/out/tails > tails.txt`, 79 s): order N asked
in the spec of the largest type (`butterworth_design<S, 8>`, `svf_design<S, 4>`) against the type of N's own
sections, at 41 corners over each format's range, both responses, N from 1 to 8: 656 designs a line.

| Format | Family | Made | One made, the other refused | Exact tail differs | Practical tail differs | Longest exact tail |
|---|---|---|---|---|---|---|
| float | biquad | 656 | 0 | 0 | 0 | 1,510,002 |
| float | svf | 656 | 0 | 0 | 0 | 1,438,713 |
| double | biquad | 656 | 0 | 0 | 0 | 116,711,771 |
| double | svf | 656 | 0 | 0 | 0 | 115,630,853 |
| q15 | biquad | 656 | 0 | 0 | 0 | 23,150 |
| q15 | svf | 650 (6 refused by both) | 0 | 0 | 0 | 308,251 |
| q31 | biquad | 656 | 0 | 0 | 0 | 425,277 |
| q31 | svf | 656 | 0 | 0 | 0 | 399,429 |
| Q4.27 | biquad | 656 | 0 | 0 | 0 | 425,277 |
| Q4.27 | svf | 656 | 0 | 0 | 0 | 399,429 |

So with idle rows not counted, the tail of an order in the spec is the tail of its own type, exact and
practical, in every format and both families. The program also runs each tail at six of the corners: after
the exact tail no output is past the stated residue except in the float biquad, 29 of 96 cases (2.42e-35 at
most), and those 29 are past it in the type of their own sections too, by the same amounts, so that is today's
float biquad and not the patch. The longest lines of `tails.txt` carry what is left after the practical tail
and an idle svf section's own state at the exact tail (7.16e-32 in float, 8.92e-05 full scales in q15: an
idle section's two states are not zero when the output is).

## 4. The biquad's change of order under signal (part 2)

`$D/build.sh $B/tree $B/out/order_change $D/order_change.cpp && $B/out/order_change > order_change.txt` and
`python3 $D/summarize.py order_change.txt > order_change_summary.txt` (60 s). A type of four sections, mono; a
constant of 0.5 and a 50 Hz tone of amplitude 0.5; high-passes at 20, 40, 80 and 100 Hz and a low-pass at
1 kHz; changes 2 to 4, 4 to 2, 1 to 3, 3 to 1 and 2 to 8 (one parity) and 1 to 2, 2 to 1, 2 to 3, 3 to 2, 3 to
4, 4 to 3 and 7 to 8 (across parity); a step and ramps of 64, 1,024, 4,800 and 48,000 frames. Each number is
the largest amount, in full scales, by which the output from the change on passes the largest either design
gives the same signal once settled.

The forms: `ramped`, the library's `ramped_biquad`; `stepped`, `biquad` with `set_design()`; and from
`candidates.h`, `plain` (the library's ramp written again, to show the sketch stage is the library's),
`bridge`, `direct`, `ahead` and `cancelled`, below; `fade` and `fade+`, two stages and a host's linear fade.

Across parity, a constant of 0.5, by the ramp's length (0: a step):

| Form | 0 | 64 | 1,024 | 4,800 | 48,000 | Worst case |
|---|---|---|---|---|---|---|
| float `ramped` (today) | 87.1 | 82.1 | 33.2 | 8.29 | 1.05 | high-pass 20 Hz, 1 to 2 |
| float `stepped` (today) | 87.1 | | | | | high-pass 20 Hz, 1 to 2 |
| float `bridge` | 0.228 | 0.227 | 0.174 | 0.0416 | 0.00438 | high-pass 20 Hz, 1 to 2 |
| float `cancelled` | 0.469 | 0.227 | 0.174 | 0.0417 | 0.00458 | low-pass 1 kHz, 3 to 2 |
| float `direct` | 1.4e-05 | 1.47e-05 | 1.42e-05 | 4.36e-05 | 5.43e-04 | high-pass 20 Hz, 2 to 1 |
| float `ahead` | 1.4e-05 | 1.51e-05 | 1.63e-05 | 1.18e-04 | 5.16e-04 | high-pass 40 Hz, 2 to 1 |
| float `fade` | 0.499 | 0.423 | 0.118 | 0.0383 | 0.00383 | high-pass 40 Hz, 2 to 1 |
| float `fade+` | 0.0244 | 0.0244 | 0.0135 | 0.00446 | 0.000446 | high-pass 20 Hz, 7 to 8 |
| double `ramped` (today) | 87.1 | 82.1 | 33.2 | 8.3 | 1.05 | high-pass 20 Hz, 1 to 2 |
| double `direct` | 1.48e-15 | 1.5e-14 | 9.92e-15 | 1.58e-13 | 8.9e-13 | high-pass 20 Hz, 4 to 3 |
| double `ahead` | 1.48e-15 | 8.82e-15 | 9.42e-15 | 8e-14 | 4.9e-13 | high-pass 40 Hz, 2 to 1 |
| q31 `ramped` (today) | 0 | 1.25e-06 | 4.94e-06 | 1.18e-05 | 3.5e-05 | high-pass 20 Hz, 1 to 2 |
| q31 `stepped` (today) | 0 | | | | | |

Across parity, the 50 Hz tone:

| Form | 0 | 64 | 1,024 | 4,800 | 48,000 | Worst case |
|---|---|---|---|---|---|---|
| float `ramped` (today) | 29.4 | 24.4 | 3.69 | 0.749 | 0.182 | high-pass 20 Hz, 1 to 2 |
| float `bridge` | 0.116 | 0.095 | 0.042 | 0.004 | 0.001 | high-pass 100 Hz, 3 to 2 |
| float `direct` | 0.083 | 0.169 | 0.204 | 0.207 | 0.182 | high-pass 100 Hz, 3 to 2 |
| float `ahead` | 0.084 | 0.17 | 0.206 | 0.208 | 0.182 | high-pass 100 Hz, 3 to 2 |
| float `fade` | 0.07 | 0.07 | 0.07 | 0.015 | 0.001 | high-pass 20 Hz, 7 to 8 |
| float `fade+` | 0.004 | 0.004 | 0.004 | 0.001 | 0 | high-pass 20 Hz, 7 to 8 |
| q31 `ramped` (today) | 0.083 | 0.169 | 0.204 | 0.207 | 0.182 | high-pass 100 Hz, 3 to 2 |

Between orders of one parity today's float ramp passes the settled level by 0.498 at a step (a low-pass at
1 kHz, 4 to 2) and 0.03 over 64 frames on the constant, and by 0.12 to 0.21 on the tone, as `direct`, `ahead`
and q31 do; the summary file has the four tables whole, with double and the fades in q31.

What the numbers say:

- **Today, in float and double, a change across parity is loud**: a constant of 0.5 through a 20 Hz high-pass
  going from order 1 to order 2 gives 87.1 full scales at a step and still 1.05 over 48,000 frames. The
  order-3 layout puts the first-order row first, so 3 to 2 is as loud as 1 to 2. The transposed section's two
  states hold products made by earlier frames' rows; where a row gains or loses its second pole those products
  are at another scale. `biquad` stepped is the same at a step.
- **Fixed point does not have it**: q31's ramp passes the settled level by at most 3.5e-05 on the constant.
  Its sections are direct form I, whose histories are signals and not products.
- **On the tone no form is silent**, and the fixed-point ramp is no quieter than `direct` or `ahead` (0.2 at
  worst): rows half way between two orders are no design, and the 50 Hz tone stands in or near every one of
  these cuts' transition. That part is the moving filter's, not the form's.

### The candidates

Each is in `candidates.h`. Its transient is in the tables above; its idle exactness, accuracy at 20 Hz and
cost follow.

- `bridge`: the rows are taken to a two-pole shape with one pole cancelled for the ramp's length alone, the
  state mapped where the ramp starts.
- `cancelled`: a first-order section is always written as two poles, one cancelled, so every row has one shape.
- `direct`: direct form I while a ramp runs, over histories of the last two frames of every joint, kept at
  rest too.
- `ahead`: the transposed section, each state's update reading the rows of the frame that state is read in:
  `b1` and `a1` one frame ahead of `b0`, `b2` and `a2` two. Frame n's output is then
  `b0[n] x[n] + b1[n] x[n-1] + b2[n] x[n-2] - a1[n] y[n-1] - a2[n] y[n-2]` by the ramp's rows at n, which
  is direct form I in exact arithmetic, with no history kept and nothing done at rest. The rows' line runs
  over the ramp's length less two frames, and a jump takes three frames.
- `counted`: at rest, a count of active sections read once a call, the idle ones not run.
- `fade`, `fade+`: two `biquad` stages and a linear fade of the ramp's length written by the host; `fade`
  resets the new stage where the fade starts, `fade+` runs it on the input for 4,800 frames before.

**Idle exactness under a caller's contraction.** `idle_exact.cpp` runs order N in the spec of four sections
against the type of N's own sections, bit for bit: orders 1 to 8, a high-pass at 20 Hz and a low-pass at 1 kHz,
140,000 frames of noise and 60,000 of silence, at rest and through two ramps of the cutoff, 16 cases and
3,200,000 frames a line. Five builds, each `> idle_exact_<name>.txt`:

```sh
$D/build.sh $B/tree $B/out/ie $D/idle_exact.cpp                                              # gcc_off
CONTRACT=-ffp-contract=fast $D/build.sh $B/tree $B/out/ie $D/idle_exact.cpp -mfma            # gcc_fma
CXX=clang++-18 CONTRACT= $D/build.sh $B/tree $B/out/ie $D/idle_exact.cpp                     # clang
CXX=clang++-18 CONTRACT= $D/build.sh $B/tree $B/out/ie $D/idle_exact.cpp -mfma               # clang_fma
CXX=clang++-18 CONTRACT=-ffp-contract=fast $D/build.sh $B/tree $B/out/ie $D/idle_exact.cpp -mfma   # clang_fma_fast
(echo "$(objdump -d $B/out/ie | grep -c 'vfn\?m\(add\|sub\)') fused multiply-add instructions in the image"; $B/out/ie)
```

The images hold 0, 445, 0, 1,292 and 1,116 fused multiply-add instructions. In all five, in float and
double, **no frame differs in value** for `biquad` at rest, `ramped_biquad` through the two ramps, `plain`,
`bridge`, `direct` and `ahead`. In the three builds with fused multiply-adds one frame of 3,200,000 in float
and seven in double are a zero of the other sign (a flushed tail's -0 comes out of an idle row as +0); in the
two without, none. `cancelled` is measured against the plain row and is another filter through a ramp of the
cutoff: 8 of 16 cases differ, by 0.128 at most.

`ahead` was exact only once its ramp frame was the library's own `biquad_cascade_frame` over a table of rows
and nothing else: two earlier writings of it, which computed more in the frame's loop, differed between the
type of four sections and the own type under `clang++-18 -mfma -ffp-contract=fast` (in float by 5.4e-4 at
most). The exactness is a property of how the frame is written, held by a test and not by the form.

**Accuracy at 20 Hz in float** (`$D/build.sh $B/tree $B/out/accuracy20 $D/accuracy20.cpp && $B/out/accuracy20 >
accuracy20.txt`): float against double of the same form, a 20 Hz high-pass, noise of peak 0.5, RMS of the
difference. At rest the plain rows give -137.9 dB at order 1, -83.5 at order 2, -83.1 at 3 and -78.7 at 4;
the `cancelled` rows give -81.4 dB at order 1 and -79.3 at order 3, so a first-order cut written as two poles
loses 56 dB of float's accuracy at 20 Hz. Through a change of order `ahead` stays between -77.6 and -103.9 dB,
as the other forms do (1 to 2 over 1,024 frames: plain -78.1, bridge -82.6, direct -81.4, ahead -81.3). In
double, `ahead` is within 8.23e-13 of direct form I in long double run by its schedule at 20 Hz, 9.72e-14 at
100 Hz and 4.54e-15 at 1 kHz.

**Cost on the M4F**, instructions a stereo frame in float, orders 2 and 8 (`table.txt`; the candidates are
the sketch's own stage, which costs more than the library's for the same arithmetic, so they are compared
with `plain`):

| Form | Order 2 | Order 8 |
|---|---|---|
| `biquad` at rest (the library) | 22.5 | 78.3 |
| `ramped_biquad` at rest (the library) | 24.4 | 82.1 |
| `ramped_biquad` ramping (the library) | 39.9 | 158.8 |
| `plain` ramping | 64.2 | 218.4 |
| `bridge` ramping | 53.8 | 196.6 |
| `direct` ramping | 66.5 | 196.0 |
| `ahead` ramping | 59.2 | 168.8 |
| `direct` at rest (it keeps its histories) | 26.3 | 86.9 |
| two stages and a fade, while fading | 61.2 | 172.9 |

`counted` at rest, the order asked in the spec of four sections, orders 1, 2, 4, 6 and 8: 26.7, 26.7, 43.7,
59.1 and 77.4, against 78.3 for any order when every section runs, with the type's own output on the M4F and
the host. It does nothing for a change of parity.

### The finding: `ahead` holds both

`ahead` is exact when idle in the five builds and quiet across parity: on a constant it passes the settled
level by 1.4e-05 to 5.2e-04 in float, where float's own settled level at a 20 Hz high-pass is 7.6e-05, and by
4.9e-13 at most in double; on the tone it is the fixed-point ramp's 0.08 to 0.21. It keeps float's accuracy at
20 Hz, a first-order row staying plain.

`ramped_ahead.patch` writes it into `ramped_biquad` for float and double (131 lines; fixed point is not
touched). Measured over that copy (`$B/tree3`):

- Transients (`order_change.cpp` built over `$B/tree3`, `order_change_ramped_ahead_summary.txt`): the
  `ramped` rows are `ahead`'s, to every digit printed.
- Idle exactness (`idle_exact.cpp` over `$B/tree3` in the five builds,
  `idle_exact_ramped_ahead_<name>.txt`): `ramped_biquad` through two ramps of the cutoff, 0 frames differ in
  value in float and double in all five.
- Cost on the M4F (`counts_m4f_variants.txt`, the copy with both variant patches): ramping 55.9 at order 2
  and 163.3 at order 8, against 39.9 and 158.8 today; at rest 24.5 and 82.2, against 24.4 and 82.1.
- A design set while a ramp runs (`restart.cpp`; `restart.txt` over `$B/tree`, `restart_ramped_ahead.txt`
  over `$B/tree3`): orders A, B, C with the second change a quarter, a half and all but three frames into the
  first ramp. Today: 45.4 full scales on the constant, 13.4 on the tone. With the patch: 0.00162 on the
  constant in float (0.0005 in double), 0.23 on the tone. The restart takes the rows the second state last
  read, so `b0` is up to two steps of the line off for one frame; that is the 0.0016.
- **It moves the bits of every float and double ramp**, not only a change of order: the rows' line is two
  frames shorter than the ramp, and a length of 0 is three frames and no longer `biquad`'s jump. The battery's
  `catenae_tests_ramped_biquad` over that copy fails 16 of 76 tests (`battery_variants.txt`), eight in float
  and the same eight in double: `ANewFilterIsReachedOverTheRamp`, `ARampOfNoFramesJumpsAsBiquadDoes`,
  `AFilterSetWhileARampRunsStartsFromWhereTheRowsAre`, `ALengthOfNoFramesEndsARunningRamp`,
  `ALengthShorterThanWhatIsLeftShortensARunningRamp`, `HalfwayBetweenTwoLowPassesIsNoLowPassOfTheirs`,
  `OverTheBatterysPairsTheOutputStaysBounded` and `TheTransientIsSmallerNotNone`. Each pins today's ramp; none
  was looked at further. The stage's requirements on a ramp's frames, its swell under a constant and a jump
  would be worded again.

`biquad` itself has no ramp: stepped across parity it stays at 87.1 full scales in float and double whatever
`ramped_biquad` does. That is a Limit of `biquad` in either case.

### If the ramp stays as it is: the Limit, and a host's crossfade

The Limit's numbers are the first rows of the two tables. A host that fades two `biquad` stages over 1,024
frames, for the same signals: the output passes the settled level by 0.118 on the constant and 0.07 on the
tone when the new stage is reset where the fade starts (it is the new high-pass's own step response), and by
0.0135 and 0.004 when the new stage has run on the input for 4,800 frames before. The fade's frames cost
61.2 instructions a stereo frame at order 2 and 172.9 at order 8 on the M4F, two stages and the fade, against
22.5 and 78.3 for one stage at rest (86.1 and 371.1 on the host, against 36.5 and 179.1). The same fade in q31
gives the same largest outputs.

## 5. The svf's order in the spec (part 3)

**Between orders, every format** (`$D/build.sh $B/tree $B/out/svf_order_change $D/svf_order_change.cpp &&
$B/out/svf_order_change > svf_order_change.txt`, 53 s): `svf<S, 1, 4>`; a constant of 0.5 and the 50 Hz tone;
high-passes at 20, 100, 1,000 and 5,000 Hz and low-passes at 1,000 and 5,000 Hz; resonance 0, 0.5 and 0.9;
changes 2 to 4, 4 to 2, 1 to 3, 2 to 8 (one parity) and 1 to 2, 2 to 1, 3 to 4, 4 to 3, 7 to 8, 8 to 1 (across);
the design's `ramp_frames` 0, 64, 1,024 and 4,800. All 720 pairs of designs are made in every format. The
largest amount by which the output passes the settled level of either design:

| Format | Signal | Parity | 0 | 64 | 1,024 | 4,800 |
|---|---|---|---|---|---|---|
| float | constant | either, any resonance | 1.01e-05 | 9.48e-06 | 8.52e-06 | 8.52e-06 |
| double | constant | either, any resonance | 1.4e-14 | 1.3e-14 | 3.32e-15 | 1.89e-15 |
| q31, Q4.27 | constant | either, any resonance | 0 | 0 | 0 | 3.26e-08 |
| q15 | constant | either, any resonance | 3.05e-05 | 3.05e-05 | 3.05e-05 | 3.05e-05 |
| every format | tone | one, resonance 0 | 0.194 | 0.0492 | 0.012 | 0.0029 |
| every format | tone | across, resonance 0 | 0.0965 | 0.09 | 0.0082 | 0.0016 |
| every format | tone | one, resonance 0.5 | 0.433 | 0.203 | 0.015 | 0.0054 |
| every format | tone | across, resonance 0.5 | 0.105 | 0.119 | 0.013 | 0.0045 |
| every format | tone | one, resonance 0.9 | 0.643 | 0.327 | 0.118 | 0.0123 |
| every format | tone | across, resonance 0.9 | 0.205 | 0.243 | 0.0697 | 0.0079 |

(The constant's rows are the largest over the three resonances and both parities; the tone's rows are
double's, the other formats' are within 3 % of them, and the file has each.) A constant through an svf changing order is
quiet in every format and at a jump: its two states are the integrators' and mean the same under any row.
The float figure is float's own floor at a 20 Hz high-pass, and q15's is one of its last bit. On the tone a
jump from order 2 to order 8 at resonance 0.9 passes the settled level by 0.643, and a ramp of 4,800 frames by
0.012.

**The last bit, and the sign of a zero** (`$D/build.sh $B/tree $B/out/svf_last_bit $D/svf_last_bit.cpp &&
$B/out/svf_last_bit 2000000 > svf_last_bit.txt`; the long run is `$B/out/svf_last_bit 33554432 0 >
svf_last_bit_long.txt`, the fixed formats alone, 2^25 frames a case): order N in the spec of four sections
against the type of N's own sections, orders 1 to 7, a high-pass and a low-pass each, noise. (In these files
the line `all:` is the total; its label reads `order 0`.)

- float: no frame differs in value; 1 of 2,752,512 is a zero of the other sign. double: none in value; 116
  are a zero of the other sign. They are in a flushed tail.
- q15 at rest: 65,416 of 469,762,048 frames differ, every one by one of the last bit, in one of the two cases
  of each of orders 2, 4, 5 and 6 (about 16,360 of that case's 33,554,432 frames, one frame in 2,050); none at
  orders 1, 3 and 7. The program does not print which case; by the rows it is the high-pass: a low-pass's mix
  and the 1/Q of orders 1 and 3 are whole numbers, so their sums are exact, and order 7 has no idle section.
- q31 at rest: 3 of 469,762,048 (orders 4 and 6). Q4.27 at rest: 5 of 469,762,048 (orders 4, 5 and 6). The
  shorter run found 2 in q31 and none in Q4.27 of 28,000,000, so a rate from these counts is an estimate of
  a rare event: about one frame in 10^8.
- Through two ramps of the corner and then silence: q15 255 of 2,752,512; q31 and Q4.27 none.

An active section's output is rounded once where it is the stage's last, and once at the joint and once more
at the output where idle sections follow; the difference is that second rounding.

**An idle section that hands its input on unrounded** is small: `svf_unrounded.patch`, 80 lines of `svf.h`.
The designed stage reads the count of active sections from the rows (once a call at rest, once a frame in a
ramp), takes the output from the last active section's sum, and still advances the idle sections' states on
that joint. Over that copy (`$B/tree2`; `svf_last_bit_unrounded.txt`, the same command with 2,000,000): q15,
q31 and Q4.27, 0 of 28,000,000 frames differ at rest and 0 of 2,752,512 through the ramps. `catenae_tests_svf`
(116) and `catenae_tests_svf_control` (65) pass over the copy with both variant patches
(`battery_variants.txt`). Its cost on the M4F, instructions a stereo frame at rest (`counts_m4f_variants.txt`
against `counts_m4f.txt`):

| Format | Where the order is | Order 1 | Order 3 | Order 5 | Order 8 |
|---|---|---|---|---|---|
| q31 | the type, today's stage | 423.9 | 859.8 | 1,423.4 | 1,905.0 |
| q31 | the type, unrounded | 419.6 | 1,020.2 | 1,448.1 | 1,895.8 |
| q31 | the spec of four, today's stage | 1,904.5 | 1,905.0 | 1,905.0 | 1,905.0 |
| q31 | the spec of four, unrounded | 1,359.9 | 1,578.3 | 1,778.1 | 1,895.8 |
| q15 | the type, today's stage | 222.5 | 435.2 | 664.5 | 884.1 |
| q15 | the type, unrounded | 224.5 | 469.5 | 681.2 | 889.2 |
| q15 | the spec of four, today's stage | 882.2 | 883.8 | 884.0 | 884.1 |
| q15 | the spec of four, unrounded | 724.7 | 802.1 | 870.3 | 889.2 |

It makes an order in the spec cheaper, since an idle section's mix is not computed, and costs a type of two
sections up to 19 % in q31 (orders 3 and 4: 859.8 to 1,020.2) and 8 % in q15; a ramp frame costs 1 to 4 %
more (q31 order 8: 2,635.6 to 2,693.6; q15 order 8: 1,705.2 to 1,769.6). This is one writing of it: the count of
active sections is a number read at run time where the type's count was a constant, and that is what the type
of two sections pays. The patch does not touch the controlled stage's frame, which was not measured with idle
sections.

**What `q` and `resonance` mean when an order is given** (`$D/build.sh $B/tree $B/out/meaning $D/meaning.cpp
&& $B/out/meaning > meaning.txt`, 57 s; part 1 of the file): as prototyped, `q` is not read (the rows at `q`
0.5 and at 4 are the same), and `resonance` scales the sharpest pair's 1/Q by `1 - resonance`, as it does
today in a cascade of the type's own order. At resonance 0 every order is -3.010 dB at the corner and peaks
at 0 dB. At 0.5 the corner is at +3.010 dB and the peak is 3.59 dB at order 2 rising to 3.69 dB at order 8;
at 0.9, +16.990 dB at the corner. An order of 1 has no pair, so `resonance` is not read: -3.010 dB whatever
it is. One thing to word: a type of one section at order 0 reads `q` (at `q` 0.5 it is -6.021 dB at the
corner), and the same type asked for order 2 does not (-3.010 dB). An order with a response that is neither
cut is `unsupported`.

**The corners each format makes, both ends** are in section 6's last table. q15 is the format that differs
between the families: the biquad's designer refuses a corner below 0.001 (48 Hz at 48 kHz) and above 0.499 at
every order; the svf's makes every order from 0.0001 (4.8 Hz) and refuses orders 6, 7 and 8 above 0.4897,
0.4889 and 0.4881 (a low-pass; 0.4895, 0.4890 and 0.4884 a high-pass), where the count of its sums passes
q15's limit. Each range was searched on 200 corners and then by bisection, and no format refuses inside it.

## 6. The neutral table (part 4)

Every cell is copied from an output file by `python3 $D/neutral.py > neutral.md`, which types no number. A
cut is a high-pass at 1 kHz of 48 kHz for the costs. The table recommends neither family.

Cost at rest on the M4F, instructions a stereo frame (`counts_m4f.txt`):

| family | format | the order is | order 1 | order 2 | order 3 | order 4 | order 5 | order 6 | order 7 | order 8 | output |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| biquad | float | the type's | 22.5 | 22.5 | 38.8 | 38.8 | 59.9 | 59.9 | 78.3 | 78.3 |  |
| biquad | float | the spec's, of four sections | 78.3 | 78.3 | 78.3 | 78.3 | 78.3 | 78.3 | 78.3 | 78.3 | the type's |
| svf | float | the type's | 40.3 | 40.3 | 61.8 | 61.8 | 81.4 | 81.4 | 112.5 | 112.5 |  |
| svf | float | the spec's, of four sections | 112.5 | 112.5 | 112.5 | 112.5 | 112.5 | 112.5 | 112.5 | 112.5 | the type's |
| biquad | q31 | the type's | 319.5 | 319.8 | 571.4 | 571.9 | 857.1 | 857.7 | 1127.9 | 1128.5 |  |
| biquad | q31 | the spec's, of four sections | 1111.8 | 1112.4 | 1118.7 | 1119.3 | 1123.4 | 1124.0 | 1127.9 | 1128.5 | the type's |
| svf | q31 | the type's | 423.9 | 424.0 | 859.8 | 859.8 | 1423.4 | 1423.4 | 1905.0 | 1905.0 |  |
| svf | q31 | the spec's, of four sections | 1904.5 | 1904.7 | 1905.0 | 1905.0 | 1905.0 | 1905.0 | 1905.0 | 1905.0 | the type's |
| biquad | q15 | the type's | 90.7 | 90.8 | 144.2 | 145.0 | 182.1 | 182.9 | 229.8 | 230.4 |  |
| biquad | q15 | the spec's, of four sections | 227.9 | 228.8 | 229.9 | 230.6 | 229.9 | 230.6 | 229.8 | 230.4 | the type's |
| svf | q15 | the type's | 222.5 | 222.8 | 435.2 | 434.7 | 664.5 | 664.9 | 884.1 | 884.1 |  |
| svf | q15 | the spec's, of four sections | 882.2 | 881.0 | 883.8 | 884.2 | 884.0 | 884.2 | 884.1 | 884.1 | differs at orders 4, 5 |

Cost while a ramp runs on the M4F, instructions a stereo frame, every frame a ramp frame:

| family | format | order 2 | order 8 |
| --- | --- | --- | --- |
| biquad | float | 39.9 | 158.8 |
| svf | float | 73.2 | 312.9 |
| biquad | q31 | 430.5 | 1572.3 |
| svf | q31 | 593.5 | 2635.6 |
| biquad | q15 | 175.1 | 512.9 |
| svf | q15 | 378.4 | 1705.2 |

Cost at rest on the host (x86-64), instructions a stereo frame (`counts_host.txt`):

| family | format | the order is | order 1 | order 2 | order 3 | order 4 | order 5 | order 6 | order 7 | order 8 | output |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| biquad | float | the type's | 36.5 | 36.5 | 65.8 | 65.8 | 95.9 | 95.9 | 179.1 | 179.1 |  |
| biquad | float | the spec's, of four sections | 179.1 | 179.1 | 179.1 | 179.1 | 179.1 | 179.1 | 179.1 | 179.1 | the type's |
| svf | float | the type's | 55.7 | 55.7 | 96.4 | 96.4 | 143.3 | 143.3 | 186.3 | 186.3 |  |
| svf | float | the spec's, of four sections | 186.3 | 186.3 | 186.3 | 186.3 | 186.3 | 186.3 | 186.3 | 186.3 | the type's |
| biquad | q31 | the type's | 182.0 | 182.2 | 326.5 | 326.7 | 472.3 | 472.5 | 613.1 | 613.5 |  |
| biquad | q31 | the spec's, of four sections | 612.1 | 612.6 | 613.2 | 613.6 | 613.2 | 613.6 | 613.1 | 613.5 | the type's |
| svf | q31 | the type's | 354.3 | 354.6 | 685.4 | 685.4 | 1159.0 | 1159.0 | 1534.3 | 1534.3 |  |
| svf | q31 | the spec's, of four sections | 1534.0 | 1534.1 | 1534.3 | 1534.3 | 1534.3 | 1534.3 | 1534.3 | 1534.3 | the type's |
| biquad | q15 | the type's | 75.7 | 75.8 | 136.5 | 136.6 | 179.9 | 180.0 | 225.5 | 225.6 |  |
| biquad | q15 | the spec's, of four sections | 225.1 | 225.2 | 225.5 | 225.6 | 225.5 | 225.6 | 225.5 | 225.6 | the type's |
| svf | q15 | the type's | 159.6 | 160.1 | 298.4 | 298.2 | 435.3 | 435.6 | 579.9 | 580.0 |  |
| svf | q15 | the spec's, of four sections | 578.0 | 577.6 | 579.8 | 580.1 | 580.0 | 580.0 | 579.9 | 580.0 | differs at orders 4, 5 |

Cost while a ramp runs on the host (x86-64), instructions a stereo frame, every frame a ramp frame:

| family | format | order 2 | order 8 |
| --- | --- | --- | --- |
| biquad | float | 61.6 | 229.5 |
| svf | float | 107.6 | 361.4 |
| biquad | q31 | 223.5 | 823.7 |
| svf | q31 | 498.7 | 2190.3 |
| biquad | q15 | 138.6 | 410.6 |
| svf | q15 | 299.7 | 1261.9 |

Distance from the double stage, RMS in dB below full scale, a high-pass, the order in its own type (`distance.txt`, which has the low-passes, Q4.27 and q15 too; `*`: the double output passes full scale, which the format holds at its rail):

| format | signal | corner | family | order 1 | order 2 | order 3 | order 4 | order 5 | order 6 | order 7 | order 8 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| float | noise | 20 Hz | biquad | -137.9 | -82.7 | -81.6 | -79.2 | -77.2 | -76.5 | -74.5 | -74.9 |
| float | noise | 20 Hz | svf | -142.9 | -140.5 | -142.7 | -133.1 | -140.8 | -124.9 | -130.6 | -126.5 |
| float | noise | 100 Hz | biquad | -144.6 | -103.0 | -101.0 | -99.9 | -97.1 | -97.5 | -95.3 | -94.8 |
| float | noise | 100 Hz | svf | -141.9 | -140.6 | -144.2 | -144.0 | -143.1 | -139.5 | -135.4 | -127.9 |
| float | noise | 1000 Hz | biquad | -152.6 | -132.2 | -131.5 | -129.1 | -127.9 | -125.8 | -124.5 | -123.9 |
| float | noise | 1000 Hz | svf | -154.4 | -151.1 | -152.2 | -151.6 | -142.4 | -144.7 | -145.9 | -146.2 |
| float | noise | 5000 Hz | biquad | -157.1 | -150.6 | -150.1 | -149.2 | -147.7 | -147.4 | -146.2 | -145.1 |
| float | noise | 5000 Hz | svf | -153.3 | -150.6 | -149.3 | -150.6 | -150.3 | -148.9 | -145.8 | -144.4 |
| float | tone | 20 Hz | biquad | -148.4 | -85.1 | -98.9 | -93.1 | -83.8 | -78.9 | -75.4 | -75.2 |
| float | tone | 20 Hz | svf | -156.9 | -157.7 | -150.2 | -151.1 | -151.4 | -152.6 | -150.0 | -148.3 |
| float | tone | 100 Hz | biquad | -143.7 | -105.9 | -102.8 | -97.7 | -100.5 | -99.4 | -97.2 | -95.2 |
| float | tone | 100 Hz | svf | -147.2 | -149.6 | -149.0 | -148.0 | -149.1 | -147.1 | -142.5 | -136.5 |
| float | tone | 1000 Hz | biquad | -152.5 | -126.1 | -125.9 | -120.0 | -126.9 | -113.4 | -111.8 | -115.7 |
| float | tone | 1000 Hz | svf | -141.9 | -136.9 | -142.1 | -141.5 | -126.8 | -132.1 | -127.1 | -130.8 |
| float | tone | 5000 Hz | biquad | -157.1 | -154.5 | -156.5 | -151.6 | -156.9 | -150.6 | -157.7 | -153.8 |
| float | tone | 5000 Hz | svf | -151.8 | -153.2 | -156.7 | -153.2 | -156.4 | -157.0 | -156.5 | -154.7 |
| q31 | noise | 20 Hz | biquad | -182.4 | -135.6 | -133.0 | -134.0 | -132.6 | -120.4 | -133.9 | -125.7 |
| q31 | noise | 20 Hz | svf | -151.3 | -146.1 | -142.0 | -139.3 | -137.6 | -136.2 | -134.6 | -133.7 |
| q31 | noise | 100 Hz | biquad | -184.2 | -163.7 | -160.1 | -165.9 | -162.3 | -160.0 | -146.9 | -147.3 |
| q31 | noise | 100 Hz | svf | -162.0 | -156.5 | -152.4 | -150.0 | -148.5 | -146.9 | -145.0 | -143.7 |
| q31 | noise | 1000 Hz | biquad | -191.9 | -188.4 | -184.3 | -183.8 | -185.3 | -183.7 | -173.6 | -92.6* |
| q31 | noise | 1000 Hz | svf | -163.1 | -157.1 | -153.4 | -151.7 | -148.7 | -147.7 | -146.1 | -92.6* |
| q31 | noise | 5000 Hz | biquad | -192.0 | -189.7 | -190.7 | -191.7 | -188.6 | -187.5 | -186.7 | -186.7 |
| q31 | noise | 5000 Hz | svf | -181.2 | -175.9 | -169.7 | -167.2 | -161.0 | -166.2 | -162.2 | -163.5 |
| q31 | tone | 20 Hz | biquad | -182.7 | -164.0 | -163.9 | -160.7 | -172.4 | -152.0 | -163.4 | -163.1 |
| q31 | tone | 20 Hz | svf | -151.8 | -148.8 | -145.2 | -142.4 | -141.0 | -139.4 | -138.0 | -136.9 |
| q31 | tone | 100 Hz | biquad | -178.1 | -172.7 | -169.3 | -175.2 | -168.5 | -162.6 | -156.8 | -152.7 |
| q31 | tone | 100 Hz | svf | -154.9 | -152.4 | -148.4 | -146.6 | -144.6 | -143.5 | -141.1 | -140.0 |
| q31 | tone | 1000 Hz | biquad | -194.1 | -177.7 | -168.7 | -167.8 | -179.2 | -168.2 | -156.7 | -157.3 |
| q31 | tone | 1000 Hz | svf | -152.3 | -143.7 | -139.2 | -136.5 | -133.4 | -131.7 | -130.1 | -128.9 |
| q31 | tone | 5000 Hz | biquad | -195.2 | -192.3 | -194.3 | -194.8 | -195.6 | -193.2 | -194.2 | -194.8 |
| q31 | tone | 5000 Hz | svf | -187.6 | -188.9 | -195.1 | -194.6 | -195.1 | -193.2 | -194.2 | -194.8 |

Design time, one `from_spec()` (`counts_m4f.txt`, `counts_host.txt`, `links_m4f.txt`): instructions on the M4F, the largest of 20 corners and their mean; the host's mean; and the software-double and double maths routines the designer links on the M4F:

| family | format | order | M4F, largest call | M4F, mean | host, mean | software double linked |
| --- | --- | --- | --- | --- | --- | --- |
| biquad | float | 1 | 19257307 | 18704547.4 | 1075025.1 | 52 routines |
| biquad | float | 4 | 25261490 | 24092604.6 | 1074698.6 | 52 routines |
| biquad | float | 8 | 36353316 | 34212307.5 | 1037292.3 | 52 routines |
| biquad | q31 | 1 | 21150998 | 20509867.9 | 1136951.5 | 60 routines |
| biquad | q31 | 4 | 30750057 | 30024287.8 | 1256912.3 | 60 routines |
| biquad | q31 | 8 | 54496423 | 50926343.0 | 1496449.2 | 60 routines |
| biquad | q15 | 1 | 20907667 | 20411919.3 | 1128908.6 | 60 routines |
| biquad | q15 | 4 | 30568309 | 29905353.4 | 1249797.4 | 60 routines |
| biquad | q15 | 8 | 54397070 | 50716383.0 | 1489707.4 | 60 routines |
| svf | float | 1 | 62735 | 62511.1 | 61347.9 | none |
| svf | float | 4 | 60656 | 60561.1 | 59463.2 | none |
| svf | float | 8 | 55595 | 55447.0 | 54461.0 | none |
| svf | q31 | 1 | 4752789 | 982144.2 | 982676.4 | 21 routines |
| svf | q31 | 4 | 9787355 | 1998139.6 | 2004019.4 | 21 routines |
| svf | q31 | 8 | 17087272 | 3536368.1 | 3553137.5 | 21 routines |
| svf | q15 | 1 | 4753183 | 982224.7 | 982735.6 | 21 routines |
| svf | q15 | 4 | 9787362 | 1998167.6 | 2004039.4 | 21 routines |
| svf | q15 | 8 | 17087279 | 3536371.6 | 3553137.5 | 21 routines |

The corners each format makes, cycles per sample, the order asked in the spec of the largest type (`meaning.txt`, part 2); outside them `from_spec()` answers `out_of_range`:

| format | family | response | orders | lowest corner | highest corner |
| --- | --- | --- | --- | --- | --- |
| float | biquad | low-pass | 1 to 8 | 0.0001 | 0.4999 |
| float | svf | low-pass | 1 to 8 | 0.0001 | 0.4999 |
| float | biquad | high-pass | 1 to 8 | 0.0001 | 0.4999 |
| float | svf | high-pass | 1 to 8 | 0.0001 | 0.4999 |
| double | biquad | low-pass | 1 to 8 | 1e-05 | 0.49999 |
| double | svf | low-pass | 1 to 8 | 1e-05 | 0.49999 |
| double | biquad | high-pass | 1 to 8 | 1e-05 | 0.49999 |
| double | svf | high-pass | 1 to 8 | 1e-05 | 0.49999 |
| q31 | biquad | low-pass | 1 to 8 | 0.0001 | 0.4999 |
| q31 | svf | low-pass | 1 to 8 | 0.0001 | 0.49 |
| q31 | biquad | high-pass | 1 to 8 | 0.0001 | 0.4999 |
| q31 | svf | high-pass | 1 to 8 | 0.0001 | 0.49 |
| q4_27 | biquad | low-pass | 1 to 8 | 0.0001 | 0.4999 |
| q4_27 | svf | low-pass | 1 to 8 | 0.0001 | 0.49 |
| q4_27 | biquad | high-pass | 1 to 8 | 0.0001 | 0.4999 |
| q4_27 | svf | high-pass | 1 to 8 | 0.0001 | 0.49 |
| q15 | biquad | low-pass | 1 to 8 | 0.001 | 0.499 |
| q15 | svf | low-pass | 1 to 5 | 0.0001 | 0.49 |
| q15 | svf | low-pass | 6 | 0.0001 | 0.4896751 |
| q15 | svf | low-pass | 7 | 0.0001 | 0.4888927 |
| q15 | svf | low-pass | 8 | 0.0001 | 0.4881439 |
| q15 | biquad | high-pass | 1 to 8 | 0.001 | 0.499 |
| q15 | svf | high-pass | 1 to 5 | 0.0001 | 0.49 |
| q15 | svf | high-pass | 6 | 0.0001 | 0.4895305 |
| q15 | svf | high-pass | 7 | 0.0001 | 0.4889589 |
| q15 | svf | high-pass | 8 | 0.0001 | 0.4884219 |

Three things the tables say that hold for both families: an order asked in the spec of four sections costs
what four sections cost, whatever the order; its output is the type's own (in fixed point the svf's differs
in the last bit at the rate of section 5); and in q15 and q31 a steep high-pass's output can pass full scale
on noise, which both hold at the rail alike.

## 7. What is left to the maintainer

None of these is decided here. Each names what was measured.

1. **The biquad's float and double ramp.** (a) `ramped_ahead.patch`: quiet across parity and exact when idle
   in the five builds, at 16 more instructions a stereo ramp frame at order 2 on the M4F and 4.5 at order 8,
   every float and double ramp's bits moved, a jump three frames, and a click of 0.0016 where a design is set
   while a ramp runs. (b) Today's ramp, with the Limit (87.1 full scales at a step, 33.2 over 1,024 frames,
   1.05 over 48,000) and a host's crossfade (0.0135 over 1,024 frames with the new stage run ahead, 0.118
   without). (c) The rows read ahead only in a ramp that changes a section's kind: not prototyped; today's
   ramps would keep their bits. In each case `biquad` stepped across parity is a Limit.
2. **The fixed-point svf's idle sections.** (a) One Limit for the three formats: one frame in about 2,000 of
   one q15 case of orders 2, 4, 5 and 6, about one in 10^8 in q31 and Q4.27, each by one of the last bit.
   (b) `svf_unrounded.patch`: no difference in 84,000,000 frames, an order in the spec cheaper, a type of two
   sections up to 19 % dearer in q31.
3. **The sign of a zero.** In float and double an idle section of either family turns a flushed tail's -0
   into +0 (svf: 1 frame of 2,752,512 in float, 116 in double; biquad: 1 and 7 of 3,200,000, in the builds
   with fused multiply-adds alone). "The same output" on a card is then "the same values".
4. **`q` with an order.** As prototyped it is not read. A type of one section reads it at order 0 and not at
   order 2.
5. **The words that still differ** between the two specs: the corner is `butterworth_spec::cutoff`, a
   `double` whatever the format, and `svf_spec::frequency`, in the designer's type; `butterworth_spec` is no
   template and `svf_spec<S>` is one; a response that is no cut is `unsupported` in the svf's spec and cannot
   be written in the biquad's, whose only refusal of a response is a value that is no enumerator
   (`invalid_argument`).
6. **One shared cut spec**, as an option. It was not prototyped and nothing of it was measured. What the
   tables bear on it: the svf's float designer links no software double and costs about 60,000 instructions on
   the M4F, and the biquad's works in double, 19 to 36 million; a shared spec whose corner is a `double` would
   put a conversion from double in the svf's float path, which the link-stage gate refuses on the M4F today,
   and one in the designer's type would make `butterworth_spec` a template, which changes every source that
   names it.

## 8. What was not run, and what is doubted

- The patch was built and run on the host with g++ 13 and clang 18, and on the M4F with arm-none-eabi-gcc
  13.2.1. No other target, compiler or standard, no audit level, no sanitizer, and none of the library's
  source checks (`check_layout.py`, clang-tidy, the trace) were run over it.
- Only the three battery images and the four files named were run. The main image, the C ABI, the examples
  and the notebooks were not built over the patch.
- Idle exactness under a fused multiply-add was measured on x86-64 with `-mfma` alone. The M4F has a fused
  multiply-add; there the workloads were built by the library's flags, and an order in the spec gave the
  type's checksum at rest in float, q31 and q15 for the biquad and in float and q31 for the svf.
- `ahead`'s restart was measured at three points of a ramp and five triples of orders. A change in the last
  two frames of a ramp was not measured.
- The fixed-point svf's rates are counts over noise at two corners an order. Q4.27's and q31's are a few
  events in 4.7e+08 frames.
- The controlled svf (`svf_control::frequency`) with an order in its spec is made (`meaning.txt`, part 3) and
  its battery passes, but no order-change, last-bit or cost measurement was made of it.
- The designers' instruction counts are of the patched designers; today's were not counted beside them.
- Nothing was measured on the M33, and the host's counts are callgrind's on this machine's x86-64.
