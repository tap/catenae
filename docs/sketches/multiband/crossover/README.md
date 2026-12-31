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
| `mutants.py` | 37 defects, one at a time, and which the tests miss |
| `sizes.cpp` | the bytes |
| `bounds.cpp` | the designer's bounds against what they bound |
| `workload.cpp`, `per_frame.py` | the counted rows |
| `design_workload.cpp`, `design_cost.py` | what a design costs to make |
| `motion.cpp` | a crossover whose design moves: the peaks under tones to 20 kHz with corners to 16 kHz, at 2 and 4 bands (`loud.cpp` has the whole range); the noise, the lag; and a quiet tone on a constant |
| `loud.cpp` | how loud a move is by where the old corners were, under any input and under tones, over the whole range of corners, at every order, by bands and by rate, and by climbs over many bands' corners; the click by the tone's phase; a knob |
| `still.cpp` | one that stands still over the whole range: bands at unequal gains, the delay, `float` at low corners and its noise, the headroom at rest, what it rests at, one set of numbers for a range |
| `stack.sh`, `stack.py` | the stack its designer takes on an M4F, by shape: `from_spec()`'s own frame, and the whole call's through GCC's call graph |
| `rest_probe.cpp`, `rest_loop.sh` | the resting loop a function of each form, one of both or inlined, and calls cut otherwise |
| `paired_poles.sh` | a side's two real poles as one section or as two |
| `rest_board.py` | the resting loop each way on a board, and with no copy made, over nine counted shapes |
| `boards.sh` | the tests on boards, both images of each in one record |
| `last_frame.sh` | a ramp's last frame run by the form's resting function, or in the ramp's own loop |
| `compare_with_model.py` | the stage's flatness beside the model's |

It takes these names of `catenae::detail` beside the seam's (`nodes.h`): `svf_finite`,
`svf_half_damping` and `k_svf_max_ramp_frames` from `catenae/detail/svf_kernel.h`; `k_svf_g_low` from the public
header `catenae/svf_design.h`; and `k_audit_level` for the audit check a recursive stage makes, by
`catenae::flush_to_zero_as_stated`, which the library made public after the sketch was written and the
sketch's two headers name there. `nodes.h` marks its two section functions with the library's own
`CATENAE_ALWAYS_INLINE` (`catenae/compiler.h`).

## Commands

```sh
./build.sh crossover                                   # g++, the boundary level: 211 tests
LEVEL=audit ./build.sh crossover                       # the audit level
CXX=clang++-18 ./build.sh crossover                    # clang, and with LEVEL=audit
RECORD=1 ./build.sh crossover                          # writes crossover/out/tests-<tree>.txt

crossover/compile_fail.sh                              # crossover/out/compile-fail.txt
python3 crossover/mutants.py                           # crossover/out/mutants.txt (an hour on four cores)
python3 crossover/compare_with_model.py                # crossover/out/flatness-vs-model.txt
"$(./build.sh -t)"/crossover/sketch_crossover_sizes > crossover/out/sizes-host.txt
"$(./build.sh -t)"/crossover/sketch_crossover_bounds > crossover/out/bounds.txt     # half a minute
"$(./build.sh -t)"/crossover/sketch_crossover_motion > crossover/out/motion.txt     # some minutes
crossover/loud.sh                                      # crossover/out/loud.txt (an hour and a quarter, two parts at a time)
"$(./build.sh -t)"/crossover/sketch_crossover_still > crossover/out/still.txt       # half a minute
crossover/stack.sh                                     # crossover/out/stack.txt
crossover/rest_loop.sh                                 # crossover/out/rest-loop.txt
crossover/paired_poles.sh                              # crossover/out/paired-poles.txt
crossover/last_frame.sh                                # crossover/out/last-frame.txt
PLUGIN=/path/to/insn_count.so python3 crossover/rest_board.py m4f    # and m55, host: out/rest-board-m4f.txt
TYPE=Release crossover/boards.sh m4f                   # out/tests-m4f-boundary-Release.txt; LEVEL=audit for the other
crossover/boards.sh m55                                # out/tests-m55-boundary.txt
./count.sh crossover host && python3 crossover/per_frame.py host     # out/icount-host.*, out/per-frame-host.txt
python3 crossover/design_cost.py host                  # out/design-cost-host.txt, from the same counts
PLUGIN=/path/to/insn_count.so ./count.sh crossover m4f && python3 crossover/per_frame.py m4f     # and design_cost.py m4f
```

`build.sh` reads `SKETCH_BUILD` and `GTEST_SOURCE` ([../README.md](../README.md)); the scripts here
read the same two and build on the tree `./build.sh -t` names. `rest_loop.sh` and `paired_poles.sh`
need valgrind, and they and `last_frame.sh` both compilers.

What was run, and where: the four host trees (g++ 13.3 and clang 18.1.3, each at both levels) pass
all 211 tests (209 of GoogleTest's and the two programs), and their four records hold the same lines
but the two the audit level does not run (flush-to-zero off). With `STRICT=1` the part builds under
both compilers with no warning; its tests were not run in those trees. On two boards under QEMU
the 208 tests built there pass: the Cortex-M4F at `-O3` at both levels (`boards.sh` with
`TYPE=Release`, `out/tests-m4f-boundary-Release.txt` and `out/tests-m4f-audit-Release.txt`) and the M55
at `-Os` at the boundary level (`out/tests-m55-boundary.txt`). Their sweeps are shorter, as the records' own lines say: the ramps
followed by a tail, half of the click's cases and the latency's points in `double` are left out. The
battery does not fit a board's code memory in one image (4 MB, the M55's 2), so the generic harness's
ten tests are an image of their own there, and each record holds both images' lines and sizes: on the M55
1,366,176 and 1,718,568 bytes. A record's count of an image's bytes moves with where the sketch is: the
image holds `crossover_generic.h`'s path as its assertions print it (`strings IMAGE | grep generic`).
`loud.cpp` and `still.cpp` are built on the host alone. The counted rows were counted on the host and on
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
- **Corners.** From the lowest the state-variable filter takes in the format to 0.49 cycles per
  sample, in `float` as in `double`: `crossover_max_frequency<S>` is the S nearest 0.49, and one step
  above it is refused (below, Refusals). The reason is Limit 8: how loud a move is grows with the old
  corner's `g`, which is 31.8 at 0.49 and passes any bound on the way to Nyquist.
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
| `CrossoverStage.EveryCornerOfTheRangeIsTaken` | 12816 corners a format from its lowest to 0.49, orders 1 to 16 at 2 bands: none refused, the largest residue 7.7e-29 |
| `CrossoverStage.TheHighestCornerIsTakenAndTheNextAboveItIsNot` | the bound in each format: the S nearest 0.49 and its `g`, by the tangent and by the fit, are taken by `from_spec()` and by `from_table()`, and the next above it is refused by both |
| `CrossoverPlan.TheLongestPathIsTheShapesOwn` | the longest band's count of sections, counted again on the tree: 68 at the most, and the designer's storage is that many |
| `CrossoverStage.AValueThatIsNotFiniteStaysUntilAReset` | the Limit, below, in both forms |
| `CrossoverStage.TheDesignerRefuses` | each refusal and its status, below |
| `CrossoverRamp.AtRestItIsTheStaticForm` | at rest the moving form is the static one bit for bit, outputs and memory |
| `CrossoverRamp.ALengthOfZeroJumps` | a ramp of 0 frames is the static form's step, bit for bit |
| `CrossoverRamp.EveryRampFrameIsAStaticCrossoverOfItsWords` | the oracle: every frame of a ramp is a static crossover of that frame's words, which the test computes itself, run from the memory the frame before left; 540 ramp frames a shape, 14 shapes; and after the ramp lands the two forms are the same bits |
| `CrossoverRamp.ARampStartsWhicheverCrossoverMoved` | a design that moves one crossover alone, each in turn, ramps it: every frame the static crossover of its words |
| `CrossoverRamp.AThirdDesignMidRampStartsFromTheLastFramesWords` | a design set while a ramp runs starts a new ramp from the words the last frame ran |
| `CrossoverRamp.OnlyAFrameStartsARamp` | a call of no frame starts nothing, and a design replaced before a frame ran is never ramped from, but for the one the stage was reset at; a new `ramp_frames` alone starts nothing |
| `CrossoverRamp.ADesignSetAfterAResetIsRampedTo` | a reset rests the state at the design held then, so a design set between the reset and the first frame is ramped to, from silence |
| `CrossoverRamp.ALongerLengthSetWhileARampRunsIsTakenWhole` | a design set in a ramp with a longer length than that ramp had left takes its own whole length |
| `CrossoverRamp.AStateThatIsNotFiniteJumps` | from a word that is not finite a new design is jumped to, whatever its ramp, as `svf` does |
| `CrossoverRamp.ARampIsTheSameInAnySplit` | a ramp cut into calls of any lengths gives the same outputs and the same state |
| `CrossoverFloor.ALongRampsFirstWordsAreHeldAtItsLowerEnd`, `AnUpperCrossoversFirstWordsAreHeldToo` | the ramp's lower bound binds, for the lowest crossover and for one above it: see the Limits |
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
| `CrossoverNumbers.ANewDesignIsAStepInTheStaticFormAndSmallerOverARamp` | the click at any phase of the tone, below |
| `CrossoverNumbers.ALowCornerInFloatHoldsAConstantLess` | the Limit at low corners by the count of bands, below |
| `CrossoverLimits.AStepFromTheTopIsLoudAndARampBringsItDown` | Limit 8 under any input, from 0.49 and from 20 kHz |
| `CrossoverLimits.TheTwoLengthsAreOfTheCornersFractionOfTheRate` | Limit 8's two lengths: 64 frames from 20 kHz at 44.1 kHz stay within 1.4 times rest at LR4 and LR8 and not at order 15; from 15,680 Hz at 32 kHz they do not, and 480 do |
| `CrossoverLimits.AtAnOddOrderPastTwoBandsTheSumLeavesTheGainsRange` | Limit 2's second half |
| `CrossoverSilence.NothingRisesHoweverTheCornersMove` | with no input, corners new every frame or on short ramps: the first section's energy falls at every frame, to 0.99993 of the frame before's at most, and the bands come to nothing |
| `CrossoverNumbers.ARunningRampIsNotInTheTail` | the Limit, below |
| `crossover.sizes`, `crossover.rest_probe` | the two programs run and return 0 |

**The refusals.** `from_spec()` returns `invalid_argument` for a frequency that is not finite and for
frequencies that do not ascend, and `out_of_range` for a frequency outside `svf_min_frequency<S>` to
`crossover_max_frequency<S>`, for two neighbours whose `g` is one word, for a pair the
kernel does not accept, and, in the moving form, for a ramp above 2^24 frames. The record's `too
close` lines are the witness of the fourth: 0.01 cycles per sample and the next `float` above it are
one `g`, and are refused.

**The bound at the top, exactly.** 0.49 is no number of either format. The highest corner in `float` is
0.49000000953674316 cycles per sample, whose `g` is 31.820547 by the tangent and by the library's fit
alike; the next `float`, 0.49000003933906555, is refused. In `double` it is 0.48999999999999999, `g`
31.820515953773928 by the tangent and ...931 by the fit, and 0.49000000000000005 is refused. A table
holds `g` and not a frequency, and two ways of making one `g` differ in its last bits, so
`from_table()` takes a `g` up to the tangent halfway from the highest corner to the next above it:
31.820592880249023 in `float`, 31.820515953774017 in `double`. In a constant expression a table past it
does not compile (`compile_fail/table_above_the_highest_corner.cpp`).

**What does not compile** (`out/compile-fail.txt`: 20 cases under each compiler, each refused with
its expected text, 17 of them with that one error alone, each control compiling): a ramped design
given to the static form, by its constructor, by `from_spec(spec, frames)` and by `set_design()`;
the moving form with no length, by `from_spec(spec)` on the stage and on its design, by
`from_table(g, numbers)`, and by the static form's design alone given to its constructor, to
`set_design()` and to its design's braces, each saying "a crossover that ramps takes its ramp's
length: write ...; 0 jumps"; one band, seventeen bands, an order of 0 and of 17, a fixed-point
format in either form, no channel, a design past 512 bytes; a band sum of one band, and a band sum
joined to a crossover of another count of bands, which the chain's own message refuses; and a table in
a constant expression whose corner is one `float` above the highest.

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
falls again to its value at Nyquist, which is small where every corner is well under a quarter of the
rate: there the deviation is nearly the whole latency (43.25 of 43.44 frames) where the peak is under
twice the value at DC, as at most orders. From a corner at a quarter of the rate the two ends are the
same, and above it Nyquist is the later: two bands of LR4 at 1, 12 and 20 kHz at 48 kHz have delays of
21.577, 1.414 and 0.379 frames at DC and 0.093, 1.414 and 5.278 at Nyquist. The deviation is then many
times the latency (0.379 +/- 6.182 at 20 kHz, 0.044 +/- 54.118 at the highest corner), and the latency
is still the delay at DC (`out/still.txt`, B).

At orders 3, 7, 11 and 15 the deviation passes the latency at low corners too: the peak is above twice
what it is at DC (at 3 bands, a third of an octave apart, order
3 30.72 +/- 33.37 frames, order 7 69.02 +/- 83.44, order 11 107.92 +/- 131.92, order 15 146.93 +/-
185.09).

The lowest band's own delay at DC is the sum's, at every order from 2. At order 1 the sum is the
input, so the latency is 0 +/- 0 and is no band's own delay: a Limit, below.

**The tails and the residue.** A band's path is a cascade of up to 68 sections (order 16 at
14 bands, the longest whose design is within 512 bytes; `crossover_path_sections(bands, order)`), where
the state-variable filter has four at most. That filter's own bound, taken over such a path as it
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
frames; the exact tail was held on the output at every shape tested. What is left after it was at most
0.0343 of the residue at the shapes the battery runs, which have no crossover of order 1 and two bands:
there it is a sixth, 0.1667 at 4.8 Hz and 0.0936 at the highest corner, and at orders 3, 4 and 8 at most
0.0101 (`out/still.txt`, E). The residue is far below the last bit of a 24-bit sample.

**The longest of the bands.** The designer takes the largest of the bands' tails. At an odd order a
band that has passed no pole of a low crossover rings for less: `out/bounds.txt` has the longest
band's tail over the highest band's, up to 26.9 times at order 1, 2.9, 3.2 and 3.3 at orders 5, 9
and 13, and at most 1.21 at every other order. So the maximum is needed, and two mutants that leave
it out are killed.

**One set of numbers for a corner that moves.** A chain's flush is as long as the tails of the design it
holds, and a host that sweeps a corner may want one set for the whole range. The lowest corner's are the
largest of the range where it starts well under a quarter of the rate: from 60 Hz to 2 or 10 kHz, and from
20 Hz to the highest corner, every number's largest is the lowest corner's. From 2 to 20 kHz the residue
alone passes it, by 1.20 times at LR4 and 1.07 at LR8. From 10 to 20 kHz none holds: the practical tail is
2.07 and 1.96 times the lowest corner's, the exact one 2.22 and 1.98, the residue 4.78 and 5.76, the
deviation 5.48 and 3.41 (`out/still.txt`, F, which has the rest of this too). At two bands of LR4 or LR8 the
larger of the two ends' is enough, each number apart: no corner between any two of 4,001 from 20 Hz to
23,520 reports more, nor at orders 1, 3, 5, 7, 12 and 16. It does at orders 2 and 6, whose practical tail
between is up to 1.006 and 1.146 times the larger end's.

With more bands the ends are not enough at either order. Four bands of LR4 moved from 252, 8,147 and
13,224 Hz to 291, 11,860 and 20,000 report 1,369 and 1,131 frames at the ends and 1,549 on the way. Over
4,420 to 5,910 ranges drawn at each of three, four, six and ten bands of LR4, and at the first three of LR8,
a design between reports up to 1.22 times the larger end's practical tail, 1.04 times its exact one and 1.02
times its deviation; over the largest of nine designs evenly spaced on the way, up to 1.18, 1.04 and 1.002.
So past two bands a host takes the largest of nine and a quarter more, which held every range drawn and is
no bound, or makes each design's own.

A stage of a host's own that takes its corner from a control gets its `g` from the public `catenae::svf_fit_g`,
as the controlled filter does.

**The designer's stack** (`out/stack.txt`, GCC's `-fstack-usage` and `-fcallgraph-info=su` on the M4F at
`-Os`). `from_spec()` holds eleven numbers for each section of its own shape's longest path, and the
design it makes. Its own frame, in bytes, and in brackets the whole call's, which is that frame and the
deepest chain under it, 320 bytes in `float` and 544 in `double` at every shape:

| Shape | Sections of the longest path | `float` | `double` |
|---|---|---|---|
| 2 bands, LR4 | 2 | 200 (520) | 384 (928) |
| 4 bands, LR4 | 5 | 384 (704) | 696 (1,240) |
| 8 bands, LR4 | 10 | 720 (1,040) | 1,360 (1,904) |
| 10 bands, LR4 | 13 | 904 (1,224) | 1,736 (2,280) |
| 10 bands, LR8 | 26 | 1,624 (1,944) | 3,168 (3,712) |
| 13 bands, LR8 | 32 | 2,016 (2,336) | |
| 16 bands, LR8 | 38 | 2,416 (2,736) | |
| 14 bands, order 16 | 68 | 4,064 (4,384) | |

A blank is a design past 512 bytes, which does not compile. The C library's maths (`tan`, `exp`, `log`,
`log1p`, `sqrt` and, in `double`, the software arithmetic) is compiled elsewhere and is in neither figure.
The sketch's first designer held the numbers of 16 bands of order 16 at every shape, 3,480 bytes in
`float` and 6,864 in `double` in one function (`../audit/out/stack.txt`): beside that, every shape above
takes less but the last, which takes more.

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
| 2 | LR4 | stereo | `float` | 149.0, 152.4, 220.3 | 83.1, 85.9, 97.7 |
| 3 | LR4 | stereo | `float` | 342.1, 349.8, 358.5 | 153.7, 157.2, 209.4 |
| 4 | LR4 | stereo | `float` | 512.8, 528.2, 548.1 | 348.8, 249.2, 366.0 |
| 8 | LR4 | stereo | `float` | 1504.6, 1486.1, 1562.3 | 1246.2, 838.3, 944.6 |
| 10 | LR4 | stereo | `float` | 2089.6, 2121.6, 2097.7 | 1749.3, 1170.2, 1319.0 |
| 4 | LR4 | mono | `float` | 253.5, 267.8, 431.1 | 177.6, 124.9, 168.5 |
| 4 | LR2 | stereo | `float` | 211.1, 217.0, 287.6 | 127.4, 124.6, 173.3 |
| 4 | LR8 | stereo | `float` | 1142.9, 1161.9, 1222.1 | 976.5, 655.5, 733.5 |
| 4 | LR4 | stereo | `double` | 514.8, 532.2, 547.2 | 16039.7, 16003.1, 19013.9 |

(`out/per-frame-host.txt` from `out/icount-host.json`, g++ 13.3 at `-O3`; `out/per-frame-m4f.txt`
from `out/icount-m4f.json`, arm-none-eabi-g++ 13.2.1, Release as `count.sh` builds a board's rows,
under QEMU's counting plugin. The M4F's `double` is software.) On both keys the moving form at rest
prints the static form's checksum in every row. On the host it costs from 1.2 % less to 5.7 % more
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
   by the resting function it differs in none under clang and in 1 under g++, mono at 3 bands of order 10,
   which is one of those whose own frames there move with the length of a call (choice 6).
3. **When a ramp starts.** In the first call of a frame or more whose design's `g` words are not the
   ones the state is going to, from the words the last frame ran. A call of no frame starts nothing;
   a design set and replaced before a frame ran is never ramped from, but for the one the stage was
   reset at; a new `ramp_frames` alone starts nothing. A reset is not a frame of the design set after it: the state rests at the design the
   stage held then, and one set between the reset and the first frame is ramped to over its length. A
   host that wants the new corners from the first frame sets them and then resets. A ramp runs on each
   crossover whose `g` moved and on no other. From a word that is not finite the new design is jumped to.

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
   arithmetic in every shape tried: outside a ramp the forms differed in none of the 198, as one function
   did, but for a ramp's last frame in one shape under g++, and nothing holds a compiler to that. Inlined
   into each form they differed, outside the ramp, in 5 shapes under g++ and in 2 under clang (how many follows what else the image
   holds, since the compiler inlines by a budget).

   A consumer's flags move the bits of one form too. With `-ffp-contract=fast -march=haswell` g++
   fuses a loop's body and its remainder differently, so the static form's own output changes when
   its calls are cut into 1, 37 or all of its frames where they were 64, in 6 of the 198 shapes, all
   mono of 3 bands at orders 3, 5 and 10, by 8.38e-09 at most in `float`; at the defaults in none, and
   under clang in none.

   The counts, for stereo, 4 bands, LR4 in `float` (instructions a frame: static, moving at rest,
   ramping):

   | Build | A function of each form | One function of both | Inlined into each |
   |---|---|---|---|
   | g++, defaults | 512.8, 528.2, 548.1 | 527.6, 528.2, 548.1 | 512.9, 537.9, 534.4 |
   | g++, fast and haswell | 304.8, 324.2, 352.7 | 323.6, 324.2, 352.7 | 320.9, 294.0, 336.1 |
   | clang, defaults | 558.1, 559.1, 641.9 | 558.1, 559.1, 641.9 | 558.3, 554.8, 647.5 |
   | clang, fast and haswell | 371.8, 372.8, 445.7 | 371.8, 372.8, 445.7 | 371.9, 370.5, 451.2 |

   Under g++ the static form's function is copied for its one call site's constants (a `.constprop`
   clone), which is what it saves over one function that may not be copied: 2.8 % at the defaults and
   5.8 % with FMA, at this shape, the moving form being the same either way. clang makes no such copy
   and counts the two the same. The static form as a constant expression, its words in read-only
   memory, counts the same as one in memory that nothing writes, in all twelve builds.

   **Called bare on a board, the copy can cost half again.** `out/rest-board-m4f.txt`, `rest-board-m55.txt` and
   `rest-board-host.txt` (`rest_board.py`) count nine shapes four ways, the three above and a function of each form with g++
   told to make no copy (`-fno-ipa-cp`), the static form's design a constant the compiler sees
   (*folded*) and hidden from it. Over one function of both, for a function of each form:

   | | folded | hidden | moving, at rest |
   |---|---|---|---|
   | The host, the nine shapes | -4.4 to +1.3 % | -1.4 to +4.6 % | 0 |
   | M4F, 2 and 3 bands LR4 | -2.5 and -1.4 % | -2.5 and -1.4 % | 0 |
   | M4F, 4, 8 and 10 bands LR4, stereo | +40.2, +48.8 and +49.7 % | -0.9, -0.3 and -0.2 % | 0 |
   | M4F, 4 bands LR4 mono; LR2; LR8; LR4 `double` | +43.7; +3.1; +49.1; +0.2 % | -0.9; -1.7; -0.3; -0.2 % | 0 |
   | M55, the nine shapes | -1.8 to +6.8 % | -0.3 to +0.2 % | 0 |

   These rows call `run()` bare, at one call site, and the dearer ones are the copy g++ makes for
   that call with a constant design. A stage runs in a chain, and there it is not seen: a function
   of each form costs what one function of both does, not one instruction apart, on all five keys,
   over seven shapes and twelve chains with a sum, the design a constant or hidden
   (`../bench/README.md`, **i**, over `../bench/out/tables.txt`). So the choice stands on every key
   counted, and nothing is left of it to settle but on Hexagon, which was not counted. Bare, a
   function of each form that is not copied counts what one function of both does in every row, on
   both boards and on the host. Inlined it is worse again (up to +50.0 % on the M4F and
   +76.6 % on the M55).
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

**What a design costs** (`out/design-cost-host.txt`, `out/design-cost-m4f.txt`): `from_spec()` is 33,093
instructions at 4 bands LR4 on the host and 36,008 on the M4F, 1.0 and 2.4 buffers of 64 stereo frames of
the static form in a chain (`../bench/out/tables.txt`, 3; the bare row's constant design is the dearer on
the M4F, and by it the second is 1.6), and 218,118 and 235,166 at 10. Nearly all of it is the numbers a
design reports: the bound under the tails is 30 to 69 % over the shapes counted, less the more bands there
are, and the latency's points most of the rest. `from_table()` of numbers made once is 361 and 328 at 4
bands.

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
   every band at one gain is all-pass at every order; "bands in phase" is the even orders'. **With
   three bands or more the sum then leaves the gains' range.** With crossovers an octave apart and each
   band at 0 or 12 dB, order 1 runs from -2.24 to +12.82 dB at three bands and from -7.87 to +13.21 at
   four, and with some bands muted and the rest at 0 dB rises to +1.58; order 3 at four from -3.35 to
   +12.67, order 5 from -0.82 to +12.19, order 7 from -0.20 to +12.05. At two bands no order leaves it,
   and at an even order none was seen to (`CrossoverLimits.AtAnOddOrderPastTwoBandsTheSumLeavesTheGainsRange`;
   `out/still.txt`, A, at orders 1 to 9 and 15).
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
   -march=haswell` a ramp's frames before its last differ from it in some value in 119 of the 198
   shapes under clang and in 3 under g++, since the ramp's loop fuses differently from the resting
   one. The ramp's last frame differed in 1 shape under g++ and in none under clang, and at rest the two
   forms were seen to differ in no value, which is no promise (`out/rest-loop.txt`, choice 6).
5. **The ramp's lower bound binds, in very long ramps from low corners.** The words of a ramp are
   worked from its goal, so a first word can round to under the ramp's start; the stage runs the start
   instead. In `float` over the range of corners taken it was found only from ramps of 8.4 million
   frames, three minutes at 48 kHz: of 3600 ramps searched of 13,000,000 to 16,251,675 frames 605 bind
   for the lowest crossover and 595 for one above it, one from `g` 0.000351858 working its first word as
   0.000350952 (`CrossoverFloor`).
6. **`double` at low corners needs its settling.** LR8 from 20 Hz measures 7.57e-07 dB over 20000
   frames where the other layouts measure 1.1e-12: the start not yet decayed, not the tree.
7. **The practical tail is a bound, not the decay.** It is 1.23 to 8.11 times the frames an
   impulse's response takes to fall 120 dB, over 21 shapes: 1.23 to 4.36 at orders 1 to 4, up to
   6.65 at LR6 and 5.88 at LR8, and up to 8.11 from LR10 (LR14, 5 bands)
   (`CrossoverResponse.ThePracticalTailCoversTheDecay`, a line a shape).
8. **A move from a high corner is loud, and a ramp makes it quieter.** The new words run over the memory
   the old ones left, and a second-order section's memory holds up to about its `g` times the input, so
   what a move gives is set by where the old corner was as a fraction of the rate, and not by where the
   new one is. `loud.cpp` works the largest the sum and a band come to under any input within full scale,
   by the weight of every frame of input before and after the move, and plays that input through the
   `float` stage. For two bands, the largest over ten new corners from 10 Hz to 16 kHz below the old one
   (`out/loud.txt`, A; at rest the sum's is 3.36 at LR4 and 4.26 at LR8 at 1 kHz):

   | The old corner | LR4: a step, 64, 480 frames | LR8: a step, 64, 480 frames |
   |---|---|---|
   | 5 kHz at 48 kHz | 3.82, 3.70, 3.69 | 5.53, 4.86, 4.83 |
   | 20 kHz at 96 kHz | 4.60, 3.71, 3.70 | 7.43, 4.91, 4.84 |
   | 20 kHz at 48 kHz | 12.65, 3.79, 3.70 | 23.69, 5.29, 4.88 |
   | 20 kHz at 44.1 kHz | 22.03, 3.87, 3.71 | 41.70, 5.60, 4.92 |
   | 23 kHz at 48 kHz | 48.04, 4.15, 3.73 | 91.95, 7.34, 5.05 |
   | 0.49 of the rate, any of the three | 99.1, 5.31, 3.77 | 190.7, 14.58, 5.27 |

   What counts is the corner's fraction of the rate and not its hertz, so the two lengths a host ramps by
   are of that fraction: 64 frames from a corner at or under 0.4535 of the rate, which is 20 kHz at 44.1 kHz,
   and 480 from one above it. 15,680 Hz is under 20 kHz, and at 32 kHz it is 0.49 of the rate: 64 frames
   from there to 100 Hz give 5.28 at LR4 and 14.49 at LR8, and 480 give 3.73 and 5.17. Section H takes old
   corners of each class, three or four of them, to new ones over the whole range, 0.0001 to 0.49 of the
   rate, up and down, for two bands at every order: the largest sum, and in brackets the largest ratio of
   the sum to what the louder of its two filters gives at rest:

   | Order | 64 frames, to 0.4535 | 480 frames, above it | 64 frames, above it |
   |---|---|---|---|
   | LR4 | 3.87 (1.07) | 3.77 (1.04) | 5.31 (1.48) |
   | LR8 | 5.60 (1.24) | 5.27 (1.10) | 14.58 (3.19) |
   | the most at orders 1 to 10 | 6.68 (1.36) | 6.11 (1.17) | 23.64 (4.85) |
   | the most at orders 11 to 16 | 12.18 (1.85) | 10.33 (1.43) | 79.14 (11.51) |

   So for two bands the two lengths stay within 1.4 times what the louder filter at rest already gives the
   same input at orders 1 to 10, and within 1.9 times at 11 to 16, where order 15 is the loudest in both.
   At 48 kHz, where 20 kHz is 0.4167 of the rate, the same 64 frames give 1.18 and 1.42 at the most.
   (`CrossoverLimits.TheTwoLengthsAreOfTheCornersFractionOfTheRate`.) A move upward was no louder than the
   louder of the two filters is at rest (B). Two things add to it:

   - *Many bands.* The sum is what every crossover adds to. The largest found by climbs over every corner,
     old and new (I; the most found and not a bound), the old ones to the top one named and the new
     ones to 0.49 of the rate, and in brackets the louder of the two filters at rest:

     | Bands, order | 64 frames from 20 kHz: at 48, at 44.1 kHz | 480 frames from 20 kHz: at 48, at 44.1 | 480 from 0.49 |
     |---|---|---|---|
     | 4, LR4 | 8.95 (6.91), 9.08 (6.99) | 8.92 (6.96), 8.97 (6.89) | 9.22 (6.97) |
     | 10, LR4 | 18.98 (10.90), 20.28 (9.26) | 16.92 (11.25), 17.19 (11.09) | 19.05 (11.14) |
     | 4, LR8 | 13.57 (9.18), 15.45 (9.17) | 11.73 (9.44), 11.95 (9.17) | 13.79 (9.22) |
     | 10, LR8 | 35.14 (14.35), 67.20 (14.25) | 23.80 (15.43), 24.62 (14.90) | 46.14 (14.42) |

     C asks the same of 36 moves whose corners are evenly spaced in the logarithm and is lower: 7.4 for the
     first of these and 12.9, 11.3 and 29.4 below it. Which corners are the loudest is the shape's. Ten
     bands over 64 frames from 20 kHz at 44.1 kHz are loudest with all nine corners at the top, and ten of
     LR8 at 48 kHz with eight. Four of LR4 are loudest with one there and two far below, and among C's even
     layouts three, four and six of LR4 with the lowest corner at 1,000 Hz, not with all of them near the
     top. Over 64 frames from 0.49 ten bands of LR8 come to 658.8, and by a step to 1081.7; four of LR4 to
     13.7 and 208.6 (C).

     From lower tops, over 64 frames, the climbs' largest is (M):

     | Bands, order | Old corners to 10 kHz | to 15 kHz | to 20 kHz: at 48, at 44.1 kHz |
     |---|---|---|---|
     | 3, LR8 | 9.47 (6.43) | | 9.74 (6.67), 10.11 (6.74) |
     | 4, LR8 | 11.91 (9.42) | | 13.57 (9.18), 15.45 (9.17) |
     | 10, LR4 | 16.96 (11.41) | | 18.98 (10.90), 20.28 (9.26) |
     | 10, LR8 | 24.83 (15.79) | 26.68 (15.45) | 35.14 (14.35), 67.20 (14.25) |

     So with more than two bands a host ramps 480 frames from any corner above 0.2083 of the rate, which is
     10 kHz at 48 kHz, and 64 from lower. That holds the shapes climbed within 1.72 times their rest, but ten
     bands of LR8 from 0.49, which are 3.2 times theirs even so.
   - *High orders.* At order 15 two bands give 7.25 at rest at the lowest corner, 0.0001 of the rate, and
     that is where its loudest moves go: 12.18 over 64 frames from 20 kHz at 44.1 kHz, 9.38 at 48, and 10.33
     over 480 frames from 0.49 (H). To 1 kHz at 48 kHz it is 9.25 from 23.52 kHz over 480 and 8.44 from 20
     over 64, where rest gives 6.31 (B, every order to 16).

   **Under a tone.** Over 240 tones to Nyquist, and 60 more around the worst, two bands from 20 kHz at 48
   kHz come to 11.44 at LR4 and 20.14 at LR8 after a step and to 3.06 and 3.91 over 64 frames; from the
   highest corner to 90.2 and 164.5 after a step, by a tone a hertz under Nyquist, to 3.82 and 8.48 over
   64 frames and to 3.08 and 3.95 over 480. Tones of 20 kHz or under give 13.7 at the most after a step (D).

   **The click.** What jumps after a step is the output's value, by an amount that is the tone's phase's.
   LR4, two bands, 500 to 2000 Hz under a 1 kHz sine of peak 1, over 96 phases: the largest step between
   two frames of the sum is 0.1308 at rest, 0.1891 to 0.4602 at the new design, and at most 0.1593, 0.1359
   and 0.1313 over ramps of 64, 480 and 4800 frames. From 40 to 8000 Hz under 50 Hz it is 0.0065, 0.8926
   and, over 480 frames, 0.0805. A ramp is not quieter in everything: from 8000 to 200 Hz under 1 kHz the
   sum reaches 2.34 after a step and 1.97 over 480 frames at LR4, and 2.25 and 2.61 at LR8 (E;
   `CrossoverNumbers.ANewDesignIsAStepInTheStaticFormAndSmallerOverARamp`).

   **A knob.** A new design at the start of each buffer, its corner a sine of time between two ends, under
   tones to Nyquist at every phase (F). From 200 to 4000 Hz in a second the sum comes to 1.05 at the most,
   by steps, in buffers of 64 or 512 frames. From 1 to 20 kHz in a second, by steps, it comes to 1.07 in
   buffers of 64 and in buffers of 512 to 1.24 at 48 kHz and 1.53 at 44.1; in a fifth of a second to 2.12
   and 3.32. Ramped over the buffer it is 1.02 at the most in a second to 20 kHz, 1.04 in a fifth
   of one, and 1.21 up to the highest corner.

   **In silence** the first section's energy never rises, however its words move, and the sections after it
   are fed by it and rest after it (`CrossoverSilence`). That bounds the memory and not what is read of it: a
   step from 23.52 to 1 kHz with silence from that frame on still gives a sum of 89.8 at LR4 and 163.7 at
   LR8, and 2.65 and 4.44 over 64 frames (G). G also works the searches again with four times the frames
   after the ramp and the memory followed to 1e-13 of its largest: no figure moves in the digits printed.

   The words between two designs in a ramp are no design of the designer's, and no bound is claimed but the
   figures of the moves tried. `CrossoverLimits.AStepFromTheTopIsLoudAndARampBringsItDown` holds the two
   lengths' figures on the stage: from 0.49 to 1 kHz at 48 kHz 90.65 and 164.40 by a step, 5.06 and 14.22
   over 64 frames, 3.65 and 4.87 over 480; from 20 kHz 11.46 and 20.28, 3.46 and 4.72.
9. **A value that is not finite stays until a reset.** One such sample in a channel leaves every band
   of that channel not finite, and neither a new design nor a ramp clears it; the other channels
   never see it. `sanitize` ahead of the crossover is the remedy, as it is for `biquad` and `svf`
   (`CrossoverStage.AValueThatIsNotFiniteStaysUntilAReset`).
10. **`float` at the lowest corners.** Crossing at 5 Hz, 2 bands, the sum of a constant is off it by
   0.0012, 0.0041 and 0.0044 dB at LR4, LR8 and LR16, past the 0.001 dB of the layouts above. More bands
   there lose more at LR4: with crossovers a third of an octave apart from 5 Hz it is 0.0104 dB at 10
   bands and 0.0115 at 13, and 0.0002 at 10 of LR8. An octave apart from 31.5 Hz it is 0.00001
   (`CrossoverNumbers.ALowCornerInFloatHoldsAConstantLess`; `out/still.txt`, C).
11. **One count of frames serves every crossover.** Moving one starts every running ramp again, so
    an upper crossover sent over 4800 frames lands at 7200 when a lower one is moved at 2400
    (`out/motion.txt`, D). Under a design every 64 frames the crossover is behind a knob of 200 to
    4000 Hz in a second by up to 0.037 octaves with a ramp of 480 frames and 0.373 with 4800 (E).
12. **A quiet low tone on a constant is lost in `float`.** On a constant of 0.5 a 20 Hz tone at -80
    dBFS is 0.137 dB low through 4 bands LR4 from 100 Hz and 0.253 through 10 from 45 Hz, and at
    -100 dBFS 10.683 and 44.748 dB low; alone it is right to the digits printed (`out/motion.txt`, F).
    The count is the layout's: at -100 dBFS 8.04 dB at two bands crossing at 100 Hz, 0.29 at 1 kHz, and
    52.36 at four crossing at 100, 200 and 400 Hz (`out/still.txt`, C).
13. **`float`'s noise is the corner's.** Against the `double` stage of the same words, under white noise, the
    sum of two bands of LR4 stands 110 dB under the input at 5 Hz, 124 at 20 and 100 Hz, 135 at 1 kHz, and
    rises again toward the top: 125 at 23 kHz at 48 kHz; LR8 117, 114 to 127, 137 and 122
    (`out/still.txt`, G). A 24-bit sample's range is 144 dB, and at no corner tried is the noise under it.
14. **The headroom at rest.** Under any input within full scale two bands' sum comes to 3.36 at LR4 and 4.26
    at LR8 at 1 kHz; ten bands' to 10.0 and 13.9 an octave apart, and at LR8 to 16.1 at the most unevenly
    from 5 Hz to 23.5 kHz and to 17.4 at twelve bands, the largest of the layouts tried; a band alone to
    2.6 and 3.5, and to 9.9 where thirteen crowd at the top. The memory holds up to 1.1 and 1.4 at 1 kHz,
    36 and 46 at the highest corner and 132.5 at thirteen bands crowded there (`out/still.txt`, D).

## The mutants

`mutants.py` copies the sketch, breaks one thing in the copy, and builds and runs the tests there
(g++, the boundary level, the host): 37 defects in the header, the band sum and the designer.
`out/mutants.txt` lists, for each, the tests that fail, and ends with the survivors.

Of the 37, 34 are killed, 31 by a test that fails and three (`spec_above_the_highest`,
`path_misses_the_first_split` and `table_length_lost`) by a test's static assertion, so that the part
does not build, and three survive:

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
