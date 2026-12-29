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

The headers belong to other parts. Three changes to them were proposed here as patches and are counted
beside the headers as they stand ("The patches" below); the maintainer has declined the two that
change the ramp (MB43), so those are evidence and nothing more. A fourth, `patches/left`, takes back
what the headers have since asked of the compiler, so that what the ask is worth is counted. Every
row and image whose name does not end in `_patched`, `_channel` or `_left` is of the sketch as it
stands, and one that ends in `_one`, `_inl` or `_nc` is of it with the crossover's resting loop
compiled another way (**i** below).

The design's audit found these counts bare where a stage runs in a chain, stereo alone, and its
compressors mostly idle (`docs/audits/2026-12-25-multiband-design.md`, findings 22 to 25). What that
added is mono rows, rows of 1 and 64 frames with a sum behind, a ramp in a chain in every shape, a
multiband whose every band compresses, every path at `MinSizeRel` too, and stack probes.

## Commands

From `docs/sketches/multiband/bench`. `COPY` is a directory that does not exist yet, outside the
repository. `PLUGIN` is the counting plugin, `tools/qemu_insn_plugin/insn_count.c` built as
`.github/workflows/bench.yml` builds it (step "Build the counting plugin"). catedyn is read from
`CATEDYN_ROOT`, by default the checkout beside catenae's; without it the rows that hold its
compressor are left out.

```sh
export COPY=/path/to/a/new/directory PLUGIN=/path/to/insn_count.so
./apply.sh $COPY                       # the copy, with the sketch in it
./tables.sh $COPY                      # bank_tables.h and bus_tables.h are what the designers write here
JOBS=1                                 # the keys share no directory, so all five can run at once
export JOBS
for key in host m4f m33 m55 m4-softfp; do ./run.sh $COPY $key & done; wait
./versions.sh                          # out/versions.txt
python3 -B table.py                    # out/tables.txt; returns 1 if two rows that must agree do not
python3 -B loop.py $COPY m4f           # out/loop-m4f.txt; and m33
python3 -B moved.py 4df664a            # out/moved.txt: these records beside that commit's
GTEST_SOURCE=/path/to/googletest ./patched.sh /path/to/another/new/directory    # out/patched.txt
```

`./run.sh $COPY KEY baseline` (or `rows`, `small`, `code` or `probes`) does one part of a key, and
`python3 -B table.py m4f m33` prints the tables of some keys and writes nothing. A key takes twenty to
forty minutes on one processor, and soft float's longer. `GTEST_SOURCE` is what `../build.sh` takes,
and may be left out where GoogleTest can be fetched.

| File | What it is |
|---|---|
| `apply.sh`, `run.sh`, `tables.sh`, `versions.sh` | the steps above |
| `CMakeLists.txt` | the fragment: the rows, the code images and the programs |
| `sketch_main.cpp`, `rows.h` | the rows, one binary each |
| `code_main.cpp`, `sizes_main.cpp`, `code.py` | the code images, the bytes of every type, and what reads them |
| `check_main.cpp` | what the rows assume of each other, compared value by value on the host |
| `probe_main.cpp`, `probes.toml` | the size and stack probes, and what catenae's `scripts/ceilings.py` reads of them |
| `shapes.h` | every type and design counted |
| `tables_main.cpp`, `bank_tables.h` | the bank's designs as constants, written by the sketch's designer, so no design is made in a count |
| `bus_main.cpp`, `bus_tables.h` | the compressor at a threshold of -40 dB, written by catedyn's designer |
| `table.py` | the tables and the checksums' check |
| `loop.py` | what the resting loop is made of on a board, copied for a constant design and not |
| `moved.py` | every record beside the ones another commit holds |
| `patches/`, `patched.sh` | the four patches, and the seam's and the crossover's own tests run over the first three |
| `out/` | `counts-KEY.json`, `baseline-KEY.json`, `small-KEY.json`, `code-KEY.json`, `sizeof-KEY.txt`, `check-host.txt`, `patched.txt`, `probes-KEY.json`, `loop-KEY.txt`, `moved.txt`, `versions.txt` and `tables.txt` |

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
catenae 77766ea682f513ab0f2903fcb9bceaf788e55274
catedyn 08e6c3df54fb7c19748ea5a454cb41b300228e7f
the sketch's sources 32aa812dcead6713
```

The last line names the sources as they were counted. `./versions.sh` prints another there now, since four
headers moved after the counts: `crossover.h`, `filter_bank.h` and `seam_tables.h` in their comments alone, and
`bands.h` in what `spaced_bands` and `explicit_bands` refuse. No row or probe calls either; the program that writes
`bank_tables.h` does, and `./tables.sh` finds that table the same. So nothing was counted again.

## What a row is

1,000 calls of 64 stereo frames in `float`, unless its name says otherwise (`_ch1` is mono, `_nN` a
call of N frames), on the ratchet's noise, with a checksum of the first and the last value of each
call's output. A board's count is the whole image, start-up included; the host's is what callgrind
collects in the counted function. Three things to know when reading one:

- **The harness is in it.** Making the input and folding the checksum cost what the `harness_*` rows
  count, 18.5 of a stereo frame's instructions on the M4F and 9.5 of a mono one's. "Less the
  harness" takes that row away. The input is made out of line, so that part is the same code in every
  row of a length. Written in the loop, as the ratchet's rows are, it is compiled differently from
  row to row, and the difference of two rows holds that too.
- **The compiler does not see the design.** The stage is a variable that passes through an empty
  `asm`, again after each new design a ramping row sets, as a stage whose design a host sets is.
  The rows named `*_const_*` hold it as a constant instead, and sections 2 to 5 of the tables give
  the difference.
- **A bare row is not a chain.** `xo_*` and `bank_bare_*` call a stage's own `run()` at one place;
  `xoc_*`, `bank_*` and every multiband call a chain's `process()`, which is what an image does. A
  call's length is a constant in every row, as in the ratchet's: called bare the compiler may fold
  it into the stage, and in a chain it reaches the stage as a number. The two differ by more than
  the chain's own few instructions, and **i** is where. The figures to quote are a chain's. The rows
  of 1, 8 and 512 frames are builds of their own.

Rows that must write one output print one checksum: the static form and the moving form at rest,
bare, in a chain, before a band sum and inside the multiband, stereo and mono; the bare crossover
and the chain of it while it ramps; every row of a crossover, a bank or a meter built another way
(without the vectorisers, over a patch, with nothing asked to be inlined, with the resting loop
compiled another way) and the row as it stands; a constant crossover, its sum, its multiband of
gains and a constant bank, and the same with the design hidden; the bank's two forms at rest;
`each_band` and the nested parallels, however they are nested; and `svf4` here and the library's
`svf_4`. `table.py` asserts it on every key and returns 1 otherwise. A checksum reads two values a
call; `sketchcheck` compares every value of the pairs of different types on the host, on the rows'
noise, on an impulse and on a constant 1 (`out/check-host.txt`).

The boards with an FPU print another checksum at `MinSizeRel` than at Release in 16 of 186 rows: the
banks of three sections, their stereo meter and the constant multibands of compressors. Without a
fused multiply-add, on the host and in soft float, all 186 agree.

**A constant compressor is not among them.** The bench builds at the compiler's own contraction, and
on the three boards with an FPU a compressor whose design is a constant prints another checksum than
one whose design is hidden, catedyn's stage alone and in the multiband. With `-ffp-contract=off` the
two agree (`compressor_off` and `compressor_const_off`, `mb_comp_steps_b3_off` and
`mb_comp_const_b3_off`), so it is which products are fused and not the holder. What is asserted of
the multiband of compressors is one checksum among its constant rows, one among its hidden ones, and
one for all with contraction off.

```
host: 705 pairs of rows must print one checksum: all do
host: at the compiler's own contraction, a constant compressor's bits are a hidden one's in the compressor alone and the multiband of three
host: of 186 rows counted at MinSizeRel too, 186 print the checksum they print at Release
m4-softfp: 705 pairs of rows must print one checksum: all do
m4-softfp: at the compiler's own contraction, a constant compressor's bits are a hidden one's in the compressor alone and the multiband of three
m4-softfp: of 186 rows counted at MinSizeRel too, 186 print the checksum they print at Release
m4f: 705 pairs of rows must print one checksum: all do
m4f: at the compiler's own contraction, a constant compressor's bits are a hidden one's in neither the compressor alone nor the multiband of three
m4f: of 186 rows counted at MinSizeRel too, 170 print the checksum they print at Release; the others are the banks of three sections, their stereo meter and the constant multibands of compressors
m33: 705 pairs of rows must print one checksum: all do
m33: at the compiler's own contraction, a constant compressor's bits are a hidden one's in neither the compressor alone nor the multiband of three
m33: of 186 rows counted at MinSizeRel too, 170 print the checksum they print at Release; the others are the banks of three sections, their stereo meter and the constant multibands of compressors
m55: 705 pairs of rows must print one checksum: all do
m55: at the compiler's own contraction, a constant compressor's bits are a hidden one's in neither the compressor alone nor the multiband of three
m55: of 186 rows counted at MinSizeRel too, 170 print the checksum they print at Release; the others are the banks of three sections, their stereo meter and the constant multibands of compressors
host: of the crossover part's 20 rows of the same shapes, 20 print the checksum of the row here; the counts here are -2.97% to +0.69% of theirs
m4f: of the crossover part's 20 rows of the same shapes, 20 print the checksum of the row here; the counts here are -1.99% to +0.19% of theirs
host: of the bank part's 4 rows of the same shapes, 4 print the checksum of the row here; the counts here are -0.01% to +5.57% of theirs
m4-softfp: of the bank part's 4 rows of the same shapes, 4 print the checksum of the row here; the counts here are -0.01% to -0.00% of theirs
m4f: of the bank part's 4 rows of the same shapes, 4 print the checksum of the row here; the counts here are -0.34% to +0.73% of theirs
m33: of the bank part's 4 rows of the same shapes, 4 print the checksum of the row here; the counts here are -0.34% to +0.95% of theirs
m55: of the bank part's 4 rows of the same shapes, 4 print the checksum of the row here; the counts here are -0.24% to +0.97% of theirs
```

## The figures to quote

`out/tables.txt`, section 8, as printed. The whole tables, every row by key, are its sections 2 to
7. The twelve shapes are 2, 3, 4, 5, 6 and 8 bands at LR4, 2, 3 and 4 at LR8, and 2 bands at orders
1, 2 and 3; those that catedyn's battery is to have (MC3) are among them.

```
                                                                                                                            host       m4-softfp             m4f             m33             m55
a: crossover, 2 bands LR4, static, in a chain, instructions a stereo frame less the harness                                127.0          3223.2            67.0            67.0            63.0
   a mono frame                                                                                                             61.5          1610.7            32.5            32.5            30.5
a: crossover, 3 bands LR4, static, in a chain, instructions a stereo frame less the harness                                324.2          7511.7           137.6           135.6           131.6
   a mono frame                                                                                                            161.2          3754.2            67.9            66.9            64.9
a: crossover, 4 bands LR4, static, in a chain, instructions a stereo frame less the harness                                503.5         11798.0           230.4           234.7           230.7
   a mono frame                                                                                                            252.9          5891.7           114.4           116.5           115.4
a: crossover, 5 bands LR4, static, in a chain, instructions a stereo frame less the harness                                739.1         17131.0           382.2           390.5           386.5
   a mono frame                                                                                                            347.6          8564.1           191.2           188.4           193.5
a: crossover, 6 bands LR4, static, in a chain, instructions a stereo frame less the harness                               1000.3         22480.6           525.8           539.9           537.9
   a mono frame                                                                                                            484.3         11240.5           266.2           270.2           271.2
a: crossover, 8 bands LR4, static, in a chain, instructions a stereo frame less the harness                               1461.0         33179.1           819.0           847.5           841.4
   a mono frame                                                                                                            718.8         16605.5           408.7           422.8           436.9
   3 bands LR8                                                                                                             730.8         16745.4           360.3           370.3           364.4
   a mono frame                                                                                                            361.4          8365.3           179.2           183.2           181.2
   and svf of four sections, counted and held as they are, for scale                                                       189.7          4504.2           113.6           115.7           144.3
   4 bands LR4 over it                                                                                                      2.65            2.62            2.03            2.03            1.60
   8 bands LR4 over 4                                                                                                       2.90            2.81            3.55            3.61            3.65
b: the moving form at rest over the static, stereo, in a chain, whose run is 64 frames,
   the most of the twelve shapes, a call of 1 frame: as counted / less the harness                                 10.63%/15.38%     2.16%/3.11%   11.84%/19.38%   11.61%/19.39%   12.08%/20.72%
   the most of the twelve shapes, a call of 8 frames: as counted / less the harness                                  6.47%/8.02%     0.51%/0.73%     6.16%/8.04%     5.94%/8.04%   14.71%/16.43%
   the most of the twelve shapes, a call of 64 frames: as counted / less the harness                                 0.83%/1.33%     0.08%/0.11%     0.91%/1.59%     0.91%/1.59%     1.94%/2.18%
   the most of the twelve shapes, a call of 512 frames: as counted / less the harness                                0.83%/1.32%     0.10%/0.14%     0.96%/1.66%     0.96%/1.66%     2.06%/2.32%
b: the moving form at rest over the static, mono, in a chain, whose run is 64 frames,
   the most of the twelve shapes, a call of 1 frame: as counted / less the harness                                 19.99%/32.26%     4.20%/6.22%   18.63%/37.57%   18.35%/38.78%   19.23%/42.94%
   the most of the twelve shapes, a call of 64 frames: as counted / less the harness                                 1.18%/2.19%     0.14%/0.21%     1.73%/3.18%     1.73%/3.18%     2.19%/4.03%
   and in instructions a stereo call of 64 frames                                                                           +243            +102             +82             +78            +184
   with band_sum behind and in the multiband of gains, 2 to 8 bands LR4, the most, calls of 64                       1.29%/1.49%     0.05%/0.06%     0.75%/0.84%     2.33%/2.45%     1.86%/2.10%
   with band_sum behind and in the multiband of gains, 2 to 8 bands LR4, the most, calls of 1                        6.25%/7.18%     0.71%/0.76%     6.67%/8.55%     7.19%/9.33%    9.61%/12.55%
   with band_sum behind and in the multiband of gains, 2 to 8 bands LR4, the most, calls of 64, mono                 0.99%/1.19%     0.11%/0.11%     0.96%/1.18%     0.96%/1.19%     2.09%/2.34%
   and called bare, the most of the twelve shapes, a call of 1 frame                                                     136.33%           8.72%          65.20%          63.32%          48.99%
   and called bare, the most of the twelve shapes, a call of 64 frames                                                     4.81%           0.37%           6.26%           6.27%           2.11%
c: a call that ramps over one at rest, stereo, in a chain, 4 bands LR4, as it is                                            1.02            1.12            1.46            1.43            1.55
   no vectoriser                                                                                                            1.04            1.12            1.46            1.43            1.45
   barrier                                                                                                                  1.01            1.12            1.47            1.44            1.56
   channel                                                                                                                  1.04            1.12            1.31            1.35            1.73
   mono, as it is                                                                                                           1.52            1.23            1.34            1.34            2.04
c: a call that ramps over one at rest, stereo, in a chain, 5 bands LR4, as it is                                            2.23            1.11            1.27            1.26            1.44
   no vectoriser                                                                                                            1.03            1.11            1.27            1.26            1.27
   barrier                                                                                                                  1.05            1.11            1.27            1.26            1.46
   channel                                                                                                                  1.06            1.11            1.25            1.28            1.57
   mono, as it is                                                                                                           1.75            1.21            1.24            1.30            1.98
c: a call that ramps over one at rest, stereo, in a chain, 3 bands LR8, as it is                                            2.24            1.10            1.27            1.27            1.44
   no vectoriser                                                                                                            0.99            1.10            1.27            1.27            1.29
   barrier                                                                                                                  1.03            1.10            1.28            1.28            1.45
   channel                                                                                                                  1.03            1.10            1.23            1.25            1.29
   mono, as it is                                                                                                           1.09            1.19            1.19            1.21            1.99
c: the most of the twelve shapes, stereo, in a chain, as it is                                                             2.239           1.477           1.463           1.428           2.440
      at (bands/order)                                                                                                       3/8             2/1             4/4             4/4             3/4
   no vectoriser                                                                                                           1.225           1.477           1.463           1.428           1.455
   barrier                                                                                                                 1.222           1.474           1.527           1.539           1.604
   channel                                                                                                                 1.370           1.478           1.545           1.456           1.765
   the same less the harness                                                                                               2.280           1.685           1.500           1.462           2.616
c: the most of the twelve shapes, mono, in a chain, as it is                                                               1.748           1.938           1.685           1.638           2.253
      at (bands/order)                                                                                                       5/4             2/1             2/1             2/1             3/4
   the same less the harness                                                                                               2.122           2.348           2.242           2.156           2.598
   no vectoriser                                                                                                           1.572           1.938           1.685           1.638           1.852
   called bare, stereo, the most of the twelve                                                                             2.246           1.470           1.464           1.433           2.345
   a ramp of 4,096 frames over a ramp of 64, the ratio's largest change over seven shapes, stereo and mono                +0.011          +0.006          -0.009          -0.009          -0.004
   what the vectorisers change at rest and static, the largest of the twelve shapes                                       -0.44%          +0.00%          +0.00%          +0.00%          -1.18%
   the multiband of compressors ramping over at rest, 5 bands LR4, as it is                                                 1.59            1.06            1.07            1.07            1.16
   barrier                                                                                                                  1.02            1.05            1.07            1.07            1.16
   the multiband of compressors ramping over at rest, 3 bands LR8, as it is                                                 1.73            1.06            1.12            1.10            1.20
   barrier                                                                                                                  1.00            1.06            1.12            1.10            1.21
d: parallels nested one a level over each_band, 4 stereo gains, less the harness                                            1.88            1.20            1.64            1.59            1.36
   and nested in halves                                                                                                     1.76            1.14            1.53            1.47            0.95
   the workspaces, bytes: each_band's, one a level, in halves                                                                                      520/9228/8200
d: parallels nested one a level over each_band, 8 stereo gains, less the harness                                            2.72            1.46            2.47            2.47            2.79
   and nested in halves                                                                                                     2.23            1.30            1.99            1.99            1.19
   the workspaces, bytes: each_band's, one a level, in halves                                                                                    524/35868/24592
e: today's composition over the multiband, 2 bands of gains, less the harness                                               1.26            1.21            1.51            1.58            1.65
   with a band's two sections in one biquad                                                                                 1.18            1.21            1.40            1.44            1.46
f: 3 bands LR4 with a compressor each, a stereo frame less the harness                                                       857           17359             837             837             574
f: 4 bands LR4 with a compressor each, a stereo frame less the harness                                                      1205           24994            1163            1168             814
f: 5 bands LR4 with a compressor each, a stereo frame less the harness                                                      1623           33669            1546            1556            1114
f: 6 bands LR4 with a compressor each, a stereo frame less the harness                                                      2064           42203            1922            1939            1414
f: 3 bands LR8 with a compressor each, a stereo frame less the harness                                                      1263           26626            1064            1075             807
   the holder and its compressors' part of it at 4 bands, in place                                                           57%             51%             78%             78%             69%
f: 3 bands LR4, every band compressing (-40 dB), a stereo frame less the harness                                             851           17975             856             854             570
f: 4 bands LR4, every band compressing (-40 dB), a stereo frame less the harness                                            1198           25870            1193            1197             811
f: 5 bands LR4, every band compressing (-40 dB), a stereo frame less the harness                                            1613           34649            1583            1590            1112
f: 6 bands LR4, every band compressing (-40 dB), a stereo frame less the harness                                            2050           43493            1965            1979            1408
f: 3 bands LR8, every band compressing (-40 dB), a stereo frame less the harness                                            1258           27211            1080            1090             803
f: four multibands of compressors as constants over hidden, -18 dB: the least and the most                          -13.8%/-9.5%     -7.9%/-4.4%    -10.5%/-5.7%    -10.4%/-5.5%     -7.8%/-4.0%
   the compressor alone                                                                                                    -2.8%           -3.6%           -2.0%           -1.2%           -1.8%
f: four multibands of compressors as constants over hidden, -40 dB, every band compressing: the least and the most     -8.7%/-6.0%     -1.9%/-1.3%     -1.5%/-1.2%     -1.3%/-1.0%     -2.0%/-1.4%
   the compressor alone                                                                                                    -3.2%           -3.5%           -2.1%           -1.3%           -2.1%
   at 4 bands LR4, every band compressing, millions of instructions a second at 48 kHz                                      57.5          1241.8            57.3            57.4            38.9
   and the crossover of 4 bands LR4 alone                                                                                   24.2           566.3            11.1            11.3            11.1
g: 31 third-octave bands of 3 sections, mono, less the harness, a section of a band                                         19.2           469.9            10.2            10.2             9.9
h: a band of a channel of the meter over the bank's (a level kept, no output written), 3 sections, mono                     +2.1          +173.1            +1.2            +1.2            +0.2
   3 sections, stereo                                                                                                       +3.2          +173.1            +0.3            +0.2            -6.6
   1 section, mono                                                                                                          +2.1          +175.1            +0.1            +0.1            +0.2
   1 section, stereo                                                                                                        +3.0          +174.0            +0.2            +0.2            +0.2
i: the resting loop a function of each form (as it is), 4 bands LR4, bare, the design hidden, a stereo frame               543.5         12014.1           246.7           251.0           247.0
   one function of both forms, never copied                                                                                527.7         12028.5           248.9           253.2           247.2
   inlined into each                                                                                                       523.6         12020.2           250.6           250.8           352.4
i: the resting loop a function of each form (as it is), 4 bands LR4, bare, a constant, a stereo frame                      512.9         12007.9           349.0           256.6           252.6
   one function of both forms, never copied                                                                                527.7         12028.5           248.9           253.2           247.2
   inlined into each                                                                                                       484.7         12008.0           348.8           256.4           252.5
i: the resting loop a function of each form (as it is), 4 bands LR4, in a chain of one, the design hidden, a stereo frame           527.7         12028.5           248.9           253.2           247.2
   one function of both forms, never copied                                                                                527.7         12028.5           248.9           253.2           247.2
   inlined into each                                                                                                       547.4         12028.3           270.5           284.5           362.0
i: the resting loop a function of each form (as it is), 4 bands LR4, in a chain of one, a constant, a stereo frame           527.7         12028.5           248.9           253.2           247.2
   one function of both forms, never copied                                                                                527.7         12028.5           248.9           253.2           247.2
   inlined into each                                                                                                       513.2         12018.1           366.3           276.2           272.3
   each form's over the one function, bare, hidden, the least of seven shapes                                              -2.8%           -0.2%           -2.5%           -2.5%           -0.5%
      at (bands/order)                                                                                                       2/4             2/8             2/4             2/4             5/4
   and the most                                                                                                            +3.0%           +0.0%           -0.3%           -0.3%           +0.5%
      at (bands/order)                                                                                                       4/4             8/4             8/4             8/4             3/8
   inlined over the one function, bare, hidden, the least of seven shapes                                                 -11.2%           -0.1%           -2.7%           -2.7%          +19.6%
      at (bands/order)                                                                                                       3/4             4/4             2/4             2/4             2/4
   and the most                                                                                                           +10.4%           -0.0%           +0.7%           -0.3%          +51.4%
      at (bands/order)                                                                                                       8/4             8/4             4/4             8/4             8/4
   each form's over the one function, bare, constant, the least of seven shapes                                            -3.8%           -0.2%           -2.6%           -2.6%           -0.2%
      at (bands/order)                                                                                                       3/8             2/8             2/4             2/4             2/4
   and the most                                                                                                            +1.3%           -0.0%          +50.5%           +6.0%           +6.8%
      at (bands/order)                                                                                                       8/4             8/4             3/8             8/4             8/4
   inlined over the one function, bare, constant, the least of seven shapes                                               -12.0%           -0.2%           -2.7%           -2.7%           -0.3%
      at (bands/order)                                                                                                       2/8             2/8             2/4             2/4             2/4
   and the most                                                                                                            -0.2%           -0.0%          +50.6%           +6.0%          +33.8%
      at (bands/order)                                                                                                       8/4             8/4             3/8             8/4             2/8
   a constant over a hidden design, each form's, bare, the least of seven shapes                                           -5.6%           -0.1%           -0.0%           -0.0%           -0.0%
      at (bands/order)                                                                                                       4/4             8/4             2/4             2/4             2/4
   and the most                                                                                                            -0.0%           +0.0%          +51.4%           +6.3%           +6.6%
      at (bands/order)                                                                                                       2/4             3/8             3/8             8/4             8/4
   each form's over the one function, in a chain, hidden, the least of seven shapes                                        +0.0%           +0.0%           +0.0%           +0.0%           +0.0%
      at (bands/order)                                                                                                       2/4             2/4             2/4             2/4             2/4
   and the most                                                                                                            +0.0%           +0.0%           +0.0%           +0.0%           +0.0%
      at (bands/order)                                                                                                       8/4             8/4             8/4             8/4             8/4
   inlined over the one function, in a chain, hidden, the least of seven shapes                                           -12.4%           -0.0%           -2.6%           -2.6%          +19.7%
      at (bands/order)                                                                                                       3/4             4/4             2/4             2/4             2/4
   and the most                                                                                                           +11.8%           +0.6%          +14.4%          +26.1%          +61.2%
      at (bands/order)                                                                                                       5/4             2/4             8/4             5/4             8/4
   each form's over the one function, in a chain, constant, the least of seven shapes                                      +0.0%           +0.0%           +0.0%           +0.0%           +0.0%
      at (bands/order)                                                                                                       2/4             2/4             2/4             2/4             2/4
   and the most                                                                                                            +0.0%           +0.0%           +0.0%           +0.0%           +0.0%
      at (bands/order)                                                                                                       8/4             8/4             8/4             8/4             8/4
   inlined over the one function, in a chain, constant, the least of seven shapes                                         -13.1%           -0.1%           -2.6%           -2.6%           -0.3%
      at (bands/order)                                                                                                       3/4             8/4             2/4             2/4             2/4
   and the most                                                                                                            +9.5%           +0.3%          +68.8%          +25.5%          +26.9%
      at (bands/order)                                                                                                       8/4             2/4             3/8             5/4             5/4
   a constant over a hidden design, each form's, in a chain, the least of seven shapes                                     -0.0%           -0.0%           -0.0%           -0.0%           -0.0%
      at (bands/order)                                                                                                       2/4             2/4             2/4             2/4             2/4
   and the most                                                                                                            -0.0%           -0.0%           -0.0%           -0.0%           -0.0%
      at (bands/order)                                                                                                       8/4             8/4             8/4             8/4             8/4
   each form's, not copied, over the one function, bare, constant, the least of seven shapes                               +0.0%           +0.0%           +0.0%           +0.0%           +0.0%
      at (bands/order)                                                                                                       2/4             2/4             2/4             2/4             2/4
   and the most                                                                                                            +0.0%           +0.0%           +0.0%           +0.0%           +0.0%
      at (bands/order)                                                                                                       8/4             8/4             8/4             8/4             8/4
   each form's over the one function at MinSizeRel, constant or hidden, the most of seven shapes                           +0.0%           +0.0%           +0.0%           +0.0%           +0.0%
   the 12 chains with a sum, a constant, each form's over the one function, the least and the most                   +0.0%/+0.0%     +0.0%/+0.0%     +0.0%/+0.0%     +0.0%/+0.0%     +0.0%/+0.0%
   the 12 chains with a sum, a constant, inlined over the one function, the least and the most                     -12.8%/+12.3%     -0.2%/+0.2%    -2.3%/+69.1%    -2.3%/+36.5%    -0.2%/+61.2%
   the 12 chains with a sum, hidden, each form's over the one function, the least and the most                       +0.0%/+0.0%     +0.0%/+0.0%     +0.0%/+0.0%     +0.0%/+0.0%     +0.0%/+0.0%
   the 12 chains with a sum, hidden, inlined over the one function, the least and the most                          -6.9%/+10.0%     -0.1%/+0.6%    -2.2%/+19.4%    -2.2%/+38.7%    -0.2%/+61.5%
k: the ramping bank at rest over the static, in a chain, whose run is 64 frames, the most of six shapes,
   a call of 1 frame                                                                                                     +60.78%          +3.61%         +70.88%         +70.76%         +65.78%
   a call of 8 frames                                                                                                    +12.21%          +0.49%         +16.62%         +16.61%         +16.73%
   a call of 64 frames                                                                                                    +1.66%          +0.06%          +2.33%          +2.33%          +2.43%
   a call of 512 frames                                                                                                   +1.77%          +0.07%          +2.46%          +2.65%          +2.66%
   10 bands of 1 section, mono, a call that finds no new design, instructions                                               +250            +191            +207            +201            +221
   a design taken up and its ramp started                                                                                   +386          +12677            +917            +889            +859
   31 bands of 1 section, mono, a call that finds no new design, instructions                                               +415            +523            +490            +489            +489
   a design taken up and its ramp started                                                                                   +694          +37852           +1947           +1821           +1645
   31 bands of 3 sections, mono, a call that finds no new design, instructions                                             +1223           +1613           +1425           +1424           +1424
   a design taken up and its ramp started                                                                                  +5059         +121053           +6329           +6082           +5430
k: a call of the bank that ramps over one at rest, 10 bands x 1, mono                                                       2.28            2.45            2.55            2.56            2.74
k: a call of the bank that ramps over one at rest, 10 bands x 1, stereo                                                     1.50            1.72            1.47            1.41            1.74
k: a call of the bank that ramps over one at rest, 31 bands x 1, mono                                                       2.29            2.47            2.60            2.53            2.85
k: a call of the bank that ramps over one at rest, 31 bands x 1, stereo                                                     1.54            1.72            1.48            1.45            1.78
k: a call of the bank that ramps over one at rest, 31 bands x 3, mono                                                       2.38            2.44            3.50            3.25            3.86
k: a call of the bank that ramps over one at rest, 31 bands x 3, stereo                                                     1.80            1.72            2.05            2.06            2.21
l: the crossover at -Os over -O3, less the harness, static, stereo, seven shapes, least and most                    -17.8%/+1.6%     -0.3%/+0.3%    +0.0%/+16.5%    +0.0%/+12.6%    +1.6%/+13.1%
l: the crossover at -Os over -O3, less the harness, static, mono, seven shapes, least and most                      -16.2%/+1.7%     -0.4%/+0.1%    -0.0%/+16.5%    -0.0%/+12.7%     +1.5%/+8.8%
   a bank, static, six shapes, least and most                                                                       +4.3%/+41.5%     +1.7%/+3.4%   +0.1%/+146.4%   +0.0%/+146.4%   -0.5%/+153.7%
l: the crossover at -Os over -O3, less the harness, at rest, stereo, seven shapes, least and most                   -17.8%/+0.8%     -0.3%/+0.3%    -0.5%/+16.7%    -0.5%/+12.7%    -0.3%/+13.3%
l: the crossover at -Os over -O3, less the harness, at rest, mono, seven shapes, least and most                     -16.7%/+0.9%     -0.4%/+0.1%    -0.4%/+16.2%    +0.1%/+12.3%     +0.4%/+7.7%
   a bank, at rest, six shapes, least and most                                                                      +4.4%/+42.1%     +1.7%/+3.5%   +1.0%/+146.5%   +0.9%/+146.5%   +0.4%/+153.6%
l: the crossover at -Os over -O3, less the harness, ramping, stereo, seven shapes, least and most                  -53.2%/+32.7%     +0.4%/+1.3%   +21.8%/+47.4%   +13.1%/+47.5%   -34.5%/+24.8%
l: the crossover at -Os over -O3, less the harness, ramping, mono, seven shapes, least and most                    -29.3%/+30.8%     -0.3%/+2.7%    -1.0%/+95.1%    -2.1%/+89.4%   -40.0%/+22.7%
   a bank, ramping, six shapes, least and most                                                                      -0.6%/+48.6%     +0.1%/+5.4%   +4.2%/+150.8%   +1.6%/+155.7%   -0.3%/+121.6%
j: of the .text a static crossover of 4 LR4 bands made on the target adds, the C library's                                                   53%             51%             51%             46%
```

What they say, and what they do not:

- **a.** Quoted in a chain, stereo and mono, where the audited figures were bare and stereo. A mono
  frame costs 0.45 to 0.52 of a stereo one at every shape on every key. `svf` of four sections is
  counted as the crossover is, its input made out of line and its design hidden: a stereo crossover
  of four bands at LR4 costs 2.65, 2.62, 2.03, 2.03 and 1.60 times it on the host, soft float, M4F,
  M33 and M55. The cost grows faster than the bands, the all-pass sections growing with the tree:
  eight cost 2.81 to 3.65 times four, and their state is 496 bytes to 176 (section 6).
- **b.** The moving form at rest runs the static form's sections and adds a few hundred instructions
  **a run of the stage**, at most. A chain runs its stage once a chunk, 64 frames, so at a call of
  64 the most of the twelve shapes is 1.94 % as counted and 2.18 % less the harness in stereo, and
  2.19 % and 4.03 % in mono, all of them on the M55. The percentage falls with what the stage costs,
  so the most is at two or three bands: at four bands and up in stereo it is under 0.6 %. A short
  call pays the same few hundred over fewer frames: 14.71 and 16.43 % at eight frames, and at one
  12.08 and 20.72 % in stereo and 19.99 and 42.94 % in mono. With a sum behind the crossover, and in
  a multiband of gains, it is 2.33 and 2.45 % at 64 and 9.61 and 12.55 % at one. Bare it is up to
  136 % at one frame, because GCC folds the call's length into the static form's loop and not into
  the moving form's: that is the bare call's.
- **c.** The row sets a new design before each call and its ramp is the call's length: 63 of the 64
  frames ramp, the last is a frame at rest, and each call pays for taking a design up. A ramp of
  4,096 frames set before every call, so that every frame ramps, moves the ratio by 0.011 at most
  (section 3, which also has a call of one frame and a frame inside a ramp). **In a chain a ramping
  call costs up to 2.44 times one at rest in stereo, at three bands of LR4 on the M55, and 2.25 in
  mono, the same shape and key; less the harness 2.62 and 2.60.** On the M4F and the M33 the most is
  1.46 in stereo and 1.69 in mono, the last at two bands of order 1, whose frame is small. **The
  high figures are the compiler's and not the arithmetic's.** In stereo, at five bands of LR4 and
  three of LR8 on the host and at three of LR4 and two of LR8 on the M55, a ramping call costs more
  than twice one at rest; built with GCC's vectorisers off, the same source and the same output, no
  stereo shape costs more than 1.48 times one at rest on any key. In mono there is no loop over
  channels to take, and the vectorisers cost the host and the M55 all the same: with them the M55 is
  about twice at rest from three bands up, without them 1.13 to 1.43. What mono keeps
  without them is at two bands of low order, 1.94 at most. The maintainer has left the loop as it is
  with this figure stated (MB43). A multiband of compressors carries it diluted: 1.59 times rest at
  five bands of LR4 on the host, 1.07 to 1.16 on the boards with an FPU.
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
- **f.** At -18 dB, catedyn's example's threshold, the rows' noise leaves bands idle: from three
  bands up the lowest band's compressor takes 0.00 dB throughout (`out/check-host.txt`, "a band's
  frames over the knee's foot"). At -40 dB every band is reducing throughout, by 6 dB or more. **It
  moves a hidden design's count by -0.7 to +4.2 % and a constant one's by more**: a constant
  multiband is 4.0 to 13.8 % cheaper than a hidden one with bands idle and 1.2 to 1.5, 1.0 to 1.3
  and 1.4 to 2.0 % on the M4F, the M33 and the M55 with every band compressing (6.0 to 8.7 on the
  host). So the figure to plan by is the one at -40 dB, hidden. The holder's part is counted in
  place, the multiband less `crossover | band_sum` of the same shape, so the holder is in it;
  section 4 has it for each shape. The rows are the shapes of catedyn's MC3; it promises any count.
- **g.** Mono. Stereo, and one section a band, are in section 5. On the M55 a stereo section of the
  31 bands of three costs 12.8 to the M4F's 10.8, which the inline ask did ("What moved").
- **h.** Not the meter's price alone: under a `tap` the bank's bands are measured and not written,
  so the row trades an output's store for a level's step. With an FPU, and on the host, the
  difference is at most 3.2 instructions a band of a channel, and on the M55 in stereo at three
  sections the meter is the cheaper by 6.6: both under what the compiler moves between two builds.
- **i.** **The five keys do not overturn the maintainer's choice (MB42), each form's resting loop
  out of line and its own.** In a chain, which is how a stage is run, it costs what one function of
  both forms costs, on every key, at every one of the seven shapes, its design hidden or a constant.
  The same holds of twelve chains with a sum (`crossover | band_sum` and the multibands), and at
  `MinSizeRel` bare too. Inlined into each form it saves 2.6 % at most on a board, and with an FPU it
  can cost far more. Over one function, inlined, the least and the most:

  | | host | M4, soft float | M4F | M33 | M55 |
  |---|---|---|---|---|---|
  | The crossover alone in a chain, seven shapes, hidden | -12.4, +11.8 % | -0.0, +0.6 % | -2.6, +14.4 % | -2.6, +26.1 % | +19.7, +61.2 % |
  | the same, a constant | -13.1, +9.5 % | -0.1, +0.3 % | -2.6, +68.8 % | -2.6, +25.5 % | -0.3, +26.9 % |
  | The twelve chains with a sum, hidden | -6.9, +10.0 % | -0.1, +0.6 % | -2.2, +19.4 % | -2.2, +38.7 % | -0.2, +61.5 % |
  | the same, a constant | -12.8, +12.3 % | -0.2, +0.2 % | -2.3, +69.1 % | -2.3, +36.5 % | -0.2, +61.2 % |

  **Called bare the keys disagree, and with the host.** There GCC copies the function for the call it
  sees, with the length and a constant design folded in. On the host that saves at most 3.8 %
  over the one function and costs at most 3.0 %; at four bands of LR4 with a constant design it is
  512.9 against 527.7. On the M4F the same copy of the same shape costs 349.0 against 248.9, 40.2 %
  more, and 45.3, 48.8 and 50.5 % more at five and eight bands of LR4 and three of LR8; on the M33
  and the M55 it is at most 6.0 and 6.8 % more. With the design hidden no key's is more than 3.0 %
  dearer. The copy does no more arithmetic: at four bands on the M4F it has 80 such instructions, as
  the one function has, and 78 loads and 58 stores to its 49 and 37 (`out/loop-m4f.txt`); on the M33
  the two are nearly alike. So it is GCC's code for the Cortex-M4. Telling GCC to copy nothing
  (`-fno-ipa-cp`, the `_nc` rows) makes the bare rows the one function's to 0.1 %.

  **A constant design does not fold in a chain**: the constant's count is the hidden one's to 0.12 %
  on every key and shape, the crossover's, the sum's and the multiband of gains'. Called bare it
  does fold, since the function may be copied, and it is no reliable gain: 5.6 % less to 0.0 % on
  the host, up to 6.3 and 6.6 % more on the M33 and the M55 and up to 51.4 % more on the M4F. A
  multiband of compressors held as a constant is cheaper than one hidden (**f**), and that is the
  compressors': the crossover inside costs the same.
- **k.** The ramping bank at rest is the static bank and a comparison: each call reads the three
  words of every section and compares them with the state's, since a design past 512 bytes is a view
  of a table the caller may write again. That is 13 to 31 instructions a section a run, at 31 bands
  of three sections 1,222 to 1,613 a run. In a chain, a run a chunk of 64 frames, it is at most
  2.43 % of a call of 64, 2.66 % of one of 512, 16.73 % of one of eight and 70.88 % of one of a single
  frame. The comparison alone, as the bank part counts it in a loop of its own at 31 bands of three
  sections, is 1,223 on the host and 1,504 on the boards: it is all of it. A call that ramps costs
  2.28 to 3.86 times one at rest in mono and 1.41 to 2.21 in stereo, the derivation of a section's
  words being shared by the channels; every frame ramping, 3.93 at most. Taking a design up is 333
  to 6,329 instructions with an FPU and on the host, once a design. A ramping bank's state holds
  where a ramp runs from and goes to: in stereo 484 bytes to the static form's 160 at ten bands,
  1,492 to 496 at 31, and 4,468 to 1,488 at 31 of three sections, its configuration 4 bytes more on
  a board. Its code is 1,024 to 1,472 bytes of `.text` more on the boards with an FPU, whether its
  design is a constant or made on the target (section 7). A static bank held as a constant costs
  what one hidden costs, on every key.
- **l.** The next section.

## At MinSizeRel

Every count above is of the ratchet's build, Release, which is `-O3`. catenae's own boards build
`MinSizeRel`, `-Os`, and `run.sh`'s part `small` counts every path there (section 9 of the tables).
The sketch now asks for the section and the band's frame inline (`CATENAE_ALWAYS_INLINE` in
`nodes.h` and `filter_bank.h`), which the audit's finding on `-Os` asked, so the figures are of
that. Less each build's harness, in a chain, `-Os` over `-O3`:

| | host | M4, soft float | M4F | M33 | M55 |
|---|---|---|---|---|---|
| The crossover static, seven shapes, stereo | 0.82 to 1.02 | 1.00 | 1.00 to 1.17 | 1.00 to 1.13 | 1.02 to 1.13 |
| the same, mono | 0.84 to 1.02 | 1.00 | 1.00 to 1.17 | 1.00 to 1.13 | 1.02 to 1.09 |
| The crossover ramping, stereo | 0.47 to 1.33 | 1.00 to 1.01 | 1.22 to 1.47 | 1.13 to 1.48 | 0.66 to 1.25 |
| the same, mono | 0.71 to 1.31 | 1.00 to 1.03 | 0.99 to 1.95 | 0.98 to 1.89 | 0.60 to 1.23 |
| A bank static, six shapes | 1.04 to 1.41 | 1.02 to 1.03 | 1.00 to 2.46 | 1.00 to 2.46 | 1.00 to 2.54 |
| A bank ramping, six shapes | 0.99 to 1.49 | 1.00 to 1.05 | 1.04 to 2.51 | 1.02 to 2.56 | 1.00 to 2.22 |
| `svf` of four sections, for scale | 1.38 | 1.02 | 2.21 | 2.17 | 1.74 |

**A crossover no longer pays for the build**: at `-Os` it costs at most 1.17 times its Release count
static, where it was 3.46 to 5.18 times with an FPU. While it ramps it costs up to 1.48 times in
stereo and 1.95 in mono. **A bank of one section a band costs 1.00 to 1.10 times, and one of three
sections 2.3 to 2.5 times on the M4F and the M33**, 2.0 to 2.5 on the M55 and 1.3 to 1.4 on the
host: there the section is inlined, and what `-Os` leaves is the loop over a band's three sections,
which `-O3` unrolls. The multibands cost 0.94 to 1.26 times static and at rest and 0.62 to 1.48
ramping. An image built for size that runs a third-octave bank of three sections should count on the
higher figure.

## What moved since the sketch was last counted

`out/moved.txt` sets every record beside the ones at 4df664a, which the audit read: 655 rows a key
in both, and **every checksum the same**. What moved them is one thing, that the section and the
band's frame are now always inlined. The rows named `_left` are counted over `patches/left`, which
takes the ask back, and **every one of them that is of a row 4df664a's record holds is equal to that
record to the instruction**: 42 of the crossover's, 18 of the
bank's and, at `MinSizeRel`, 7 and 1, on all five keys. On each key besides:

- The harness, `each_band`, the nested parallels, the compressor, `svf`, today's composition and the
  library's own twelve rows, none of which holds the sketch's filters: equal to the instruction.
- The meter's rows are the exception to the one cause: their header changed as well, a level's floor
  now applied at whole hops. With nothing asked inline they stand within 2.0 % of 4df664a's but for
  one, the M55's mono meter at three sections, 23.0 % dearer. The ask then takes that one back to
  what it was and makes the host's 3.9 and 7.2 % dearer at one section in stereo and three in mono.
- The bytes of all 88 types are what they were. The code images' `.text` moved with the inlining,
  by -1,248 to +384 bytes.

What the ask does at each build, over the same with nothing asked (`out/tables.txt`, section 9), as
counted. At `-Os` it saves 58 to 78 % of a static crossover and 47 to 65 % of a ramping one on the
keys with hardware floats, 6 to 56 % of a bank at rest, and changes no static bank. **At `-O3` it is
not free everywhere**, though GCC inlined most of these already:

- 36 of the 42 crossover rows there move by less than 1 % on every key.
- The stereo bank of 31 bands of three sections costs the M55 21.7 % more, 2,403 instructions a frame
  for 1,975, static and at rest alike, and the host 7.2 % less.
- A stereo crossover of two bands of LR4 that ramps costs the M55 32.2 % more, and the M4F and the
  M33 9.6 and 10.4 % less.
- A static mono crossover costs the M55 17.0 and 31.6 % less at two and three bands of LR4: without
  the ask its static form was dearer there than its moving form at rest, 38.5 to 31.2 and 98.7 to
  66.5 less the harness, which the audit found. That is gone.

Each is GCC's choice of what to vectorise and hold in registers in a frame it now sees whole; the
output is the same bits. On these figures none is a reason to take the ask back: what it saves at
`-Os` is several times what it costs in the few rows it makes dearer.

## The patches

The sketch's headers belong to other parts, so what this one found in them is a patch and its
numbers. **The maintainer has declined the two of the ramp (MB43)**: the loop is left and its figure
stated. They are kept as the evidence for that answer, made again over the headers as they now are,
and apply to them.

| Patch | Changes | Why |
|---|---|---|
| `patches/patched/float_table.patch` | `nodes.h`: `butterworth_q<T>()` reads a table in T that the compiler casts from the `double` one | a `float` designer whose order is known only at run time links software `double` ("Bytes, stack and code") |
| `patches/patched/ramp_barrier.patch` | `crossover.h`: an empty `asm` that clobbers memory between a ramping frame's channels | no vectoriser runs across the channels |
| `patches/channel/ramp_by_channel.patch` | `crossover.h`: eight frames' words derived, and then a channel at a time through them | the same end with no `asm` |
| `patches/left/left_to_the_compiler.patch` | `nodes.h`, `filter_bank.h`: the section and the band's frame no longer asked inline | what the ask is worth ("What moved"); not a proposal |

The two of the ramp are alternatives. `out/patched.txt` has the seam's and the crossover's own tests
over the first three:

```
patches/patched, the tests of seam, g++: 100% tests passed, 0 tests failed out of 52
   the numbers they print are the unpatched record's, line for line
patches/patched, the tests of seam, clang++-18: 100% tests passed, 0 tests failed out of 52
   the numbers they print are the unpatched record's, line for line
patches/patched, the tests of crossover, g++: 100% tests passed, 0 tests failed out of 211
   the numbers they print are the unpatched record's, line for line
patches/patched, the tests of crossover, clang++-18: 100% tests passed, 0 tests failed out of 211
   the numbers they print are the unpatched record's, line for line
patches/channel, the tests of crossover, g++: 100% tests passed, 0 tests failed out of 211
   the numbers they print are the unpatched record's, line for line
patches/channel, the tests of crossover, clang++-18: 100% tests passed, 0 tests failed out of 211
   the numbers they print are the unpatched record's, line for line
```

The barrier takes the worst of the twelve stereo shapes, in a chain, from 2.24 and 2.44 on the host
and the M55 to 1.22 and 1.60, and costs the M4F and the M33, whose worst goes from 1.46 and 1.43 to
1.53 and 1.54. A channel at a time has worsts of 1.37, 1.48, 1.55, 1.46 and 1.77 on the five
keys. By its worst shape neither does as well on a board with an FPU as the same source built with
the vectorisers off, which a header cannot ask of its caller.

## Bytes, stack and code

Section 6 of the tables has the configuration, state and workspace of every type counted, on the Arm
ABI (the four boards' are the same file) and on the host. Section 7 has each code image's `.text`
and `.rodata` at `MinSizeRel` over the image that holds no stage, as `arm-none-eabi-size` prints
them. An image marked `table` holds a constant design. One marked `spec` makes it on the target, so
it holds the designer and the C library's `float` maths, whose bytes are given apart: on the M4F
they are 5,284 of the 10,304 a static crossover of four bands of LR4 adds.

**Stack, and what a call reaches, are catenae's ceilings' figures** (section 10): four images built
as the library's probes are and measured by the copy's `scripts/ceilings.py`, the static bound and
the painted figure of each call. On the M4F, bytes, the bound:

| Call | Stack |
|---|---|
| A crossover of four bands of LR4, its reset, a call, a call that ramps | 56, 136, 224 |
| the same made from its spec | 1,096 |
| A multiband of four gains, its reset, a call | 20, 240 |
| A bank of 31 bands of three sections, its reset, a call, a design taken up, a call that ramps | 92, 104, 128, 332 |
| A designer: a crossover of 4 bands of LR4, of 10 of LR8 | 944, 2,320 |
| a bank of 31 bands of three sections, a meter of 31 of one | 1,208, 1,568 |
| `svf`'s, for scale | 984 |

A designer's stack is its working arrays, the rows and their design held at once, so it grows with
the bands and the order; no call on the audio path passes 336 bytes on a board with an FPU. No
ceiling is set here: a throwaway sketch gates nothing.

**The crossover's designer links software double.** catenae's link-stage gate
(`scripts/link_gate.py`'s list) passes every image on the M4F, the M33 and the soft-float M4 but the
four that make a crossover's design on the target, which it refuses for `__aeabi_d2f` and
`__truncdfsf2`. The caller is `sketch::detail::plan_k<float>`: its order is known only at run time
there, and `butterworth_q<float>()` (`include/sketch/nodes.h`) casts an entry of a `double` table. A
crossover whose design is a constant passes. With `float_table.patch` the four pass too
(`xo_*_spec_patched`), at 128 to 192 bytes of `.text` less on the M4F, and both parts' tests print the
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
- The bare rows of the bank are at 64 frames alone, and so is every row at `MinSizeRel`. A mono
  crossover alone is counted at 1 and 64 frames, not at 8 and 512.
- The ratchet's build is the `boundary` level's alone: catenae refuses to configure its bench at
  `audit`.
- The crossover part's own rows (`crossover/out/icount-*.json`) print the checksums of the rows of
  the same shapes here. Their counts differ by what `out/tables.txt` says under its first lines:
  they are built apart, and make their input in the loop.
