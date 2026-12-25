<!-- Copyright 2026 Timothy Place -->

# The counts

Throwaway evidence for the multiband design (`docs/sketches/multiband`), part "bench": the
crossover, the band sum, the holder of bands, the filter bank and the meter counted as catenae's
ratchet counts the library, on the host and on the four Cortex-M keys, with their code and their
bytes. **There is no Hexagon count**: this machine has no toolchain for it, and none is estimated.

The counts are taken by catenae's own bench. `apply.sh` makes a copy of the repository at `HEAD`,
puts the sketch's headers, its compiled files and this directory's workloads in it as
`bench/sketch/`, and adds one line, `add_subdirectory(sketch)`, to the copy's
`bench/CMakeLists.txt`. No other file of the library's is touched. The rows are built with the
bench's support library and warnings as `catenae_sketch_<row>`, and counted by the copy's
`scripts/icount.py`.

Three changes to the sketch's own headers, which other parts own, are proposed here as patches and
counted beside the headers as they stand (`patches/`, "Three patches" below). Every row and image
whose name does not end in `_patched` or `_channel` is of the sketch as it stands.

## Commands

From `docs/sketches/multiband/bench`. `COPY` is a directory that does not exist yet, outside the
repository. `PLUGIN` is the counting plugin, `tools/qemu_insn_plugin/insn_count.c` built as
`.github/workflows/bench.yml` builds it (step "Build the counting plugin"). catedyn is read from
`CATEDYN_ROOT`, by default the checkout beside catenae's; without it the rows that hold its
compressor are left out.

```sh
export COPY=/path/to/a/new/directory PLUGIN=/path/to/insn_count.so
./apply.sh $COPY                       # the copy, with the sketch in it
./tables.sh $COPY                      # bank_tables.h is what the designer writes here
JOBS=1                                 # the keys share no directory, so all five can run at once
export JOBS
for key in host m4f m33 m55 m4-softfp; do ./run.sh $COPY $key & done; wait
./versions.sh                          # out/versions.txt
python3 -B table.py                    # out/tables.txt; returns 1 if two rows that must agree do not
GTEST_SOURCE=/path/to/googletest ./patched.sh /path/to/another/new/directory    # out/patched.txt
```

`./run.sh $COPY KEY baseline` (or `rows`, or `code`) does one part of a key, and `python3 -B
table.py m4f m33` prints the tables of some keys and writes nothing. Each shape's four rows of 512
frames make the soft-float key by far the slowest. `GTEST_SOURCE` is what `../build.sh` takes, and
may be left out where GoogleTest can be fetched.

| File | What it is |
|---|---|
| `apply.sh`, `run.sh`, `tables.sh`, `versions.sh` | the steps above |
| `CMakeLists.txt` | the fragment: the rows, the code images and the programs |
| `sketch_main.cpp`, `rows.h` | the rows, one binary each |
| `code_main.cpp`, `sizes_main.cpp`, `code.py` | the code images, the bytes of every type, and what reads them |
| `check_main.cpp` | what the rows assume of each other, compared value by value on the host |
| `shapes.h` | every type and design counted |
| `tables_main.cpp`, `bank_tables.h` | the bank's designs as constants, written by the sketch's designer, so no design is made in a count |
| `table.py` | the tables and the checksums' check |
| `patches/`, `patched.sh` | the three patches, and the seam's and the crossover's own tests run over them |
| `out/` | `counts-KEY.json`, `baseline-KEY.json`, `code-KEY.json`, `sizeof-KEY.txt`, `check-host.txt`, `patched.txt`, `versions.txt` and `tables.txt` |

## The toolchain counts as CI's does

`run.sh`'s first part counts twelve of the library's own rows (`recursive`, `ramped_biquad_rest`,
`svf_1`, `svf_2`, `svf_4` and multitap's seven) and `table.py` compares each with
`bench/baselines.json` (`out/tables.txt`, section 1, both numbers of every row):

```
host       9 of 12 equal, the largest move 0.0507%: within the tolerance
m4-softfp  8 of 12 equal, the largest move 0.1691%: within the tolerance
m4f        10 of 12 equal, the largest move 0.0470%: within the tolerance
m33        10 of 12 equal, the largest move 0.0456%: within the tolerance
m55        9 of 12 equal, the largest move 0.1598%: within the tolerance
of all the keys' 60 rows 46 are equal, and the largest move is 0.1691%
```

So a count here can be set beside a recorded one of the library's. The tools, as each prints itself
(`out/versions.txt`):

```
g++ (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0
arm-none-eabi-g++ (15:13.2.rel1-2) 13.2.1 20231009
QEMU emulator version 8.2.2 (Debian 1:8.2.2+ds-0ubuntu1.20)
valgrind-3.22.0
cmake version 3.28.3
Python 3.13.18
catenae 41e22bc1c7eab9d6bccf0a5995dbbdc9c8c7fd97
catedyn 5325b65e346a9509359bde0c39b26859d493819f
the sketch's sources fb5b8be7eae62890
```

## What a row is

1,000 calls of 64 stereo frames in `float`, unless its name says otherwise, on the ratchet's noise,
with a checksum of the first and the last value of each call's output. A board's count is the whole
image, start-up included; the host's is what callgrind collects in the counted function. Three
things to know when reading one:

- **The harness is in it.** Making the input and folding the checksum cost what the `harness_*` rows
  count, about 18 of a stereo frame's instructions on the M4F. "Less the harness" takes that row
  away. The input is made out of line, so that part is the same code in every row of a length.
  Written in the loop, as the ratchet's rows are, it is compiled differently from row to row, and
  the difference of two rows holds that too.
- **The compiler does not see the design.** The stage is a variable that passes through an empty
  `asm`, again after each new design a ramping row sets, as a stage whose design a host sets is.
  `xo_const_*`, `mb_gain_const_*` and `svf4_const` hold it as a constant instead, and sections 2 and
  3 of the tables give the difference.
- **A call's length is a constant**, as in every row of the ratchet's, so the compiler may use it.
  The rows of 1, 8 and 512 frames are builds of their own.

Rows that must write one output print one checksum: the static form and the moving form at rest,
bare, in a chain, before a band sum and inside the multiband; the bare crossover and the chain of it
while it ramps; every row of a crossover built another way (without the vectorisers, over a patch,
with the resting loop inlined) and the row as it stands; `each_band` and the nested parallels,
however they are nested; and `svf4` here and the library's `svf_4`. `table.py` asserts it on every
key and returns 1 otherwise. A checksum reads two values a call; `sketchcheck` compares every value
of the pairs of different types on the host, on the rows' noise, on an impulse and on a constant 1
(`out/check-host.txt`).

```
host: 270 pairs of rows must print one checksum: all do
m4-softfp: 270 pairs of rows must print one checksum: all do
m4f: 270 pairs of rows must print one checksum: all do
m33: 270 pairs of rows must print one checksum: all do
m55: 270 pairs of rows must print one checksum: all do
host: of the crossover part's 15 rows of the same shapes, 15 print the checksum of the row here; the counts here are -2.97% to +0.94% of theirs
m4f: of the crossover part's 15 rows of the same shapes, 15 print the checksum of the row here; the counts here are -1.05% to +0.22% of theirs
```

## The figures to quote

`out/tables.txt`, section 8, as printed. The whole tables, every row by key, are its sections 2 to
7. The twelve shapes are 2, 3, 4, 5, 6 and 8 bands at LR4, 2, 3 and 4 at LR8, and 2 bands at orders
1, 2 and 3; those that catedyn's battery is to have (MC3) are among them.

```
                                                                                                         host  m4-softfp        m4f        m33        m55
a: crossover, 2 bands LR4, static, instructions a stereo frame less the harness                         127.0     3223.2       67.0       67.0       63.0
a: crossover, 3 bands LR4, static, instructions a stereo frame less the harness                         324.0     7515.7      137.6      135.6      131.6
a: crossover, 4 bands LR4, static, instructions a stereo frame less the harness                         501.2    11801.9      230.4      234.5      230.5
a: crossover, 5 bands LR4, static, instructions a stereo frame less the harness                         738.5    17133.0      382.2      390.7      386.7
a: crossover, 6 bands LR4, static, instructions a stereo frame less the harness                        1000.1    22486.5      525.4      539.5      537.5
a: crossover, 8 bands LR4, static, instructions a stereo frame less the harness                        1461.0    33179.1      819.0      847.5      841.4
   3 bands LR8                                                                                          730.4    16745.3      360.2      370.3      364.3
   and svf of four sections, counted and held as they are, for scale                                    189.7     4504.2      113.6      115.7      144.3
   4 bands LR4 over it                                                                                   2.64       2.62       2.03       2.03       1.60
   8 bands LR4 over 4                                                                                    2.91       2.81       3.55       3.61       3.65
b: the moving form at rest over the static, bare, the most of the twelve shapes,
   a call of 1 frame                                                                                  +13.83%     +2.17%    +12.08%    +11.84%    +12.32%
   a call of 8 frames                                                                                  +6.25%     +0.49%    +11.09%    +11.09%    +15.09%
   a call of 64 frames                                                                                 +0.81%     +0.08%     +1.48%     +1.48%     +2.03%
   a call of 512 frames                                                                                +0.10%     +0.03%     +0.19%     +0.19%     +0.26%
   and in instructions a call of 64 frames                                                               +241       +432        +84        +86       +192
b: the moving form at rest over the static, in a chain of one, whose run is 64 frames, the most of the twelve shapes,
   a call of 1 frame                                                                                  +12.63%     +2.16%    +11.84%    +11.61%    +12.08%
   a call of 8 frames                                                                                  +6.48%     +0.51%    +10.24%    +10.10%    +14.71%
   a call of 64 frames                                                                                 +0.83%     +0.08%     +1.37%     +1.35%     +1.94%
   a call of 512 frames                                                                                +0.83%     +0.10%     +1.46%     +1.46%     +2.06%
   and in instructions a call of 64 frames                                                               +243       +438        +82        +78       +184
   in crossover | band_sum and the multiband of gains, 2 to 8 bands, the most, calls of 64             +1.29%     +0.05%     +2.23%     +2.33%     +1.86%
c: a call that ramps over one at rest, 4 bands LR4, as it is                                             1.02       1.12       1.47       1.44       1.55
   no vectoriser                                                                                         1.05       1.12       1.47       1.44       1.46
   barrier                                                                                               1.01       1.12       1.48       1.44       1.57
   channel                                                                                               1.14       1.12       1.33       1.34       1.83
c: a call that ramps over one at rest, 5 bands LR4, as it is                                             2.20       1.11       1.26       1.26       1.47
   no vectoriser                                                                                         1.03       1.11       1.26       1.26       1.27
   barrier                                                                                               1.05       1.11       1.27       1.27       1.47
   channel                                                                                               1.18       1.11       1.25       1.29       1.69
c: a call that ramps over one at rest, 3 bands LR8, as it is                                             2.24       1.10       1.27       1.26       1.44
   no vectoriser                                                                                         0.99       1.10       1.27       1.26       1.28
   barrier                                                                                               1.00       1.10       1.28       1.27       1.45
   channel                                                                                               1.02       1.10       1.23       1.25       1.34
   the most of the twelve shapes, as it is                                                               2.24       1.47       1.47       1.44       2.34
   no vectoriser                                                                                         1.23       1.47       1.47       1.44       1.46
   barrier                                                                                               1.22       1.47       1.53       1.54       1.60
   channel                                                                                               1.38       1.48       1.54       1.51       1.83
   a ramp of 4,096 frames over a ramp of 64, the ratio's largest change over seven shapes              +0.012     +0.003     -0.011     -0.011     -0.004
   what the vectorisers change at rest and static, the largest of the twelve shapes                    -0.44%     +0.00%     +0.04%     +0.07%     -1.18%
   the multiband of compressors ramping over at rest, 5 bands LR4, as it is                              1.59       1.05       1.07       1.07       1.17
   barrier                                                                                               1.02       1.05       1.07       1.07       1.17
   the multiband of compressors ramping over at rest, 3 bands LR8, as it is                              1.73       1.06       1.12       1.10       1.20
   barrier                                                                                               1.00       1.06       1.12       1.10       1.21
d: parallels nested one a level over each_band, 4 stereo gains, less the harness                         1.88       1.20       1.64       1.59       1.36
   and nested in halves                                                                                  1.76       1.14       1.53       1.47       0.95
   the workspaces, bytes: each_band's, one a level, in halves                                                           520/9228/8200
d: parallels nested one a level over each_band, 8 stereo gains, less the harness                         2.72       1.46       2.47       2.47       2.79
   and nested in halves                                                                                  2.23       1.30       1.99       1.99       1.19
   the workspaces, bytes: each_band's, one a level, in halves                                                           524/35868/24592
e: today's composition over the multiband, 2 bands of gains, less the harness                            1.26       1.21       1.51       1.58       1.65
   with a band's two sections in one biquad                                                              1.18       1.21       1.40       1.44       1.46
f: 3 bands LR4 with a compressor each, a stereo frame less the harness                                    857      17363        837        837        574
f: 4 bands LR4 with a compressor each, a stereo frame less the harness                                   1203      24998       1163       1168        814
f: 5 bands LR4 with a compressor each, a stereo frame less the harness                                   1623      33671       1546       1556       1114
f: 6 bands LR4 with a compressor each, a stereo frame less the harness                                   2064      42209       1922       1939       1414
f: 3 bands LR8 with a compressor each, a stereo frame less the harness                                   1263      26626       1064       1075        806
   the holder and its compressors' part of it at 4 bands, in place                                        58%        51%        78%        78%        69%
   at 4 bands LR4, millions of instructions a second at 48 kHz                                           57.7     1199.9       55.8       56.1       39.1
   and the crossover of 4 bands LR4 alone                                                                24.1      566.5       11.1       11.3       11.1
g: 31 third-octave bands of 3 sections, mono, less the harness, a section of a band                      18.8      470.9       10.2       10.2        9.8
h: a band of a channel of the meter over the bank's (a level kept, no output written), 3 sections, mono       +0.3     +169.6       +1.2       +1.2       +0.3
   3 sections, stereo                                                                                    +1.1     +176.6       -0.8       -0.8       +0.3
   1 section, mono                                                                                       +2.1     +172.6       +0.2       +0.2       +0.3
   1 section, stereo                                                                                     +2.1     +172.5       -0.8       -0.8       +0.3
i: the static form as a constant over it hidden, 4 bands LR4, the resting loop one function (as it is)      -0.0%      -0.0%      -0.0%      -0.0%      -0.0%
   and with that loop inlined, the constant over it hidden                                              -7.4%      -0.1%     +39.2%      +2.2%     -28.3%
   the inlined loop over the one function, the design hidden                                            -0.4%      -0.1%      +0.7%      -0.9%     +42.7%
   the constant over it hidden, inlined, the least of seven shapes                                     -12.1%      -0.2%      -0.1%      -0.1%     -31.5%
      at (bands/order)                                                                                    3/8        2/8        2/4        2/4        3/4
   and the most                                                                                        +10.6%      -0.0%     +50.7%      +6.3%      -0.1%
      at (bands/order)                                                                                    3/4        3/8        3/8        8/4        2/4
   the one function over the inlined loop, hidden, the least of seven                                   -9.4%      +0.0%      -0.7%      +0.3%     -33.9%
      at (bands/order)                                                                                    8/4        8/4        4/4        8/4        8/4
   and the most                                                                                        +12.6%      +0.1%      +2.7%      +2.7%      +0.3%
      at (bands/order)                                                                                    3/4        4/4        2/4        2/4        2/4
   the one function over the inlined loop, constant, the least of seven                                 +0.2%      +0.0%     -33.6%      -5.7%     -25.2%
      at (bands/order)                                                                                    8/4        8/4        3/8        8/4        2/8
   and the most                                                                                        +13.6%      +0.2%      +2.8%      +2.8%      +0.3%
      at (bands/order)                                                                                    2/8        2/8        2/4        2/4        2/4
j: of the .text a static crossover of 4 LR4 bands made on the target adds, the C library's                           55%        48%        47%        42%
```

What they say, and what they do not:

- **a.** `svf` of four sections is counted here as the crossover is, its input made out of line and
  its design hidden from the compiler. A stereo crossover of four bands at LR4 costs 2.64, 2.62,
  2.03, 2.03 and 1.60 times it on the host, soft float, M4F, M33 and M55. (The library's own `svf_4`
  row holds its design as a constant and makes its input in the loop: section 2 has both, and on the
  M55 that constant alone is a fifth of the count.) The cost grows faster than the bands: eight cost
  2.8 to 3.7 times four, and their state is 496 bytes to 176 (section 6), the all-pass sections
  growing with the tree.
- **b.** The moving form at rest runs the static form's sections and adds at most a few hundred
  instructions **a run of the stage**, whatever the run's length. A bare call is one run, so the
  most it is of a call falls from 13.83 % at one frame and 15.09 % at eight to 2.03 % at 64 and
  0.26 % at 512. A chain runs its stage once a chunk, 64 frames, so there it does not fall past 64:
  14.71 % at eight frames, 1.94 % at 64 and 2.06 % at 512.
- **c.** The row sets a new design before each call and its ramp is the call's length: 63 of the 64
  frames ramp, the last is a frame at rest, and each call pays for taking a design up. A ramp of
  4,096 frames set before every call, so that every frame ramps, moves the ratio by 0.012 at most
  (section 3). **The high figures are the compiler's and not the arithmetic's.** At five bands of
  LR4 and three of LR8 on the host, and at three of LR4 and two of LR8 on the M55, a ramping call
  costs more than twice one at rest; built with GCC's vectorisers off, the same source and the same
  output, no shape costs more than 1.47 times one at rest on any key. The vectorisers take the loop
  over the two channels inside the frame, and pack and unpack the state for it. At rest the loop
  runs a channel at a time and they change little (1.18 % at most). A multiband of compressors
  carries it diluted: at 5 bands LR4 on the host ramping is 1.59 times rest, and 1.02 with the
  barrier below.
- **d.** Of the same gains nested two ways. One a level, `parallel{a, parallel{b, ...}}`, copies
  each remaining band at every level; nested in halves it copies less. Both are dearer than
  `each_band` but in one case: at four gains on the M55, parallels in halves cost 0.95 of it. The
  instructions alone do not make the case for the holder on that core. The workspace does, on every
  core: at eight stereo bands `each_band`'s is 524 bytes, the halves' 24,592 and one a level's
  35,868 (the stage alone; a chain of the parallels takes 4,100 more, section 6).
- **e.** The composition it is compared with is catedyn's `tests/test_multiband.cpp`'s, a gain in
  the place of each compressor, two biquads of one section a band. With the two sections in one
  biquad, the same output bit for bit, it is cheaper and still dearer than the multiband. The
  composition and the multiband are one signal to a rounding, not bit for bit: at most 1.15e-6 apart
  on the rows' noise, 1.9e-7 on an impulse and 6.0e-6 on a constant 1 (`out/check-host.txt`).
- **f.** The part is counted in place: the multiband of compressors less `crossover | band_sum` of
  the same shape, so the holder is in it. Section 4 has it for each shape, and beside it four times
  the compressor alone on the whole band's noise, which is less, as the band's signal and the holder
  are not in it. The rows are the shapes of catedyn's MC3; it promises any count.
- **g.** Mono. Stereo, and one section a band, are in section 5.
- **h.** Not the meter's price alone: under a `tap` the bank's bands are measured and not written,
  so the row trades an output's store for a level's step. With an FPU, and on the host, the
  difference is at most 2.1 instructions a band of a channel, which is under what the compiler moves
  between two builds.
- **i.** **A constant design does not fold into the static form as the sketch stands.** The resting
  loop is one function, out of line and never cloned, that both forms call, so that the moving form
  at rest is the static form's bits under a caller's own flags (`crossover/README.md`); a constant
  design reaches it as a pointer, and the count is the hidden design's. Inlined
  (`SKETCH_CROSSOVER_SHARED_REST=0`) the compiler does see it, and it is not reliably a gain: over
  the seven shapes counted a constant over a hidden design is from 12.1 % less to 10.6 % more on the
  host, up to 50.7 % more on the M4F and up to 31.5 % less on the M55. Against the one function, the
  inlined loop with a hidden design costs 38 to 51 % more on the M55 at every shape but two bands of
  LR4, and with a constant one 40 to 51 % more on the M4F from four bands of LR4 and at three of
  LR8; what it saves is 12 % at most, on the host. That the short spelling is the cheap form still
  holds; that a constant design folds into it (MB25) does not, and the design has to say which of
  the two it takes.

## Three patches

The sketch's headers belong to other parts, so what this one found in them is a patch and its
numbers.

| Patch | Changes | Why |
|---|---|---|
| `patches/patched/float_table.patch` | `nodes.h`: `butterworth_q<T>()` reads a table in T that the compiler casts from the `double` one | a `float` designer whose order is known only at run time links software `double` ("Bytes and code") |
| `patches/patched/ramp_barrier.patch` | `crossover.h`: an empty `asm` that clobbers memory between a ramping frame's channels | no vectoriser runs across the channels |
| `patches/channel/ramp_by_channel.patch` | `crossover.h`: eight frames' words derived, and then a channel at a time through them | the same end with no `asm` |

The two of the ramp are alternatives. `out/patched.txt` has the seam's and the crossover's own tests
over each:

```
patches/patched, the tests of seam, g++: 100% tests passed, 0 tests failed out of 50
   the numbers they print are the unpatched record's, line for line
patches/patched, the tests of seam, clang++-18: 100% tests passed, 0 tests failed out of 50
   the numbers they print are the unpatched record's, line for line
patches/patched, the tests of crossover, g++: 100% tests passed, 0 tests failed out of 171
   the numbers they print are the unpatched record's, line for line
patches/patched, the tests of crossover, clang++-18: 100% tests passed, 0 tests failed out of 171
   the numbers they print are the unpatched record's, line for line
patches/channel, the tests of crossover, g++: 100% tests passed, 0 tests failed out of 171
   the numbers they print are the unpatched record's, line for line
patches/channel, the tests of crossover, clang++-18: 100% tests passed, 0 tests failed out of 171
   the numbers they print are the unpatched record's, line for line
```

The barrier takes the worst of the twelve shapes on the host and the M55 from 2.24 and 2.34 to 1.22
and 1.60, and costs the M4F and the M33 at two bands and at three of LR4, whose worst goes from 1.47
and 1.44 to 1.53 and 1.54. A channel at a time is not better: its worst is 1.38, 1.48, 1.54, 1.51
and 1.83 on the five keys. By its worst shape neither does as well on a board with an FPU as the
same source built with the vectorisers off, which a header cannot ask of its caller. A library's
ramp loop needs one of the three, or the figure stated as the compiler's; it is not chosen here.

## Bytes and code

Section 6 of the tables has the configuration, state and workspace of every type counted, on the Arm
ABI (the four boards' are the same file) and on the host. Section 7 has each code image's `.text`
and `.rodata` at `MinSizeRel` over the image that holds no stage, as `arm-none-eabi-size` prints
them. An image marked `table` holds a constant design. One marked `spec` makes it on the target, so
it holds the designer and the C library's `float` maths, whose bytes are given apart.

**The crossover's designer links software double.** catenae's link-stage gate
(`scripts/link_gate.py`'s list) passes every image on the M4F, the M33 and the soft-float M4 but the
four that make a crossover's design on the target, which it refuses for `__aeabi_d2f` and
`__truncdfsf2`. The caller is `sketch::detail::plan_k<float>`: its order is known only at run time
there, and `butterworth_q<float>()` (`include/sketch/nodes.h`) casts an entry of a `double` table. A
crossover whose design is a constant passes. With `float_table.patch` the four pass too
(`xo_*_spec_patched`), at 128 bytes of `.text` less on the M4F, and both parts' tests print the
numbers they printed. `with_double` is the image the gate must refuse, and does. On the M55 a
`double` conversion is an instruction, which the gate cannot see.

## Limits

- An instruction is not a cycle: a load, a divide and a Helium instruction count one each.
- Each row is a binary with one path in it, and what the compiler does with a stage depends on the
  code around it. Differences of a few per cent between two rows of different types are its, not the
  stage's; under **c** and **i** are cases of half as much and of twice.
- What GCC 13 does with a loop is not what another compiler does. Nothing here was counted with
  Clang.
- `float` alone is counted. `double` is not, nor Q4.27, in which catedyn asks for the crossover and
  the band sum (MB24) and which the sketch does not have; nor the banks inside `steady`.
- The ratchet's build is the `boundary` level's alone: catenae refuses to configure its bench at
  `audit`.
- The crossover part's own rows (`crossover/out/icount-*.json`) print the checksums of the rows of
  the same shapes here. Their counts differ by what `out/tables.txt` says under its first lines:
  they are built apart, and make their input in the loop.
