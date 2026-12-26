<!-- Copyright 2026 Timothy Place -->
# The stage in partitions of three hops

Throwaway evidence for the partitioned convolution (`../README.md`): the stage and its designer as
the revised design will have them, in the structure the maintainer chose from `../structures/`, C at
M 3, written over catenae's public surface as an author outside the library writes a stage. Nothing
in the library builds on it.

A hop is `Hop` frames. A response is cut into partitions of 3 Hop taps; a partition is followed by
Hop zeros and transformed once, over 4 Hop. At each hop every input's last 4 Hop frames are
transformed, its spectrum is kept in the backing, partition p reads the spectrum of 3 p hops ago,
the products are summed over the inputs and the partitions, and the last Hop frames of one inverse
an output are written. It is the filter of Eneman and Moonen, IEEE Trans. Speech and Audio
Processing 11(2), March 2003, pp. 143-158, equations 1 to 4, without its adaptation. P is the
longest path's count of partitions. All of a hop's work falls in the call that completes it, and a
state holds no partial sum.

Two of its template arguments are the sketch's alone, each run both ways:

- `take_up`, when a design set between calls is taken up. `next_hop`: by the hop that completes
  next, as `fft_fir` does. `first_frame`: by the hop whose first frame arrives next, as the draft
  has it.
- `sum_order`, the order of a hop's terms: input by input and partition 0 first, the paper's; input
  by input and the oldest first; or the draft's.

## Files

| File | What it is |
|---|---|
| `partitioned_fir_sketch4.h` | A table's view, the spec, the design and its designer, the stage. |
| `partitioned_fir_kernel4.cpp` | The products, the sums and the fade, scalar, at contraction off. |
| `model4.h`, `rig4.h` | The convolution in long double, the words' arithmetic; a rig. |
| `takeup4.cpp` | When a design is taken up, against the words, one hop a run. |
| `stage4.cpp` | The arithmetic, resets, tails, a NaN, the generic tests, flushes, the bytes. |
| `accuracy4.cpp` | The hops there are, the table's error, the order, the fade, the refusals. |
| `bound4.cpp` | A design whose `longest_taps` is not the binding's, at both check levels. |
| `rom4.cpp`, `rom4.sh` | The longest table two compilers make a constant design of. |
| `backends4.cpp`, `backends.sh` | The stage where a transform takes scratch; 32-bit sizes. |
| `forms4.cpp`, `forms.sh` | The library's warnings and clang-tidy over it; its stack frames. |
| `image4.cpp` | An image that designs and fades, for the software-double gate. |
| `mutants4.sh` | Twenty-three changes to the stage, each of which the checks have to fail. |
| `pfir4_main.cpp` | The counted workload, one a binary, as `../structures`' is. |
| `counts_<key>.json`, `table4.py` | `../count.py`'s records, and the tables from them. |

## Commands

From the checkout's root, `build/` a Release tree at `boundary` by GCC 13 that has built `catenae`,
`$S` a directory outside the checkout, `$S/lib-<key>` a Release tree of the library for the key, and
`$S/plugin` as `../README.md` makes it:

```sh
T=docs/sketches/partitioned_fir/fourth
cmake -S $T -B $S/host -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13
cmake --build $S/host -j2                  # some twenty minutes, the sanitized checks most of it
$S/host/takeup4 64                         # and 256, 480; each program has its _san beside it
$S/host/stage4                             # or one section of seven: stage4 3
$S/host/accuracy4                          # or one of five
$S/host/bound4                             # and from a tree over a library built at audit
$T/backends.sh $PWD/build/generated/include $S/backends
$T/forms.sh $PWD/build/generated/include $S/forms          # two minutes
$T/rom4.sh $PWD/build                      # six minutes
$T/mutants4.sh $PWD/build $S/mutants       # forty minutes; FIRST LAST after them for a part
python3 docs/sketches/partitioned_fir/count.py host $S/host --out $T/counts_host.json
cmake -S $T -B $S/m4f -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_M4_FPU=ON \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake \
      -DFOURTH_CATENAE_BUILD=$S/lib-m4f    # m55: arm-cortex-m55-mps3.cmake, no FPU option
cmake --build $S/m4f -j2
python3 scripts/link_gate.py --nm arm-none-eabi-nm $S/m4f/f4_image
python3 docs/sketches/partitioned_fir/count.py m4f $S/m4f --plugin $S/plugin/libinsncount.so \
      --out $T/counts_m4f.json
python3 $T/table4.py                       # every table of instructions below, and more
```

The three check programs pass with GCC 13, with GCC 13 under the address and undefined-behaviour
sanitizers, with Clang 18 (`-DFOURTH_SANITIZED=OFF`), and over a library built at `audit`, and print
the same text in all four. The three keys print the same checksum for every workload.

All twenty-three mutants are seen (`mutants4.sh`). Four brought a check: a ring one spectrum short,
for which the runs of `takeup4` begin with the longest response's hops; the counts left out of the
test of identity, for which `stage4 2` sets the table in use with fewer partitions; and the two
tails, for which `stage4 5` flushes a chain at random with a design set at every place.

## When a design is taken up

`takeup4` writes both rules as words and runs a model of them: a list of which design each hop has,
the arithmetic without a ring, a state or a table, and the fade between two such outputs. Eight
designs with paths of none, Hop / 2 - 3, 3 Hop / 2, 2 Hop + Hop / 3, 3 Hop, 3 Hop + 1 and 24,000
taps are set some fifty times in the last 110 hops of a run, once enough hops are past that the
longest is heard whole: at a hop's first frame, a frame in, a frame before its end, three in one
hop, the same again, another and back, two between the same calls, in successive hops, at random.
The calls are of eight lengths, to six hops, the one-frame calls at Hop 64 and at 1 by 1 alone.
Before every call each table that the words say is not read is filled with NaN.

At Hop 64, 256 and 480, 1 by 1, 1 by 2, 2 by 1 and 2 by 2, stepping and fading, in `float` and
`double`, under both rules, 0 of 56,303,616 values are unlike the model's by bits, `settled()` is
the words' at each of 2,336,592 calls, and the output is within -133.5 dB of long double in `float`
and -309.0 in `double` (`takeup4 64`, `256` and `480`; the two totals are their rows' sums).

| | the hop that completes next | a hop's first frame |
|---|---|---|
| a design set at frame s is of hop k where | s is at most (k + 1) Hop - 1 | s is at most k Hop |
| its first output after s | Hop - (s mod Hop) frames | the same at s mod Hop 0, else Hop more |
| designs in a state that steps | none | one |
| designs in a state that fades | one | two, and a flag |
| a step has settled | from the set | when the hop in progress is out, or at once between hops |
| a fade has settled | when the next hop to complete is out | when the faded hop is, to 2 Hop on |
| zeros a flush has to feed a fade to no path | Hop | 2 Hop - 1 |

**H1 holds.** A stage that steps under `next_hop` holds no design in its state, `settled()` is true
from the set, and a NaN in every other table from then on reaches no output. `reset`, `run` and the
bytes say the same: the state is 2,072 bytes at Hop 128 and one input where the other rule's is
2,088 (`stage4 6`). A copy of the configuration made before the set still holds the old view and
reads it: what is free is the state's reading, not every copy's. It rests on a hop being summed
whole in one call.

**H2 holds.** A stage that fades holds the view of the last hop's design and nothing more. The fade
is made whole in the call that completes the hop, and the state is settled when that call returns.

**H3** is about an exchange, and `../together4/` runs the stage through one: a stage that fades
passes one design a hop where a hop is two callbacks or more, against one in two hops.

**H4 holds.** With a design set in every hop at 0.5 s, the worst callback under one rule is the
other's to 0.02 %, on the M4F, the M55 and the host. A step's is the one at rest to 0.01 %. A fade's
is 1.82 to 1.98 times it: 1.96 at Hop 128 and one path, 1.98 at four, 1.84 and 1.91 at Hop 512 on
the M4F. The means agree as closely where the set comes before a hop's first callback. Before its
last callback the first-frame rule's mean is lower, only because the last design set is not taken up
within the frames counted: 7 fades of 8 at Hop 512, 31 of 32 at 128 (`table4.py`).

**H5 holds, and what a split can change is this.** The output is a function of the input and of the
frame at which each design was set. With those frames fixed no split of the calls moves a bit. A
host can set a design only between calls, so the calls bound which frames those are, and nothing
else. All the frames from k Hop to (k + 1) Hop - 1 give one output, that with hop k the new
design's, so callbacks shorter than a hop change nothing by falling differently inside one. A call
that completes several hops runs them all by the design set before it: 20 frames into hop 10 and
then a call of nine hops, a step is whole from hop 10 and a fade from 11, where the other rule has
11 and 12 (`stage4 2`). `next_hop`'s output is `first_frame`'s with every set moved back to the
first frame of its hop.

**What the simpler rule might have lost, and does not.** The first two are in `takeup4`'s schedule,
the flush is `stage4 5`'s and the rest are `stage4 2`'s, each under both rules, stepping and
fading:

- Several designs set before one hop completes: the last is heard, the others never.
- The same design set again, or another and back within a hop: no fade, and settled.
- A reset with a design waiting: the design's own output from rest, bit for bit, none faded, over a
  state a NaN had spoiled. The reset takes the configuration's view as the last hop's.
- A design set after the reset and before the first call: hop 0 is a fade from the reset's design,
  or the new one's whole where the stage steps. Both rules agree.
- A table rewritten in place under one view, inside a hop: the hop is its new values', whole. No hop
  is ever made of two designs' partitions, since the sum is made in one call. It is not faded to,
  and the state cannot see it: with nothing set, the view compares equal.
- A slot written again once settled and set under its own view: heard, and faded to by a stage that
  fades, since the state's view by then is the other slot's. The test of identity is of the pointer
  and the counts. The counts are needed: the same table with fewer partitions is another design.
- Two states through one configuration, one of them inside a hop: each settles at its own hop, so a
  slot is free when all have. A stage that steps has nothing to wait for.
- A flush of a chain, a design set ahead of it: zero-padding's bits, and nothing left after it,
  behind a gain and in `steady`. "The tail", below, has what is set inside it and after it.

It loses one thing the draft's rule had. A design set inside a hop is heard on output frames whose
input had begun to arrive before the set, up to Hop - 1 frames before. Nothing already written
changes. `fft_fir` does the same (CAT-FFT-FIR-005).

Nothing found here favours the first-frame rule once a hop is summed in one call.

## The stage

- **Latency {0, 0}, not exact**, as chosen. `input_group` and `output_quantum` are Hop, the largest
  shortfall Hop - 1.
- **A NaN spoils 3 P + 1 hops** of each output that its input has a path to, and a longer design set
  later reads it again from the ring (`stage4 4`).
- **A design whose `longest_taps` is not the binding's.** A spec states the longest response its
  states are bound for, in taps, and 0 is its own longest. The design holds it rounded up to whole
  partitions, at least 1, so two counts of taps in one partition ask for one ring. A longer response
  runs as its taps cut to the binding's partitions, each later path still read from its own place
  (`stage4 2`). At the boundary level a chain says nothing. At `audit` it stops the next call, code
  73, whichever way the partitions differ, a shorter response and silence among them (`bound4`). So
  every design a host sets, silence included, carries the binding's number:
  `with_longest_taps(longest)` and `design::silence(longest)`. The default spec's silence asks for
  one spectrum an input, and in a stage made of it no response is heard past its first partition.
  Through a chain the ring bound is what the design of that moment asks and no more, however much
  storage is given.
- **A hop's stack.** On the M4F at -Os the largest frame of a call's own functions is 72 bytes, at
  62 by 2 paths too, and the designer's is 88 (`forms.sh`). An earlier form copied the
  configuration's counts at every hop, and that frame was over a kilobyte.
- **The generic tests pass**: `reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold`
  and `splitting_is_bit_exact`, bare, behind a gain, and in `steady` where the ports are alike
  (`stage4 5`).

### The tail

An input frame is in its own hop's segment and the next three, and partition P - 1 reads a segment
3 (P - 1) hops late. The stage states two tails, P being the design's longest path in partitions and
B the binding's `longest_taps` in them, at least 1:

- `tail_frames()`, **(3 B + 1) Hop - 1**: every spectrum that a later hop reads is silence after it,
  so the output is 0 whatever design is set, before the flush, inside it or after it, stepped to or
  faded to. The ring's oldest spectrum can still hold the stream's end; the next hop writes over it
  before any sum. It is `delay_line`'s rule, whose tail is its longest time's.
- `practical_tail_frames()`, **(3 P + 1) Hop - 1**, what a chain's flush feeds unless it is asked
  for the exact one: the output is 0 after it for the design that stands, or one set by the flush's
  first frame. With no path a stage that fades has one hop still, the fade to silence, which Hop
  zeros complete, and 2 Hop - 1 under `first_frame`.

`stage4 5` flushes `gain | stage` at Hop 16 with a ring bound for 4 partitions, 1,500 random flushes
a cell, and holds each against zeros given by hand. The exact tail leaves nothing in any form. The
practical one leaves nothing where the design was set ahead of the flush. Where the flush was
finished and a longer design is set after it, the old stream's end is heard again: 230 of 321 with
one of 4 partitions, whether the stage steps or fades. In a stage that fades, a design shorter than
the one that stands, set inside a flush after its own practical tail's zeros or too near them for
another hop to complete, leaves the hop that fades unmade: the state still reads the old table, and
the next hop fades from the old stream. `stage4 3` shows it, the frames past the later of the set
and the tail: up to 20 with one partition and 63 with no path, and none where the stage steps.
`stage4 5` shows it for no path alone, since it sets its design after the flush's first piece,
before a design with a path has had its zeros.

**The first form of this sketch had one tail, (3 P + 1) Hop - 1 with no exception, and it was
wrong.** A design of silence set at a hop's edge in a stage that fades left the hop that fades
unmade, 15 of 260 flushes: the output stopped dead and the state went on holding the old table. And
a longer design after a flush brought the old stream back by either tail. The two are mutants 20 and
21. `stage4 3` had measured where the last frame that is not zero falls, which is not what a flush
has to feed.

One tail of P alone, or one of B alone, are the other two forms. The first keeps a Limit: reset
after a flush before a longer design. The second makes every flush as long as the binding.

### Which hops there are

`accuracy4 1` asks `fft_accepts_constant<S>(4 Hop)`. A hop is even, since the transform packs its
frames in pairs. With the library's own engines, `float` and `double` alike:

- powers of two: 2 to **16,384**, the longest hop: its segment, 65,536 frames, is the longest a
  constant plan takes;
- D60's: 6, 10, 12, 20, 24, 30, 40, 48, 60, 80, 96, 120, 160, 192, 240, 320, 384, 480, 640, 768,
  960, 1280, 1536, 1920, 2560, 3072 and 3840.

By the ranges `fft.h` states for the back ends, neither of which is built here: CMSIS-DSP in `float`
8 to 1,024 (segments of 32 to 4,096); vDSP 2 to 16,384. In q15 and q31 CMSIS-DSP takes segments to
8,192, a hop of 2,048. A back end whose transform takes scratch gives the workspace an array and the
designer an argument: `from_spec()` has a form without it, which there does not compile and says
what to pass. That path compiles over a configuration header that names CMSIS-DSP or vDSP, by GCC
13 and Clang 18 (`backends.sh`); no engine of theirs was built or run. The first form of this sketch
did not compile there, and nothing had tried.

### The designer

`from_spec(spec, table, scratch)` is a template in the header, in the stage's own type. The table is
packed: output by output, its inputs ascending, a path's partitions ascending, 2 Hop + 1 bins each.
A path of N taps takes ceil(N / (3 Hop)) (2 Hop + 1) bins and an absent one none. A host asks
`table_size_for({taps...})` and `backing_size_for(longest_taps)` before it has storage; both take
taps and count bins, and give the largest `std::size_t` where the bytes of so many do not fit one.
On a target of 32-bit sizes a ring at Hop 128 is taken to 696,331 partitions, 267,391,104 taps, and
refused at one tap more (`backends.sh`). The ring is 3 (B - 1) + 1 spectra an input.

Refused, in this order (`accuracy4 5`):

| What | Status | Written |
|---|---|---|
| a tap that is not finite | `invalid_argument` | nothing |
| `longest_taps` not 0 and below the longest's; a size past its type | `out_of_range` | nothing |
| a table shorter than the design's; a longer one is taken | `size_mismatch` | nothing |
| a bin that does not fit the format | `out_of_range` | the table, its contents unspecified |

The last is the transform's own: at Hop 64, 192 taps of a 192nd of `float`'s largest value are made
and 192 of a 128th refused. A partition's bins are those of its taps designed alone, and
`longest_taps` moves none of them.

`from_table(view, counts, longest_taps)` returns the design or a status, and is `constexpr`:
`out_of_range` and `size_mismatch` as above, with two differences. A table says how many partitions
a path has and not how many taps, so a bound is refused where it is of fewer partitions than the
longest path: a response of 400 taps at Hop 64 refuses a bound of 399 by its spec, and its table one
of 384. And the length is exactly the counts', so a host that views a slot longer than its design
passes the design's `table().size()` and not the slot's; `invalid_argument` for a part that is not
finite or a partition whose DC or Nyquist is not real. A zero of either sign passes. With its
comparisons in line, no call in the loop, GCC 13 makes a constant design of 1,494 partitions at Hop
128 and Clang 18 of 2,020, 573,696 and 775,680 taps, at their default limits (`rom4.sh`). The
draft's worry about a long table in ROM is so met by the form of the check, for these two compilers;
MSVC is not tried.

`silence(longest_taps)` is the design of no path for states bound for so many taps, over no table,
and a constant: `constexpr design silence = *design::silence(24000);`. A constant whose bound does
not fit a size does not compile. `from_spec()` of a spec with no response makes the same when the
program runs (`stage4 7`).

The designer costs 3.6 to 4.5 of its own stage's hops at 0.5 s on the boards and 3.9 to 5.2 on the
host: at Hop 128 and one path 1,683,719 instructions on the M4F, against 393,984 for the hop.

An image that makes two `float` designs when it runs, and fades from one to the other, links no
software double on the M4F (`image4.cpp`, `scripts/link_gate.py`).

### Accuracy

`accuracy4 2`, one path, dB re the largest: the table against its transform summed in long double,
and the output against the convolution in long double, over the designer's table and over one made
of the same taps by the double transform and rounded once. `float`:

| Hop | taps | own table | double's | output, own | output, double's |
|---|---|---|---|---|---|
| 64 | 329, falling 60 dB | -137.9 | -150.1 | -132.9 | -135.3 |
| 64 | 96,000, falling 60 dB | -139.1 | -150.3 | -130.3 | -131.5 |
| 256 | 96,000, falling 60 dB | -137.9 | -145.7 | -132.4 | -135.0 |
| 480 | 96,000, falling 60 dB | -136.5 | -150.0 | -133.1 | -136.0 |
| 1,024 | 96,000, falling 60 dB | -139.2 | -147.4 | -133.1 | -136.1 |
| 3,840 | 96,000, falling 60 dB | -134.6 | -149.0 | -130.7 | -134.0 |
| 16,384 | 96,000, falling 60 dB | -136.6 | -150.2 | -132.8 | -136.3 |
| 64 | 96,000, uniform | -140.2 | -149.5 | -127.9 | -126.8 |
| 256 | 96,000, uniform | -136.1 | -147.6 | -130.5 | -130.9 |
| 480 | 96,000, uniform | -136.6 | -146.5 | -131.4 | -133.5 |

The own type's table is 7.8 to 14.4 dB the worse. The output over it is the farther in nine rows of
ten, by 0.4 to 3.5 dB, and the nearer in one by 1.1: the transform is longer than the draft's and
the picture is not changed. Over a falling response the floor moves little with the hop, -130.3 dB
at Hop 64 and -133.1 at 1,024 at 2 s; over a uniform one, where every partition is as loud, it is
-127.9 at 64. In `double` the table is within -311.1 dB and the output within -302.4 (Hop 64,
uniform) to -309.7. D60's hops do as the powers of two do. An earlier printing of this table was
made before the sum's order below was the default, and its output columns were the paper's order's.

### The fade

`a + g (b - a)`, g = (n + 1)(1 / Hop) and the last frame b itself. Against the second sketch's form,
whose weight is the division (n + 1) / Hop at every frame (`accuracy4 4`): at a power of two the
weights are the same bits and the two forms differ only at the last frame, where a + (b - a) is not
b in about half the hops of a test in half of which b is 60 dB under a. At 480, 314 of the 479
weights differ in `float` and 38 % of the values, and the largest error is -134.8 dB re 1 against
the division's -139.1; in `double` -313.1 against -314.3. So the form costs up to 4.6 dB at a hop
that is no power of two (960), at a level under the convolution's own error, for no division a
frame, and buys a last frame that is the new design's bit for bit.

### The order of the sum

The two orders that go input by input, and the draft's (every input's partitions but the first,
oldest first, then partition 0 of each input). `accuracy4 3`, the median over nine responses of the
RMS error, dB re the output:

| type, Hop, taps, inputs | input, response | partition 0 first | oldest first | the draft's |
|---|---|---|---|---|
| `float`, 128, 24,000, 1 | noise, falling 60 dB | -131.4 | -134.1 | -134.1 |
| `float`, 512, 24,000, 1 | noise, falling 60 dB | -132.5 | -133.3 | -133.3 |
| `float`, 128, 24,000, 2 | noise, falling 60 dB | -130.3 | -132.2 | -132.5 |
| `float`, 64, 96,000, 1 | noise, falling 60 dB | -124.9 | -132.7 | -132.7 |
| `float`, 128, 24,000, 1 | a constant, falling 60 dB | -131.7 | -135.7 | -135.7 |
| `float`, 128, 24,000, 2 | a constant, falling 60 dB | -135.9 | -128.8 | -135.9 |
| `float`, 128, 24,000, 1 | noise then 78 dB less, falling 60 dB | -132.5 | -132.2 | -132.2 |
| `float`, 128, 24,000, 1 | noise, uniform | -132.4 | -132.5 | -132.5 |
| `float`, 64, 96,000, 1 | noise, uniform | -127.1 | -127.1 | -127.1 |
| `double`, 128, 24,000, 1 | noise, falling 60 dB | -306.3 | -309.1 | -309.1 |

The three cost the same to 0.04 % of the worst callback on every key (`table4.py`). With one input
to an output the last two are one order and give one checksum; with two all three give other bits.
The draft's order was for partial sums between calls, and that ground is gone. One
ground is left, and it is for the oldest first: a response falls, so its small terms are added
before its large ones, and the draft's order and the oldest first are nearer than the paper's in
every row of noise through a falling response, by 0.8 to 7.8 dB, the draft's in all nine responses
of each. Where the input has fallen by more than the response has, the paper's order is the nearer,
by 0.1 to 0.3 dB. Between the oldest first input by input and the draft's, noise says 0.3 dB for the
draft's at two inputs and a constant input 7.1; the first is one loop and walks the table once an
output. The sketch's default is input by input, the oldest first.

## Instructions

`table4.py` prints them all. The M4F, callbacks of 64 frames, at rest, the worst callback / the
mean:

| taps | Hop 128, 1 path | 2 paths | 4 paths |
|---|---|---|---|
| 0.04 s | 64,486 / 32,341 | 128,982 / 64,658 | 185,806 / 93,070 |
| 0.1 s | 109,934 / 55,065 | 219,878 / 110,106 | 367,598 / 183,966 |
| 0.2 s | 178,106 / 89,151 | 356,222 / 178,278 | 640,286 / 320,310 |
| 0.5 s | 393,984 / 197,090 | 787,978 / 394,156 | 1,503,798 / 752,066 |
| 2 s | 1,456,331 / 728,264 | 2,912,672 / 1,456,503 | 5,753,186 / 2,876,760 |

| taps | Hop 512, 1 path | 2 paths | 4 paths |
|---|---|---|---|
| 0.04 s | 220,663 / 27,757 | 441,352 / 55,460 | 531,680 / 66,750 |
| 0.1 s | 265,819 / 33,402 | 531,664 / 66,748 | 712,304 / 89,328 |
| 0.2 s | 333,553 / 41,868 | 667,132 / 83,682 | 983,240 / 123,196 |
| 0.5 s | 536,755 / 67,268 | 1,073,536 / 134,482 | 1,796,048 / 224,796 |
| 2 s | 1,597,921 / 199,914 | 3,195,868 / 399,774 | 6,040,712 / 755,380 |

A completing callback is a fixed part, the transforms with the gathering and the writing, and a term
a partition a path. On the M4F the fixed part is 36,081 instructions at Hop 128 and one path, 72,186
at 2 by 2, 175,507 and 351,056 at Hop 512, and a term 5,681 and 22,578, which is 22.1 and 22.0 a
bin. The sum equals the fixed part at 2,439 taps and one path at Hop 128 and at 11,940 at Hop 512,
and is 97.5 % and 89.0 % of the callback at 2 s.

A path is 1 by 1; two are a stereo pair's own; four are 2 by 2 whole. The M55's are 0.95 to 0.99 of
these. Every kernel is scalar, on the M55 too.

### Beside `fft_fir`

`catenae::fft_fir_any` transforms 2 Hop where this stage transforms 4, holds a response of up to Hop
+ 1 taps, and keeps no ring. One path, the M4F, the worst callback / the mean:

| taps | `fft_fir` at its least hop | this stage at that hop | this stage at a shorter one |
|---|---|---|---|
| 129 | 128: 19,533 / 9,862 | 41,762 / 20,979 | 64: 19,407 / 19,407 |
| 257 | 256: 42,227 / 10,700 | 91,882 / 23,120 | 128: 41,762 / 20,979 |
| 513 | 512: 92,890 / 11,778 | 198,085 / 24,935 | 128: 47,443 / 23,820 |
| 1,025 | 1,024: 200,181 / 12,690 | 428,418 / 26,963 | 128: 53,124 / 26,660 |
| 1,920 | 2,048: 432,690 / 13,707 | 917,805 / 28,874 | 128: 64,486 / 32,341 |
| 4,800 | 8,192: 1,979,354 / 15,653 | 4,172,485 / 32,795 | 512: 265,819 / 33,402 |
| 9,600 | 16,384: 4,207,221 / 16,625 | 8,846,642 / 34,755 | 512: 333,553 / 41,868 |
| 24,000 | 32,768: 8,916,194 / 17,605 | past the longest hop | 512: 536,755 / 67,268 |

- **At any hop that holds the response, Taps at most Hop + 1, `fft_fir` costs 0.46 to 0.48 of this
  stage**, worst and mean, on all three keys, and at 1,025 taps and Hop 1,024 its state, workspace
  and table are 24,596 bytes against a ring besides. So a response of at most Hop + 1 taps, at a hop
  the host already has, is `fft_fir`'s.
- A longer response costs `fft_fir` a longer hop, and its worst callback and its waiting grow with
  it, and its mean far less, 1.8 times over the table. This stage's mean is about twice it or more
  wherever both were counted. What this stage buys is a short hop: at 1,025 taps, Hop 128 has 0.27
  of the worst callback and an eighth of the wait, for 2.1 times the mean.
- `fft_fir`'s count of taps is a compile-time number and it runs one response over every channel. A
  response whose length is known only at run time, or a matrix of paths, is this stage's at any
  length, or `fft_fir`'s with the taps padded with zeros to a fixed count.

## Bytes

`stage4 6`, `float`, pointers of 8 bytes; four paths are 2 by 2. The configuration is 24 bytes at
one path, 32 at 2 by 2 and 512 at 124 paths, the most the stage takes, so that it fits a chain's
limit with either size of pointer. The state is of a stage that steps under `next_hop`; one that
fades holds 16 bytes more at one path and 24 at four.

| Hop, taps, paths | ring | table | state | workspace |
|---|---|---|---|---|
| 128, 1,920, 1 | 26,728 | 10,280 | 2,072 | 2,056 |
| 512, 1,920, 1 | 32,800 | 16,400 | 8,216 | 8,200 |
| 128, 24,000, 1 | 384,472 | 129,528 | 2,072 | 2,056 |
| 128, 24,000, 4 | 768,944 | 518,112 | 4,120 | 2,056 |
| 512, 24,000, 1 | 377,200 | 131,200 | 8,216 | 8,200 |
| 512, 24,000, 4 | 754,400 | 524,800 | 16,408 | 8,200 |
| 512, 96,000, 4 | 3,066,800 | 2,066,400 | 16,408 | 8,200 |

A host that exchanges designs has two tables or three beside the one ring.

## What the sketch leaves for the design to say

1. Every design has to carry the binding's `longest_taps`. It is in taps, as every size a host asks
   for is. What still counts partitions of 3 Hop taps is `from_table()`'s counts, which describe a
   table's layout, for which `partitions_for(taps)` is public, and what a design says of itself:
   `partitions(i, o)`, `counts()`, `longest_partitions()` and `most_partitions()`.
2. `with_responses()` takes an array of spans and cannot see that one was built from a temporary;
   `with_response()` refuses a temporary array.
3. A step's old table is free once the set has been made and no other copy of the configuration
   runs.
4. The first hop after a reset fades from the reset's design where another was set before the first
   call. A host that wants none sets first and resets after.

## Not done

- The M33, Hexagon, any time in seconds and cache misses. A ring read three hops apart walks memory
  as nothing in the ratchet does.
- Fixed point, and any vectorized kernel.
- CMSIS-DSP's and vDSP's engines: their hops are read from `fft.h`, the stage was compiled over
  their headers, and nothing ran.
- MSVC, for the constant table's limits and for anything else.
- The three orders with a design set, and `fft_fir` with more than one channel.
- Two threads: `../exchange4/`. A chain of two of these stages. Nobody has listened.
