<!-- Copyright 2026 Timothy Place -->
# Other structures for the same convolution

Throwaway evidence for the partitioned convolution (`../README.md`): other structures for the same
convolution, set beside the draft's, each a stage written over catenae's public surface as an author
outside the library writes one, with one set of checks and one set of counts. Nothing in the library
builds on it.

Everywhere below a hop is `Hop` frames, a response is P partitions of Hop taps, `H[p]` is partition
p's spectrum and k counts hops. **P0** is the draft's structure,
`../third/partitioned_fir_sketch3.h` at Spread 0, included and not changed: segments of 2 Hop, the
input's spectra kept, each hop `sum of H[p] X[k - p]`, one inverse an output, its first half
dropped.

## The structures

- **A, `products_kept`.** Hop k alone, followed by Hop zeros, is transformed, multiplied by every
  partition and added into the slots of hops k to k + P - 1. Slot k is then whole: one inverse, its
  first half added to the last hop's second half. The ring holds output spectra, one set an output,
  and no input. A new design is heard by the hops of input begun after it; the old one rings out.
  Its fade is of the input: `(1 - w) x` through the old design, `w x` through the new.
- **B, `padded`.** The same zero-padded hops and joined halves, with the input's spectra kept and
  the sum made when the hop completes. Its tail, the half that the next hop adds, belongs to one
  design, so a step makes it again with the new one, from the spectra still kept. The tail is kept
  as the inverse's second half (`tail_as::samples`) or as the sum itself (`tail_as::bins`), joined
  to the next hop's sum before the one inverse.
- **C, `strided<M>`.** Partitions of M Hop taps in segments of (M + 1) Hop, one a hop. Every hop's
  spectrum is kept and a hop reads one in M of them. `strided<1>` is P0's arithmetic. Both are the
  filter of Eneman and Moonen, "Iterated Partitioned Block Frequency-Domain Adaptive Filtering for
  Acoustic Echo Cancellation", IEEE Trans. Speech and Audio Processing 11(2), March 2003, pp.
  143-158, equations 1 to 4 (read as the authors' report ESAT-SISTA/TR 2000-83), without its
  adaptation: their partition is P taps, their block L samples and their transform at least
  P + L - 1 points, and where L divides P partition p's input spectrum is the one taken p P / L
  blocks before.
- **S1, `along<M>`.** For one bin, the sum over the partitions is itself a convolution along the
  hops. The first M - 1 partitions are summed as P0 sums them; the rest by a second overlap-save
  along the hops, by a complex transform of 2 M points, which gives M hops of output at once. The
  bins are in M groups and one group does this at each hop, so every hop does the same work. A step
  makes the other groups' pending outputs again.

All share P0's rules: a hop's work falls in the call that completes it, a design set between calls
is taken up at a hop's first frame, `settled()` says when no other table is read, and a stage steps
or fades by its type. A and B read P0's own table, by P0's designer. C and S1 have their own shape
of table, `structures::design<Layout>`.

**Not built.** The overlap-save form of A, whose steps repeat at every hop while the old response
leaves. S1 with the short algorithm of two in place of the transform, which nothing here counts. A
ladder of hop sizes, whose levels can be any of these. An exact step of S1 whose pending groups are
summed directly, from plain input spectra and a plain table kept beside its own. B, which P0 matches
or beats on instructions and memory in either form, is built all the same.

## Files

| File | What it is |
|---|---|
| `structures.h` | The structures, their designs and the one stage that runs them. |
| `structures_kernel.cpp` | What they add to the second sketch's compiled kernel. |
| `structures_check.cpp` | The checks, in eight sections. |
| `mutants.sh` | Twelve changes to the header, each of which the checks have to fail. |
| `structures_main.cpp` | The counted workload, in `../pfir_main.cpp`'s form, one a binary. |
| `counts_<key>.json`, `table.py` | `../count.py`'s records, and the tables below from them. |

`structures_kernel.cpp` holds the ramps, the join and the short transform, scalar, at contraction
off. The second sketch's kernel is `../second/partitioned_fir_kernel2.cpp`, whose terms are
`../partitioned_fir_kernel.cpp`'s.

## Commands

From the checkout's root, `build/` a Release tree at `boundary` by GCC 13 that has built `catenae`,
`$S` a directory outside the checkout, `$S/lib-<key>` a Release tree of the library for the key (or
the `catenae/` directory of the first sketch's tree) and `$S/plugin` as `../README.md` makes it:

```sh
T=docs/sketches/partitioned_fir/structures
cmake -S $T -B $S/host -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13
cmake --build $S/host -j2
$S/host/structures_check                                      # or a section's number, 1 to 8
for n in 1 2 3 5 7 8; do $S/host/structures_check_san $n; done    # address and undefined behaviour
cmake -S $T -B $S/clang -G Ninja -DCMAKE_BUILD_TYPE=Release -DSTRUCTURES_SANITIZED=OFF \
      -DCMAKE_CXX_COMPILER=clang++-18 -DCMAKE_C_COMPILER=clang-18
cmake --build $S/clang -j2 && $S/clang/structures_check
$T/mutants.sh $PWD/build $S/mutants

# m33 and m55 the same way, by arm-cortex-m33-mps2.cmake and arm-cortex-m55-mps3.cmake
cmake -S $T -B $S/m4f -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_M4_FPU=ON \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake \
      -DSTRUCTURES_CATENAE_BUILD=$S/lib-m4f
cmake --build $S/m4f -j2
python3 docs/sketches/partitioned_fir/count.py m4f $S/m4f --plugin $S/plugin/libinsncount.so \
        --out $T/counts_m4f.json
python3 docs/sketches/partitioned_fir/count.py host $S/host --only 0s5 --out $T/counts_host.json
python3 $T/table.py
```

## What a hop costs

Float, two channels in and out, the worst callback of 64 frames over P0's worst at rest: **at rest /
a step in every hop / a fade in every hop** (`table.py m4f`). Two paths are each channel's own. The
sums over the callbacks give the same ratios within 0.02, and are `table.py`'s second table.

| M4F, Hop 128 | 0.5 s, 2 paths | 0.5 s, 4 paths | 2 s, 4 paths |
|---|---|---|---|
| P0, instructions | 1,111,818 | 2,189,428 | 8,632,196 |
| P0 | 1.00 / 1.00 / 1.99 | 1.00 / 1.00 / 1.99 | 1.00 |
| A | 1.00 / 1.00 / 1.98 | 1.00 / 1.00 / 1.99 | 1.00 |
| B, samples | 1.00 / 1.98 / 2.97 | 1.00 / 1.99 / 2.98 | 1.00 |
| B, bins | 1.00 / 1.97 / 2.96 | 1.00 / 1.98 / 2.98 | 1.00 |
| C, M 3 | 0.71 / 0.71 / 1.39 | 0.69 / 0.69 / 1.36 | 0.67 |
| S1, M 4 | 0.56 / 2.02 / 2.55 | 0.54 / 2.01 / 2.54 | 0.52 |
| S1, M 8 | 0.34 / 2.04 / 2.35 | 0.32 / 2.01 / 2.32 | 0.28 |
| S1, M 16 | 0.27 / 2.19 / 2.43 | 0.24 / 2.07 / 2.29 | 0.16 |

| M4F, Hop 512 | 0.5 s, 2 paths | 0.5 s, 4 paths | 2 s, 4 paths |
|---|---|---|---|
| P0, instructions | 1,229,820 | 2,293,424 | 8,675,084 |
| P0 | 1.00 / 1.00 / 1.94 | 1.00 / 1.00 / 1.97 | 1.00 |
| A | 1.00 / 1.00 / 1.94 | 1.00 / 1.00 / 1.97 | 1.00 |
| B, samples | 1.00 / 1.93 / 2.88 | 1.00 / 1.96 / 2.93 | 1.00 |
| B, bins | 1.01 / 1.87 / 2.82 | 1.00 / 1.93 / 2.90 | 1.00 |
| C, M 3 | 0.88 / 0.88 / 1.61 | 0.79 / 0.79 / 1.49 | 0.70 |
| S1, M 4 | 0.66 / 1.95 / 2.51 | 0.60 / 1.94 / 2.49 | 0.54 |
| S1, M 8 | 0.53 / 2.02 / 2.44 | 0.45 / 1.94 / 2.33 | 0.31 |
| S1, M 16 | 0.61 / 2.46 / 2.94 | 0.51 / 2.10 / 2.54 | 0.23 |

At Hop 512 the 64 callbacks are 8 hops, half the turns of S1's groups at M 16. Over 32 hops its
worst callback at rest is 748,636 with two paths, which is the 0.61 (`table.py`'s last lines; the 64
callbacks give 0.60), and 1,180,958 with four, 0.51 either way. The step's and the fade's cells are
of the 64 callbacks.

The M33's and the M55's ratios are these within 0.02 (`table.py m33 m55`). The host's, by callgrind:

| Host | 128, 0.5 s, 2 paths | 128, 0.5 s, 4 paths | 512, 0.5 s, 2 paths | 512, 0.5 s, 4 paths |
|---|---|---|---|---|
| P0, instructions | 972,744 | 1,906,742 | 1,110,576 | 2,029,910 |
| C, M 3 | 0.72 / 0.72 / 1.41 | 0.69 / 0.69 / 1.37 | 0.94 / 0.94 / 1.70 | 0.82 / 0.82 / 1.54 |
| S1, M 8 | 0.35 / 2.06 / 2.38 | 0.32 / 2.02 / 2.33 | 0.57 / 2.09 / 2.53 | 0.48 / 1.98 / 2.39 |
| S1, M 16 | 0.29 / 2.27 / 2.52 | 0.25 / 2.11 / 2.34 | 0.65 / 2.71 / 3.21 | 0.54 / 2.24 / 2.70 |

Shorter responses, and C at two more lengths of its partition: the worst callback at rest over P0's,
on the M4F (`table.py m4f`'s third table; `table.py m55` has the M55's, which are these within
0.04). Below 0.2 s a response is few partitions of three hops, and the transforms, which C has at
twice P0's length and S1 at two levels, weigh more.

| | | 128, 2 paths | 128, 4 paths | 512, 2 paths | 512, 4 paths |
|---|---|---|---|---|---|
| 0.5 s | P0 | 1,111,818 | 2,189,428 | 1,229,820 | 2,293,424 |
| 0.5 s | C, M 2 | 0.80 | 0.77 | 0.97 | 0.87 |
| 0.5 s | C, M 3 | 0.71 | 0.69 | 0.88 | 0.79 |
| 0.5 s | C, M 7 | 0.69 | 0.63 | 1.14 | 0.89 |
| 0.5 s | S1, M 8 | 0.34 | 0.32 | 0.53 | 0.45 |
| 0.2 s | P0 | 464,102 | 893,996 | 596,180 | 1,026,144 |
| 0.2 s | C, M 2 | 0.88 | 0.82 | 1.20 | 1.03 |
| 0.2 s | C, M 3 | 0.77 | 0.72 | 1.13 | 0.96 |
| 0.2 s | S1, M 8 | 0.45 | 0.40 | 0.86 | 0.74 |
| 0.1 s | P0 | 252,018 | 469,828 | 392,510 | 618,804 |
| 0.1 s | C, M 2 | 0.97 | 0.87 | 1.39 | 1.16 |
| 0.1 s | C, M 3 | 0.88 | 0.79 | 1.37 | 1.16 |
| 0.1 s | S1, M 8 | 0.59 | 0.51 | 1.19 | 1.08 |
| 0.04 s | P0 | 120,182 | 206,156 | 256,730 | 347,244 |
| 0.04 s | C, M 2 | 1.26 | 1.06 | 1.73 | 1.47 |
| 0.04 s | C, M 3 | 1.09 | 0.91 | 1.74 | 1.55 |
| 0.04 s | S1, M 8 | 0.94 | 0.80 | 1.24 | 1.18 |

C at M 2 takes a segment of 3 Hop, one of the lengths the library's own engines take and a back end
does not; at M 3 and 7 it is a power of two where the hop is.

P0's four-path rows at rest have the first sketch's checksums (`0a0d6e0160c4d4e0` at Hop 128,
`c6cc769b671fa2f0` at 512) and its M4F worst callbacks within 0.11 %; each row's checksum is the
same on every key it was counted on. An instruction count shows no cache miss and no wait of an
external memory: A writes its ring in every term, and C and S1 keep twice P0's ring.

## Memory

Bytes in float, two in and two out, 0.5 s, four paths (`structures_check 7`, on the host, whose
pointers are 8 bytes; it has 2 s and two paths too); in brackets over P0's. An exchange needs a
second table, the last column.

| | Hop | Ring | Table | Ring and table | Ring and 2 tables | State | Workspace |
|---|---|---|---|---|---|---|---|
| P0 | 128 | 388,032 | 776,064 | 1,164,096 | 1,940,160 | 2,104 | 1,032 |
| A; B, samples | 128 | 388,032 | 776,064 | 1,164,096 (1.00) | 1,940,160 (1.00) | 2,112 | 1,032 |
| B, bins | 128 | 388,032 | 776,064 | 1,164,096 (1.00) | 1,940,160 (1.00) | 3,152 | 1,032 |
| C, M 3 | 128 | 768,944 | 518,112 | 1,287,056 (1.11) | 1,805,168 (0.93) | 4,160 | 2,056 |
| S1, M 8 | 128 | 809,088 | 1,548,000 | 2,357,088 (2.02) | 3,905,088 (2.01) | 2,112 | 2,176 |
| S1, M 16 | 128 | 825,600 | 1,514,976 | 2,340,576 (2.01) | 3,855,552 (1.99) | 2,112 | 2,304 |
| P0 | 512 | 385,776 | 771,552 | 1,157,328 | 1,928,880 | 8,248 | 4,104 |
| A; B, samples | 512 | 385,776 | 771,552 | 1,157,328 (1.00) | 1,928,880 (1.00) | 8,256 | 4,104 |
| B, bins | 512 | 385,776 | 771,552 | 1,157,328 (1.00) | 1,928,880 (1.00) | 12,368 | 4,104 |
| C, M 3 | 512 | 754,400 | 524,800 | 1,279,200 (1.11) | 1,804,000 (0.94) | 16,448 | 8,200 |
| S1, M 8 | 512 | 853,632 | 1,428,192 | 2,281,824 (1.97) | 3,710,016 (1.92) | 8,256 | 8,320 |
| S1, M 16 | 512 | 919,296 | 1,296,864 | 2,216,160 (1.91) | 3,513,024 (1.82) | 8,256 | 8,448 |

With two paths C is 1.32 with one table and 1.11 with two, S1 2.03 to 2.04 and 1.91 to 2.03. S1's
designer takes one partition's spectrum as scratch; the others none. A stage that fades holds 16 to
32 bytes more of state, and B in bins one spectrum an input more of ring. A's ring follows its
outputs, the others' their inputs.

## An exchange

`structures_check 2` and `3`: 2 by 2 at Hop 64, designs of 0 to 26 hops that grow, shrink and have
no path, twelve sets at hops' first frames and inside hops, some in successive hops, in float and
double. Every other table is filled with NaN as soon as `settled()` is true.

- **P0, B in both forms, C at M 1, 2, 3 and 7, S1 at M 4, 8 and 16: 0 of 17,920 values differ by a
  bit** from the stage that ran the new design alone, from the first frame of the hop that takes it
  up; faded, from the two such stages' outputs faded by P0's formula.
- **A gives its own formula**: each hop of input through the design that hop began with, within
  -134.8 dB in float and -311.9 in double of the direct sum; faded, within -135.2 and -311.4. A
  design set inside a hop is not heard by the rest of that hop. From 512 taps to 512 others at Hop
  64 the output is the new design's to 1e-5 from frame 511 of the exchange on, and in bits from 8
  hops on; faded, from 565 and 9. By the formula a fade ends at frame 574: its last ramped frame of
  input, the hop's 63rd, is heard for 512.
- `settled()` turned true within as many calls in every structure, a hop's for a step, two for a
  fade.

How large the change is, `structures_check 4`: responses of 24,000 taps falling 60 dB, 10 unlike
pairs by 3 exchanges, in double, the output less the old response's own, dB re that. The first frame
is the exchange's; *later* is the largest step at a later hop's first frame, the tone's own movement
with it. *The same direct sound in both* is the first two columns again, for such pairs. *Level* is
white noise in the middle half of the exchange's hop, good to about 0.2 dB.

| Hop 128 | First frame: tone; pink noise | Later, tone | The same direct sound in both | Level |
|---|---|---|---|---|
| P0, step | 3.7; 2.3 | -26.5 | -0.6; -0.8, later -30.9 | 0.2 |
| A, step | -24.9; -26.8 | -24.7 | none; none, later -29.0 | -0.2 |
| P0, fade | -38.4; -39.9 | -26.5 | -42.8; -42.9, later -30.9 | -2.8 |
| A, fade | -67.0; -69.0 | -26.5 | none; none, later -30.8 | -0.2 |

At Hop 512 the steps are within 1.1 dB of these and the fades' first frames 11 to 13 dB lower. B, C
and S1 give P0's output, and so its rows.

## The rest of what was checked

- **The arithmetic** (section 1). 3 by 2 with paths of 40 Hop + 17 taps, none, Hop/2 - 3, 2 Hop +
  Hop/3, Hop and 5 Hop, at Hop 64 and 256, against the sum made directly in long double: the largest
  error re the peak is -131.1 to -134.6 dB in float and -307.9 to -309.3 in double, P0's -132.6 and
  -133.9, -308.7 and -308.4. No bit moves in calls of 1, 7, 64, Hop, Hop + 1 and 3 Hop frames and
  three random runs. `strided<1>` is P0 bit for bit.
- **The generic harness** (section 8) passes over each bare (`float` stepping, mono and 2 by 2;
  `double` fading, 2 by 2), and behind a `gain` and inside `steady` (`float`, 2 by 2, stepping).
- **Silence** (section 5, one path of 20 hops at Hop 64). P0, A, B and C end in exact zeros
  within the tail they state. C at M 3 and 7 rings one hop past the response's end, to frame 1,344.
  S1 rings on past the response's own end, 1,280 frames, at -184 to -204
  dB re the peak, to 1,664, 1,984 and 3,008 frames at M 4, 8 and 16: what its second transforms
  round where the true sum is zero. After a set to a design of 2 hops where the input ends, A still
  rings 1,280 frames, so the tail it states is its ring's (2,623 frames) and not its design's.
- **One NaN** spoils 21 hops of P0, A and B, 22 of C at M 3, and 28, 32 and 48 of S1 at M 4, 8, 16.
  A design of 40 hops set 40 hops after it reads it again, and spoils 1 hop more in P0 and B, 3 in
  C, 8 to 16 in S1 and none in A. A shorter one set 5 hops after it ends it at once in all but A
  (and C at M 7).
- **A reset** inside a hop, over a spoiled state, leaves a fresh state's bits. A's leaves its ring
  as it is, since a slot is overwritten by its first term; the others' clear theirs.
- **Rounding in float** (section 6, one path of 24,000 taps, RMS re the output). Noise: every
  structure within 1.0 dB of P0's -134.0 and -133.8 (Hop 128, 512). A constant: B's tail in samples
  and A are 4.4 and 3.2 dB worse than P0 in the median of nine responses, B's in bins P0's own, C at
  M 3 4.1 dB worse at Hop 512, S1 up to 6.8 dB worse. After noise falls 80 dB, a response's length
  on: P0 -133.8 and -133.4, C at M 3 -133.8 and -131.5, S1 at M 8 -132.4 and **-125.7**, at M 16
  **-130.5 and -112.6**, since its runs still transform loud hops when the response has left them;
  10,240 frames later (the section's *later*) every one is within 0.2 dB of its figure for noise.
- **The checks can fail**: each of `mutants.sh`'s twelve changes is seen.

## What was found

1. **A costs what P0 costs and takes its memory, and is the one that is not exact at a step.** Its
   step is free, its first frame some 30 dB under P0's step for unlike responses, and its fade's
   level hardly dips; the old response rings out, a set to nothing silences only what comes after,
   and the tail is the ring's.
2. **B is P0 with a dearer exchange.** At rest it is the same count; an exact step costs 1.8 to 2.0
   hops and a fade 2.8 to 3.0. Kept as bins its tail takes no more inverses, but a fade then needs
   one spectrum more an input, or a second tail an output.
3. **C at M 3 is cheaper at 0.5 s and 2 s, at both hops, and dearer for a short response at a long
   hop**: 0.67 to 0.88 of P0 on the boards at 0.5 s and 2 s (0.94 on the host at the worst), and at
   Hop 512 1.13 at 0.2 s with a path a channel and 1.74 at 0.04 s, its transforms being twice P0's
   length. It is exact at a step for nothing, for a ring twice as long and a table two thirds as
   large. No one M is best: M 7 is a little cheaper at Hop 128 and dearer at 512, and M 2 gains less
   for less memory.
4. **S1 is cheapest at rest, 0.16 to 0.69 of P0**, at twice the memory, and its exact step costs 1.9
   to 2.5 hops of P0's (2.7 on the host at M 16, Hop 512), so the worst call that a host has to plan
   for is twice P0's: near P0's fade, from 0.03 of a hop under it to 0.52 over it (M 16, Hop 512,
   two paths). M 8 is the better length at 0.5 s and Hop 512, 16 at the others. A path more shares
   the second transform of its input.
5. **S1 needs its bounds read again**: the tail, a NaN's reach and the error after a loud passage
   all grow with 2 M hops, and none is P0's.
6. B, S1 and a faded stage hold outputs made by a table: one rewritten in place under the same view,
   with no design set between, goes unseen, as in the third sketch.

## Not done

- The shorter responses and C's other lengths on the M33 and the host, or with a design set.
- What is under *Not built*, and S1's exchange a group at a time over M - 1 hops, which is cheap and
  not exact until it ends.
- Hexagon, any time in seconds, cache misses, and any vectorized kernel: every kernel here is
  scalar, on the M55 too.
- The designers' cost, what C's and S1's designer refuses, and `from_table`.
- Fixed point. A chain's flush beyond the generic tests. Nobody has listened.
- A designer in double for C's and S1's tables: both are made in the stage's own type. The counted
  rows of P0, A and B are over the double designer's tables, which the counts do not include.
- The sanitizers over sections 4 and 6, and with Clang, which has no runtime for them on this
  machine.
