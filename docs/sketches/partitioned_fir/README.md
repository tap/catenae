<!-- Copyright 2026 Timothy Place -->

# The partitioned convolution sketch

Throwaway evidence for the design issue 131 asks for, as `docs/sketches/taps/` is for
`docs/design/taps.md`: nothing in the library builds on it, and nothing is copied from it unread.
It goes when the design's last pull request lands.

The files at this level are the first stage. What followed stands in directories of its own, each with
a README:

| Directory | What it is |
|---|---|
| `second/`, `third/` | The stage revised by what the first found, then a design taken up at a hop's first frame. |
| `exchange/`, `together/` | The first exchange, alone and with the second stage. |
| `check/` | An independent check of `second/`, `exchange/` and `together/`. |
| `audit/` | The lead's checks of the audit of the draft design, which was written from the above. |
| `structures/` | Four other structures beside the draft's; the maintainer chose C at M 3. |
| `fourth/`, `exchange4/`, `together4/` | The chosen structure, the exchange as answered, and the two together: what the revised design is written from. |

At this level it is a uniformly partitioned overlap-save convolution, a partition a hop, written as an
author outside the library writes a stage
(`docs/contracts/outside.md`), over the public surface alone, at `bec33a0` (with a
commit that changes `PLAN.md` and `CLAUDE.md` only). Its job is to print each number a design
would quote from the host, and to say where the working design could not be built as worded. The
counts on the cores are a second program's, `pfir_main.cpp`, written against the stage's
signatures: their records are `counts_<key>.json`, and `table.py` prints the tables a design
quotes from them. They are instructions and nothing else: no clock is assumed, and no multiple of
real time is printed.

| File | What it is |
|---|---|
| `partitioned_fir_sketch.h` | `sketch::partitioned_fir<S, In, Out, Hop, Variant>` in `float` and `double`: an FIR from each of `In` channels to each of `Out`, each path's response of any length, the count of partitions in no type. Its design, `sketch::partitioned_fir_design<S, In, Out, Hop>`, is a view of a table in the caller's storage (a pointer, each path's count, `most_partitions`), made by `from_spec()` in double or by `from_table()`; `sketch::sized_table_view<T>` is the view of run-time length it is made from. The history of input spectra is a backing. `sketch::variant<Spread, Order, Ring, First>` holds the sketch's four choices, so each is measured beside the others: where a hop's work falls, the order of the sum, a ring of bins or of scalars, and whether a sum's first term overwrites. |
| `partitioned_fir_kernel.cpp` | The compiled multiply-accumulate, `partitioned_fir_first` (y = h x) and `partitioned_fir_add` (y += h x) over `Hop + 1` bins, in `float` and `double`, over an input spectrum of bins or of scalar pairs; kept scalar under GCC as `src/fft_fir.cpp` keeps its product. Two macros, which only the counted workloads named `_vector` and `_twopass` set, leave GCC to vectorize it: as it is written, or each term over a ring of bins in two loops of 32 bins, the products' parts into two locals and the locals then written or added. |
| `measure.cpp` | What a design quotes from the host, in ten sections, `measure N` running one and `measure` all. Each prints a table and a `PASS` or `FAIL` line; section 6 prints a `FINDING` line besides. Built twice: `measure`, and `measure_san` under the address and undefined-behaviour sanitizers, which prints the same lines and no report. |
| `bound.cpp` | A chain whose stage is given a design of another `most_partitions` between calls, under a handler of its own that prints the failed check's code: what the chain does at each check level. |
| `cast.cpp` | A backing of scalars read as bins through a cast, which the sketch does not do: built with `-Wstrict-aliasing=1`, it prints whether the transform through the cast gives the bits of a transform over bins. |
| `pfir_main.cpp` | The counted workloads, one a binary chosen by compile definitions, in the form of the ratchet's (`bench/icount/`): 4,096 frames in callbacks of `PFIR_CALL` after the ring has filled, each callback between the probe's markers, a checksum of every output value. `PFIR_KIND` chooses the bare stage with every path, four bare mono stages with a copy to four channels ahead and a sum to two behind, `fft_fir_any`, the stage with each channel's own path alone, `steady{stage}` in a chain, `mix` into four `steady`s in `parallel` into `mix`, a new design before every hop with the old design's hop made again over the stage's ring and faded to the new over the hop, or one `from_spec()`. The responses are decaying noise. |
| `count.py` | Counts every workload of a build tree on one key into `counts_<key>.json`: the host by callgrind under `scripts/icount.py`'s pinned environment, a dump after each callback; a board under QEMU with the ratchet's plugin (`tools/qemu_insn_plugin/insn_count.c`), which reports the largest region between the markers and their sum. |
| `table.py` | Prints the tables from the records, instructions alone. |
| `counts_host.json`, `counts_m4f.json`, `counts_m33.json`, `counts_m55.json` | The records: for each workload its callbacks, their sum, the worst and which it was, the checksum, and the bytes the sketch's linker fragment placed. The host's has the first 32 callbacks' counts besides. |
| `pfir_big_an386.ld`, `pfir_big_an505.ld`, `pfir_big_an547.ld` | A linker fragment a board: a table and a ring too large for the data the tree's linker script gives go to RAM the board has and that script does not use (finding 25). |
| `CMakeLists.txt` | Builds the programs with fp contraction off, as the library's battery is built, over the library built from the checkout with its test support; or over a build tree that holds `libcatenae.a` (`-DPFIR_CATENAE_BUILD=`), where only the handler and GoogleTest are compiled again. Cross-compiled, it builds the library alone and the counted workloads, each `catenae_icount_callmax_<name>`, at the compiler's default contraction as the ratchet's are, over the kernel with contraction off; `pfir_verify_xfade`, the host's, checks the faded workload's old hop against a stage that ran that design alone. |

## Reproducing

From the checkout's root. The host's checks, the library built from the checkout at the
`boundary` level (GoogleTest is fetched for the generic harness, or read from sources already on
the machine):

```sh
cmake -S docs/sketches/partitioned_fir -B build-pfir -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 \
      -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$PWD/build/_deps/googletest-src   # or leave it out, to fetch
cmake --build build-pfir -j2 --target measure measure_san bound cast
build-pfir/measure && build-pfir/measure_san        # or: build-pfir/measure 6
for n in 1 2 3; do build-pfir/bound $n; done
build-pfir/cast
```

The same at the `audit` level, where the sketch's own check of the inverse transform's exponent
and the chain's checks of a backing run:

```sh
cmake -S docs/sketches/partitioned_fir -B build-pfir-audit -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 -DCATENAE_CHECKS=audit \
      -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$PWD/build/_deps/googletest-src
cmake --build build-pfir-audit -j2 --target measure measure_san bound
build-pfir-audit/measure && build-pfir-audit/measure_san
for n in 1 2 3; do build-pfir-audit/bound $n; done
```

Over a library already built (`build/` a Release tree of the checkout at `boundary`, by GCC 13),
with GCC and with Clang, whose programs then compile every template of the traits, the chain,
`steady` and the harness themselves:

```sh
cmake -S docs/sketches/partitioned_fir -B build-pfir-gcc -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 -DPFIR_CATENAE_BUILD=$PWD/build
cmake --build build-pfir-gcc -j2 --target measure measure_san bound cast
cmake -S docs/sketches/partitioned_fir -B build-pfir-clang -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=clang++-18 -DCMAKE_C_COMPILER=clang-18 -DPFIR_CATENAE_BUILD=$PWD/build
cmake --build build-pfir-clang -j2 --target measure bound cast
build-pfir-gcc/measure > gcc.txt; build-pfir-clang/measure > clang.txt; diff gcc.txt clang.txt
```

That no name of `catenae::detail` is written:

```sh
grep -c detail docs/sketches/partitioned_fir/*.h docs/sketches/partitioned_fir/*.cpp
```

The counts on the keys. The plugin is the ratchet's, built against QEMU 8.2.2's plugin header as
`.github/workflows/bench.yml` builds it (`qemu-system-arm -h` lists `-plugin` on this machine's
build). The trees are outside the checkout; `$S` is any directory:

```sh
mkdir -p $S/plugin
curl -fsSL -o $S/plugin/qemu-plugin.h \
  https://raw.githubusercontent.com/qemu/qemu/11aa0b1ff115b86160c4d37e7c37e6a6b13b77ea/include/qemu/qemu-plugin.h
echo "c53a2af163e80e3f4bc6c60dbdfc84003db329d757e37cd8a16a77e1d82606ff  $S/plugin/qemu-plugin.h" | sha256sum -c
gcc -shared -fPIC $(pkg-config --cflags glib-2.0) -I$S/plugin -o $S/plugin/libinsncount.so \
    tools/qemu_insn_plugin/insn_count.c

cmake -S docs/sketches/partitioned_fir -B $S/build-host -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 -DPFIR_CATENAE_BUILD=$PWD/build
cmake -S docs/sketches/partitioned_fir -B $S/build-m4f -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake -S docs/sketches/partitioned_fir -B $S/build-m33 -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m33-mps2.cmake
cmake -S docs/sketches/partitioned_fir -B $S/build-m55 -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m55-mps3.cmake
for key in host m4f m33 m55; do cmake --build $S/build-$key -j2; done
$S/build-host/pfir_verify_xfade

for key in m4f m33 m55; do
    python3 docs/sketches/partitioned_fir/count.py $key $S/build-$key --plugin $S/plugin/libinsncount.so \
            --out docs/sketches/partitioned_fir/counts_$key.json --jobs 2
done
python3 docs/sketches/partitioned_fir/count.py host $S/build-host \
        --out docs/sketches/partitioned_fir/counts_host.json --jobs 2
python3 docs/sketches/partitioned_fir/table.py
```

`count.py --only REGEX` counts the workloads whose names match and leaves the record's other rows.
A cross tree builds the library and the 90 workloads, and nothing of the battery, in about three
minutes at `-j2`; the four keys count in about seven minutes together, two workloads at a time.

## Where it was run

Ubuntu 24.04.5 on x86-64 (an Intel Xeon at 2.10 GHz, four cores shared with other work, so no
time is quoted), GCC 13.3.0, Clang 18.1.3, CMake 3.28.3 with Ninja 1.11.1, on 2026-12-23. `measure`
printed the same lines in the four trees above (GCC over the library built from the checkout at
`boundary` and at `audit`, GCC and Clang over the library already built), `measure_san` the same
lines and no report in the three GCC trees, and the `grep` 0 for each file. Clang's sanitizer
program was not linked: this machine has no `libclang_rt.asan` for it.

The counts, the same day: `arm-none-eabi-gcc` 13.2.1 20231009 at `-O3` (the trees above are
Release, the ratchet's build type), QEMU 8.2.2 (Debian 1:8.2.2+ds-0ubuntu1.20) with the plugin
above on `mps2-an386` (the M4F), `mps2-an505` (the M33) and `mps3-an547` (the M55), each from
`scripts/icount.py`'s table of machines; the host's by valgrind 3.22.0 over GCC 13.3.0's `-O3`.
Counted twice over, a board's record is the same numbers; the host's are the same under the pinned
environment.

Not run: Hexagon and the soft-float M4, the ratchet's other two keys, which the count was not
asked for; the CMSIS-DSP and vDSP back ends, where the FFT's accepted lengths and its scratch are
the back end's; MSVC; a spread stage's faded exchange, which the sketch's stage does not have (the
fade is the workload's own, over a stage that does not spread).

## What the sketch found

Numbers to finding 15 are `measure`'s on the host above; the section that prints each is named.
From finding 16 they are `table.py`'s, instructions on the key named, the M4F's where none is.

1. **It is the linear convolution** (section 1). A 3 by 2 matrix whose paths are 12 Hop + 17 taps,
   none, Hop/2 - 3, 2 Hop + Hop/3, Hop and 5 Hop taps, against the sum computed directly in long
   double with compensated sums: the largest error re the reference's peak is -138.2 dB in `float`
   and -312.7 dB in `double` at Hop 64, and -133.8 dB and -308.4 dB at Hop 256, in either order
   of the sum.

2. **At one partition it is `fft_fir`, bit for bit, where a sum's first term overwrites** (section
   2). The designer's table holds `fft_fir_design::from_taps`'s bits. With `first_term::overwrites`
   every output value has `fft_fir`'s bits over noise, silence, negative zeros, noise then silence
   and two impulses. With `first_term::from_zero`, a zeroed frame and every term added, the
   outputs differ in the sign of a zero and in nothing else: a product of a zero spectrum has
   parts that are -0, which `fft_fir` writes and transforms (24 of 1,536 values under silence at
   Hop 64), and adding them to +0 gives +0 (none).

3. **The sum's order as worded cannot be spread with one frame an output, past one input**
   (sections 3 and 5; the header's `static_assert`). The working design's order is one running
   sum over i ascending and, within i, p from P - 1 down to 0. Input 1's older terms are then
   added to a sum that already holds input 0's partition 0, which needs the spectrum of the hop
   still being gathered. The sketch offers two orders. `sum_order::by_input` is the wording, and
   with `Spread` it does not compile unless `In` is 1. `sum_order::older_first`, the default, adds
   every term of p >= 1 (i ascending, p from P - 1 down to 1) and then partition 0's terms (i
   ascending): spread and not spread are then one order, with `Out` frames of partial sums. With
   one input the two are the same order. Over section 3's 2 by 2 they differ in about a third of
   the values (870 of 2,560 at Hop 64 in `float`), at Hop 64 and 256 by at most -137.5 dB re the
   peak in `float` and -310.9 dB in `double`. Not sketched: a frame of partial sums for each input of each output
   (In x Out frames, the sums added at the hop: a third order), and spreading the first input's
   older terms alone under the worded order.

4. **The bits do not depend on how the input is split, and spread is not spread, bit for bit**
   (section 3). In one call and in calls of 1, 7, 64, Hop, Hop + 1 and 3 Hop frames and four
   random runs of sizes with 0 among them, at Hop 64 and 256 in `float` and `double`: every split
   gives the bits of one call, for the work on the completing call, spread over Hop/2 and over
   Hop - 1 frames, a ring of scalars, and the worded order; and the spread stages' bits are the
   unspread stage's. The share is `min(T, ceil(T count / Spread))` of the T older terms once
   `count` frames of the hop are gathered. At Hop 256 in calls of 64, with 14 older terms and 4
   of partition 0: `Spread` 128 sums 7, 7, 0 and then 0 + 4; `Spread` 255 sums 4, 4, 3 and then
   3 + 4. The completing call holds no older term only where `Spread` is at most Hop less the
   caller's call, which the stage does not know: `Spread` is a number someone chooses.

5. **Spread, a new design cannot reach the partial sums, so the state latches the design**
   (section 6). `set_design()` changes the configuration and the sums are in the state. The
   sketch's spread state keeps the table's address and the counts its sums were made with; a call
   that finds another design empties the sums and makes again, on that call, the terms already
   due (at worst every older term, the unspread stage's hop). With it the exchange is exact. It
   costs the state a pointer, In x Out counts and five words, and each call In x Out compares.
   What it does not see is printed as section 6's `FINDING`: a table written again in place and
   its design set again, with no call since another design was set, leaves the old table's
   partial sums in one hop (all 64 of its values differ). A generation in the design, as a table
   design's exchange between threads already has (`mailbox.h`), would close it.

6. **A chain, a name and `steady` take the stage and a backing of `catenae::complex<S>`**
   (sections 4 and 5). Nothing was refused by GCC 13 or Clang 18: the traits publish the backing,
   `reset(state, backing<Stage>(ring))` and `backing<Name>(ring)` bind a `std::vector` of bins,
   `backing_sizes()` gives its count, and `steady{stage}` carries it. `gain | stage` has the bare
   stage's bits over the halved input and the tail's zeros, its latency {0, 0} and its tail
   (P + 1) Hop - 1 frames (575 at 8 partitions and Hop 64). Inside `steady` it is
   frame-synchronous, latency {63, 0}, the bare stage's bits Hop - 1 frames later. `steady` hands
   its stage 64 frames at most a call, so the spread placement spreads inside it.

7. **The generic harness passes** (section 5): `reset_ignores_storage`, `counts_are_exact`,
   `arrival_numbers_hold` (exact) and `splitting_is_bit_exact` over the stage in `float` and
   `double`, mono and 2 by 2, spread, a ring of scalars, the worded order, hops of 12, 20 and 60,
   and the two chains. The harness fills a backing of bins with its byte as it fills one of
   scalars.

8. **A ring of scalars costs a copy a hop; a cast is not sound** (sections 3 and 5, `cast.cpp`).
   `ring_form::scalars` transforms in the workspace and copies Hop + 1 bins an input a hop into a
   backing of `S`, and the kernel reads the pairs through overloads of its own: the same bits.
   Reading a backing of scalars as bins through a cast gives the same bits too under both
   compilers at `-O3`, and a store through `float*` is seen by a read through the bin; but no
   object of the bin's type lives in an array of scalars, so the access is undefined by the
   standard's words, and GCC says so at `-Wstrict-aliasing=1` ("dereferencing type-punned pointer
   might break strict-aliasing rules"; at the level `-Wall` sets it is silent, and Clang is).

9. **A new design applies at once, exactly, and the output steps** (section 6). A design set 60
   frames into a hop, the old of 4, 1, 0 and 2 partitions and the new of 1, 0, 10 and 6: before
   the hop that completes after it every value is the old design's stage's, and from that hop on
   every value is that of a stage that ran the new design from its reset, with no wait for a
   tail, since the history is the ring's and belongs to no design. For two responses of 0.5 s
   under noise falling 3 dB an octave, at each of 655 hop boundaries, re the old output's RMS:
   the new output less the old is +4.00 dB RMS (+15.14 dB at most), where the output itself
   moves -4.79 dB RMS from one frame to the next (+8.04 dB at most). A linear crossfade of one
   hop of 256 frames moves -6.55 dB RMS a frame (+7.50 dB at most), no faster than the output
   does, and its middle quarter stands 3.20 dB under the mean of the two outputs' powers, two
   uncorrelated signals at equal weights. The faded hop costs both sums and two inverse
   transforms an output: 48,316 products of bins against 24,158 at 94 partitions and Hop 256.

10. **Held to the bound by the stage; refused by the chain at the audit level** (section 6,
    `bound.cpp`). The stage reads min(P, bound) partitions of each path, a compare a path a hop:
    a state bound for 3 spectra and then given a design of 7 partitions has the bits of the
    response cut to 3 Hop taps. But `backing_size()` follows the design, and a chain at the audit
    level stops any call whose design's size is not what its state was bound with: `bound 2` (more)
    and `bound 3` (fewer) each print "check 73 failed" there, and at the boundary level each runs.
    So in a chain every design a state is given carries the `most_partitions` it was bound with,
    and the hold is reached by a bare stage or at the boundary level alone.

11. **Memory** (section 7). The design is 16 bytes for one path and 32 for 2 by 2 (a pointer, a
    count a path, `most_partitions`), within 512 bytes to 125 paths. The state is two hops of
    samples a channel and 24 bytes (8,216 bytes at 2 by 2, Hop 512, `float`); spread adds `Out`
    frames of bins and the latch (16,472). The workspace is one frame (4,104). The backing is
    In x `most_partitions` x (Hop + 1) bins and the table In x Out x P x (Hop + 1): for 2 s at
    48 kHz in `float`, one path, 774,000 bytes each at Hop 128 and 771,552 at Hop 512; true
    stereo, 1,543,104 and 3,086,208 at Hop 512; 10 s true stereo in `double` at Hop 512,
    15,398,208 and 30,796,416. The table is laid out by the longest path, so a matrix of one long path and short
    ones stores, and never reads, the long path's size for each.

12. **The lengths past the powers of two work** (sections 5, 7 and 8).
    `fft_accepts_constant<S>(2 Hop)` holds for hops of 96, 160 and 480 in `float` and `double`,
    and the stage runs through `fft_plan<S>::of<2 Hop>()` with no scratch: section 1's matrix is
    within -132.8 dB (`float`) and -308.9 dB (`double`) at Hop 480, and section 3's splits and
    placements give one set of bits. The designer's 2/N is then a division by Hop that rounds,
    where at a power of two it is exact. `fft_fir` refuses these hops, so there is nothing to
    compare with bit for bit.

13. **The designer** (section 9). It refuses a tap that is NaN or infinite (`invalid_argument`)
    and a `most_partitions` below the longest path or a table one bin short (`out_of_range`),
    writing nothing. A bin that does not fit the format can arise in `double` alone (64 taps of
    the largest value overflow the double transform; in `float` a bin is at most the largest tap,
    since a partition has Hop taps and the scale is 1/Hop), and is refused with the table written
    in part. A partition's bins are those of its own Hop taps designed alone, so a response may be
    designed a partition at a time; a response followed by zeros gives its own partitions and
    partitions of zero (two of whose parts are -0); `most_partitions` moves no bit of the table;
    every partition's DC and Nyquist bins are real; `from_table()` over the table gives the same
    design, and makes a constant from a table in ROM. Its cost is one double transform of 2 Hop a
    partition a path: 94 for 0.5 s mono at Hop 256, 15,000 for 10 s true stereo at Hop 128. Its
    workspace is one frame of complex doubles. `partitioned_fir_spec{}` is made: no path, silence,
    a ring of one spectrum a channel.

14. **A value that is not finite spoils whole hops, and stays in the ring** (section 10). A NaN
    or an infinity in input i spoils, of each output o, the P_io + 1 hops from its own on, every
    value of each, and no output that input has no path to. Its two spectra stay in the ring
    while the ring holds them: a design of 2 partitions set to one of 8 after the spoiled hops
    have passed reads them again (hops 6 to 8, and then 10 to 14). Only a reset clears them.

15. **The surface** (the `grep` above). The header, the kernel and the programs name nothing of
    `catenae::detail`. What an author outside had to find or write: a view of run-time length,
    which `table_view<T, N>` is not; `holds_view` for the design and the stage, by hand, as the
    library's own table designs have it; a handler linked by each program itself, since
    `catenae::trap_handler` is an object library whose object does not travel through an
    interface target; and GoogleTest for the generic harness.

16. **A hop is a fixed part and a term a partition a path, and the terms are nearly all of it**
    (the tables "The completing call as a line" and "By that line"). The completing call of the
    stage that does not spread is a line in its terms on every key, through the shortest and the
    longest response and within 0.002 % of the two between. A term, Hop + 1 bins multiplied and
    added, is 22.1 to 22.2 instructions a bin on the M4F and the M33, 21.1 to 21.2 on the M55 and
    19.1 to 19.3 on the host, at either hop and in either stage. The fixed part (the gather, the transforms,
    the interleave) is 16,791 a hop at Hop 128 and 82,145 at Hop 512 for one path on the M4F, 131.2
    and 160.4 an output frame, and 34,221 and 166,234 for true stereo. The sum equals it at 5.9
    partitions a path (Hop 128) and 7.3 (Hop 512) for one path, and at 3.0 and 3.7 for true
    stereo. So at 0.25 s the sum is 94.1 % of the completing call at Hop 128 and 76.8 % at Hop
    512, at 2 s 99.2 % and 96.3 %, and for true stereo 2 s it is 99.6 % and 98.1 %: the worst
    callback is the transforms' only for the shortest response at the longer hop (40.8 % sum at
    0.05 s and Hop 512, one path). An output frame costs, the mean, 4,336.3 at Hop 128 and 1,201.5
    at Hop 512 for one path of 0.5 s, 16,902.3 and 4,316.4 for 2 s, and 67,371.5 and 16,943.7 for
    true stereo 2 s: the hop divides the sum, and a response four times as long at four times the
    hop costs the same sum.

17. **Spreading buys the hop over the callback, less one, and nothing where the callback is half
    the hop** (the tables of the worst callback, "Spread over not spread" and "by the callback's
    frames"). Spread over the hop less a callback, the older terms fall evenly on the callbacks
    before the completing one, which keeps the fixed part and partition 0's terms. Its worst
    callback is then the larger of the two. At Hop 512 in callbacks of 64 the completing call is
    the worst up to 0.5 s for one path (96,035 at each length, against 138,700 to 613,762 not
    spread) and up to 0.25 s for true stereo (216,603, against 392,474 and 1,252,186); past that
    a summing callback is, a seventh of the older terms, and the ratio to the stage that does not
    spread settles near call / (Hop - call): 0.139 at 2 s for one path, 0.140 for true stereo.
    By the callback, true stereo 0.5 s: at Hop 512, 0.094 at 16 and 32 frames (the completing
    call), 0.133 at 64, 0.306 at 128 and 0.907 at 256; at Hop 128, 0.141 at 16, 0.329 at 32 and
    0.985 at 64. At Hop 128 in callbacks of 64 every older term falls on the one other callback,
    so a long response gains nothing (0.999 at 2 s, and 1.001 for true stereo, the share's
    bookkeeping) and only a short one does (0.724 at 0.05 s). The mean a frame rises by at most
    0.8 % on the cores and 1.4 % on the host. Spread and not spread print one checksum in each of
    the 30 pairs on every key.

18. **Four mono stages cost the one stage's sum and twice its fixed part** (the table "Four mono
    stages over the one stage"). Composed, true stereo is four forward and four inverse transforms
    a hop where the one stage has two and two, and four gathers: its fixed part is 69,935 against
    34,221 at Hop 128 and 338,461 against 166,234 at Hop 512, and its term the same. So the mean a
    frame is 1.145 times the one stage's at 0.05 s and 1.004 at 2 s at Hop 128, 1.453 and 1.021
    at Hop 512; and where spreading has made the completing call the worst (Hop 512 to 0.25 s), the
    composed worst callback is 1.82 times the one stage's. The four stages hold four rings where
    the one holds two: 6,172,416 bytes of table and rings against 4,629,312 at 2 s and Hop 512.
    As a chain (`mix` to four channels, `parallel` of two `parallel`s of two `steady`s by the
    caller, `mix` to two; `parallel` refuses a bursting arm and takes two arms) it is 1.027 times
    `steady` of the one stage a frame at Hop 128 and 1.118 at Hop 512, at 0.5 s.

19. **At one partition it costs what `fft_fir_any` costs** (the table "One partition"). 255 taps
    in hops of 256, the same input, the same checksum: a frame is 168.4 against 167.2 mono and
    340.0 against 341.3 for two channels each with its own response, within 0.8 % either way on
    every key, and the worst callback within 0.8 %.

20. **`steady` costs 17 to 40 instructions a frame, and the stage spreads inside it** (the table
    "Inside `steady<>`"). In a chain inside `steady` a frame is 4,360.0 against 4,336.3 bare (one
    path, Hop 128) and 1,224.6 against 1,201.5 (Hop 512), 0.2 % to 2.0 % by the hop and the
    paths. The spread stage's worst callback there is 101,887 against 620,167 at Hop 512 for one
    path and 304,798 against 2,301,111 for true stereo: `steady` hands on the caller's 64 frames,
    so the placement is the bare stage's.

21. **The order of the sum and the ring's form cost nothing to tell apart** (the table "the sum's
    order and the ring's form"). Input by input is within 0.04 % of older partitions first a
    frame on every key, with other bits (finding 3); a ring of scalars, a copy of Hop + 1 bins an
    input a hop, is 0.02 % to 0.36 % more, with the same bits.

22. **Kept scalar, the kernel is nearly all of the M55's cost; vectorized as it is written, its
    bits move there** (the table "the kernel kept scalar"). Every row above is the kernel as
    `src/fft_fir.cpp` keeps its product, scalar under GCC. Left to GCC 13's vectorizer as it is
    written, a frame of true stereo 0.5 s on the M55 is 3,664.2 against 16,357.9 at Hop 128 and
    1,108.1 against 4,291.0 at Hop 512, 0.224 and 0.258 of the scalar kernel's, and the checksum
    is another: the object holds MVE's `VCMUL` and `VCMLA`, whose accumulation is fused. With each
    term in two loops (the products' real and imaginary parts into two locals of 32 bins, then
    written or added) the object's two functions over bins hold neither instruction, the checksum
    is the scalar kernel's, and a frame is 6,367.2 and 1,731.3, 0.389 and 0.403. On the host
    (SSE2) either form is 0.55 to 0.58 with the scalar kernel's checksum. On the M4F and the M33,
    which have no vector unit, the kernel as written counts what the scalar one does (1.000) and
    the two loops cost 1.31 and 1.29 times it. A caution on the checksum: a first form of the two loops left the
    sum's first term a `VCMUL` and a `VCMLA`, and printed the scalar kernel's checksum all the
    same, the first term of a decaying response being its oldest partition's; that no fused
    instruction is left is read from the object (`objdump -d`), not from the checksum.

23. **A faded exchange is two hops in one callback** (the table "An exchange faded over its hop").
    The hop that fades from the old design to the new makes both sums and two inverse transforms
    an output: 1,101,564 against 554,847 for one path of 0.5 s at Hop 128 and 4,505,907 against
    2,292,890 for true stereo at Hop 512, 1.93 to 1.99 times a hop without on every key. The
    workload makes the old hop over the stage's ring, as a stage would (`pfir_verify_xfade`: 0 of
    13,568 values differ from a stage that ran the old design alone), and does not spread: where
    the older terms of both designs would fall, spread, is not sketched. Its four rows are the
    only ones whose checksum differs by key: the fade is the workload's own arithmetic at the
    compiler's default contraction, which the cores fuse.

24. **The designer, in double** (the table "The designer"). One `from_spec()` of one path of 2 s:
    194,685,679 instructions at Hop 128 (750 transforms of 256) and 248,050,491 at Hop 512 (188 of
    1,024) on the M4F, where double is software, the M33 within 0.3 % of it; 10,627,520 and
    12,302,280 on the M55, whose double is hardware, 18.3 and 20.2 times fewer, and the host's
    within 1 % of the M55's. A partition is 259,581 and 1,319,418 on the M4F: 90.0 and 112.3
    hops of the stage running the design, and 5.1 and 5.8 on the M55. The checksum of the table
    is one on the four keys.

25. **What the boards hold** (the table of workloads placed by the fragment). The tree's linker
    scripts give a program 4 MB of data on `mps2-an386` and `mps2-an505` and 2 MB on `mps3-an547`.
    True stereo of 2 s is 4,629,312 bytes of table and ring at Hop 512 (4,644,000 at Hop 128) and
    the four mono stages 6,172,416 (6,192,000), past either; the faded true stereo of 0.5 s, two
    tables, is 1,928,880 and 1,940,160, past the M55's with the rest of the image. Those ten
    workloads (eight on the M4F and M33) keep their tables and rings in a section the
    sketch's fragment places in RAM QEMU's model of the board has and the tree's script leaves
    unused (16 MB at 0x21000000 on an386 and at 0x80000000 on an505; 16 MB of the M55's DDR above
    what the tree's script reads from, at 0x61000000). Every workload was counted on every key; 82
    of 90 (80 on the M55) link with the tree's script as it is.

