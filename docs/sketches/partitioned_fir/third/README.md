<!-- Copyright 2026 Timothy Place -->

# The partitioned convolution, third sketch: a design taken up at a hop's first frame, and one call

Throwaway evidence for the design issue 131 asks for, as the directories beside it are: nothing in
the library builds on it, and nothing is copied from it unread. It goes when the design's last pull
request lands.

Two things were asked of it, and nothing beyond them.

**A.** The second sketch's stage (`../second/partitioned_fir_sketch2.h`) takes a design up in the
call after `set_design()`, wherever in a hop that is, and second 57 and 58 and together 62 are what
that costs. Here the stage takes a design up **at a hop's first frame alone**
(`partitioned_fir_sketch3.h`, `sketch3::partitioned_fir<S, In, Out, Hop, Spread, Change>`). The
design, its spec, its table and the compiled kernel are the second sketch's, unchanged and read
from its header.

**B.** together 57 has the audio thread write three things in one order, and together 58 two ways
of getting the order wrong that compile. Here the exchange has **one call** for the audio thread
(`exchange_sketch3.h`, a copy of `../exchange/exchange_sketch.h` with one member added;
`take_into.h` is the same call as a function over the exchange unchanged).

Findings are numbered T1 to T16. The READMEs beside this one share numbers (52 to 64 are in both
`../second/README.md` and `../together/README.md`), so one of theirs is cited as "second N" or
"together N".

The rigs: section A's checks are `float` and `double`, 2 by 2 and 3 by 2, Hop 64, 256 and 480;
section B's is together's, `float`, 2 in and 2 out, Hop 256 in callbacks of 64 frames, a state
bound for 4 partitions a path, not spread and spread over 192 frames. The counted workloads are
second's Table 2 shapes at Hop 512 in callbacks of 64 frames, spread over 448.

## Files

| File | What it is |
|---|---|
| `partitioned_fir_sketch3.h` | The stage. `Change` is `change::step` or `change::fade`; `SKETCH3_SERIAL` (0 unless a program sets it) compiles the second sketch's count of `set_design()` calls out (0) or in (1 and 2, below). |
| `measure3.cpp` | The stage's checks, in five sections: `measure3 N` runs section N, and no argument all. Built three times: `measure3`, `measure3_serial1`, `measure3_serial2`; and `measure3_san` under ASan and UBSan. |
| `exchange_sketch3.h` | The exchange, copied, with `take_into(stage, state)`. `diff ../exchange/exchange_sketch.h exchange_sketch3.h` prints the banner, the guard, the namespace and the member. |
| `take_into.h` | `sketch3::take_into(designs, stage, state)`, the same call over `sketch::exchange<T>` as it stands. |
| `together3.h`, `callbacks3.h` | together's rig over the third header, and the audio thread's callback in eight forms (`THIRD_CALLBACK` 0 to 7), for the bare stage and for `gain \| steady{stage}`. |
| `two_threads3.cpp` | together's two threads and its one-thread schedule over those callbacks, the output compared by bits with a replay that has storage of its own. `two_threads3 [designs a row] [designs a schedule row]`; `two_threads3_form_N` is callback form N; `_tsan` and `_san` the sanitizers' builds. |
| `terms3.cpp` | together's count of the terms a callback sums, over the third header and callback form 0 (`terms3_serial1`, `terms3_serial2`: the header's other two modes). |
| `pfir3_main.cpp` | The counted workload, by `../second/pfir2_main.cpp`'s method. `pfir3_verify_*` are the same sequences on a host at 2,400 taps with each design's own stage beside them. |
| `CMakeLists.txt` | Builds all of it over a build tree of the library (`THIRD_CATENAE_BUILD`). |
| `table3.py` | Prints `counts_host.json` and `counts_m4f.json` beside `../second/counts_<key>.json`. |
| `counts_host.json`, `counts_m4f.json` | `../count.py`'s records of the 16 workloads on each key. |
| `mutants3.sh` | Nine changes to the two headers, each built and run by the program that ought to fail. |

## Reproducing

From the checkout's root, over the Release build of the library at the `boundary` level in `build/`.
`$D` is `docs/sketches/partitioned_fir`; `$P` holds the first sketch's cross tree of the library
and the plugin (`../README.md` builds them: `$P/build-m4f/catenae`, `$P/plugin/libinsncount.so`);
`$S` is any directory outside the checkout.

```sh
cmake -S $D/third -B $S/build-host -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 -DTHIRD_CATENAE_BUILD=$PWD/build
cmake --build $S/build-host -j2
cmake --build $S/build-host -j2 --target pfir3_verify

$S/build-host/measure3                                   # A: sections 1 to 5
$S/build-host/measure3_serial1; $S/build-host/measure3_serial2
$S/build-host/measure3_san
$S/build-host/terms3; $S/build-host/terms3_serial1
$S/build-host/terms3_serial2                             # is to FAIL, and to be reported
for v in $S/build-host/pfir3_verify_*; do $v; done

$S/build-host/two_threads3 10000 1000                    # B: the member
TSAN_OPTIONS=halt_on_error=0 $S/build-host/two_threads3_tsan 10000 300
$S/build-host/two_threads3_san 5000 300
$S/build-host/two_threads3_form_1 10000 1000             # the function
TSAN_OPTIONS=halt_on_error=0 $S/build-host/two_threads3_form_1_tsan 10000 300
for n in 2 3 4 5 6 7; do                                 # form 2 is to FAIL
    $S/build-host/two_threads3_form_$n 2000 300
    TSAN_OPTIONS=halt_on_error=0 $S/build-host/two_threads3_form_${n}_tsan 2000 0
    $S/build-host/two_threads3_form_$n 0 1000            # the schedule alone
done

cmake -S $D/third -B $S/build-m4f -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON \
      -DTHIRD_CATENAE_BUILD=$P/build-m4f/catenae
cmake --build $S/build-m4f -j2
python3 $D/count.py host $S/build-host --out $D/third/counts_host.json --jobs 2
python3 $D/count.py m4f $S/build-m4f --plugin $P/plugin/libinsncount.so \
        --out $D/third/counts_m4f.json --jobs 2
python3 $D/third/table3.py

sh $D/third/mutants3.sh $PWD $PWD/build $S/mutants

cmake -S $D/third -B $S/build-clang -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=clang++-18 -DCMAKE_C_COMPILER=clang-18 -DTHIRD_SANITIZED=OFF \
      -DTHIRD_CATENAE_BUILD=$PWD/build
cmake --build $S/build-clang -j2 --target measure3 terms3 two_threads3 pfir3_verify
```

`grep -c "catenae/detail\|catenae::detail" $D/third/*.h $D/third/*.cpp` prints 0 for each file.

## Where it was run

Ubuntu 24.04.5 on x86-64 (four cores shared with other work, so no time is quoted), GCC 13.3.0,
Clang 18.1.3, arm-none-eabi-gcc 13.2.1, QEMU 8.2.2, Valgrind 3.22.0, CMake 3.28.3 with Ninja
1.11.1, on 2026-12-23, the checkout at `89eccf2` with another session's uncommitted work on the
feedback delay in the tree, which nothing here runs. Every host program was built with `-Wall
-Wextra -Wpedantic -Wconversion -Wshadow` over the sketches' own headers and no warning, under GCC
and under Clang.
`measure3_san` prints `measure3`'s lines and no report, and `two_threads3_san 5000 300` 18 PASS and
no report. Under Clang `measure3` and `terms3` print GCC's lines, `two_threads3 2000 1000` 18 PASS
with the schedule's rows GCC's, and the sixteen `pfir3_verify_*` PASS. The sanitizers are GCC's:
this machine has no sanitizer runtime for Clang.

The threaded rows' counts differ from run to run, as two threads' do; what is the same every run
is that the replay writes the same bits, and the schedule's rows, which one thread makes.

## The rule, as built

Hop h is the hop made of frames h Hop to (h + 1) Hop - 1 of the input. The state holds the design
its hop was begun with; `set_design()` between calls writes the configuration and nothing else; a
call reads the configuration's design only where a hop begins, with no frame of the hop gathered
and a frame arriving.

- **A design set before a hop's first frame** (h Hop frames consumed, none of hop h gathered) is
  hop h's. A stage that steps writes hop h with the new design, whole. A stage that fades writes
  hop h as the fade from the design hop h - 1 was written with to the new one, both begun at the
  hop's first frame, so where the stage spreads each is spread.
- **A design set inside hop h** (1 to Hop - 1 of its frames gathered) changes nothing of hop h. It
  is hop h + 1's: stepped to there, or faded to there.
- **Two designs set in one hop:** the last alone is read. The first is never read, by any call.
  The same holds for any number set before one hop begins. A design whose view is the one the
  state holds starts no fade and no step; a design set and then the held one set again in the same
  hop leaves every value as it was.
- **`settled(state)`** is false from `set_design()` itself, before any call, while the state may
  still read a design that is not the configuration's. For a stage that fades: from the set until
  the hop faded to the configuration's design is out, which for a design set inside hop h is the
  rest of hop h and all of hop h + 1. For a stage that steps: from a set inside hop h until hop h
  is out; it is true at once for a design set with no frame of a hop gathered, since the design
  the state holds will not be read again. A second design set while the first waits or fades keeps
  it false until the hop that takes the second up is out.
- **A reset with a design waiting** takes the configuration's design up from rest: nothing is
  faded, the design that was held is forgotten, and `settled()` is true.
- A call of no frames takes nothing up.

The table a design views must not be written while a state may read it, which is from the design's
`set_design()` until `settled()` is true with another design in the configuration (T5 is what a
host that writes one anyway gets).

## The one call, as built

```cpp
template <typename Stage, typename State>
bool take_into(Stage& stage, const State& state) noexcept {
    if (stage.settled(state)) {
        release();
    }
    return take([&stage](const T& arrived) noexcept { stage.set_design(arrived); });
}
```

It is named `take_into` because the audio thread's verb at a mailbox is already `take` and at this
exchange too, and the name says where what is taken goes: into the stage. The release is not in
the name because it is the exchange's own bookkeeping, which the caller is being relieved of; a
name that said it (`release_and_take`) would name the thing the caller no longer has to know. It
returns whether a design was set. It asks two members of a stage: `settled(state)` and
`set_design(design)`.

The audio thread's callback, bare and in a chain (`callbacks3.h`, form 0), where together 57 has
five lines and seven:

```cpp
designs.take_into(stage, state);
return stage.run(state, workspace, in, out);
```

```cpp
using held        = catenae::steady<Stage>;
Stage&      stage = catenae::stage<held>(chain).inner();
const auto& state = held::inner_state(Chain::template stage_state<held>(memory.state));
designs.take_into(stage, state);
return chain.process(memory, in, out);
```

The alternative is `sketch3::take_into(designs, stage, state)` (`take_into.h`), the same two
statements by the exchange's public members, the exchange not changed. T11 compares them.

## What it found

### A. The take-up

**T1. Where every design is set before a hop's first frame, the bits are the second sketch's**
(`measure3 1`; note). Both headers compiled in one program over the same designs: no design set (20
Hop + 37 frames, one call and ten splits), and nine designs set with no frame of a hop gathered
(one hop given two, two given the design they hold) in seven splits; `float` and `double`, Hop 64
and 256, 2 by 2 and 3 by 2, step and fade, Spread 0, 1, Hop less a callback and Hop. `7372800 values
compared in 64 rows`, 0 differ, in 0 splits; the sets move 1,664 of 2,560 values in a row that
steps at Hop 64 and 1,790 in one that fades, so the comparison is of something. The 16 counted
workloads say the same on two keys (T8).

**T2. Every value is the rule's, in every split** (`measure3 2`; major, since it is what the card
would say). Twelve scenarios (a design 15/16 of the way into a hop; a second in the same hop; one
with a frame of the hop to come; one with no frame gathered; one inside a hop and another at the
next hop's first frame; one inside each of two hops; the held design again; a design and then the
held one again; one design twice; three in three hops; one at each of three hops' first frames;
one at a hop's first frame and another inside it) by fifteen stages (`float` 64, 256 and 480,
`double` 64, step and fade, not spread and spread) in six splits each, against what the designs'
own stages write (the second header's, step and not spread, each design alone from its reset) and
the fade's formula over them. Every cell prints `0/0/0`: values that differ before, within and
after the hops that take another design up. The same sequences on the counted shape, Hop 512 with
2,400 taps a path: `pfir3_verify_*`, sixteen programs, each `0 of 4096` or `0 of 8192 counted
values differ from what the two designs' own stages say`.

**T3. `settled()` as built, and a reset** (`measure3 2`; minor). Asked in turn (at rest; the held
design set again; another set 10 frames into a hop; 30 frames on; that hop out; one frame of the
next; that hop out; another set with no frame gathered; another over it; the hop that began with
it out), a stage that steps answers `1 1 0 0 1 1 1 1 1 1` and one that fades `1 1 0 0 0 0 1 0 0
1`, not spread and spread alike. With a design set 20 frames into a hop, `a design waiting 0,
after the reset 1, and 0 of 1536 values differ from that design's stage from rest`. That the
answer is safe to act on: 6 random runs of 60 hops a row, a design set before one call in five,
calls of no frame among them, and each table made not a number the moment `settled()` says it is
read no more: `257 sets, 134 hops take another design up, 180 tables made not a number: 0 of 46080
values differ from the rule's, 0 not a number` (135 tables where the stage fades); made so without
asking, 15,104 to 15,552 values are not numbers where it steps and 26,624 to 27,008 where it
fades.

**T4. A stage that steps is no longer always settled** (`measure3 2`, mutant 2 of `mutants3.sh`;
major). together 61 rests on "a stage of `exchange::step` has always settled", so a caller of one
may release in the callback that took. Under this rule a stage that steps keeps reading the design
it began the hop with until the hop is out, and says so (T3's `0 0`). A stage that says it has
settled always, as the second sketch's does, fails here: `measure3 2` 2 FAIL, `two_threads3 2000
300` 3 FAIL of 18 rows, and the thread sanitizer reports the designer's write of a table against
the kernel's read (T15). So there is one callback for both kinds of stage still, but for a new
reason: both must be asked.

**T5. The serial is not needed by anything the rule allows, and mends only some of what it
forbids** (`measure3 3`, `measure3_serial1 3`, `measure3_serial2 3`, `terms3_serial2`; major). The
second sketch counts `set_design()` calls so that a table written again in place and set again is
seen (second 26 to 29). Here `SKETCH3_SERIAL` compiles the count out (0), in as the second sketch
has it under the new take-up (1: a call inside a hop that finds another count, the configuration's
view one the hop reads, makes the hop's spread sums again), or in whatever the configuration's
view (2). The checker's five cases (`../check/rewrite.cpp`) and a sixth of this sketch's (case 6:
B set at hop 5's first frame, so hop 5 fades from A; later in hop 5 the host writes A again in
place and sets nothing), mono, four partitions, Hop 64 in calls of 8 frames, the event 40 frames
into hop 5; "differ" is against the rule's hops over each table's values as they stand when the
hop is written. Rows that spread, of six (Spread 32 and 64 stepping; 1, 32, 63 and 64 fading):

| Case | No serial | Serial 1 | Serial 2 |
|---|---|---|---|
| 1: A written again in place and set again | 6 rows, 64 values of hop 5, -13.8 dB | 0 rows | 0 |
| 2: B set, A written and set again, no call between | 6, 64, -13.8 dB | 0 | 0 |
| 3: A written and set again, then B set, no call between | 6, 64, -13.8 dB | 6, 64, -13.8 dB | 0 |
| 4: A written and set again, a call of no frame, then B set | 6, 64, -13.8 dB | 0 | 0 |
| 5: B set, A written and set again, then B set | 6, 64, -13.8 dB | 6, 64, -13.8 dB | 0 |
| 6: A written in place while hop 5 fades from it, nothing set | 4 (the four that fade), 63, -14.6 dB | the same | the same |
| The first sketch's FINDING (second 27), ten rows | 64 of hop 5's 64 in each of the 8 that spread | 0 | 0 |
| The FINDING through a chain, `catenae::apply_design` | 64 | 0 | 0 |
| A second configuration over the state whose design views the first table, written again (second 29) | 64 | 64 | 64 |
| The FINDING and 2^32 sets in all between two calls | no serial to wrap | 64 | 64 |
| A copy of the stage, each set once; a stage constructed from another design (second 28) | 0 | 0 | 0 |

The decibels are the largest difference against the output's peak; at Spread 63 and 64 they are
-33.7 dB (cases 1 to 5) and -36.2 dB (case 6). In all three builds: a stage that does not spread
differs in 0 values in every case; with the same event at hop 5's first frame, no frame gathered,
every row of every case differs in 0; and no hop but hop 5 differs in any row.

So what a host gets that writes a table in place while a stage may still read it: **the hop in
progress, and no other**, wrong in every value where the stage spreads (63 of 64 where the table
is the one a fade fades from, whose weight at the hop's last frame is nothing), by up to -13.8 dB
of the output's peak in this rig; on one thread a stage that does not spread shows nothing, since
it reads the table once, at the hop's last frame. With the serial the same host gets the same in
cases 3, 5 and 6 (mode 1) or in case 6 (mode 2), and in the two sequences neither mode sees. Mode 2
pays for cases 3 and 5 with the bound T6 measures: `terms3_serial2` prints `20 FAIL`, a callback
summing up to 16 terms where the stage spread over 192 frames sums 4 with no exchange. Mode 1 keeps
the bound (`terms3_serial1`: the figures of `terms3`). The count is 8 bytes of the configuration
and 0 to 16 of the state (T10).

By experiment, then: no. Every sequence the rule allows (a table written before a hop's first
frame, or once `settled()` is true) is exact with no serial, because a hop's sums are begun from
the table as it stands at the hop's first frame and nothing of a table is kept across a hop. What
the serial bought the second sketch was the take-up inside a hop, and that is gone. A host that
breaks the rule is not made safe by either mode, and between two threads it is a race whatever the
stage counts.

**T6. No callback sums more than twice the steady figure, wherever the design arrives**
(`terms3`; major). together 62's method and rig through `take_into`: every path 4 partitions (12
older terms a hop and 4 of partition 0), a design ready at the control side's turn before the
callback `phase` callbacks into the hop, 2 and 3 slots, 392 hops. The most terms one callback
sums:

| Placement | No exchange | Fade, 2 or 3 slots, phase 0, 1, 2, 3 | Step, the same | together 62's form 0, 2 slots | together 62's form 4 |
|---|---|---|---|---|---|
| not spread | 16 | 32, 32, 32, 32 | 16, 16, 16, 16 | 32, 32, 32, 32 | 32 |
| spread over 192 frames | 4 | 8, 8, 8, 8 | 4, 4, 4, 4 | 8, 12, 16, 20 | 8 |
| spread over the hop | 7 | 14, 14, 14, 14 | 7, 7, 7, 7 | 14, 14, 14, 23 | 14 |

The program fails a row that passes twice the first column for a fade and once for a step, and
prints `0 FAIL`. A hop sums at most 32 terms where together's form 0 reached 44 with 3 slots. The
gate together's form 4 writes around the take with a contract member used for something else
(`frames_needed(state, 1) == hop`) is the stage's own here, and the caller writes nothing for it.
What it does to how many designs get through is T13.

**T7. What the wait costs: a hop, for a design set anywhere inside one** (`measure3 4`; minor).
Mono, Hop 512 in callbacks of 64, a design set c callbacks into hop 6; the first output frame that
is not the old design's, and the frames consumed from the set to the return of the callback that
writes it:

| c | second: frame, frames from the set | third: frame, frames from the set | later by |
|---|---|---|---|
| 0 | 3072, 512 | 3072, 512 | 0 |
| 1 | 3072, 448 | 3584, 960 | 512 |
| 2 | 3072, 384 | 3584, 896 | 512 |
| 3 | 3072, 320 | 3584, 832 | 512 |
| 4 | 3072, 256 | 3584, 768 | 512 |
| 5 | 3072, 192 | 3584, 704 | 512 |
| 6 | 3072, 128 | 3584, 640 | 512 |
| 7 | 3072, 64 | 3584, 576 | 512 |

The same four tables for step and fade, not spread and spread over 448. Counted in output frames
the wait is Hop exactly, whatever c past 0, because a new design is heard only from a hop's first
frame in either header: the second sketch hears it in the hop the set fell in, the third in the
next. second 57 worded the wait "at most Hop - 1 frames", which is the wait for the take-up; the
change in what is heard is one hop, or none.

**T8. Instructions: a design set anywhere costs what one set before the hop's first callback
costs** (`count.py host`, `count.py m4f`, `table3.py`; major). second's Table 2 shapes, Hop 512 in
callbacks of 64, spread over 448, 24,000 taps a path; the worst callback (and which of the hop's
eight), and the mean a frame, each also over the same header's row with no design set. The third
header counts the same to the instruction whichever of the three callbacks the design is set
before (in `counts_host.json` the hop's eight counts are equal across the three), so its column
repeats.

One path, 0.5 s:

| Key | Workload | second 57 and 58: worst callback, over none set | third: worst callback, over none set | second: a frame, over none set | third: a frame, over none set |
|---|---|---|---|---|---|
| host | step, none set | 104,577 (8) | 104,546 (8) | 1,085.8 | 1,085.6 |
| host | step, set before callback 4 | 263,959 (4), 2.524 | 104,546 (8), 1.000 | 1,466.9, 1.351 | 1,085.6, 1.000 |
| host | step, set before the completing callback | 554,710 (8), 5.304 | 104,546 (8), 1.000 | 1,964.9, 1.810 | 1,085.6, 1.000 |
| host | fade, none set | 104,847 (8) | 104,824 (8) | 1,086.7 | 1,086.4 |
| host | fade, set before the first callback | 171,428 (8), 1.635 | 171,391 (8), 1.635 | 2,096.4, 1.929 | 2,095.8, 1.929 |
| host | fade, set before callback 4 | 332,730 (4), 3.173 | 171,391 (8), 1.635 | 2,096.3, 1.929 | 2,095.8, 1.929 |
| host | fade, set before the completing callback | 621,756 (8), 5.930 | 171,391 (8), 1.635 | 2,096.3, 1.929 | 2,095.8, 1.929 |
| m4f | step, none set | 96,057 (8) | 96,018 (8) | 1,203.6 | 1,203.5 |
| m4f | step, set before callback 4 | 303,560 (4), 3.160 | 96,018 (8), 1.000 | 1,641.1, 1.364 | 1,203.5, 1.000 |
| m4f | step, set before the completing callback | 614,811 (8), 6.400 | 96,018 (8), 1.000 | 2,216.7, 1.842 | 1,203.5, 1.000 |
| m4f | fade, none set | 96,096 (8) | 96,036 (8) | 1,204.1 | 1,203.7 |
| m4f | fade, set before the first callback | 158,905 (2), 1.654 | 158,869 (2), 1.654 | 2,334.7, 1.939 | 2,334.1, 1.939 |
| m4f | fade, set before callback 4 | 383,002 (4), 3.986 | 158,869 (2), 1.654 | 2,334.5, 1.939 | 2,334.1, 1.939 |
| m4f | fade, set before the completing callback | 674,825 (8), 7.022 | 158,869 (2), 1.654 | 2,334.4, 1.939 | 2,334.1, 1.939 |

True stereo, 0.5 s:

| Key | Workload | second: worst callback, over none set | third: worst callback, over none set | second: a frame, over none set | third: a frame, over none set |
|---|---|---|---|---|---|
| host | step, none set | 264,016 (4) | 264,022 (1) | 3,977.1 | 3,976.8 |
| host | step, set before callback 4 | 1,037,793 (4), 3.931 | 264,020 (1), 1.000 | 5,488.3, 1.380 | 3,976.8, 1.000 |
| host | step, set before the completing callback | 2,035,050 (8), 7.708 | 264,020 (1), 1.000 | 7,498.4, 1.885 | 3,976.8, 1.000 |
| host | fade, none set | 264,132 (4) | 264,037 (1) | 3,978.7 | 3,976.9 |
| host | fade, set before the first callback | 527,942 (1), 1.999 | 527,870 (1), 1.999 | 7,801.9, 1.961 | 7,800.1, 1.961 |
| host | fade, set before callback 4 | 1,301,731 (4), 4.928 | 527,870 (1), 1.999 | 7,801.7, 1.961 | 7,800.1, 1.961 |
| host | fade, set before the completing callback | 2,190,061 (8), 8.292 | 527,870 (1), 1.999 | 7,802.7, 1.961 | 7,800.1, 1.961 |
| m4f | step, none set | 303,789 (4) | 303,789 (1) | 4,490.6 | 4,490.0 |
| m4f | step, set before callback 4 | 1,196,446 (4), 3.938 | 303,789 (1), 1.000 | 6,234.1, 1.388 | 4,490.0, 1.000 |
| m4f | step, set before the completing callback | 2,297,050 (8), 7.561 | 303,789 (1), 1.000 | 8,554.0, 1.905 | 4,490.0, 1.000 |
| m4f | fade, none set | 303,753 (4) | 303,801 (1) | 4,490.3 | 4,490.2 |
| m4f | fade, set before the first callback | 607,191 (1), 1.999 | 607,237 (1), 1.999 | 8,833.3, 1.967 | 8,832.9, 1.967 |
| m4f | fade, set before callback 4 | 1,499,839 (4), 4.938 | 607,237 (1), 1.999 | 8,833.2, 1.967 | 8,832.9, 1.967 |
| m4f | fade, set before the completing callback | 2,439,978 (8), 8.033 | 607,237 (1), 1.999 | 8,832.6, 1.967 | 8,832.9, 1.967 |

So over the spread hop with no exchange the worst callback is 1.000 for a step wherever the design
is set, and 1.635 to 1.999 for a fade, where second 57 has 2.524 to 8.292: 0.130 to 0.515 of the
second header's worst callback on the two keys. The mean a frame of a step is 1.000 where second
58 has 1.351 to 1.905 (the sums made with the old design are no longer dropped: 0.525 to 0.740 of
second's mean), and of a fade 1.929 to 1.967, as second's. With no design set the two headers' worst
callbacks are within 95 instructions of each other on both keys (the take-up's test at a hop's
first frame against the second header's every call). On the host, true stereo, a faded hop's eight
callbacks count 527,870, 510,245, 510,203, 527,815, 510,203, 510,245, 510,218, 386,883 whichever
callback the design was set before, where second's read 264,114, 255,343, 255,323, 1,301,731,
510,328, 510,368, 510,341, 386,955 for one set before callback 4.

**T9. Every counted workload prints one checksum on both keys, and the second sketch's**
(`table3.py`'s last line; note). `16 workloads: 16 print one checksum on every key counted (host,
m4f); 16 of 16 print the second sketch's`. The sequences heard are the same as second's because
`pfir3_main.cpp` sets a design that is to change counted hop h one hop early where it is set past a
hop's first callback (the hop before is the last that fills the ring), which is the wait of T7
written into the workload; the three placements of a set therefore print one checksum each for
step (`f97c438bb9c2c9ce` one path, `985605a5657bdec5` stereo) and one for fade
(`238d4bfc9fbb4be0`, `b4d772cac63d1406`).

**T10. The bytes** (`measure3 5`, by `sizeof` on the host, `float`; note). The configuration is the
design alone, 24 bytes at 1 by 1 and 32 at 2 by 2, where the second header's is 32 and 40; with
the serial compiled in it is the second's. The state latches the hop's design (16 bytes at 1 by 1,
24 at 2 by 2; 16 and 32 with the serial):

| Shape | second: state step, fade | third: state step, fade |
|---|---|---|
| 1 by 1, Hop 64, not spread | 536, 560 | 560, 584 |
| 1 by 1, Hop 64, spread 48 | 1,128, 1,712 | 1,120, 1,688 |
| 2 by 2, Hop 64, not spread | 1,048, 1,088 | 1,080, 1,112 |
| 2 by 2, Hop 64, spread 48 | 2,176, 3,296 | 2,160, 3,256 |
| 2 by 2, Hop 512, not spread | 8,216, 8,256 | 8,248, 8,280 |
| 2 by 2, Hop 512, spread 448 | 16,512, 24,800 | 16,496, 24,760 |

A stage that steps and does not spread now holds a design it did not hold before (24 to 32 bytes
more); a stage that spreads holds a little less than the second's.

### B. One call on the audio thread

**T11. The one call passes between two threads, as a member and as a function**
(`two_threads3_tsan 10000 300`, `two_threads3_form_1_tsan 10000 300`; note). Ten rows of 10,000
designs each (the bare stage fading, not spread and spread, with 2 and 3 slots; stepping, spread;
`gain | steady{stage}`; the first design in no slot), the output compared by bits with a replay on
one thread that holds tables of its own. Under GCC's thread sanitizer each program prints 18 PASS
(the ten rows and eight of the schedule), `differ 0` in every row, and no report; the plain builds
the same (`two_threads3 10000 1000`, `two_threads3_form_1 10000 1000`). One run's rows of the
member under the sanitizer:

| Row | Posted | Taken | Never taken | Settled on a design | Applied before the last had settled | Most callbacks from applied to settled |
|---|---|---|---|---|---|---|
| fade, not spread, 2 slots | 10,000 | 10,000 | 0 | 10,000 | 0 | 7 |
| fade, not spread, 3 slots | 10,000 | 9,947 | 53 | 9,887 | 60 | 11 |
| fade, spread, 2 slots | 10,000 | 10,000 | 0 | 10,000 | 0 | 7 |
| fade, spread, 3 slots | 10,000 | 9,951 | 49 | 6,311 | 3,640 | 11 |
| step, spread, 2 slots | 10,000 | 10,000 | 0 | 10,000 | 0 | 3 |
| step, spread, 3 slots | 10,000 | 9,868 | 132 | 9,657 | 211 | 3 |
| in a chain, fade, spread, 2 slots | 10,000 | 10,000 | 0 | 10,000 | 0 | 7 |
| in a chain, fade, spread, 3 slots | 10,000 | 9,938 | 62 | 5,737 | 4,201 | 11 |
| fade, spread, 2 slots, the first design in no slot | 10,000 | 10,000 | 0 | 10,000 | 0 | 7 |
| fade, spread, 3 slots, the first design in no slot | 10,000 | 9,915 | 85 | 6,072 | 3,843 | 11 |

The most callbacks from a design applied to the stage settled is 7 for a fade with 2 slots in
every run (a design set one callback into a hop: three more of that hop and four of the next), 3
for a step, and up to 11 with 3 slots, where a second design is set while the first waits. Between
the member and the function nothing measured differs: the same rows, the same schedule to the figure
(T13). What differs is who is changed. The member puts a template that names a stage's two members
into the exchange, which until now knew no stage (together 60's question); the function leaves the
exchange as it is and can be written by anyone, in the library or outside it, and nothing stops a
caller writing the three lines himself again. Neither can take the other members away: `take()`
and `release()` are still what a caller of anything but such a stage uses.

**T12. The mistakes still possible: one compiles and fails, five compile and pass** (`callbacks3.h`
forms 2 to 7; `two_threads3_form_N 2000 300` and `two_threads3_form_N_tsan 2000 0`; major for form
2, the rest note). All compile with no warning.

| Form | What the caller writes | Plain, 2,000 designs a row | The schedule on one thread | Thread sanitizer |
|---|---|---|---|---|
| 2 | `take_into`, then his own `release()`, then the run | 10 of 10 rows FAIL: 2,304 to 807,483 values differ a row | 8 of 8 FAIL; with 1,000 designs (`two_threads3_form_2 0 1000`) `differ 126414` of 129,024 values where it fades and 110,592 of 128,512 where it steps | 151 reports, 10 of 10 FAIL, exit 66 |
| 3 | `take_into`, the run, then `release()` once settled (together's form 0's tail kept) | 18 PASS | PASS | no report, 10 PASS |
| 4 | his own `take()` into the stage, then `take_into` | 18 PASS | PASS | no report, 10 PASS |
| 5 | `take_into`, then his own `take()` into the stage | 18 PASS | PASS | no report, 10 PASS |
| 6 | `take_into` twice | 18 PASS | PASS | no report, 10 PASS |
| 7 | the run, then `take_into`, and nothing before the run | 18 PASS | PASS | no report, 10 PASS |

Form 2 is together 58's mistake 1 come back through the new call: the caller's own `release()`
says the design just taken is the only one read, and the stage has not begun a hop with it. Unlike
together's two mistakes it fails on one thread too, because this rig's replay holds tables of its
own; together's schedule passed both of its mistakes. Every report is a race between the
designer's write of a table (`from_spec`, which 77 of the 151 name) and the kernel's read of it (74).
The other five are sound for the reason together 59 gives, which still holds and is now what the
call rests on: `settled()` is false from `set_design()` itself, so no second question in a callback
can release a design the call has just set. A caller's own `take()` whose callable does not set the
design was not built; it would leave the stage settled on a design the exchange believes replaced.
Nothing here refuses form 2: an exchange that has given out `take_into` cannot tell a `release()`
its caller wrote from one a caller without such a stage needs.

**T13. Written before the run, the one call passes a fading stage one design in two hops through 2
slots, where together's three lines pass one a hop** (`two_threads3_form_N 0 1000`, the schedule:
one thread, the control side's turn before every callback with a design ready; beside
`../together`'s `two_threads 0 1000`, `two_threads_ahead 0 1000` and `two_threads_gated 0 1000`,
its forms 0, 3 and 4; major). The bare stage, spread; not spread prints the same.

Fading:

| The callback | Slots | Posted | Taken | Never taken | Most callbacks waited for a slot | Most callbacks from applied to settled | Callbacks for 1,000 designs |
|---|---|---|---|---|---|---|---|
| together form 0: `take`, run, `release` once settled | 2 | 1,000 | 1,000 | 0 | 3 | 4 | 4,007 |
| together form 3: `take`, `release` once settled, run | 2 | 1,000 | 1,000 | 0 | 4 | 4 | 4,007 |
| together form 4: form 0, the take gated to a hop's first callback | 2 | 1,000 | 1,000 | 0 | 3 | 4 | 4,007 |
| third form 0 or 1: `take_into`, run | 2 | 1,000 | 1,000 | 0 | 7 | 7 | 8,003 |
| third form 7: run, `take_into` | 2 | 1,000 | 1,000 | 0 | 7 | 8 | 8,007 |
| third form 3: `take_into`, run, `release` once settled | 2 | 1,000 | 1,000 | 0 | 3 | 4 | 4,007 |
| together form 0 | 3 | 1,000 | 1,000 | 0 | 2 | 4 | 2,007 |
| together form 3 | 3 | 1,000 | 1,000 | 0 | 3 | 4 | 2,007 |
| together form 4 | 3 | 1,000 | 667 | 333 | 3 | 4 | 2,675 |
| third form 0 or 1 | 3 | 1,000 | 1,000 | 0 | 7 | 8 | 4,007 |
| third form 7 | 3 | 1,000 | 1,000 | 0 | 6 | 8 | 4,007 |
| third form 3 | 3 | 1,000 | 1,000 | 0 | 6 | 8 | 4,007 |

Stepping (the third header alone; together's rig fades):

| The callback | Slots | Most callbacks waited for a slot | Most callbacks from applied to settled | Callbacks for 1,000 designs |
|---|---|---|---|---|
| third form 0 or 1 | 2 | 3 | 3 | 4,003 |
| third form 7 | 2 | 3 | 4 | 4,007 |
| third form 3 | 2 | 2 | 3 | 2,007 |
| third form 0 or 1 | 3 | 2 | 3 | 2,007 |
| third form 7 | 3 | 2 | 4 | 2,007 |
| third form 3 | 3 | 1 | 3 | 1,340 |

Every design posted is taken in every row of the third header's, and the replay writes the same
bits. Forms 4, 5 and 6 of T12 print form 0's columns, and the chain's rows the bare stage's. With
2 slots and `take_into` before the run, the release and the take are one moment: the
hop that fades completes in a run, the release is said at the next callback, which is the next
hop's first, the control side can post only after it, and the design it posts is set one callback
into that hop and waits for the hop after. Two hops a design, 8 callbacks, where together's three
lines release straight after the run that completes the fade and the next design is set before
the next hop's first frame: one hop a design. Written after the run (form 7) the call is no
better, since then the take is what comes a callback late. Two things give the hop back: the
release said again after the run (form 3, which is two calls again, though the second cannot be
put in a wrong order: it asks the stage first), or a third slot, with which the control side posts
while the first design waits or fades and `take_into` alone passes a design a hop (4,007). The
third slot does not spend designs here as it does in together 54: there, of two designs applied in
one hop one was never heard alone; here a design set while another fades waits and is faded to in
a hop of its own. Between two real threads a third slot still loses the designs the control thread
posts over one not yet taken (49 to 132 of 10,000 in T11's rows).

The same seen from the terms' rig, where the control side's turn comes once a hop (`terms3`,
"taken" of 392 hops): fading through 2 slots 196 at every phase, through 3 slots 262 at phase 0
and 392 at phases 1 to 3; stepping 392, and 784 through 3 slots at phases 1 and 2, two designs a
hop of which the first is never read.

**T14. In a chain the caller still writes the lookup** (`callbacks3.h`, the chain's form; minor).
The call takes a stage and its state, so inside `gain | steady{stage}` the caller reaches both as
together 64 found: `catenae::stage<held>(chain).inner()` and
`held::inner_state(Chain::template stage_state<held>(memory.state))`, three lines ahead of the one.
together 57's seven lines are five, and the two that could be put in a wrong order are gone; what
together 63 to 65 found of `steady` and the lookup is as it was. The chain's rows pass with the
bare stage's figures (T11).

### C. The checks checked

**T15. Each section's claim fails when the header is wrong, but for one change that is not wrong**
(`mutants3.sh`; note). Nine copies of the sources, one place changed in each, built and run by the
programs that ought to see it. The line is the program's exit, the sanitizer's reports, and its
PASS and FAIL words.

| Mutant | Program: what it printed |
|---|---|
| 1: a design taken up only where a hop's first frame is a call's first | `measure3 1`: 1 FAIL. `measure3 2`: 3 FAIL |
| 2: a stage that steps says it has settled always | `measure3 2`: 2 FAIL. `two_threads3 2000 300`: 3 FAIL, 15 PASS. `two_threads3_tsan 2000 0`: 25 reports, 2 FAIL |
| 3: a stage that fades says it has settled once the faded hop has begun | `measure3 2`: 2 FAIL. `two_threads3 2000 300`: 14 FAIL. `two_threads3_tsan 2000 0`: 79 reports, 8 FAIL |
| 4: a stage that steps completes a hop with the configuration's design | `measure3 3`: 1 FAIL. `measure3 4`: 1 FAIL. `pfir3_verify_stereo_step_spread_set4`: FAIL, `8192 of 8192`. `measure3 2`: exit 139 |
| 5: a faded hop is faded to the configuration's design | `pfir3_verify_stereo_fade_spread_set4`: FAIL, `8192 of 8192`. `measure3 2`: exit 139. `measure3 4`: PASS |
| 6: a faded hop's new design is not spread | `terms3`: 16 FAIL. `measure3 2`: 3 PASS |
| 7: `take_into()` releases without asking the stage | `two_threads3 2000 300`: 17 FAIL, 1 PASS. `two_threads3_tsan 2000 0`: 131 reports, 10 FAIL |
| 8: `take_into()` takes first and asks the stage after | `two_threads3 2000 300`: 18 PASS. `two_threads3_tsan 2000 0`: no report, 10 PASS |
| 9: `take_into()` asks, takes, and releases on the earlier answer | `two_threads3 2000 300`: 18 FAIL. `two_threads3_tsan 2000 0`: 106 reports, 10 FAIL |

Exit 139 is a segmentation fault: the mutant reads one design's table by sums aimed at another's,
past its end (`measure3_san 2` over mutant 5 names the read, in the kernel from `complete()`); it
is a failure, and not the kind the program was written to print. Mutant 5 passes `measure3 4`,
which sets one design and so has no second for the configuration to hold; the workload's check
sees it. Mutant 6 passes every check of bits, as it should: where the terms are summed changes no
value, and only `terms3` counts them. The sanitizer's counts vary from run to run.

**T16. The order inside the call is not pinned by anything measured** (mutant 8; minor). As built
the order is release, then take. The other order, take and then ask, passes every row and prints the
same schedule to the figure: when a design is taken `settled()` is false, so nothing is released
in that call, and when none is taken the two orders are the same statement. The order that fails
is the one that acts on an answer older than the take (mutant 9, which is together 58's mistake 2
inside the call). The design can state the order as written; a test of the bits will not hold it.

## What was not built or measured

- No core but the host and the Cortex-M4F: the M33 and the M55, arm64 and Hexagon were not counted
  or run. The two-thread rows ran on x86-64 alone, where the memory orders are stronger than
  arm64's; the exchange's own sketch ran its interrupt on the M4F, and that was not repeated with
  `take_into`.
- No build at the `audit` level, and none under MSVC or AppleClang; no CMSIS-DSP or vDSP back end.
  C++17 alone. Under Clang the counted workloads were not counted.
- Counted at Hop 512 alone, 0.5 s, one path and true stereo, `float`: no Hop 128, no not-spread
  workload with a design set, no other length. second's Table 3 (the two rules of spreading), its
  designers and its boards' memory were not repeated; the stepped share (`SKETCH2_SHARE_STEPPED`)
  is not carried, and the share is the closed form.
- The serial was measured as two modes of one count. A generation in the design, a checksum of the
  table, or an audit check that a table has not moved under a hop were not built.
- Of the mistakes: a caller's own `take()` that does not set the design, a caller's `release()`
  after the run in place of before, and any mistake on the control side (together's
  `TOGETHER_CONTROL`) were not built. Nothing that would refuse form 2 was built (T12).
- A call that gives 2 slots their hop back in one statement (the release asked again after the
  run, inside the stage's run or by a second member) was not built: form 3 writes it by hand.
- No fixed-point format, no response longer than the binding, no reset between designs through the
  exchange, and nothing of together's sections C and D (the chain's refusals, the lengths) was run
  again.
- No time and no multiple of real time was measured.
