<!-- Copyright 2026 Timothy Place -->

# The partitioned convolution sketch, revised

Throwaway evidence for the design issue 131 asks for, as the first sketch beside it
(`../README.md`) is: nothing in the library builds on it, and nothing is copied from it unread. It
goes when the first sketch goes.

It is the first sketch's stage revised by what its two reports found (the first README's findings
3, 5, 9, 11, 13 and 23, and the independent check's fourteen items), as a second header, so that
the first sketch's files stand as they were and the two stages are compared in one program. It is
written over the public surface alone, at `bec33a0`. Each section of `measure2` is a question the
design must answer with a measured number; the findings below continue the first README's
numbering, from 26, and each names the section that prints it. No time is quoted, and no count of
instructions was made: the counts on the cores are the first sketch's, of the first header.

| File | What it is |
|---|---|
| `partitioned_fir_sketch2.h` | `sketch2::partitioned_fir<S, In, Out, Hop, Spread, Exchange>` in `float` and `double`. One order of the sum (the first sketch's `sum_order::older_first` with `first_term::overwrites`, over a ring of bins) and nothing else offered. `Spread` is a count of frames from 0 to `Hop`. `Exchange` is `exchange::step` or `exchange::fade`. Its design, `sketch2::partitioned_fir_design<S, In, Out, Hop>`, is a view of a packed table (a pointer, each path's count, `most_partitions`, the longest count), made by `from_spec()` in the stage's own type, by `from_spec_double()`, the first sketch's designer, or from a table by `from_table()` (checked by bits) or `from_constant_table()` (a constant expression). The stage holds a serial that `set_design()` counts. A seventh template argument, `latch_by::serial_only`, is a measurement's: what the view adds to the serial. The macro `SKETCH2_SHARE_STEPPED` chooses the stepped share. |
| `partitioned_fir_kernel2.cpp` | The compiled arithmetic: the first sketch's `partitioned_fir_first` and `partitioned_fir_add` over a ring of bins, and `partitioned_fir_fade`, one hop's fade, compiled with contraction off for the reason the first sketch's finding 23 gives. |
| `measure2.cpp` | Eight sections, A to H, `measure2 N` (or its letter) running one and `measure2` all. Each prints a table and a `PASS` or `FAIL` line; B and G print a `FINDING` line besides. It compiles the first sketch's header and kernel in beside the revised ones. Built three times: `measure2`; `measure2_stepped`, with the stage's share stepped; and `measure2_san` under the address and undefined-behaviour sanitizers. |
| `unbound.cpp` | A state that is not bound (a backing too short, a state never reset, a count past the hop), under a handler of its own that prints the failed check's code. |
| `warn2.cpp`, `warn_control.cpp`, `warn.sh` | The header with every variant instantiated, and its kernel, under `tools/warnings/gcc.txt` with g++-13 and `tools/warnings/clang.txt` with clang++-18 as errors, at C++17, 20 and 23: the count of diagnostics of each, and of a control the sets must refuse. |
| `arm_stage.cpp`, `arm_designer.cpp`, `arm_sizes.cpp`, `arm.sh` | The Cortex-M4F: the stage's object at `-Os` and `-O2` and what it leaves undefined (`nm -u`), the same for a core with no divide instruction; an image that makes a float design at run time by each designer and runs the float stage, read by `scripts/link_gate.py`; and the bytes and the designer's refusals where a `size_t` is 32 bits, printed under QEMU. |
| `mutants.sh` | Eight copies of the directory with one line of the header or the kernel changed, each built and run on one section, which must print `FAIL`. |
| `CMakeLists.txt` | Builds the programs with fp contraction off over a build tree of the library that holds `libcatenae.a` (`-DPFIR2_CATENAE_BUILD=`, by default the checkout's `build/`); only the handler and GoogleTest are compiled again. The check level is that library's. |

## Reproducing

From the checkout's root, over `build/`, a Release tree of the checkout at `boundary` by GCC 13
(`OUT` any directory outside the checkout):

```sh
cmake -S docs/sketches/partitioned_fir/second -B $OUT/build-gcc -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 -DPFIR2_CATENAE_BUILD=$PWD/build
cmake --build $OUT/build-gcc -j2
$OUT/build-gcc/measure2 > $OUT/measure2.gcc.txt          # or: measure2 5, measure2 E
$OUT/build-gcc/measure2_stepped | cmp - $OUT/measure2.gcc.txt
$OUT/build-gcc/measure2_san | cmp - $OUT/measure2.gcc.txt
for n in 1 2 3; do $OUT/build-gcc/unbound $n; done
```

With Clang (no sanitizer program: this machine has no `libclang_rt.asan`):

```sh
cmake -S docs/sketches/partitioned_fir/second -B $OUT/build-clang -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=clang++-18 -DCMAKE_C_COMPILER=clang-18 -DPFIR2_CATENAE_BUILD=$PWD/build \
      -DPFIR2_SANITIZED=OFF
cmake --build $OUT/build-clang -j2 --target measure2 unbound
$OUT/build-clang/measure2 | diff - $OUT/measure2.gcc.txt
```

At the `audit` level, over a tree of the library built at that level (`AUDIT` its directory, here
the first sketch's `build-audit/catenae`, whose GoogleTest the build tree above supplies):

```sh
cmake -S docs/sketches/partitioned_fir/second -B $OUT/build-audit -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 -DPFIR2_CATENAE_BUILD=$AUDIT \
      -DPFIR2_CATENAE_GENERATED=$AUDIT/generated/include \
      -DPFIR2_GTEST_SOURCE=$PWD/build/_deps/googletest-src -DPFIR2_SANITIZED=OFF
cmake --build $OUT/build-audit -j2 --target measure2 unbound
$OUT/build-audit/measure2 | diff - $OUT/measure2.gcc.txt
for n in 1 2 3; do $OUT/build-audit/unbound $n; done
```

The warning sets, the Cortex-M4F (`M4F` a cross tree of the library for it, here the first
sketch's `build-m4f`, which holds `catenae/libcatenae.a` and `catenae/generated/include`), the
mutants, and that no name of `catenae::detail` is written:

```sh
sh docs/sketches/partitioned_fir/second/warn.sh $PWD $PWD/build $OUT/warn
sh docs/sketches/partitioned_fir/second/arm.sh $PWD $M4F $OUT/arm
sh docs/sketches/partitioned_fir/second/mutants.sh $PWD $PWD/build $OUT/mutants
grep -c detail docs/sketches/partitioned_fir/second/*.h docs/sketches/partitioned_fir/second/*.cpp
```

## Where it was run

Ubuntu 24.04.5 on x86-64 (four cores shared with other work, so no time is quoted), GCC 13.3.0,
Clang 18.1.3, CMake 3.28.3 with Ninja 1.11.1, `arm-none-eabi-g++` 13.2.1 20231009 and QEMU 8.2.2,
on 2026-12-23. `measure2` printed the same lines in the three trees above (GCC and Clang over the
library at `boundary`, GCC over the library at `audit`), `measure2_stepped` the same lines, and
`measure2_san` the same lines and no report; every section passed in each. The `grep` printed 0
for each file.

Not run: any count of instructions (the revised header was not counted on a core: finding 38 is
what its fade and its spread do to a call's terms, in terms and not in instructions); the M33,
the M55, Hexagon and the soft-float M4; the CMSIS-DSP and vDSP back ends, where the transform takes
scratch and the own-type designer's scratch argument is not empty; MSVC; Clang's sanitizers; a
fixed-point format, which the stage does not have.

## What the revision found

### A. The one order of the sum

26. **The revised header has the first header's bits** (section A). The 2 by 2 of the first
    sketch's section 3 (paths of 5 Hop + 9, 3 Hop, Hop/2 and 7 Hop + 1 taps, 20 Hop + 37 frames)
    and section 1's 3 by 2, in `float` and `double` at Hop 64 and 256, in one call and in the ten
    splits: against the first header's `variant<Spread>` in one call, 0 values differ and 0 splits
    differ in each of 32 rows, not spread, spread over Hop/2 and over Hop - 1, and with
    `exchange::fade` while no design is set. Spread over the whole hop, which the first header
    refuses, gives the unspread stage's bits. Every partition's bins in the packed table are the
    first table's, bit for bit (0 of 18 and 0 of 23 partitions differ).

### B. A serial in place of the latch by address

27. **A table written again in place and set again with no call between is exact** (section B).
    The first sketch's FINDING (mono, four partitions, Hop 64, calls of 8; 40 frames into hop 5 a
    design of another table set, the first table rewritten and its design set again): the first
    header leaves 64 values of hop 5 wrong at Spread 1, 32 and 63; the revised header leaves 0, at
    Spread 1, 32, 63 and 64, step and fade. `set_design()` increments a 32-bit serial in the
    configuration; the reset latches it in the state; a call that finds another serial empties the
    spread partial sums and makes again the terms due. Not spread and step, the state holds
    nothing of a design, and there is nothing to latch.

28. **The serial alone does not survive two configurations; with the design's view it does**
    (section B). With the serial alone (`latch_by::serial_only`), a copy of the stage, where the
    copy and the original are each set once more and run the one state in turn, leaves 64 values
    wrong, and so does a stage constructed from another design and given a state another
    configuration reset: both serials read the same. With the view latched beside the serial
    (the table's address and each path's count, as the first sketch latched them), each is 0. The
    FINDING through a chain's `catenae::apply_design<Stage>(chain, design)` is 0 either way, and
    so is the serial wrapping from 2^32 - 1 to 1 across the two sets.

29. **What neither sees** (section B, its FINDING line). A second configuration whose serial and
    view are the first's, constructed over the first table after that table was rewritten, run on
    the first configuration's state: 64 values of one hop. And 2^32 sets between two calls, which
    bring the serial back to the latched value (not looped: the serial's bytes are written where
    the last set would leave it): 64 values. The second needs 2^32 sets with no call between. The
    first is a table rewritten under a state no `set_design()` told. A generation the caller
    writes in the design would close it only where the caller changes the number, which is the
    same discipline as calling `set_design()` on the configuration that runs the state; and a
    caller who forgets the number has the first sketch's FINDING again. By `sizeof` on the host
    the serial costs the configuration 8 bytes at one path (32 against the design's 24) and 8 at
    2 by 2 (40 against 32), and the spread state a latch of 16 and 32 bytes; a generation in the
    design in the serial's place is a design, and so a configuration, of 24 bytes at one path,
    where it lies in the design's padding, and 40 at 2 by 2. Where a pointer is 32 bits the stage is 20 bytes at one path and 32 at 2 by 2
    (`arm.sh`, part 3). The sketch's reading: the serial with the view is enough, and the rule
    that remains is one sentence of the card, that a table is rewritten in place only by a caller
    who then sets its design on the configuration that runs the state.

### C. The share, with no division where it runs

30. **Two forms give the first sketch's counts** (section C). The older terms due once `count`
    frames are gathered, min(T, ceil(T count / Spread)), which the first sketch computed in 64
    bits with a division by a template argument that could be zero. The closed form is
    `whole count + (part count + Spread - 1) / Spread`, `whole` and `part` the quotient and
    remainder of T by Spread, made only where the count of terms changes; every operand fits 32
    bits for a hop to 32,768. The stepped form adds T a frame and subtracts Spread a term. Against
    the 64-bit count: every Spread from 1 to 512, T from 0 to 3,000 and count from 0 to 511,
    786,694,144 triples, the closed form differs in 0 and the stepped in 0; ten Spreads from 513 to
    32,768 with T to 2^31 - 1, 14,135,590 triples sampled, 0 and 0. The stage's own shares are
    `terms_due(count)` in every row of the example, and `measure2_stepped` prints `measure2`'s
    lines.

31. **On the Cortex-M4F neither form reaches a runtime routine; on a core with no divide
    instruction the closed form does at `-Os`** (`arm.sh`, part 1). The stage's object for the
    M4F, at `-Os` and `-O2`, step and fade, Spread 63 and 64, either share: no `__aeabi_uidiv`, no
    `__aeabi_uldivmod`, no `__aeabi_ldivmod`, in 16 objects; what it leaves undefined is the
    kernel's functions, `fft_plan<float>`'s two transforms and its table, `memmove` and `memset`.
    At `-Os` the closed form at Spread 63 is three `udiv` instructions (one in the reset, one where
    a design's share is made, one a call), at `-O2` five `umull` and no divide; the stepped form
    keeps the reset's one. For a core with no divide instruction (a Cortex-A8 stands in: the
    library refuses a Cortex-M0, which has no lock-free 32-bit atomic), the closed form at `-Os`
    and Spread 63 references `__aeabi_uidiv` and `__aeabi_uidivmod`; at Spread 64, at `-O2`, and
    stepped at either, it references none. No object references a 64-bit division.

32. **The proportional rule leaves the completing call the last callback's share** (section C).
    Spread equal to the hop, T count / Hop rounded up, which no one chooses a number for: over the
    first sketch's example (2 by 2, Hop 256 in calls of 64, 14 older terms and 4 of partition 0)
    the calls sum 4, 3, 4 and 3 + 4 terms, where Spread 192, the hop less the callback, sums 5, 5,
    4 and 0 + 4, and Spread 128 sums 7, 7, 0 and 0 + 4. The completing call holds T less
    ceil(T (Hop - call) / Hop) older terms beside partition 0's and the transforms: at Hop 256 and
    T 372, 23 of them in callbacks of 16, 46 in 32, 93 in 64 and 186 in 128. The first sketch's
    finding 17 put the saving at the hop over the callback, less one; the proportional rule gives
    up that last callback's share to save the caller a number.

### D. The packed table

33. **Packed in the order the sum reads, the offsets cost an addition a path and no byte**
    (section D). Each path's partitions are contiguous and ascending, and the paths lie output
    after output, an output's inputs ascending: the order in which a hop's sum, spread or not,
    walks them, so a path's place is the counts already walked, and the designer writes the table
    front to back. By input then output the walk would need every path's place before it starts.
    The output's bits are the first layout's (finding 26; again over the 3 by 2 at Hop 64, 0
    values differ, the first table 5,070 bins and the packed 1,495). The design is a pointer, the
    counts, `most_partitions` and the longest count, held so nothing loops for it. By `sizeof` on
    the host the stage is 32 bytes at 1 by 1, 40 at 2 by 2, 88 at 4 by 4 and 512 at 11 by 11, and
    fits a configuration's 512 bytes to 122 paths; with each path's offset held in the design it
    would be 32, 56, 152 and 992, and fit to 61 paths, 7 by 7 the largest square. Where a pointer
    is 32 bits the stage as built is 20, 32, 80 and 500 bytes and fits to 124 paths (`arm.sh`,
    part 3).

34. **What packing saves** (section D). Nothing where every path is the longest: the first
    README's finding 11 examples are the same bytes (774,000 and 771,552 for one path of 2 s in
    `float`, 3,086,208 for true stereo at Hop 512, 30,796,416 for 10 s true stereo in `double`).
    A 2 by 2 whose cross paths are a tenth of the direct paths' 2 s, `float`, Hop 512: 1,699,056
    bytes against 3,086,208, 1,387,152 saved; at Hop 128, 1,702,800 against 3,096,000. With no
    cross path, half: 1,543,104. A 4 by 4 with 2 s on the diagonal and 0.2 s elsewhere: 4,021,920
    against 12,344,832.

### E. The fade, inside the stage

35. **Exact before, within and after** (section E). `exchange::fade` writes the hop that completes
    after a design is set as old[n] + (new[n] - old[n]) (n + 1) / Hop, the difference, its product
    and the sum each rounded, in the compiled kernel. Over three designs of a 2 by 2, ten
    scenarios and six splits, in `float` and `double`, at Hop 64, 256 and 480, not spread and
    spread over 1, 32, 63, 192, 240 frames and the hop: before the first exchanged hop every value
    is the old design's stage's, after an exchanged hop every value is that of a stage that ran
    the new design from its reset, and within one every value is the formula in the stage's type
    over those two stages' values; 0 values differ in each of 150 cells. On the finding 9 signal,
    a design set at every hop boundary, 0 of 167,680 faded values differ from the formula.

36. **What the scenarios define** (section E). A second design set before the faded hop completes:
    the hop fades from the design that made the last completed hop to the newest, and the design
    between is never heard. A design set with one frame of the hop to come, or with none
    gathered: that hop fades. A second design set once the faded hop is out: the next hop fades
    again. The same design set again, or another set and then the first again within a hop: no
    fade, by the view. A reset during a fade: the configuration's design from rest, the old
    design forgotten (0 of 1,536 values differ from the new design's stage). A table rewritten in
    place and set again is not faded but stepped, exactly (finding 27's fade column): the old
    values are gone.

37. **The state keeps the old design, and says when it is no longer read** (section E). Only the
    state knows which design made its last completed hop, so the view of that design (the
    table's address, the counts, the serial) is in the state, not the configuration:
    `settled(state)` is false from the call that sees a design of another view until the hop
    faded to it is out, and the old table must stand until then; step, it is always true. By
    `sizeof` on the host at 2 by 2 in `float`: the state is 1,048 bytes at Hop 64 and 8,216 at Hop
    512 for step, 40 more for fade; spread, 2,176 and 16,512 for step, and 3,296 and 24,800 for
    fade, a second set of partial sums (Out (Hop + 1) bins), a cursor and a view more. The
    configuration is 40 bytes in each.

38. **Fade with Spread: the call after the design is set makes the new design's terms due at
    once** (section E). The old design's partial sums are kept and finished; the new design's are
    begun on the first call that sees it, with every term already due, and spread from there.
    2 by 2, Hop 256 in calls of 64, the old design 14 older terms and 4 of partition 0, the new 10
    and 4, Spread 128: set after call 1, the calls sum 7, 7 + 10, 0 and 4 + 4 terms; set after
    call 3, 7, 7, 0 and 4 + 14. The worst call is 18 terms at Spread 128 and at 192, and 21 at 256,
    against 32 for a faded hop not spread and 18 for an unfaded hop not spread; an unfaded hop
    spread over 128 frames has 7 at worst (section C). So an exchange gives back most of what the spread
    bought, on one call. Beginning the new design's sums at the next hop's first frame instead
    would spread them, and delay the fade by up to a hop: not built.

39. **The level of the fade** (section E). The finding 9 signal (mono, Hop 256, `float`, responses
    of 0.5 s under noise falling 3 dB an octave, 654 exchanges, dB re the old output's RMS). Two
    uncorrelated responses: the step is +4.00 dB RMS (+15.14 dB at most) at the first frame, the
    output itself moving -4.79 dB RMS a frame (+8.04 at most); the linear fade moves -6.55 dB RMS
    a frame (+7.46 at most) and an equal-power pair (cos and sin of a quarter turn, computed in
    the test) -4.80 dB RMS (+8.23 at most). The hop's middle quarter, re the mean of the two
    outputs' powers there: linear -3.02 dB, equal-power -0.10 dB. The second response the first
    with 1 % of noise added: the step is -40.17 dB RMS; linear -0.00 dB, equal-power +2.95 dB.
    The second the first times 1.1: the step -20.34 dB RMS; linear -0.01 dB, equal-power +2.95 dB.
    The same taps in another table: linear 0.00 dB, equal-power +2.95 dB. A linear fade dips 3 dB
    between unlike responses and is level between like ones; an equal-power fade is the reverse,
    and a host that turns a room's size by a little hears its 3 dB rise at every exchange.

40. **At weight 1 the formula is not the new sample** (section E). The faded hop's last frame is
    old + (new - old), which rounds: for the uncorrelated pair 154 of 654 last frames are not the
    new output's bits, by 256 units of the last place at most; for the like pairs 0. Written as
    old (1 - w) + new w the last frame would be exact, and a fade of an output to itself would
    not be that output in 5,348 of 167,424 values. The formula as built is exact where the two
    are the same and one rounding off at the hop's end; the hop after is the new design's bits
    either way.

### F. A designer in the stage's own type

41. **The own-type designer's table differs from the double designer's in most values and in no
    accuracy the output shows** (section F). `from_spec()` writes each partition's Hop taps into
    its place in the table, transforms them there with `fft_plan<S>` and divides by Hop in S: no
    workspace but the transform's scratch, none on the own engines. In `double` its table is the
    double designer's, bit for bit (0 of 2,990 and 0 of 11,822 values). In `float`, over finding
    1's 3 by 2: 2,043 of 2,990 values differ at Hop 64 and 8,699 of 11,822 at Hop 256, the largest
    difference -139.0 and -134.1 dB re the table's largest value; the stage's output against the
    linear convolution in long double is -136.4 dB re the peak with the own table and -138.2 with
    the double designer's at Hop 64, -132.5 and -133.8 at Hop 256, -132.8 and -132.8 at Hop 480.
    Over one path of 2 s at 48 kHz (1,500 frames compared): a response falling 60 dB, -130.5 and
    -130.0 dB at Hop 64, -131.6 and -131.8 at Hop 256, -132.5 and -133.7 at Hop 1024; uniform
    taps, -122.6 and -123.7 at Hop 64, -128.0 and -127.9 at Hop 256.

42. **At one partition it is `fft_fir` bit for bit only with the double designer's table**
    (section F). `fft_fir_design::from_taps` makes its table in double. With
    `from_spec_double()`, 0 of 130 and 0 of 514 table values differ from it and 0 output values
    differ from `catenae::fft_fir`'s, in `float` and `double` at Hop 64 and 256. With the own-type
    table in `float`, 82 of 130 and 375 of 514 table values differ, and 1,173 of 1,536 and 5,013 of
    6,144 output values, by -135.7 and -133.0 dB re the peak at most; in `double` 0.

43. **The own-type designer refuses taps the double designer makes** (section F). 64 taps of
    `float`'s largest value overflow the float transform's sums: `out_of_range`, the table written
    in part; the double designer makes the design. 64 taps of a 64th of that value are made.

44. **A float design made at run time links no software double** (`arm.sh`, part 2). A Cortex-M4F
    image that makes a design by `from_spec()` and runs the float stage (fade, spread): no
    `__aeabi_` routine at all, `scripts/link_gate.py` passes it, 23,168 bytes of text. The same
    image with `from_spec_double()`: `__aeabi_d2f`, `dadd`, `ddiv`, `dmul`, `drsub`, `dsub`,
    `f2d`, `i2d`, `l2d`, `ui2d` and `ul2d`, the gate refuses it on 21 symbols, 38,844 bytes of
    text. Each ran under QEMU and returned 0.

### G. The zero-latency composition

45. **The public surface composes it** (section G). The response's first Hop - 1 taps in
    `catenae::fir<S, 1, Hop - 1, fir_phase::any>` from a table of run-time taps
    (`fir_design::from_table(taps, {0, 0})`), the rest, from tap Hop - 1 on, in
    `steady{partitioned stage}`, whose Hop - 1 frames place it; summed in one chain,
    `mix<S, 1, 2> | parallel<fir, steady, align::by_caller> | mix<S, 2, 1>`, the backing bound
    through the chain, or by hand, the two run by the caller over the same input and added. The
    default `parallel` asks each arm for an exact latency, which neither has (read in
    `parallel.h`, not compiled here); `align::by_caller` takes them. Against the linear convolution of the whole response at latency 0, in long double: at
    12 Hop + 17 taps, -139.4 dB re the peak in `float` at Hop 64 and -133.8 at Hop 256, -315.9 (by
    hand) and -312.2 in `double`; at 0.5 s, -133.8 and -133.3 in `float`, -310.0 (by hand) and
    -308.6 in `double`. The chain and the sum by hand give the same bits (0 values differ). A
    response of Hop - 1 taps or fewer runs with a design of no partition.

46. **In `double` at Hop 64 the chain is refused** (section G, its FINDING line).
    `fir<double, 1, 63, any>` holds its taps by value while its design fits 512 bytes, and is 512;
    the `parallel` that holds it and `steady{stage}` is 544, past a configuration's 512, and the
    chain does not form (`stage_traits.h`, "a stage's configuration is at most 512 bytes"). In
    `float` at Hop 64 the FIR is 260 bytes and the parallel 296; at Hop 256 in either format the
    FIR views its table, 16 bytes, and the parallel is 48. Nothing in the public surface makes
    `fir_design` view a table it would hold by value. By hand it runs.

47. **The chain states a latency of Hop - 1 with a deviation of Hop - 1** (section G). A parallel
    aligned by the caller states the later arm's nominal latency and a deviation that reaches the
    earlier one: {63, 63} and {255, 255}, where the composition's response is the whole response
    at latency 0. A stage that held the two arms itself could state {0, 0}.

### H. Housekeeping

48. **The independent check's items, as built** (section H, `unbound.cpp`, `warn.sh`, `arm.sh`).
    The reset is `st = state{}`. The audit level checks that the state is bound, that its count is
    below the hop and its newest slot below the bound, that the output holds what the call writes,
    that the inverse's exponent is 1, and the cursor's bounds: a backing one bin short of a
    spectrum, a state never reset and a count written past the hop each reach the handler with
    code 65, `check::invariant`; at `boundary` the reset returns a state bound for 0 spectra and
    nothing is checked. No 64-bit division is linked (finding 31). `catenae::narrow` stands where
    an integer narrows. `from_table()` asks whether a value is finite and whether a bin's
    imaginary part is zero by the value's bits (`catenae/ieee_fields.h`), with no equality of
    floating point. The table's and the ring's sizes saturate: computed in 32 bits, four paths of
    2,100,000 partitions at Hop 512 give 4,294,967,295 where the product wraps to 14,232,704, and
    66,076,420 partitions at Hop 64 and a ring for 33,038,210 give 4,294,967,295 where the product
    wraps to 4; on the Cortex-M4F under QEMU `from_spec()` makes a design at `most_partitions`
    33,038,209 and refuses 33,038,210 and 4,294,967,295, `out_of_range`. The longest count is held
    in the design. `partitioned_fir_spec{}` is made: no partition, silence, a ring of one spectrum
    a channel. The generic harness passes over twelve stages and chains, fade and spread among
    them.

49. **Under the warning sets, 0 diagnostics** (`warn.sh`). The header with ten stages
    instantiated, every member of each, the two designs, the view, the spec and the templates that
    are members' own, and the kernel: 0 diagnostics with g++-13 under `tools/warnings/gcc.txt` and
    0 with clang++-18 under `tools/warnings/clang.txt`, `-Werror`, at C++17, 20 and 23. The
    control, a file with an equality of floating point, a cast in the old style and a narrowing
    conversion, gets 3 from each compiler at each standard.

50. **A table checked by its bits is not a constant in C++17** (section H). Reading a value's
    bits is `std::memcpy`, so `from_table()` is not `constexpr`; a table in ROM is made a constant
    design by `from_constant_table()`, which checks by comparisons, none an equality
    (`h <= max && h >= -max`, `!(v < 0) && !(v > 0)`), as the library's table designs do. The two
    give the same design over a table `from_spec()` wrote.

51. **The sections fail when the stage is wrong** (`mutants.sh`). Eight mutants, one line each:
    the fade's weight n / Hop (E); the step latch by the view alone (B); the share rounded down
    (C); an output's place in the packed table not accumulated (A); the faded-to design not taken
    as the one that made the hop (E); a fade's same view set again keeping its spread sums (B); a
    second design before the faded hop keeping the first's sums (E); a spread term's spectrum one
    hop older (A). Each prints `FAIL` for its section.

## What the revision did not do

It did not count instructions, so what the fade, the serial's compare and the packed table's walk
cost a callback on a core is not measured; the first sketch's counts are of the first header. It
has no fixed-point format. Its fade is linear and of one hop, and no other length or law is
offered. A fade that begins at the next hop's first frame, so that the new design's sums are
spread (finding 38), is not built. The generation in the design (finding 29) is counted in bytes
and not built. The composition of finding 45 is not a stage: it is a chain, or two runs.

## The counts on the keys

Added after the sections above were written, by a second pass over the same header, whose
behaviour it does not change. Where the text above says that no count of instructions was made
(its opening, "Not run", and "What the revision did not do"), that was so when it was written;
this section is the count. The method is the first sketch's exactly (`../README.md`, "The counts
on the keys"): every callback runs inside `catenae_host_counted()` between the ratchet's markers,
the host is counted by callgrind under `scripts/icount.py`'s pinned environment, the Cortex-M4F,
M33 and M55 under `qemu-system-arm` with the ratchet's plugin, and the first sketch's `count.py`
is used as it is, by argument. Instructions only: no time, and no multiple of real time.

| File | What it is |
|---|---|
| `pfir2_main.cpp` | The counted workload: the first sketch's `pfir_main.cpp` over the revised stage. `float`, callbacks of 64 frames, 4,096 frames counted after the ring has filled, a checksum of every output value; the noise, the two responses of decaying noise and the paths' order are the first sketch's. Compile definitions choose the hop, the taps, the channels, `Spread`, the exchange, the callback of each counted hop before which the other design is set (the `set_design()` itself is outside the count), the designer, and a workload that counts one `from_spec()` instead. With `PFIR2_VERIFY`, on the host, it compares every counted value, bit for bit, with two stages not spread that each ran one design alone (a faded hop against `before + (after - before) w`, `w = (n + 1) / Hop` in `float`). |
| `CMakeLists.txt` (its second half) | `pfir2_workload()`, the 126 counted workloads (`catenae_icount_callmax_<shape>_<hop>_<length><variant>`), the kernel as an object library, and 44 `pfir2_verify_*` host programs at 2,400 taps (target `pfir2_verify`). A workload whose tables and ring pass a board's data is placed by the first sketch's linker fragment (`../pfir_big_*.ld`). The first half, the revision's programs, is as it was but for a guard that leaves the host's programs out of a cross tree: `measure2` built in the tree that holds the workloads prints the revision's record, byte for byte. |
| `table2.py` | Prints Tables 1 to 6 from `counts_<key>.json` here and the first sketch's `../counts_<key>.json`; `table2.py summary [KEY ...]` prints one key as a table, a workload a row and a shape a column. Every number in the findings below is a line of its output. |
| `fused.sh` | Reads a cross tree's images with `objdump` and prints each function that holds a fused multiply-add. |
| `counts_host.json`, `counts_m4f.json`, `counts_m33.json`, `counts_m55.json` | `count.py`'s records, 126 workloads a key. |

The variants: none (step, not spread); `_spread` (`Spread` = Hop less the callback's 64 frames);
`_prop` (`Spread` = Hop, the proportional rule of finding 32); `_fade`, `_fade_spread`,
`_fade_prop` (`exchange::fade` and no design set); `_step_set1`, `_fade_set1` (not spread, the
other design set before the first callback of every counted hop, so every hop is exchanged);
`_step_spread_set1`, `_fade_spread_set1`, `_fade_prop_set1` (the same, spread);
`_step_spread_setlast`, `_fade_spread_setlast`, `_fade_prop_setlast` (set before the callback that
completes the hop); `_step_spread_set4`, `_fade_spread_set4` (Hop 512 alone: set before callback 4
of the hop's 8). And `design_own_<hop>_2s`, `design_double_<hop>_2s` (one `from_spec()` or
`from_spec_double()` of one path of 96,000 taps) and `mono_<hop>_0s5_own` (the stage over the
own-type designer's table).

### Reproducing the counts

From the checkout's root. `$P` holds the first sketch's cross trees of the library and the plugin
(`../README.md` builds them: `$P/build-m4f/catenae`, `$P/build-m33/catenae`,
`$P/build-m55/catenae`, `$P/plugin/libinsncount.so`); `$S` is any directory outside the checkout:

```sh
D=docs/sketches/partitioned_fir
cmake -S $D/second -B $S/build-host -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 -DPFIR2_CATENAE_BUILD=$PWD/build
cmake -S $D/second -B $S/build-m4f -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON \
      -DPFIR2_CATENAE_BUILD=$P/build-m4f/catenae
cmake -S $D/second -B $S/build-m33 -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m33-mps2.cmake -DPFIR2_CATENAE_BUILD=$P/build-m33/catenae
cmake -S $D/second -B $S/build-m55 -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m55-mps3.cmake -DPFIR2_CATENAE_BUILD=$P/build-m55/catenae
for key in host m4f m33 m55; do cmake --build $S/build-$key -j2; done

for p in $S/build-host/pfir2_verify_*; do $p; done          # 44 programs: "0 of 4096" or "0 of 8192"
for key in m4f m33 m55; do
    python3 $D/count.py $key $S/build-$key --plugin $P/plugin/libinsncount.so \
            --out $D/second/counts_$key.json --jobs 2
done
python3 $D/count.py host $S/build-host --out $D/second/counts_host.json --jobs 2
python3 $D/second/table2.py                                 # Tables 1 to 6, every key a column
python3 $D/second/table2.py summary m4f                     # one key, a workload a row
for key in m4f m33 m55; do sh $D/second/fused.sh $S/build-$key | tail -1; done
```

### Where the counts were run

The machine and the tools of "Where it was run" above, with valgrind 3.22.0, on 2026-12-23; the
boards are `mps2-an386` (M4F), `mps2-an505` (M33) and `mps3-an547` (M55), `-O3`, the library's
trees the first sketch's. The four builds printed no warning. The 44 verify programs each printed
0 values that differ, the two designs' outputs differing in every counted value where a design is
set. `count.py` exited 0 on each key, and `fused.sh` read 126 images in each cross tree. The 118
workloads that existed before the two `_set4` variants were added were counted twice, and the two
records are equal in every field on every key.

Not run: Hexagon and the soft-float M4; the CMSIS-DSP and vDSP back ends; a callback of any length
but 64 frames; `double`; a hop other than 128 and 512; a design set at any callback but the first,
the fourth of eight and the last.

### What the counts found

In what follows a *share* is the worst callback of a spread hop with no exchange, and the cores'
figures are the M4F's unless a key is named; the M33's differ from them in the third digit and the
M55's follow them.

52. **The revised stage costs what the first sketch's costs** (Table 1). Over the sixteen
    workloads of the first sketch (eight shapes, not spread and spread over the hop less a
    callback) the revised stage's count over the first's is 0.9992 to 1.0008 on the host, 0.9986
    to 1.0010 on the M4F, 0.9990 to 1.0003 on the M33 and 0.9989 to 1.0004 on the M55, the mean
    a frame and the worst callback alike (one path, Hop 128, 0.5 s, worst callback: 555,408
    against 554,847 on the M4F). Every one of the eight shapes prints the first sketch's checksum
    on every key. The serial's compare, the packed table's walk and `Spread` as a count of frames
    are not to be seen in the count.

53. **A stage that can fade costs nothing until it fades** (Table 1). `exchange::fade` with no
    design set, over `exchange::step`, in 24 pairs (eight shapes, not spread and spread either
    way): a frame 1.0000 to 1.0017 on the host, 0.9990 to 1.0007 on the M4F, 0.9993 to 1.0007 on
    the M33, 0.9993 to 1.0003 on the M55; the worst callback 0.9996 to 1.0026, 0.9986 to 1.0007,
    0.9990 to 1.0007 and 0.9986 to 1.0003.

54. **A step exchange costs nothing where the design is taken up at once** (Table 2). Not spread,
    a design set before every hop: the count of the hop with no exchange, to the instruction, in
    eight shapes on four keys (1.0000). Spread, and set before the hop's first callback: 1.000 of
    the spread hop with none.

55. **The fade inside the stage costs a hop more, as the fade outside did** (Table 2). Not
    spread, a faded hop's worst callback over the hop with no exchange is 1.941 to 1.998 on the
    M4F and 1.931 to 1.998 on the host, the least at Hop 512 and 0.5 s, where the transforms are
    the larger part of a hop and the input's are not made twice. The first sketch's fade outside
    the stage, in the four shapes it counted, is 1.938 to 1.991 on the M4F and 1.925 to 1.990 on
    the host; the fade inside over the fade outside is 1.0011 to 1.0032 on the four keys (true
    stereo, Hop 512, 0.5 s: 4,514,145 against 4,505,907). With every hop faded the mean a frame
    is 1.939 to 1.998 times the mean with none.

56. **Spread, a fade whose design arrives in the hop's first callback costs two shares a
    callback** (Table 2). At Hop 512 the worst callback is 1.654, 2.000, 1.999 and 2.000 shares
    (one path at 0.5 s and 2 s, true stereo at 0.5 s and 2 s), which is 0.259, 0.277, 0.265 and
    0.280 of the hop not spread and not exchanged. The 1.654 is the shape whose worst callback
    with no exchange is the completing one, the transforms and partition 0. At Hop 128, where a
    hop is two callbacks and `Spread` of the hop less a callback moves the whole sum to the
    first, it is 2.000 to 2.001 shares and 1.940 to 2.001 times the hop not spread.

57. **A design set later in a spread hop puts on one callback every share the hop has passed**
    (Table 2, and the host's lines under Table 3). The stage takes a design up in the callback
    after it is set, and that callback makes the new design's terms for all the frames the hop
    has gone. Set before callback 4 of 8 at Hop 512, callback 4 is the worst on every key: 3.160,
    3.952, 3.938 and 3.995 shares for a step and 3.987, 4.916, 4.937 and 4.992 for a fade (0.494
    to 0.558 and 0.624 to 0.698 of the hop not spread). Set before the completing callback, that
    callback is the worst: for a step 6.400, 7.229, 7.561 and 7.165 shares at Hop 512, which is
    1.001 to 1.002 of the hop not spread (1.007 at Hop 128); for a fade 7.025, 7.425, 8.032 and
    7.281 shares (8.295 on the host), 1.018 to 1.099 of the hop not spread (1.010 to 1.030 at Hop
    128). On the host, true stereo, Hop 512, 0.5 s, a hop's eight callbacks count 264,000,
    255,231, 255,212, 264,016, 255,212, 255,229, 255,220, 232,138 with no exchange and 264,114,
    255,343, 255,323, 264,132, 255,323, 255,343, 255,329, 2,190,061 with a fade set before the
    last. So the bound `Spread` puts on a callback does not hold across an exchange unless the
    design arrives in the hop's first callback: this is finding 38 in instructions. The library
    either takes a design up at a hop's first frame alone (one set later waits for the next hop,
    at most Hop - 1 frames; a step is then free and a fade two shares a callback, findings 54 and
    56), or states the hop not spread, and a fade's part more, as the worst callback of a call
    that follows `set_design()`. In the header as it is the hop that fades is the one that
    completes after the design is set, wherever in the hop that is: the faded workloads print one
    checksum whichever callback the design is set before (Table 5). A stage that waits fades the
    hop after it, for a design set past a hop's first frame.

58. **A step exchange set late in a spread hop makes the hop's sums twice** (Table 2). The sums
    already made with the old design are dropped. Set before the completing callback of every
    hop, the mean a frame is 1.842 to 1.996 times the spread stage's mean with no exchange; set
    before callback 4 of 8 at Hop 512, 1.364 to 1.418 times. A fade drops nothing: at Hop 512 its
    mean is 1.940 to 1.991 times, whichever of the three callbacks the design is set before.

59. **Neither rule of spreading is the better at both hops** (Table 3). With no exchange,
    `Spread` = Hop (finding 32's proportional rule) leaves the completing callback a share beside
    the transforms and partition 0, and that callback is the worst in every shape on every key.
    At Hop 128, two callbacks a hop, its worst callback is 0.520, 0.508, 0.514 and 0.506 of the
    hop not spread, where `Spread` of the hop less a callback is 0.969, 0.996, 0.985 and 1.001:
    it halves what the other cannot move. At Hop 512, eight callbacks a hop, its worst callback
    is 1.590, 1.165, 1.571 and 1.048 times the other rule's (1.469, 1.246, 1.734 and 1.090 on the
    host). Against an even share, the hop not spread over its callbacks: at Hop 128 the hop less
    a callback is 1.939 to 2.001 and the hop 1.012 to 1.039; at Hop 512 the hop less a callback
    is 1.060 to 1.252 and the hop 1.172 to 1.990. The mean a frame is the same under both, 1.0000
    to 1.0007. `Spread` as a count of frames from 0 to Hop, which the header has, lets a host
    choose; the card must say which to choose by the callbacks a hop holds, or the stage must
    weigh the completing callback's fixed part in the share.

60. **A fade under the proportional rule** (Table 3). Set before the hop's first callback, its
    worst callback over the other rule's is 0.529, 0.507, 0.518 and 0.505 at Hop 128 and 1.695,
    1.106, 1.452 and 1.018 at Hop 512, and over its own hop with no exchange 1.764 to 1.994. Set
    before the completing callback it is 1.468 to 1.495 times the other rule's at Hop 128 and
    1.084 to 1.119 at Hop 512, which is 1.510 to 1.513 and 1.139 to 1.191 of the hop not spread:
    the old design's last share and all of the new design's. Finding 57's remedy serves it too.

61. **The designer in the stage's own type is a twentieth of the double designer on a core with
    no double** (Table 4). One `from_spec()` of one path of 2 s: 10,183,518 instructions at Hop
    128 (750 transforms of 256) and 11,595,934 at Hop 512 (188 of 1,024) on the M4F, where the
    double designer into the packed table is 194,978,183 and 248,337,549 (the first sketch's
    194,685,679 and 248,050,491): 19.15 and 21.42 times, and 19.19 and 21.47 on the M33. On the
    host and the M55, whose double is hardware, the double designer is 1.02 to 1.06 times the own
    type's. In hops of the stage that runs the design, the own type's call is 4.70 and 5.25 on
    the M4F (5.60 and 6.37 on the host, 5.05 and 5.63 on the M55) where the double designer's is
    90.04 and 112.41. A partition of it is 13,578 and 61,680 instructions, 0.0063 and 0.0279 of
    such a hop, or 4.74 and 5.45 terms of the stage's sum (a term 2,865 and 11,314 instructions,
    the 2 s hop less the 0.5 s hop over the partitions between). The packed double designer is
    1.0012 to 1.0277 times the first sketch's and writes a table of its checksum.

62. **Over the own-type designer's table the stage counts the same and prints another checksum**
    (Tables 1 and 4). One path, 0.5 s, Hop 128 and 512: a frame and the worst callback are the
    double designer's table's to the instruction on every key, and the checksum is not, on every
    key the same way: finding 41, on the cores.

63. **Every workload prints one checksum on the four keys, the faded ones among them** (Table 5,
    `fused.sh`). 126 of 126. The first sketch's faded rows printed one checksum on the host and
    another on the three cores (`xfade_stereo_512_0s5`: a77b2e0b671072da and 5f156fee272ca725),
    its fade being a header template the cores' compiler fused; the revised stage's print
    b4d772cac63d1406 on all four. In each of the eight shapes the six workloads with no design
    set print one checksum, the first sketch's; the step workloads with a design set print a
    second and the faded ones a third, whichever spread and whichever callback the design is set
    before. `fused.sh` over the three cross trees: of 126 images each, a fused instruction is in
    `main` (two in a stage's workload, one in a designer's: the workload's own noise and taps,
    `(float)(seed >> 8) * (1.0f / 8388608.0f) - 1.0f`, whose product is exact) and, on the M55,
    in newlib's `_dtoa_r`, and in no other function of any image: none in the kernel, the
    callback or a designer. So nothing of the stage's fuses. The compiler that fused the
    workload's own product and sum in `main` found none to fuse in the header's templates, and
    nothing more is asked of the library than what the revision did: the fade's
    `before + (after - before) w` is compiled in the core, with contraction off.

64. **What the boards hold** (Table 6). As the trees' linker scripts stand, 96 of the 126
    workloads fit the M4F's and the M33's data and 60 the M55's; the rest are placed by the first
    sketch's fragments. True stereo at 2 s is 4,644,000 bytes of table and ring at Hop 128 and
    7,740,000 with the second design's table beside the first, which an exchange needs.
