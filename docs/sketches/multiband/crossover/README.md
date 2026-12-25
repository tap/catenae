<!-- Copyright 2026 Timothy Place -->

# The crossover and the band sum

Throwaway evidence for the multiband design, as the rest of the sketch is ([../README.md](../README.md)).
Every number below is printed by a test, a program or a script of this directory, and is kept under
`out/`; each section names the command that prints it. The commands run from `docs/sketches/multiband`.

| File | What it is |
|---|---|
| `../include/sketch/crossover.h` | `crossover<S, Ch, Bands, Order = 4, Redesign = redesign::ramps>`, its spec and its two designs |
| `../include/sketch/band_sum.h` | `band_sum<S, Ch, Bands>`, the plain sum of the bands |
| `crossover_design.cpp` | the designer's numbers (latency, tails, residue), compiled into the library `sketch` |
| `test_*.cpp`, `crossover_generic.h`, `crossover_support.h` | the tests |
| `compile_fail/`, `compile_fail.sh` | what does not compile, with the text each refusal prints |
| `mutants.py` | 32 defects, one at a time, and which the tests miss |
| `sizes.cpp` | the bytes |
| `bounds.cpp` | the designer's bounds against what they bound |
| `workload.cpp`, `per_frame.py` | the counted rows |
| `design_workload.cpp`, `design_cost.py` | what a design costs to make |
| `motion.cpp` | a crossover whose design moves: the peaks, the noise, the lag; and a quiet tone on a constant |
| `rest_probe.cpp`, `rest_loop.sh` | the resting loop a function of each form, one of both or inlined, and calls cut otherwise |
| `paired_poles.sh` | a side's two real poles as one section or as two |
| `rest_board.py` | the resting loop each way on a board, and with no copy made, over nine counted shapes |
| `boards.sh` | the tests on boards, both images of each in one record |
| `last_frame.sh` | a ramp's last frame run by the form's resting function, or in the ramp's own loop |
| `compare_with_model.py` | the stage's flatness beside the model's |

It takes these names of `catenae::detail` beside the seam's (`nodes.h`): `svf_finite`,
`svf_half_damping` and `k_svf_max_ramp_frames` from `catenae/detail/svf_kernel.h`; `k_svf_g_low` and
`k_svf_g_high` from the public header `catenae/svf_design.h`; and `flush_to_zero_as_stated` and
`k_audit_level` for the audit check a recursive stage makes.

## Commands

```sh
./build.sh crossover                                   # g++, the boundary level: 174 tests
LEVEL=audit ./build.sh crossover                       # the audit level
CXX=clang++-18 ./build.sh crossover                    # clang, and with LEVEL=audit
RECORD=1 ./build.sh crossover                          # writes crossover/out/tests-<tree>.txt

crossover/compile_fail.sh                              # crossover/out/compile-fail.txt
python3 crossover/mutants.py                           # crossover/out/mutants.txt (an hour on four cores)
python3 crossover/compare_with_model.py                # crossover/out/flatness-vs-model.txt
"$(./build.sh -t)"/crossover/sketch_crossover_sizes > crossover/out/sizes-host.txt
"$(./build.sh -t)"/crossover/sketch_crossover_bounds > crossover/out/bounds.txt     # half a minute
"$(./build.sh -t)"/crossover/sketch_crossover_motion > crossover/out/motion.txt     # some minutes
crossover/rest_loop.sh                                 # crossover/out/rest-loop.txt
crossover/paired_poles.sh                              # crossover/out/paired-poles.txt
crossover/last_frame.sh                                # crossover/out/last-frame.txt
PLUGIN=/path/to/insn_count.so python3 crossover/rest_board.py m4f    # and m55, host: out/rest-board-m4f.txt
TYPE=Release crossover/boards.sh m4f                   # out/tests-m4f-boundary-Release.txt
crossover/boards.sh m55                                # out/tests-m55-boundary.txt
./count.sh crossover host && python3 crossover/per_frame.py host     # out/icount-host.*, out/per-frame-host.txt
python3 crossover/design_cost.py host                  # out/design-cost-host.txt, from the same counts
PLUGIN=/path/to/insn_count.so ./count.sh crossover m4f && python3 crossover/per_frame.py m4f     # and design_cost.py m4f
```

`build.sh` reads `SKETCH_BUILD` and `GTEST_SOURCE` ([../README.md](../README.md)); the scripts here
read the same two and build on the tree `./build.sh -t` names. `rest_loop.sh` and `paired_poles.sh`
need valgrind, and they and `last_frame.sh` both compilers.

What was run, and where: the four host trees (g++ 13.3 and clang 18.1.3, each at both levels) pass
all 174 tests (172 of GoogleTest's and the two programs), and their four records hold the same lines
but the two the audit level does not run (flush-to-zero off). With `STRICT=1` the part builds under
both compilers with no warning; its tests were not run in those trees. On two boards under QEMU
the 171 tests built there pass at the boundary level: the Cortex-M4F at `-O3` (`boards.sh` with
`TYPE=Release`, `out/tests-m4f-boundary-Release.txt`) and the M55 at `-Os`
(`out/tests-m55-boundary.txt`). Their sweeps are shorter, as the records' own lines say: the ramps
followed by a tail, half of the click's cases and the latency's points in `double` are left out. The
battery does not fit a board's code memory in one image (4 MB, the M55's 2), so the generic harness's
ten tests are an image of their own there, and each record holds both images' lines and sizes; the
M55's second is some 2,064,000 bytes, near its 2 MB, and a record's count of its bytes moves
with where the sketch is: the image holds `crossover_generic.h`'s path as its assertions print it
(`strings IMAGE | grep generic`), and a copy whose path was 46 characters longer made one of 48 bytes
more. The counted rows were counted on the host and on
the M4F, and the resting loop's (`rest_board.py`) on the M55 too. Nothing was built for the M4
without a floating-point unit or the M33, and there is no Hexagon toolchain on this machine, so
nothing was built or counted for Hexagon and no figure for it is estimated.

## What is built

`crossover<S, Ch, Bands, Order, Redesign>` reads `port<S, Ch>` and writes `port<S, Bands * Ch>`, band
b's channel c at `b * Ch + c`, in `float` and `double`, at any order from 1 to 16 and any count of
bands from 2 to 16. The header's opening comment has the tree, the words and the two forms; in
short:

- **The tree.** A range of crossovers is split at its middle one (`lo + (hi - lo - 1) / 2`, the
  smaller half below) by the seam's two-way split; the low side then passes the all-pass of each
  crossover above the middle one in its range, the high side that of each below, and each side is
  split the same way (D'Appolito 1987). The code is one recursion over the seam's tables: no order
  and no count of bands has code of its own.
- **Bands.** 2 to 16. The recursion has no limit of its own; 16 is where the sketch stops
  (`crossover_max_bands`), and the limit that binds first is the configuration's 512 bytes, which
  the stage asserts with its own message. The table under Sizes says how many bands each order
  holds: 16 in `float` at LR4 and LR8, and in `double` 16 at LR4 and 13 (the static form) or 12 at LR8.
- **Two forms, one template.** `redesign::steps`: the state is the sections' memory and nothing
  else, `rests_at_zero`, its design `crossover_design<S, Bands, Order>`, which knows nothing of a
  ramp, and a design set between calls runs from the next frame. `redesign::ramps`: its design is
  `ramped_crossover_design`, that design and `ramp_frames`; it ramps one word a crossover, `g`, by
  the state-variable filter's law, and derives the other words from it each frame.
- **A ramp's length is written.** The moving form is made by `from_spec(spec, ramp_frames)`, on the
  stage or on its design; by the design's `from_table(g, numbers, ramp_frames)`, a constant
  expression; or of a filter and a length, `{filter, ramp_frames}`. 0 is a length like another, and
  jumps. What leaves it out does not compile, in words that say to write it (below). `with_filter()`
  keeps the length its design was given, and `with_ramp_frames()` writes one.
- **`from_spec()`.** `crossover_spec<S, Bands>` holds the `Bands - 1` frequencies, ascending, in
  cycles per sample; `from_bands()` makes one from the seam's list of bands. `crossover_spec{}` is
  `Bands` bands spaced log-evenly from 100 Hz to 10 kHz at 48 kHz, two bands crossing at 1 kHz.
- **Numbers.** Latency: the group delay of the bands' sum at DC, with its largest departure over
  stated points, and not exact. Tails and residue: the longest band's, by a bound over that band's
  path written from the state-variable filter's own and changed where a path is long (below), from
  the design alone in either form.
- **Not here.** Fixed point: catedyn has asked for a crossover and a band sum in Q4.27 later, and
  nothing of this sketch is in it.
- **`band_sum<S, Ch, Bands>`** reads `port<S, Bands * Ch>` and writes `port<S, Ch>`, each output the
  bands' sum from band 0 up, with no state, no latency and no tail.

## What each test shows

`out/tests-host-g++-boundary.txt` is the record quoted below; the other three trees' records hold
the same lines.

| Test | What it shows |
|---|---|
| `CrossoverPlan.SectionCountsAreTheModels` | the tree's count of sections a channel, 2 to 10 bands at orders 1, 2, 3, 4 and 8, is the model's (LR4: 3, 7, 11, 16, 21, 26, 31, 37, 43; LR8: 7 to 95) |
| `CrossoverStage.TraitsOfBothForms` | both forms meet the stage traits: the ports, `rests_at_zero` in the static form alone, a `reset` in the moving one, the design types, the state of the static form the sections' memory alone |
| `CrossoverGenericOrder1`, `2`, `3`, `4`, `8` | catenae's generic harness (reset from any storage, exact counts, the arrival numbers, any split bit for bit) over both forms at 2 to 10 bands, one form at one channel and the other at two, in `float` and `double`; at LR4 each form at both channel counts |
| `CrossoverStage.GenericHarnessAtEveryOrder` | the same harness at 3 bands at every other order from 5 to 16 |
| `CrossoverStageLimits.GenericHarnessAtTheMostBands` | the same at 16 bands (`float` and `double`, LR4) and at 12 in `double` at LR8 |
| `CrossoverStage.TheBandSumAndTheChainWithIt` | `band_sum` passes the harness; `crossover \| band_sum` forms, and the chain's latency and tails are the crossover's |
| `CrossoverStage.TheBandSumIsEveryBandAdded` | the band sum's values: bands that are each a power of two give their exact sum, and after a crossover in a chain the output is the crossover's bands added from band 0 up, bit for bit |
| `CrossoverStage.AChainsFlushIsTheSameInEitherForm` | a chain's flush is the same length whichever form it holds: 7832 frames (practical) and 51639 (exact) in `float` at 4 bands, LR4; 388549 exact in `double` |
| `CrossoverStage.AChainFindsItByTypeAndByName` | `stage<T>(chain)` and `apply_design<T>(chain, design)` by the crossover's type and by a `named` name |
| `CrossoverStage.TheWordsAreTheSeams` | a design's words are the seam's functions of its `g`, bit for bit |
| `CrossoverStage.TheRampsLengthIsTheOneWritten` | `from_spec()`, `from_table()` as a constant and a filter with a length each give a design of the length written, 0 among them; the design is no aggregate and has no default constructor; a table's length above 2^24 frames is refused (`check::table_rejected`) |
| `CrossoverStage.ADefaultSpecIsMade` | `crossover_spec{}` is made at every order and in both forms |
| `CrossoverStage.ADefaultSpecIsMadeAtEveryShape` | the default spec at every order and every count of bands within 512 bytes, 207 shapes in `float` and 136 in `double`: made, its tails counts and its residue at most 1.3e-28 |
| `CrossoverStage.EveryCornerOfTheFormatIsTaken` | 12816 corners a format from its lowest to its highest, orders 1 to 16 at 2 bands: none refused, the largest residue 1.4e-25 |
| `CrossoverStage.AValueThatIsNotFiniteStaysUntilAReset` | the Limit, below, in both forms |
| `CrossoverStage.TheDesignerRefuses` | each refusal and its status, below |
| `CrossoverRamp.AtRestItIsTheStaticForm` | at rest the moving form is the static one bit for bit, outputs and memory |
| `CrossoverRamp.ALengthOfZeroJumps` | a ramp of 0 frames is the static form's step, bit for bit |
| `CrossoverRamp.EveryRampFrameIsAStaticCrossoverOfItsWords` | the oracle: every frame of a ramp is a static crossover of that frame's words, which the test computes itself, run from the memory the frame before left; 540 ramp frames a shape, 14 shapes; and after the ramp lands the two forms are the same bits |
| `CrossoverRamp.ARampStartsWhicheverCrossoverMoved` | a design that moves one crossover alone, each in turn, ramps it: every frame the static crossover of its words |
| `CrossoverRamp.AThirdDesignMidRampStartsFromTheLastFramesWords` | a design set while a ramp runs starts a new ramp from the words the last frame ran |
| `CrossoverRamp.OnlyAFrameStartsARamp` | a call of no frame starts nothing, and a design replaced before a frame ran is never ramped from; a new `ramp_frames` alone starts nothing |
| `CrossoverRamp.AStateThatIsNotFiniteJumps` | from a word that is not finite a new design is jumped to, whatever its ramp, as `svf` does |
| `CrossoverRamp.ARampIsTheSameInAnySplit` | a ramp cut into calls of any lengths gives the same outputs and the same state |
| `CrossoverFloor.ALongRampsFirstWordsAreHeldAtItsLowerEnd` | the ramp's lower bound binds: see the Limits |
| `CrossoverFloor.ALengthPastTheLongestInADesignWrittenByHandRunsAsTheLongest` | 2^24 + 5 and 2^32 - 1 frames, written by `{filter, ramp_frames}` or by `with_ramp_frames()`, run bit for bit as 2^24 does |
| `CrossoverResponse.TheSumIsFlatAsTheModelMeasuresIt` | flatness, below |
| `CrossoverResponse.AtOrderOneTheSumIsTheInput` | at order 1 the sum is the input: within 0.8 of the type's epsilon on noise through 10 bands, both types |
| `CrossoverResponse.EachBandIsTheClosedForm` | each band alone, and their sum, against the closed form of the tree, below |
| `CrossoverResponse.TheBandsArePhasedAsTheirOrderIs` | the phase between neighbouring bands where they cross, below |
| `CrossoverNumbers.TheLatencyIsTheSumsDelay` | the reported latency against the sum's measured group delay, below |
| `CrossoverResponse.TheLatencyIsTheSumsDelayAtEveryOrder` | the same at orders 2 to 16 against the delay worked from the Butterworth poles, 108 layouts an order |
| `CrossoverNumbers.WhereTheDeviationIsPastTheNominal` | orders 3, 7, 11 and 15, below |
| `CrossoverResponse.AfterItsTailEveryBandIsWithinTheResidue` | after the exact tail every band is within the reported residue: at most 0.0343 of it in `float` with flush-to-zero on, over tails to 101421 frames (`double`: 723896) |
| `CrossoverResponse.ThePracticalTailCoversTheDecay` | the practical tail is 1.23 to 8.11 times the frames an impulse's response takes to fall 120 dB, over 21 shapes |
| `CrossoverNumbers.TheRampsFramesAndThenTheTailWereEnough` | the Limit on a running ramp, below |
| `CrossoverNumbers.ANewDesignIsAStepInTheStaticFormAndSmallerOverARamp` | the click, below |
| `CrossoverNumbers.ALowCornerInFloatHoldsAConstantLess` | the Limit at low corners, below |
| `CrossoverNumbers.ARunningRampIsNotInTheTail` | the Limit, below |
| `crossover.sizes`, `crossover.rest_probe` | the two programs run and return 0 |

**The refusals.** `from_spec()` returns `invalid_argument` for a frequency that is not finite and for
frequencies that do not ascend, and `out_of_range` for a frequency outside the format's corners
(`svf_min_frequency`, `svf_max_frequency`), for two neighbours whose `g` is one word, for a pair the
kernel does not accept, and, in the moving form, for a ramp above 2^24 frames. The record's `too
close` lines are the witness of the fourth: 0.01 cycles per sample and the next `float` above it are
one `g`, and are refused.

**What does not compile** (`out/compile-fail.txt`: 19 cases under each compiler, each refused with
its expected text, 17 of them with that one error alone, each control compiling): a ramped design
given to the static form, by its constructor, by `from_spec(spec, frames)` and by `set_design()`;
the moving form with no length, by `from_spec(spec)` on the stage and on its design, by
`from_table(g, numbers)`, and by the static form's design alone given to its constructor, to
`set_design()` and to its design's braces, each saying "a crossover that ramps takes its ramp's
length: write ...; 0 jumps"; one band, seventeen bands, an order of 0 and of 17, a fixed-point
format in either form, no channel, a design past 512 bytes; a band sum of one band, and a band sum
joined to a crossover of another count of bands, which the chain's own message refuses.

## Flatness, the bands and their phase

Measured on the stage by a least-squares fit of a tone at the output, over 2 to 10 bands, 36 tones
and four layouts of crossovers (an octave apart, a third of an octave apart, a third of an octave
apart from 20 Hz, and 40 Hz to 12 kHz), and set beside the model's own table by
`compare_with_model.py`, which reads the model's file when it runs (`out/flatness-vs-model.txt`).
The worst departure of the sum's magnitude from 0 dB over the four layouts:

| Order | `float`, the stage | the model | `double`, the stage | the model |
|---|---|---|---|---|
| LR4 | 0.000798 dB | 0.00080 | 1.4e-12 dB | 9.7e-13 |
| LR8 | 0.000925 dB | 0.00093 | 7.57e-07 dB | 7.6e-07 |
| LR2 | 0.000101 dB | 0.00010 | 1.36e-12 dB | 2.5e-13 |
| 3 | 0.000645 dB | 0.00064 | 2.4e-11 dB | 2.4e-11 |
| 1 | 3.42e-07 dB | 0.00000 | 3.86e-15 dB | 3.9e-15 |

In `float` the stage's figure is within 0.57 to 1.10 of the model's wherever the model prints two
digits. In `double`, LR8's 7.57e-07 is the layout from 20 Hz alone, and is what 20000 frames of
settling leave of the start, as the model says of its own; the other three layouts are at 1.1e-12 or
under. The stage's LR2 and LR4 in `double` stand at 5.4 and 1.4 times the model's, both under
1.5e-12 dB: some hundreds of the type's epsilon, where the stage's sections and the model's
recurrences round in their own orders. The test holds `double` to 1e-11 dB over the three settled
layouts and to 1e-5 over the four, and `float` to 5e-3.

Each band alone, and the sum, against the closed form of the tree (each crossover's sides and
all-passes as functions of its `g`) at 5 tones: within 6.81e-14 (LR4), 9.53e-14 (LR8), 1.08e-13
(orders 5 to 7), 1.07e-13 (9 to 12) and 1.51e-13 (13 to 16) in `double`; within 2.93e-05, 3.81e-05,
1.43e-05, 1.03e-04 and 4.87e-05 in `float`. The closed form's own sum is within 1.2e-15 of
magnitude 1.

The phase between neighbouring bands at their crossover: at 4 bands LR2, LR4 and LR8 are within
0.00103, 0.00231 and 0.000395 degrees of 0 in `float` (2.2e-12 in `double`), and no further with
crossovers a third of an octave apart. At an odd order the two sides of a split are a quarter turn
apart: at 2 bands orders 1 and 3 are within 8.2e-05 degrees of 90. At more than 2 bands how far two
neighbours are from it is the layout's: a Limit, below.

## Latency and tails

`CrossoverNumbers.TheLatencyIsTheSumsDelay` differentiates the phase of the closed form of the sum
in `double`. At every shape it runs the reported nominal latency is the sum's group delay at DC to
the format's precision (3 bands, LR4, a third of an octave apart: reported 43.439770, measured
43.439768; 4 bands, LR8, 40 Hz to 12 kHz: 1058.339600 and 1058.339597), and the reported deviation
is the largest departure over the card's points (DC, Nyquist, and each crossover's corner times
2^(j/4), j from -8 to 8). `CrossoverResponse.TheLatencyIsTheSumsDelayAtEveryOrder` holds both at
every order from 2 to 16, against the delay worked from the Butterworth poles alone.

A crossover's sum is an all-pass whose delay rises from its value at DC to a peak near a corner and
falls to almost nothing at Nyquist, so the deviation is nearly the whole latency (43.25 of 43.44
frames) where the peak is under twice the value at DC, as at most orders. At orders 3, 7, 11 and 15
it is more: the peak is above twice what it is at DC (at 3 bands, a third of an octave apart, order
3 30.72 +/- 33.37 frames, order 7 69.02 +/- 83.44, order 11 107.92 +/- 131.92, order 15 146.93 +/-
185.09).

The lowest band's own delay at DC is the sum's, at every order from 2. At order 1 the sum is the
input, so the latency is 0 +/- 0 and is no band's own delay: a Limit, below.

**The tails and the residue.** A band's path is a cascade of up to 76 sections, where the
state-variable filter has four at most. That filter's own bound, taken over such a path as it
stands, multiplies a factor a section, and in `float` passes the type's largest value: this sketch's
first designer took it so, and refused the default spec at some shapes or gave it a residue near full
scale or a tail that was no count. Three things are changed, each written in `crossover_design.cpp`:

- the powers of a section's transition are bounded through its Schur form, whose element above the
  diagonal is of the order of `g`, where the filter's designer takes the square root of 2;
- the bound's running sums carry a scale of their own, so that they do not overflow;
- what a section's flushed values can hold the band's output at is taken through the rest of the path
  at once, by Carlson's inequality on that path's impulse response, and not a factor a section.

`from_spec()` refuses a design whose residue is not finite; no spec the format takes was found to
reach that, and no test does. `out/bounds.txt` holds each bound against what it bounds: a
transition's powers, a node's largest magnitude and slope, and the sum of the magnitudes of the
impulse response of every end of every band's path, which the bound is 2.99 to 1.09e+05 times. A
power's in `float` is as little as 0.9976 of what is measured, the rounding of an exponential over many
frames; the exact tail was held on the output at every shape tested. The residue is still far above what is held, and far below the last bit of a 24-bit sample.

**The longest of the bands.** The designer takes the largest of the bands' tails. At an odd order a
band that has passed no pole of a low crossover rings for less: `out/bounds.txt` has the longest
band's tail over the highest band's, up to 26.9 times at order 1, 2.9, 3.2 and 3.3 at orders 5, 9
and 13, and at most 1.21 at every other order. So the maximum is needed, and two mutants that leave
it out are killed.

## Sizes

`out/sizes-host.txt`, on a host whose pointer is 8 bytes. The configuration is the stage, which
holds its design; neither form has a workspace; `band_sum`'s configuration and state are empty types.

| Type | Bands | Order | Sections a channel | Words a crossover | Configuration: steps, ramps | State, steps: 1 ch, 2 ch | State, ramps: 1 ch, 2 ch |
|---|---|---|---|---|---|---|---|
| `float` | 2 | LR4 | 3 | 3 | 48, 56 | 24, 48 | 40, 64 |
| `float` | 3 | LR4 | 7 | 3 | 56, 64 | 56, 112 | 84, 140 |
| `float` | 4 | LR4 | 11 | 3 | 72, 80 | 88, 176 | 128, 216 |
| `float` | 8 | LR4 | 31 | 3 | 120, 128 | 248, 496 | 336, 584 |
| `float` | 10 | LR4 | 43 | 3 | 144, 152 | 344, 688 | 456, 800 |
| `float` | 4 | LR8 | 25 | 5 | 96, 104 | 200, 400 | 240, 440 |
| `float` | 10 | LR8 | 95 | 5 | 216, 224 | 760, 1520 | 872, 1632 |
| `double` | 4 | LR4 | 11 | 3 | 104, 112 | 176, 352 | 256, 432 |
| `double` | 10 | LR4 | 43 | 3 | 248, 256 | 688, 1376 | 912, 1600 |
| `double` | 4 | LR8 | 25 | 5 | 152, 160 | 400, 800 | 480, 880 |
| `double` | 10 | LR8 | 95 | 5 | 392, 400 | 1520, 3040 | 1744, 3264 |

The file has every row (2, 3, 4, 8 and 10 bands, LR4 and LR8, both types, and LR2). The moving form's
state adds, for each crossover, the goal's `g`, a step and a lower bound, and a count of frames; its
design adds `ramp_frames`.

The most bands, to the sketch's 16, whose design is within 512 bytes (steps, ramps):

| Order | 1 | 2 | 3 | 4 | 5, 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `float` | 16 | 16 | 16 | 16 | 16 | 16, 15 | 16 | 13, 12 | 16, 15 | 11, 10 | 16 | 9 | 13, 12 | 8 | 14 |
| `double` | 16 | 16, 15 | 16, 15 | 16 | 11, 10 | 8 | 13, 12 | 7, 6 | 8 | 6, 5 | 9 | 5 | 7, 6 | 4 | 7 |

## Counts

`workload.cpp` is one scenario a binary: 1000 buffers of 64 frames through the static form, the
moving form at rest, or the moving form with a new design before every buffer and a ramp of 64
frames, so every frame ramps. `count.sh` counts them as the ratchet counts a row, and `per_frame.py`
divides by the 64000 frames. Instructions a frame (a stereo frame is two samples in and two for each
band out):

| Bands | Order | Channels | Type | Host: static, at rest, ramping | M4F: static, at rest, ramping |
|---|---|---|---|---|---|
| 2 | LR4 | stereo | `float` | 146.8, 152.4, 220.3 | 83.1, 86.6, 110.2 |
| 3 | LR4 | stereo | `float` | 342.1, 349.6, 358.3 | 153.7, 157.2, 209.4 |
| 4 | LR4 | stereo | `float` | 512.8, 525.9, 547.8 | 348.8, 249.2, 366.0 |
| 8 | LR4 | stereo | `float` | 1504.6, 1486.1, 1562.3 | 1246.2, 838.3, 944.6 |
| 10 | LR4 | stereo | `float` | 2089.6, 2125.6, 2097.8 | 1749.3, 1170.2, 1319.0 |
| 4 | LR4 | mono | `float` | 253.5, 267.7, 430.9 | 177.6, 124.9, 168.5 |
| 4 | LR2 | stereo | `float` | 211.1, 217.0, 287.6 | 127.4, 124.6, 173.3 |
| 4 | LR8 | stereo | `float` | 1142.9, 1161.9, 1222.1 | 976.5, 655.4, 733.3 |
| 4 | LR4 | stereo | `double` | 514.8, 530.0, 547.0 | 16039.7, 16011.1, 19014.0 |

(`out/per-frame-host.txt` from `out/icount-host.json`, g++ 13.3 at `-O3`; `out/per-frame-m4f.txt`
from `out/icount-m4f.json`, arm-none-eabi-g++ 13.2.1, Release as `count.sh` builds a board's rows,
under QEMU's counting plugin. The M4F's `double` is software.) On both keys the moving form at rest
prints the static form's checksum in every row. On the host it costs from 1.2 % less to 5.6 % more
than the static form. On the M4F the static column is the dearer from 4 bands up, by as much as half
again, and that is this row's shape and not the form's: the row calls `run()` bare, at one call site,
with a design that is a constant the compiler sees, and g++ copies the resting loop for that call and
folds the words, which costs more there than reading them. In a chain, which is how a stage is run,
the static form costs what one function of both forms costs, to the instruction, its design a
constant or hidden (choice 6). Bare with the design hidden it counts 0.9 %
less than one function at 4 bands and 0.2 % less at 10 (`out/rest-board-m4f.txt`).

## Choices the design must record

Each is a choice this sketch made where the answers left room, with what was measured.

1. **The words a design holds.** For each crossover: `g`; a first-order section's `G` where the
   split's Butterworth has a real pole; and each pair's `a1` and `a2`. A pair's `k` is a constant of
   the order (the seam's `butterworth_k`) and is in no design. That is `crossover_words(Order)`
   numbers a crossover, 3 at LR4 and 5 at LR8, beside the design's `svf_numbers`.
2. **What ramps.** One word a crossover, `g`, linearly, by the state-variable filter's law: each
   frame's `g` is the goal less the step times the frames left, held at or above the lower of the
   two ends, never accumulated. The other words are derived from it each frame by the seam's own
   functions. A ramp's last frame is a frame at rest: it runs the design's own words, by the form's
   resting function, and not in the ramp's loop. `out/last-frame.txt` has why, over 198 shapes:
   in the ramp's loop, with `-ffp-contract=fast -march=haswell`, that frame is not the static form's
   in 31 shapes under clang and 1 under g++ with the words copied, and in 14 and 1 with them derived;
   by the resting function it differs in none.
3. **When a ramp starts.** In the first call of a frame or more whose design's `g` words are not the
   ones the state is going to, from the words the last frame ran. A call of no frame starts nothing;
   a design set and replaced before a frame ran is never ramped from; a new `ramp_frames` alone
   starts nothing. A ramp runs on each crossover whose `g` moved and on no other. From a word that is
   not finite the new design is jumped to.

   A ramp's length is always written, as `ramped_biquad`'s is, and each way there was to a length
   nobody wrote is closed: the second argument of `from_spec()` has no default; `from_table()` has a
   third; `ramp_frames` has no default of its own; and the design has constructors where
   `ramped_biquad_design` is an aggregate, since an aggregate takes `{filter}`, and with it
   `set_design({filter})`, and makes the length 0 in silence. Two ways stay, since a length was
   written in each: `with_filter()` keeps its design's, and empty braces written in the length's
   place, `{filter, {}}`, are 0.

   Two things the words do not reach. **A type trait sees no refusal.** The constructor a filter alone
   is refused in is declared, and its body is what does not compile, so
   `std::is_constructible_v<design, filter>`, `std::is_convertible_v<filter, design>` and
   `std::is_constructible_v<crossover, filter>` are all true (`CrossoverStage.TheRampsLengthIsTheOneWritten`
   pins it), as they are for the ramping bank and for the static form's constructor from a ramped design,
   and code that chooses by such a trait chooses the refusal. Deleting the constructor makes the traits
   answer false and takes the words away: both compilers then print that a deleted constructor was
   called and not what to write, and C++17 has no reason to give a deletion. **A length converts.** It is
   a `std::uint32_t`, and `from_spec(spec, false)` is a jump, `from_spec(spec, 480.7)` is 480 frames and
   `from_spec(spec, -1)` is a length past 2^24, which compiles and is refused when it runs; between
   braces, `{filter, -1}` and `{filter, 480.7}` are narrowing and do not compile. g++ says nothing of the
   three under `-Wall -Wextra -Wpedantic` and warns of the last two under catenae's own set, which has
   `-Wconversion` and `-Wsign-conversion`; of `false` neither says a word. `ramped_biquad_design::from_spec`
   has the same signature and takes the same arguments.

   **A length past 2^24 written by hand runs as 2^24.** The makers refuse one, `out_of_range` or
   `check::table_rejected`; `{filter, ramp_frames}` and `with_ramp_frames()` hold what they are given, and
   the stage holds the ramp to the longest, whose count of frames a `float` has exactly. The card says so
   (`CrossoverFloor.ALengthPastTheLongestInADesignWrittenByHandRunsAsTheLongest`).
4. **Too close.** Two neighbouring crossovers are refused where their `g` is one word of the format
   (`out_of_range`), and by nothing wider: the tree is exact for any two distinct corners, and how
   far apart two bands should be is the caller's. The witness is the record's `too close` lines.
5. **The default spec.** `Bands` bands spaced log-evenly from 100 Hz to 10 kHz at 48 kHz, the
   crossovers the geometric means of neighbouring centres, so two bands cross at 1 kHz.
6. **The resting loop is a function of each form, out of line, and the same bits are promised with
   contraction off alone.** Each form's `run` calls its own, marked `CATENAE_NOINLINE` as the library
   has it; a compiler may copy it. That the two forms at rest are the same bits, outputs and memory,
   is held where no multiply and add may be fused, as the tests and catenae's battery are built
   (`CrossoverRamp.*`, `crossover.rest_probe`). Under a consumer's flags it is no promise, and
   `out/rest-loop.txt` says what was seen: it compiles the loop three ways
   (`SKETCH_CROSSOVER_SHARED_REST`: 1, a function of each form, the default; 2, one function that
   both call and no compiler may copy; 0, inlined into each form), under g++ and clang, at the
   compilers' defaults and with `-ffp-contract=fast -march=haswell`, and compares the two forms over
   198 shapes: every order at 2, 3 and 4 bands, one channel and two, both types, and six shapes of
   more bands. At the defaults, where nothing is fused on this target, they differ in no value any
   way. Where a multiply and an add may be fused, two functions of one text were compiled to one
   arithmetic in every shape tried: outside a ramp the forms differed in none of the 198, as one
   function did, and nothing holds a compiler to that. Inlined into each form they differed, outside
   the ramp, in 5 shapes under g++ and in 2 under clang (how many follows what else the image
   holds, since the compiler inlines by a budget).

   A consumer's flags move the bits of one form too. With `-ffp-contract=fast -march=haswell` g++
   fuses a loop's body and its remainder differently, so the static form's own output changes when
   its calls are cut into 1, 37 or all of its frames where they were 64, in 4 of the 198 shapes, all
   mono of 3 bands at orders 3 and 5, by 3.73e-09 at most in `float`; at the defaults in none, and
   under clang in none.

   The counts, for stereo, 4 bands, LR4 in `float` (instructions a frame: static, moving at rest,
   ramping):

   | Build | A function of each form | One function of both | Inlined into each |
   |---|---|---|---|
   | g++, defaults | 512.8, 525.9, 547.8 | 525.3, 525.9, 547.8 | 512.9, 537.9, 534.4 |
   | g++, fast and haswell | 304.8, 324.0, 352.4 | 323.3, 324.0, 352.4 | 320.9, 294.0, 336.1 |
   | clang, defaults | 558.1, 559.1, 641.9 | 558.1, 559.1, 641.9 | 558.3, 554.8, 647.5 |
   | clang, fast and haswell | 371.8, 372.8, 445.7 | 371.8, 372.8, 445.7 | 371.9, 370.5, 451.2 |

   Under g++ the static form's function is copied for its one call site's constants (a `.constprop`
   clone), which is what it saves over one function that may not be copied: 2.4 % at the defaults and
   5.7 % with FMA, at this shape, the moving form being the same either way. clang makes no such copy
   and counts the two the same. The static form as a constant expression, its words in read-only
   memory, counts the same as one in memory that nothing writes, in all twelve builds.

   **Called bare on a board, the copy can cost half again.** `out/rest-board-m4f.txt`, `rest-board-m55.txt` and
   `rest-board-host.txt` (`rest_board.py`) count nine shapes four ways, the three above and a function of each form with g++
   told to make no copy (`-fno-ipa-cp`), the static form's design a constant the compiler sees
   (*folded*) and hidden from it. Over one function of both, for a function of each form:

   | | folded | hidden | moving, at rest |
   |---|---|---|---|
   | The host, the nine shapes | -4.3 to +1.3 % | -2.9 to +4.6 % | 0 |
   | M4F, 2 and 3 bands LR4 | -2.5 and -1.4 % | -2.5 and -1.4 % | 0 |
   | M4F, 4, 8 and 10 bands LR4, stereo | +40.2, +48.8 and +49.7 % | -0.9, -0.3 and -0.2 % | 0 |
   | M4F, 4 bands LR4 mono; LR2; LR8; LR4 `double` | +43.7; +3.1; +49.1; +0.2 % | -0.9; -1.7; -0.3; -0.2 % | 0 |
   | M55, the nine shapes | -1.8 to +6.8 % | -0.5 to +0.2 %, and +19.9 % at 2 bands | 0 |

   These rows call `run()` bare, at one call site, and the dearer ones are the copy g++ makes for
   that call with a constant design. A stage runs in a chain, and there it is not seen: a function
   of each form costs what one function of both does, not one instruction apart, on all five keys,
   over seven shapes and twelve chains with a sum, the design a constant or hidden
   (`../bench/README.md`, **i**, over `../bench/out/tables.txt`). So the choice stands on every key
   counted, and nothing is left of it to settle but on Hexagon, which was not counted. Bare, a
   function of each form that is not copied counts what one function of both does in every row, on
   both boards and on the host. Inlined it is worse again (up to +50.0 % on the M4F and +72.6 % on
   the M55).
7. **A side's two real poles as one section** (`SKETCH_CROSSOVER_PAIRED_POLES`, on by default). At
   orders 2, 6, 10 and 14 each side of a split has two first-order sections at the crossover's
   corner. The sketch runs them as one second-order section of Q 1/2 (`k` = 2), as the model's tree
   has them; the seam's `split_sections()` lists the two first-order sections. `out/paired-poles.txt`
   has both ways. At LR2, stereo, 4 bands, `float`:

   | | Paired | Unpaired |
   |---|---|---|
   | Sections a channel, words a crossover | 5, 4 | 11, 2 |
   | Configuration (steps, ramps), state at 2 channels (steps, ramps) | 80, 88; 64, 104 bytes | 56, 64; 88, 128 bytes |
   | g++: static, at rest, ramping | 211.1, 217.0, 287.6 | 257.3, 265.5, 294.5 |
   | clang: static, at rest, ramping | 319.4, 320.3, 382.4 | 321.3, 322.2, 351.8 |
   | Flatness, `float`, the four layouts | 0.000101 dB | 1.16e-05 dB |
   | Bands against the closed form, `float` | 9.62e-06 | 1.98e-07 |

   Paired is 18 % fewer instructions under g++ (2 % ramping); under clang it is 0.6 % fewer at
   rest and 9 % more ramping. It is 24 bytes less state at two channels and 24 more of
   configuration. Unpaired is 8.7 times flatter in `float` at LR2, a first-order section having no
   `a2` to round. In `double` the two are the same to the digits
   printed. The response tests pass either way. With it off the tree's count of sections is not the
   model's, so `CrossoverPlan.SectionCountsAreTheModels` is the paired form's.
8. **The latency's points.** The deviation is the largest departure of the sum's group delay over
   DC, Nyquist and each crossover's corner times 2^(j/4), j from -8 to 8, as the state-variable
   filter's card takes stated points. Between them is a Limit, below.

**What a design costs** (`out/design-cost-host.txt`, `out/design-cost-m4f.txt`): `from_spec()` is
35,820 instructions at 4 bands LR4 on the host and 40,944 on the M4F, 1.1 and 1.8 buffers of 64
stereo frames of the static form, and 229,706 and 251,940 at 10. Nearly all of it is the numbers a
design reports: the bound under the tails is 34 to 74 % over the shapes counted, less the more bands
there are, and the latency's points most of the rest. `from_table()` of numbers made once is 361 and
328 at 4 bands.

## Limits

Each was measured; the test or the file that holds it is named.

1. **A running ramp is in no tail.** The tails are the design's alone, so while a ramp runs the
   design's tail is the goal's. From 40 Hz toward 8 kHz over 48000 frames the design's practical
   tail is 32 frames (the old design's was 5361), and after 32 frames of zero input the output is
   27.6 dB below the peak, not 120 (`CrossoverNumbers.ARunningRampIsNotInTheTail`). A chain's flush
   is the same length in either form, as asked. A caller who waits for the ramp's frames and then for
   the new design's practical tail had enough in each of 8 ramps, the output at least 229.8 dB below
   the peak (`CrossoverNumbers.TheRampsFramesAndThenTheTailWereEnough`): measured, not proven.
2. **At an odd order the bands are not in phase, and by how much depends on the spacing.** The two
   sides of an odd-order split are a quarter turn apart at every frequency. At more than 2 bands a
   neighbour has passed the other splits' sides too, and at 4 bands two neighbours depart from 90
   degrees where they cross by up to these, in `double`
   (`CrossoverResponse.TheBandsArePhasedAsTheirOrderIs`, each angle within 0.0024 degrees of the
   closed form's):

   | Crossovers | Order 1 | 3 | 5 | 7 |
   |---|---|---|---|---|
   | 40 Hz to 12 kHz | 5.9 | 0.0164 | 4.8e-05 | 1.4e-07 |
   | an octave apart | 53.2 | 14.3 | 3.62 | 0.91 |
   | a third of an octave apart | 76.9 | 53.1 | 35.0 | 22.5 |

   So a gain that differs between two bands adds to a sum whose phase is the layout's. The sum with
   every band at one gain is all-pass at every order; "bands in phase" is the even orders'.
3. **The latency's deviation is over stated points, and order 1's latency is no band's delay.** Over
   64 points to the octave the sum's delay departs from the nominal by at most 1.0715 of the reported
   deviation, at order 13, over 108 layouts at each order from 2 to 16, 100 of them drawn at random:
   the largest of those tried, not a bound
   (`CrossoverResponse.TheLatencyIsTheSumsDelayAtEveryOrder`). At order 1 the reported 0 is the
   sum's, while the lowest band's own delay at DC is 202.0045 frames at 4 bands from 40 Hz to 12 kHz
   (`CrossoverNumbers.TheLatencyIsTheSumsDelay`).
4. **A ramp's frames are the static form of their words only where neither is contracted.** With
   contraction off, as the sketch's tests and catenae's battery are built, every ramp frame is a
   static crossover of that frame's words, bit for bit (the oracle). With `-ffp-contract=fast
   -march=haswell` a ramp's frames before its last differ from it in some value in 117 of the 198
   shapes under clang and in 3 under g++, since the ramp's loop fuses differently from the resting
   one; at rest, at the ramp's last frame and after it the two forms were seen to differ in no value,
   which is no promise (`out/rest-loop.txt`, choice 6).
5. **The ramp's lower bound binds, rarely.** Of 3600 long `float` ramps searched, the first word of
   15 computes below the ramp's start, and the stage runs the start instead: one of 10000000 frames
   from `g` 0.000490088481 computes 0.00048828125 (`CrossoverFloor`).
6. **`double` at low corners needs its settling.** LR8 from 20 Hz measures 7.57e-07 dB over 20000
   frames where the other layouts measure 1.1e-12: the start not yet decayed, not the tree.
7. **The practical tail is a bound, not the decay.** It is 1.23 to 8.11 times the frames an
   impulse's response takes to fall 120 dB, over 21 shapes: 1.23 to 4.36 at orders 1 to 4, up to
   6.65 at LR6 and 5.88 at LR8, and up to 8.11 from LR10 (LR14, 5 bands)
   (`CrossoverResponse.ThePracticalTailCoversTheDecay`, a line a shape).
8. **A new design under a signal clicks in the static form, and a ramp makes that smaller.** The
   static form runs the new words over the memory the old ones left, and what jumps is the output's
   value: LR4, 2 bands, 500 to 2000 Hz under a 1 kHz sine of peak 1, the largest step between two
   frames of the sum is 0.1308 before, 0.3110 at the new design, and 0.1578, 0.1358 and 0.1313 over
   ramps of 64, 480 and 4800 frames. From 40 to 8000 Hz under 50 Hz it is 0.0065, 0.7014 and, over
   480 frames, 0.0614. A ramp is not smaller in everything: from 8000 to 200 Hz under 1 kHz the sum
   reaches 1.40 after the step and 1.97 over 480 frames. `out/motion.txt` has the peaks over 111
   tones and every phase, one redesign and one every 64 frames, and two designs in turn under noise:
   a tone of peak 1 gives a sum of up to 6.68 after a step and 3.68, 3.36 and 2.81 over 64, 480 and
   4800 frames, at 2 bands LR8 from 15 kHz to 100 Hz. No bound is claimed. The words between two
   designs in a ramp are no design of the designer's
   (`CrossoverNumbers.ANewDesignIsAStepInTheStaticFormAndSmallerOverARamp`).
9. **A value that is not finite stays until a reset.** One such sample in a channel leaves every band
   of that channel not finite, and neither a new design nor a ramp clears it; the other channels
   never see it. `sanitize` ahead of the crossover is the remedy, as it is for `biquad` and `svf`
   (`CrossoverStage.AValueThatIsNotFiniteStaysUntilAReset`).
10. **`float` at the lowest corners.** Crossing at 5 Hz, 2 bands, the sum of a constant is off it by
   0.0012, 0.0041 and 0.0044 dB at LR4, LR8 and LR16, past the 0.001 dB of the layouts above
   (`CrossoverNumbers.ALowCornerInFloatHoldsAConstantLess`).
11. **One count of frames serves every crossover.** Moving one starts every running ramp again, so
    an upper crossover sent over 4800 frames lands at 7200 when a lower one is moved at 2400
    (`out/motion.txt`, D). Under a design every 64 frames the crossover is behind a knob of 200 to
    4000 Hz in a second by up to 0.037 octaves with a ramp of 480 frames and 0.373 with 4800 (E).
12. **A quiet low tone on a constant is lost in `float`.** On a constant of 0.5 a 20 Hz tone at -80
    dBFS is 0.137 dB low through 4 bands LR4 from 100 Hz and 0.253 through 10 from 45 Hz, and at
    -100 dBFS 10.683 and 44.748 dB low; alone it is right to the digits printed (F).

## The mutants

`mutants.py` copies the sketch, breaks one thing in the copy, and builds and runs the tests there
(g++, the boundary level, the host): 32 defects in the header, the band sum and the designer.
`out/mutants.txt` lists, for each, the tests that fail, and ends with the survivors.

Of the 32, 29 are killed, 28 by a test that fails and one (`table_length_lost`) by a test's static
assertion, so that the part does not build, and three survive:

- `growth_scale_lost` and `residue_of_the_last_section`: the tail's bound forgets what it took its
  scale down by, and the residue counts the last section of a path alone. The tests read a tail and a
  residue from outside, and both bounds are loose enough there to hide it. `bounds.cpp` works the two
  sums again in `double` with no scale and section by section, over every order and 2 to 16 bands: the
  growths' logarithms agree within 2.3e-05 nepers in `float`, of up to 226.3 where the type's largest
  value is at 88.7, and the residues' sums within 5.6e-07 (`out/bounds.txt`). It is a program and not
  a test, so no mutant is run against it by the script.
- `last_frame_derived`: a ramp's last frame runs in the ramp's loop, its words derived from the goal's
  `g`. With contraction off, as the tests are built, those are the design's words and that frame is
  the resting function's, bit for bit, so no test can tell. `last_frame.sh` can, under a caller's
  flags (choice 2).
