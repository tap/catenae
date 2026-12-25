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
counted beside the headers as they stand (`patches/`, "Three patches" below); the maintainer has
declined the two that change the ramp (MB43), so those are evidence and nothing more. Every row and
image whose name does not end in `_patched` or `_channel` is of the sketch as it stands, and one
that ends in `_one`, `_inl` or `_nc` is of it with the crossover's resting loop compiled another way
(**i** below).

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
python3 -B loop.py $COPY m4f           # out/loop-m4f.txt; and m33
python3 -B moved.py 07e11a7            # out/moved.txt: these records beside that commit's
GTEST_SOURCE=/path/to/googletest ./patched.sh /path/to/another/new/directory    # out/patched.txt
```

`./run.sh $COPY KEY baseline` (or `rows`, `small` or `code`) does one part of a key, and `python3 -B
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
| `loop.py` | what the resting loop is made of on a board, copied for a constant design and not |
| `moved.py` | every record beside the ones another commit holds |
| `patches/`, `patched.sh` | the three patches, and the seam's and the crossover's own tests run over them |
| `out/` | `counts-KEY.json`, `baseline-KEY.json`, `small-KEY.json`, `code-KEY.json`, `sizeof-KEY.txt`, `check-host.txt`, `patched.txt`, `loop-KEY.txt`, `moved.txt`, `versions.txt` and `tables.txt` |

## The toolchain counts as CI's does

`run.sh`'s first part counts twelve of the library's own rows (`recursive`, `ramped_biquad_rest`,
`svf_1`, `svf_2`, `svf_4` and multitap's seven) and `table.py` compares each with
`bench/baselines.json` (`out/tables.txt`, section 1, both numbers of every row):

```
host       6 of 12 equal, the largest move 0.0507%: within the tolerance
m4-softfp  6 of 12 equal, the largest move 0.1691%: within the tolerance
m4f        3 of 12 equal, the largest move 0.1330%: within the tolerance
m33        3 of 12 equal, the largest move 0.1332%: within the tolerance
m55        2 of 12 equal, the largest move 0.1598%: within the tolerance
of all the keys' 60 rows 20 are equal, and the largest move is 0.1691%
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
catenae 07e11a765d1b48483fe6e832f85bfb691c565c97
catedyn 04273200be6f1964e35bda99683254903a9c6de9
the sketch's sources 1c1bc141c31b0be6
```

The counts were made with the sources at `0343a89a5e912b4a`, and since then comments alone moved, in
`crossover.h` and `filter_bank.h`: with comments stripped (`g++ -fpreprocessed -dD -E -P`) each header
is the same text, so nothing was counted again.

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
  The rows named `*_const_*` hold it as a constant instead, and sections 2 to 5 of the tables give
  the difference.
- **A bare row is not a chain.** `xo_*` and `bank_bare_*` call a stage's own `run()` at one place;
  `xoc_*`, `bank_*` and every multiband call a chain's `process()`, which is what an image does. A
  call's length is a constant in every row, as in the ratchet's: called bare the compiler may fold
  it into the stage, and in a chain it reaches the stage as a number. The two differ by more than
  the chain's own few instructions, and **i** is where. The rows of 1, 8 and 512 frames are builds
  of their own.

Rows that must write one output print one checksum: the static form and the moving form at rest,
bare, in a chain, before a band sum and inside the multiband; the bare crossover and the chain of it
while it ramps; every row of a crossover built another way (without the vectorisers, over a patch,
with the resting loop compiled another way) and the row as it stands; a constant crossover, its sum,
its multiband of gains and a constant bank, and the same with the design hidden; the bank's two forms
at rest; `each_band` and the nested parallels, however they are nested; and `svf4` here and the
library's `svf_4`. `table.py` asserts it on every key and returns 1 otherwise. A checksum reads two
values a call; `sketchcheck` compares every value of the pairs of different types on the host, on the
rows' noise, on an impulse and on a constant 1 (`out/check-host.txt`).

**A constant compressor is not among them.** The bench builds at the compiler's own contraction, and
on the three boards with an FPU a compressor whose design is a constant prints another checksum than
one whose design is hidden, catedyn's stage alone and in the multiband. With `-ffp-contract=off` the
two agree (`compressor_off` and `compressor_const_off`, `mb_comp_steps_b3_off` and
`mb_comp_const_b3_off`), so it is which products are fused and not the holder. What is asserted of
the multiband of compressors is one checksum among its constant rows, one among its hidden ones, and
one for all with contraction off.

```
host: 483 pairs of rows must print one checksum: all do
host: at the compiler's own contraction, a constant compressor's bits are a hidden one's in the compressor alone and the multiband of three
m4-softfp: 483 pairs of rows must print one checksum: all do
m4-softfp: at the compiler's own contraction, a constant compressor's bits are a hidden one's in the compressor alone and the multiband of three
m4f: 483 pairs of rows must print one checksum: all do
m4f: at the compiler's own contraction, a constant compressor's bits are a hidden one's in neither the compressor alone nor the multiband of three
m33: 483 pairs of rows must print one checksum: all do
m33: at the compiler's own contraction, a constant compressor's bits are a hidden one's in neither the compressor alone nor the multiband of three
m55: 483 pairs of rows must print one checksum: all do
m55: at the compiler's own contraction, a constant compressor's bits are a hidden one's in neither the compressor alone nor the multiband of three
host: of the crossover part's 20 rows of the same shapes, 20 print the checksum of the row here; the counts here are -2.97% to +0.69% of theirs
m4f: of the crossover part's 20 rows of the same shapes, 20 print the checksum of the row here; the counts here are -1.99% to +0.19% of theirs
host: of the bank part's 4 rows of the same shapes, 4 print the checksum of the row here; the counts here are -0.01% to +0.79% of theirs
m4-softfp: of the bank part's 4 rows of the same shapes, 4 print the checksum of the row here; the counts here are -0.01% to -0.00% of theirs
m4f: of the bank part's 4 rows of the same shapes, 4 print the checksum of the row here; the counts here are -0.34% to +0.13% of theirs
m33: of the bank part's 4 rows of the same shapes, 4 print the checksum of the row here; the counts here are -0.34% to +0.23% of theirs
m55: of the bank part's 4 rows of the same shapes, 4 print the checksum of the row here; the counts here are -0.24% to +0.23% of theirs
```

## The figures to quote

`out/tables.txt`, section 8, as printed. The whole tables, every row by key, are its sections 2 to
7. The twelve shapes are 2, 3, 4, 5, 6 and 8 bands at LR4, 2, 3 and 4 at LR8, and 2 bands at orders
1, 2 and 3; those that catedyn's battery is to have (MC3) are among them.

```
                                                                                                             host      m4-softfp            m4f            m33            m55
a: crossover, 2 bands LR4, static, instructions a stereo frame less the harness                             118.6         3223.0           64.8           64.8           78.7
a: crossover, 3 bands LR4, static, instructions a stereo frame less the harness                             326.0         7505.3          135.4          133.4          131.5
a: crossover, 4 bands LR4, static, instructions a stereo frame less the harness                             519.2        11783.7          228.2          232.5          230.5
a: crossover, 5 bands LR4, static, instructions a stereo frame less the harness                             738.7        17120.7          380.0          386.3          384.4
a: crossover, 6 bands LR4, static, instructions a stereo frame less the harness                            1017.9        22480.3          523.5          537.6          537.6
a: crossover, 8 bands LR4, static, instructions a stereo frame less the harness                            1500.8        33186.8          816.7          845.2          843.2
   3 bands LR8                                                                                              738.5        16725.2          358.0          368.0          366.1
   and svf of four sections, counted and held as they are, for scale                                        189.7         4504.2          113.6          115.7          144.3
   4 bands LR4 over it                                                                                       2.74           2.62           2.01           2.01           1.60
   8 bands LR4 over 4                                                                                        2.89           2.82           3.58           3.64           3.66
b: the moving form at rest over the static, bare, the most of the twelve shapes,
   a call of 1 frame                                                                                     +136.33%         +8.72%        +65.20%        +63.32%        +48.99%
   a call of 8 frames                                                                                     +83.32%         +2.49%        +37.70%        +37.70%        +22.72%
   a call of 64 frames                                                                                     +6.72%         +0.37%         +6.26%         +6.27%         +2.11%
   a call of 512 frames                                                                                    +5.77%         +0.28%         +5.16%         +5.16%         +0.27%
   and in instructions a call of 64 frames                                                                   +614          +1328           +223           +225           +200
b: the moving form at rest over the static, in a chain of one, whose run is 64 frames, the most of the twelve shapes,
   a call of 1 frame                                                                                      +10.63%         +2.16%        +11.84%        +11.61%        +12.08%
   a call of 8 frames                                                                                      +6.48%         +0.51%        +10.24%        +10.10%        +14.71%
   a call of 64 frames                                                                                     +0.83%         +0.08%         +1.37%         +1.35%         +1.94%
   a call of 512 frames                                                                                    +0.83%         +0.10%         +1.46%         +1.46%         +2.06%
   and in instructions a call of 64 frames                                                                   +243           +438            +82            +78           +184
   in crossover | band_sum and the multiband of gains, 2 to 8 bands, the most, calls of 64                 +1.29%         +0.05%         +2.23%         +2.33%         +1.86%
c: a call that ramps over one at rest, 4 bands LR4, as it is                                                 1.02           1.12           1.46           1.43           1.55
   no vectoriser                                                                                             1.05           1.12           1.46           1.43           1.46
   barrier                                                                                                   1.01           1.12           1.47           1.44           1.57
   channel                                                                                                   1.12           1.12           1.31           1.34           1.83
c: a call that ramps over one at rest, 5 bands LR4, as it is                                                 2.23           1.11           1.26           1.26           1.45
   no vectoriser                                                                                             1.03           1.11           1.26           1.26           1.27
   barrier                                                                                                   1.05           1.11           1.27           1.27           1.47
   channel                                                                                                   1.06           1.11           1.25           1.28           1.64
c: a call that ramps over one at rest, 3 bands LR8, as it is                                                 2.25           1.10           1.27           1.26           1.44
   no vectoriser                                                                                             0.99           1.10           1.27           1.26           1.28
   barrier                                                                                                   1.00           1.10           1.28           1.27           1.45
   channel                                                                                                   1.17           1.10           1.23           1.25           1.75
   the most of the twelve shapes, as it is                                                                   2.25           1.47           1.46           1.43           2.34
   no vectoriser                                                                                             1.23           1.47           1.46           1.43           1.46
   barrier                                                                                                   1.22           1.47           1.53           1.54           1.60
   channel                                                                                                   1.38           1.48           1.54           1.50           1.83
   a ramp of 4,096 frames over a ramp of 64, the ratio's largest change over seven shapes                  +0.012         +0.003         -0.011         -0.011         -0.004
   what the vectorisers change at rest and static, the largest of the twelve shapes                        +2.93%         +0.00%         +0.04%         +0.07%        -16.67%
   the multiband of compressors ramping over at rest, 5 bands LR4, as it is                                  1.59           1.05           1.07           1.07           1.16
   barrier                                                                                                   1.02           1.05           1.07           1.07           1.17
   the multiband of compressors ramping over at rest, 3 bands LR8, as it is                                  1.73           1.06           1.12           1.10           1.20
   barrier                                                                                                   1.00           1.06           1.12           1.10           1.21
d: parallels nested one a level over each_band, 4 stereo gains, less the harness                             1.88           1.20           1.64           1.59           1.36
   and nested in halves                                                                                      1.76           1.14           1.53           1.47           0.95
   the workspaces, bytes: each_band's, one a level, in halves                                                                     520/9228/8200
d: parallels nested one a level over each_band, 8 stereo gains, less the harness                             2.72           1.46           2.47           2.47           2.79
   and nested in halves                                                                                      2.23           1.30           1.99           1.99           1.19
   the workspaces, bytes: each_band's, one a level, in halves                                                                   524/35868/24592
e: today's composition over the multiband, 2 bands of gains, less the harness                                1.26           1.21           1.51           1.58           1.65
   with a band's two sections in one biquad                                                                  1.18           1.21           1.40           1.44           1.46
f: 3 bands LR4 with a compressor each, a stereo frame less the harness                                        857          17363            837            837            574
f: 4 bands LR4 with a compressor each, a stereo frame less the harness                                       1203          24998           1163           1168            814
f: 5 bands LR4 with a compressor each, a stereo frame less the harness                                       1623          33671           1546           1556           1114
f: 6 bands LR4 with a compressor each, a stereo frame less the harness                                       2064          42209           1922           1939           1414
f: 3 bands LR8 with a compressor each, a stereo frame less the harness                                       1263          26626           1064           1075            806
   the holder and its compressors' part of it at 4 bands, in place                                            58%            51%            78%            78%            69%
   at 4 bands LR4, millions of instructions a second at 48 kHz                                               57.7         1199.9           55.8           56.1           39.1
   and the crossover of 4 bands LR4 alone                                                                    24.9          565.6           11.0           11.2           11.1
g: 31 third-octave bands of 3 sections, mono, less the harness, a section of a band                          19.2          469.9           10.2           10.2            9.9
h: a band of a channel of the meter over the bank's (a level kept, no output written), 3 sections, mono           -0.8         +172.6           +1.2           +1.2           +0.2
   3 sections, stereo                                                                                        -0.9         +173.6           +0.2           +0.2           +0.2
   1 section, mono                                                                                           +2.1         +177.6           +0.2           +0.2           +0.2
   1 section, stereo                                                                                         +2.1         +175.5           +0.2           +0.3           +0.2
i: the resting loop a function of each form (as it is), 4 bands LR4, bare, the design hidden, a stereo frame          543.5        12014.1          246.7          251.0          247.0
   one function of both forms, never copied                                                                 525.5        12032.4          248.9          253.0          247.0
   inlined into each                                                                                        523.6        12020.2          250.6          250.8          352.4
i: the resting loop a function of each form (as it is), 4 bands LR4, bare, a constant, a stereo frame          512.9        12007.9          349.0          256.6          252.6
   one function of both forms, never copied                                                                 525.5        12032.4          248.9          253.0          247.0
   inlined into each                                                                                        484.7        12008.0          348.8          256.4          252.5
i: the resting loop a function of each form (as it is), 4 bands LR4, in a chain of one, the design hidden, a stereo frame          525.5        12032.4          248.9          253.0          247.0
   one function of both forms, never copied                                                                 525.5        12032.4          248.9          253.0          247.0
   inlined into each                                                                                        547.4        12028.3          270.5          284.5          362.0
i: the resting loop a function of each form (as it is), 4 bands LR4, in a chain of one, a constant, a stereo frame          525.5        12032.4          248.9          253.0          247.0
   one function of both forms, never copied                                                                 525.5        12032.4          248.9          253.0          247.0
   inlined into each                                                                                        513.2        12018.1          366.3          276.2          272.3
   each form's over the one function, bare, hidden, the least of seven shapes                               -5.5%          -0.2%          -2.5%          -2.5%          -0.6%
      at (bands/order)                                                                                        2/4            2/8            2/4            2/4            5/4
   and the most                                                                                             +3.4%          +0.0%          -0.3%          -0.3%         +19.8%
      at (bands/order)                                                                                        4/4            8/4            8/4            8/4            2/4
   inlined over the one function, bare, hidden, the least of seven shapes                                  -11.2%          -0.1%          -2.7%          -2.7%          -0.3%
      at (bands/order)                                                                                        3/4            4/4            2/4            2/4            2/4
   and the most                                                                                            +10.4%          -0.0%          +0.7%          -0.3%         +51.4%
      at (bands/order)                                                                                        8/4            8/4            4/4            8/4            8/4
   each form's over the one function, bare, constant, the least of seven shapes                             -5.5%          -0.2%          -2.6%          -2.6%          -0.2%
      at (bands/order)                                                                                        2/4            2/8            2/4            2/4            2/4
   and the most                                                                                             +1.3%          -0.0%         +50.6%          +6.0%          +6.8%
      at (bands/order)                                                                                        8/4            8/4            3/8            8/4            8/4
   inlined over the one function, bare, constant, the least of seven shapes                                -11.9%          -0.2%          -2.7%          -2.7%          -0.3%
      at (bands/order)                                                                                        2/8            2/8            2/4            2/4            2/4
   and the most                                                                                             -0.2%          -0.0%         +50.6%          +6.0%         +33.8%
      at (bands/order)                                                                                        8/4            8/4            3/8            8/4            2/8
   a constant over a hidden design, each form's, bare, the least of seven shapes                            -5.6%          -0.1%          -0.0%          -0.0%         -16.7%
      at (bands/order)                                                                                        4/4            2/4            2/4            2/4            2/4
   and the most                                                                                             -0.0%          +0.0%         +51.4%          +6.3%          +6.6%
      at (bands/order)                                                                                        2/4            3/8            3/8            8/4            8/4
   each form's over the one function, in a chain, hidden, the least of seven shapes                         +0.0%          +0.0%          +0.0%          +0.0%          +0.0%
      at (bands/order)                                                                                        2/4            2/4            2/4            2/4            2/4
   and the most                                                                                             +0.0%          +0.0%          +0.0%          +0.0%          +0.0%
      at (bands/order)                                                                                        8/4            8/4            8/4            8/4            8/4
   inlined over the one function, in a chain, hidden, the least of seven shapes                            -12.4%          -0.0%          -2.6%          -2.6%          -0.2%
      at (bands/order)                                                                                        3/4            4/4            2/4            2/4            2/4
   and the most                                                                                            +11.9%          +0.6%         +14.4%         +26.0%         +61.2%
      at (bands/order)                                                                                        5/4            2/4            8/4            5/4            8/4
   each form's over the one function, in a chain, constant, the least of seven shapes                       +0.0%          +0.0%          +0.0%          +0.0%          +0.0%
      at (bands/order)                                                                                        2/4            2/4            2/4            2/4            2/4
   and the most                                                                                             +0.0%          +0.0%          +0.0%          +0.0%          +0.0%
      at (bands/order)                                                                                        8/4            8/4            8/4            8/4            8/4
   inlined over the one function, in a chain, constant, the least of seven shapes                          -13.0%          -0.1%          -2.6%          -2.6%          -0.3%
      at (bands/order)                                                                                        3/4            8/4            2/4            2/4            2/4
   and the most                                                                                             +9.5%          +0.3%         +68.8%         +25.4%         +26.8%
      at (bands/order)                                                                                        8/4            2/4            3/8            5/4            5/4
   a constant over a hidden design, each form's, in a chain, the least of seven shapes                      -0.0%          -0.0%          -0.0%          -0.0%          -0.0%
      at (bands/order)                                                                                        2/4            2/4            2/4            2/4            2/4
   and the most                                                                                             -0.0%          -0.0%          -0.0%          -0.0%          -0.0%
      at (bands/order)                                                                                        8/4            8/4            8/4            8/4            8/4
   each form's, not copied, over the one function, bare, constant, the least of seven shapes                +0.0%          +0.0%          +0.0%          +0.0%          +0.0%
      at (bands/order)                                                                                        2/4            2/4            2/4            2/4            2/4
   and the most                                                                                             +0.0%          +0.0%          +0.0%          +0.0%          +0.0%
      at (bands/order)                                                                                        8/4            8/4            8/4            8/4            8/4
   each form's over the one function at MinSizeRel, constant or hidden, the most of seven shapes            +0.0%          +0.0%          +0.0%          +0.0%          +0.0%
   the 12 chains with a sum, a constant, each form's over the one function, the least and the most    +0.0%/+0.0%    +0.0%/+0.0%    +0.0%/+0.0%    +0.0%/+0.0%    +0.0%/+0.0%
   the 12 chains with a sum, a constant, inlined over the one function, the least and the most      -12.7%/+12.3%    -0.2%/+0.2%   -2.3%/+69.1%   -2.3%/+36.5%   -0.2%/+61.2%
   the 12 chains with a sum, hidden, each form's over the one function, the least and the most        +0.0%/+0.0%    +0.0%/+0.0%    +0.0%/+0.0%    +0.0%/+0.0%    +0.0%/+0.0%
   the 12 chains with a sum, hidden, inlined over the one function, the least and the most           -6.8%/+10.0%    -0.1%/+0.6%   -2.2%/+19.4%   -2.2%/+38.7%   -0.2%/+61.5%
k: the ramping bank at rest over the static, in a chain, whose run is 64 frames, the most of six shapes,
   a call of 1 frame                                                                                      +59.40%         +3.61%        +70.88%        +70.76%        +65.78%
   a call of 8 frames                                                                                     +12.55%         +0.49%        +16.62%        +16.61%        +16.73%
   a call of 64 frames                                                                                     +1.71%         +0.06%         +2.33%         +2.33%         +2.40%
   a call of 512 frames                                                                                    +1.74%         +0.07%         +2.32%         +2.33%         +2.56%
   10 bands of 1 section, mono, a call that finds no new design, instructions                                +257           +191           +206           +198           +204
   a design taken up and its ramp started                                                                    +397         +12647          +1055          +1016           +862
   31 bands of 1 section, mono, a call that finds no new design, instructions                                +415           +523           +490           +489           +489
   a design taken up and its ramp started                                                                    +694         +37912          +1948          +1791          +1615
   31 bands of 3 sections, mono, a call that finds no new design, instructions                              +1223          +1613          +1425          +1424          +1424
   a design taken up and its ramp started                                                                   +4842        +120316          +6329          +6051          +5462
k: a call of the bank that ramps over one at rest, 10 bands x 1, mono                                        2.28           2.46           2.56           2.56           2.74
k: a call of the bank that ramps over one at rest, 10 bands x 1, stereo                                      1.50           1.71           1.47           1.47           1.80
k: a call of the bank that ramps over one at rest, 31 bands x 1, mono                                        2.24           2.47           2.60           2.60           2.92
k: a call of the bank that ramps over one at rest, 31 bands x 1, stereo                                      1.54           1.72           1.48           1.42           1.75
k: a call of the bank that ramps over one at rest, 31 bands x 3, mono                                        2.35           2.45           3.53           3.28           3.83
k: a call of the bank that ramps over one at rest, 31 bands x 3, stereo                                      1.72           1.72           2.05           2.04           2.67
j: of the .text a static crossover of 4 LR4 bands made on the target adds, the C library's                                   55%            48%            47%            42%
```

What they say, and what they do not:

- **a.** `svf` of four sections is counted here as the crossover is, its input made out of line and
  its design hidden from the compiler. A stereo crossover of four bands at LR4 costs 2.74, 2.62,
  2.01, 2.01 and 1.60 times it on the host, soft float, M4F, M33 and M55. (The library's own `svf_4`
  row holds its design as a constant and makes its input in the loop: section 2 has both, and on the
  M55 that constant alone is a fifth of the count.) The cost grows faster than the bands: eight cost
  2.8 to 3.7 times four, and their state is 496 bytes to 176 (section 6), the all-pass sections
  growing with the tree. These are Release figures; at `MinSizeRel` the crossover costs far more ("At
  MinSizeRel" below).
- **b.** The moving form at rest runs the static form's sections and adds at most a few hundred
  instructions **a run of the stage**. A chain runs its stage once a chunk, 64 frames, so the most it
  is of a call there is 14.71 % at eight frames, 1.94 % at 64 and 2.06 % at 512, and those figures
  are what they were before each form had its own resting loop. Bare they are not: at one frame the
  moving form is up to 136 % dearer, because GCC folds the call's length into the static form's loop
  and not into the moving form's. That is the bare call's and not the form's.
- **c.** The row sets a new design before each call and its ramp is the call's length: 63 of the 64
  frames ramp, the last is a frame at rest, and each call pays for taking a design up. A ramp of
  4,096 frames set before every call, so that every frame ramps, moves the ratio by 0.012 at most
  (section 3). **The high figures are the compiler's and not the arithmetic's.** At five bands of
  LR4 and three of LR8 on the host, and at three of LR4 and two of LR8 on the M55, a ramping call
  costs more than twice one at rest; built with GCC's vectorisers off, the same source and the same
  output, no shape costs more than 1.47 times one at rest on any key. The vectorisers take the loop
  over the two channels inside the frame, and pack and unpack the state for it. The maintainer has
  left the loop as it is with this figure stated (MB43). A multiband of compressors carries it
  diluted: at 5 bands LR4 on the host ramping is 1.59 times rest.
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
- **i.** **The five keys do not overturn the maintainer's choice (MB42), each form's resting loop
  out of line and its own.** In a chain, which is how a stage is run, it costs what one function of
  both forms costs, on every key, at every one of the seven shapes, its design hidden or a constant:
  not one instruction apart. The same holds of twelve chains with a sum (`crossover | band_sum` and
  the multibands), and at `MinSizeRel` bare too. Inlined into each form it saves 2.6 % at most on a
  board, and with an FPU it can cost far more. Over one function, inlined, the least and the most:

  | | host | M4, soft float | M4F | M33 | M55 |
  |---|---|---|---|---|---|
  | The crossover alone in a chain, seven shapes, hidden | -12.4, +11.9 % | -0.0, +0.6 % | -2.6, +14.4 % | -2.6, +26.0 % | -0.2, +61.2 % |
  | the same, a constant | -13.0, +9.5 % | -0.1, +0.3 % | -2.6, +68.8 % | -2.6, +25.4 % | -0.3, +26.8 % |
  | The twelve chains with a sum, hidden | -6.8, +10.0 % | -0.1, +0.6 % | -2.2, +19.4 % | -2.2, +38.7 % | -0.2, +61.5 % |
  | the same, a constant | -12.7, +12.3 % | -0.2, +0.2 % | -2.3, +69.1 % | -2.3, +36.5 % | -0.2, +61.2 % |

  **Called bare the keys disagree, and with the host.** There GCC copies the function for the call it
  sees, with the length and a constant design folded in. On the host that saves at most 5.5 %
  over the one function and costs at most 3.4 %; at four bands of LR4 with a constant design it is
  the 512.9 against 525.5 the choice was made on. On the M4F the same copy of the same shape costs
  349.0 against 248.9, 40.2 % more, and 45.3, 48.8 and 50.6 % more at five and eight bands of LR4 and
  three of LR8; on the M33 and the M55 it is at most 6.0 and 6.8 % more. With the design hidden the
  one high figure is the M55's at two bands of LR4, 19.8 % more. The copy does no more arithmetic: at
  four bands on the M4F it has 80 such instructions, as the one function has, and 78 loads and 58
  stores to its 49 and 37 (`out/loop-m4f.txt`); on the M33 the two are nearly alike. So it is GCC's
  code for the Cortex-M4. Telling GCC to copy nothing (`-fno-ipa-cp`, the `_nc` rows) makes the bare
  rows the one function's to 0.0 %.

  **A constant design does not fold in a chain**: the constant's count is the hidden one's on every
  key and shape, the crossover's, the sum's and the multiband of gains'. Called bare it does fold
  now, since the function may be copied, and it is no reliable gain: 5.6 % less to 0.0 % on the host,
  16.7 % less to 6.6 % more on the M55, up to 6.3 % more on the M33 and up to 51.4 % more on the M4F.
  A multiband of compressors held as a constant is 4.0 to 13.8 % cheaper than one hidden, by
  key and shape (section 4), and that is the compressors': the crossover inside costs the same.
- **k.** The ramping bank at rest is the static bank and a comparison: each call reads the three
  words of every section and compares them with the state's, since a design past 512 bytes is a view
  of a table the caller may write again. That is 13 to 31 instructions a section a run, at 31 bands
  of three sections 1,222 to 1,615 a run. In a chain, a run a chunk of 64 frames, it is at most
  2.40 % of a call of 64, 2.56 % of one of 512, 16.73 % of one of eight and 70.88 % of one of a single
  frame. The comparison alone, as the bank part counts it in a loop of its own at 31 bands of three
  sections, is 1,223 on the host and 1,504 on the boards: it is all of it. A call that ramps costs
  2.24 to 3.83 times one at rest in mono and 1.42 to 2.67 in stereo, the derivation of a section's
  words being shared by the channels; every frame ramping, 3.90 at most. Taking a design up is 320
  to 6,329 instructions with an FPU and on the host, once a design. A ramping bank's state holds
  where a ramp runs from and goes to: in stereo 484 bytes to the static form's 160 at ten bands,
  1,492 to 496 at 31, and 4,468 to 1,488 at 31 of three sections, its configuration 4 bytes more on
  a board. Its code is 996 to 1,280 bytes of `.text` more on the boards with an FPU, whether its
  design is a constant or made on the target (section 7). A static bank held as a constant costs
  what one hidden costs, on every key.

## At MinSizeRel

Every count above is of the ratchet's build, Release, which is `-O3`. catenae's own boards build
`MinSizeRel`, `-Os`, and `run.sh`'s part `small` counts the static crossover there (two tables of
section 3). Less the harness, GCC's `-Os` crossover costs 3.46 to 5.18 times its `-O3` one with an
FPU, 2.14 to 2.84 on the host and 1.15 to 1.21 in soft float: at four bands of LR4 on the M4F
1,046.5 instructions a stereo frame against 228.2. `svf` of four sections costs 1.02 to 2.21 times,
and a bank of 31 bands 1.00 to 1.07. In the crossover's image the section's own function is called
and not inlined, a call a section a channel. An image built for size that runs a crossover pays it,
and nothing here changes it.

## What moved since the sketch was last counted

`out/moved.txt` sets every record beside the ones at 07e11a7: 399 rows a key in both, and **every
checksum the same**. On each key:

- The harness, `each_band`, the nested parallels, the compressor, `svf` and today's composition: all
  19 rows equal to the instruction.
- The crossover in a chain, stepped or at rest, 138 rows: all equal on the four boards; on the host
  117, the others, all at two bands of orders 1 to 3, within 2.8 %; what GCC did there is not looked
  into.
- The crossover bare: moved by the resting loop. The sketch then had one function of both forms, and
  that way is still a row here: the 41 rows counted both ways are equal to the instruction, and so
  are the 14 with the loop inlined.
- The ramping rows: within 1.9 %, the last frame of a ramp being one at rest. Over the patch
  `ramp_by_channel` the host moved -12.5 to +14.3 % and the M55 -24.4 to +31.2 %, with the same
  output; its loop is compiled beside other code now. It is declined, and no figure rests on it.
- The bank and the meter: the meter's four rows equal, the bank's from 10.5 % less to 3.7 % more. Its
  resting loop is a function of its own now too, and the header has a second form. Its
  output is the same; which of the two moved its counts is not separated.
- The library's own rows: 0.15 % at most, all in the multitap's, whose header and the chain's changed
  between the two commits of the library that were counted.
- The bytes of the 82 types counted then are what they were, and the code images' `.text` is within
  64 bytes.

## Three patches

The sketch's headers belong to other parts, so what this one found in them is a patch and its
numbers. **The maintainer has declined the two of the ramp (MB43)**: the loop is left and its figure
stated. They are kept as the evidence for that answer, made again over the header as it now is, and
apply to it.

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
patches/patched, the tests of crossover, g++: 100% tests passed, 0 tests failed out of 174
   the numbers they print are the unpatched record's, line for line
patches/patched, the tests of crossover, clang++-18: 100% tests passed, 0 tests failed out of 174
   the numbers they print are the unpatched record's, line for line
patches/channel, the tests of crossover, g++: 100% tests passed, 0 tests failed out of 174
   the numbers they print are the unpatched record's, line for line
patches/channel, the tests of crossover, clang++-18: 100% tests passed, 0 tests failed out of 174
   the numbers they print are the unpatched record's, line for line
```

The barrier takes the worst of the twelve shapes on the host and the M55 from 2.25 and 2.34 to 1.22
and 1.60, and costs the M4F and the M33 at two bands and at three of LR4, whose worst goes from 1.46
and 1.43 to 1.53 and 1.54. A channel at a time is not better: its worst is 1.38, 1.48, 1.54, 1.50
and 1.83 on the five keys. By its worst shape neither does as well on a board with an FPU as the
same source built with the vectorisers off, which a header cannot ask of its caller.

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
  Clang, whose own copies, if it makes any, are not known from these rows.
- `float` alone is counted. `double` is not, nor Q4.27, in which catedyn asks for the crossover and
  the band sum (MB24) and which the sketch does not have; nor the banks inside `steady`.
- The bare rows of the bank, and its rows at `MinSizeRel`, are at 64 frames alone; the ramping forms
  are not counted at `MinSizeRel`.
- The ratchet's build is the `boundary` level's alone: catenae refuses to configure its bench at
  `audit`.
- The crossover part's own rows (`crossover/out/icount-*.json`) print the checksums of the rows of
  the same shapes here. Their counts differ by what `out/tables.txt` says under its first lines:
  they are built apart, and make their input in the loop.
