<!-- Copyright 2026 Timothy Place -->

# The band holder and the multiband

Throwaway evidence for the multiband design, as the rest of the sketch is ([../README.md](../README.md)).
Every number below is printed by a test, a program or a script of this directory and is kept under
`out/` or `../patch/out/`; each section names the command that prints it. The commands run from
`docs/sketches/multiband`. What the maintainer has settled is not argued here; what the sketch chose
where an answer left room is under Choices.

| File | What it is |
|---|---|
| `../include/sketch/each_band.h` | `each_band<Stages...>`, one stage a band, and `each_band_by_caller<Stages...>` |
| `../include/sketch/multiband.h` | `multiband<Crossover, Stages...>`, an alias of the chain of three stages; `multiband_by_caller<...>`; and `multiband_of(crossover, stages...)`, which makes one |
| `../include/sketch/splits_into_bands.h` | `splits_into_bands<T>`, what makes a stage a multiband's first part: the count of bands it says it writes side by side |
| `../patch/d54.patch`, `../patch/prove_d54.sh` | the limit of 512 bytes follows the holders: a patch over the library, and its proof |
| `../patch/catedyn.patch` | the line that patch asks of four of catedyn's stages |
| `../patch/beside_dry.cpp`, `one_stage.cpp`, `held_large.cpp` | what the proof compiles before the patches and after them |
| `test_*.cpp`, `*_support.h`, `dry_path.h` | the tests and what they share |
| `multiband_class.h` | the second spelling, a class of its own |
| `compile_fail/`, `compile_fail.sh` | 41 cases that do not compile, with the text each refusal prints |
| `prove.sh` | the records of the tests and the programs, the tests under two sanitizers, and the sources at C++17, 20 and 23 |
| `mutants.py` | 53 defects, one at a time, and which the tests miss |
| `sizes.cpp`, `shapes.cpp` | the bytes; and every type the counted rows are of, built and run once |

`each_band.h` takes from `catenae::detail` what `chain.h` and `parallel.h` are written with: `pack`,
`packed`, `pack_at`, `port_facts`, `views`, `k_is_planar`, `concat_backings`, `reset_member`,
`join_sizes`, `backing_sizes_of`, `residue_of`, `larger_residue`, `count_among`, `first_among`,
`count_by_name`, `member_backed` and `k_found_two_ways`; `multiband.h` takes `port_facts`. In the library both would be headers beside
`parallel.h`, which is where those names are at home; a holder written outside would need them public.

## Commands

```sh
./build.sh holder                        # g++, the boundary level: 55 tests (LEVEL=audit, CXX=clang++-18)
holder/prove.sh                          # four trees with STRICT=1; sizes, shapes, sanitized and standards.txt
holder/compile_fail.sh                   # out/compile-fail.txt, under both compilers
python3 holder/mutants.py                # out/mutants.txt
patch/prove_d54.sh                       # patch/out/prove-d54.txt: catenae's battery over a patched copy
RECORD=1 KEY=m4f TYPE=Release ./build.sh holder          # out/tests-m4f-boundary-Release.txt; LEVEL=audit for the other
for key in m33 m55 m4-softfp; do RECORD=1 KEY=$key ./build.sh holder; done     # out/tests-<key>-boundary.txt
```

The compressor's tests, and the sizes and shapes that hold a compressor, need a catedyn checkout:
`CATEDYN_ROOT`, or `catedyn` beside the repository. Its designers are compiled here from its own
sources; without it those tests are left out and the build says so.

## What is built

**`each_band<Stages...>`** runs its first stage on the first of its input port's channels, its second on
the next, and writes their outputs side by side: what `parallel<A, parallel<B, parallel<C, D>>>` does,
with one level, for one stage or more. A stage may be a chain, may change its channel count and may
change the rate, all of them by one L/1. It knows nothing of a crossover.

- **Alignment is `parallel`'s, in both of its forms.** `each_band` aligns by type: every band's latency is
  exact and a whole count of frames, and each band ahead of the latest is held back by the difference, on
  its output. A band of no exact latency does not compile there, and the message names
  `each_band_by_caller<...>`, which delays nothing and says so in its latency: the latest band's nominal
  with a deviation that reaches the earliest.
- **The buffers do not multiply.** A band at a time is gathered into one buffer, run, and put in its
  place in the output, so the holder's own buffers are the widest band's and not every band's at every
  level. A band's own workspace is held as well, one a band, since a chain's or a `steady`'s is inside
  its type: four bands of `gain | gain` take 2,580 bytes where one takes 1,032 (Sizes).
- **A key or a control in a band is refused**, in the holder's own words. **A backing in a band is
  carried**: the holder publishes the bands' in order, with `backing_sizes()` and the trusted
  `reset_backings`, so the chain around it is reset with `backing<Stage>(values)` as any is.
- **A band is found** as a chain's stage is: `stage<I>()`, `stage<T>()` by type or by name,
  `stage_state<...>(state)`, by the members and by the library's free functions, which call them. As in a
  chain, a band with no name of its own is found by what it holds: an `emit`, an `overlay`, a `tap` or a
  `steady` by its stage's type or by the name on that. `T` finds one band or is refused: two that answer,
  one by its own type and another by what it holds, and a holder with no name beside a band whose backing
  has that name are each refused in words that say to name the holder.
- **A name on the holder binds its one backing.** `name<bands>(each_band{...})` with one backing inside
  is reset with `backing<bands>(values)` or with the band's own name, as any named holder of catenae's is
  since `steady` was finished; with two, each is given by its band's.
- **An event reaches a band** by the band's own stage and state: `c.stage<0>().stage<T>()` and
  `holder::stage_state<T>(chain::stage_state<0>(state))`, applied between two calls. A call split at the
  event's frame is the same bits however the frames either side are divided, by catenae's own check of a
  stage's events.

**`multiband<Crossover, A, B, C>`** is an alias of the chain `crossover | each_band<A, B, C> | band_sum`, as he
answered; bands that are not to be summed are the chain written without its last stage. `multiband_by_caller<...>`
is the same over `each_band_by_caller`. **`multiband_of(crossover, a, b, c)`** makes one, and
`multiband_of<catenae::align::by_caller>(...)` the other. They add one thing to the written chain, their
refusals. **A first part says it is one**: `splits_into_bands<T>` is the count of bands `T` writes of its
input's channels, side by side, and 0 for a stage that says nothing. The crossover and the filter bank say
it, a `named` of either is one too, and a caller's own splitter says it by one specialisation. The chain's own joints compare total channel counts, so bands of 1, 2 and 3 channels join a
stereo crossover of three; these refuse them. A multiband that is refused forms no chain, so its one
message is the only one, by the type or by the maker.

## Writing one

```cpp
struct split;
struct low;
struct mid;
struct high;

const auto x  = crossover<float, 2, 3, 4, redesign::steps>::from_spec(spec).value();
auto       mb = multiband_of(name<split>(x), name<low>(comp), name<mid>(comp), name<high>(comp));

apply_design<split>(mb, wider);                    // the crossover's, one hop; or apply_design<0>
apply_design<low>(catenae::stage<1>(mb), gentler); // a band's: the chain's hop, then the holder's
```

`multiband.TheReadmesExampleRuns` runs those lines, and `prove.sh` compares the two texts. The crossover has a
name, or a place, and is not asked for by `decltype(x)`: `x` is a constant, so that is a const type, and
catenae's lookup finds no stage of one (`compile_fail/crossover_by_a_const_type.cpp`).

**With two multibands in a chain**, or one in a longer chain, `stage<1>` is not the holder: `|` flattens
the multiband, and `stage<1>` is the second stage of the whole. Give each multiband a name, which keeps it
one stage of the chain, `apply_design<low>(stage<1>(stage<voice>(chain)), design)`, or reach the holder by
its type (`multiband.WithTwoInAChainEachIsReachedByItsNameOrItsHoldersType`).

The second hop is there because catenae's lookup ends at a holder: `stage<low>(mb)` does not compile, as it
does not through a `parallel` today (`compile_fail/name_through_the_chain.cpp`).

## What each test shows

The four host records (`out/tests-host-*-strict.txt`, by `holder/prove.sh`) hold the same lines.

| Test | What it shows |
|---|---|
| `each_band.IsNestedParallelsBitForBit` | the outputs of `each_band` are nested parallels', bit for bit: 2 to 8 bands, 1 to 3 channels, calls of 1, 37, 64 and 700 frames |
| `each_band.IsNestedParallelsToTheEndOfAFlush` | the same through calls of random lengths, some empty, over storage full of 0xA5, to the last frame of a flush: `float`, `double`, q15, q31 and Q4.27 over their whole range, a NaN and an infinity among the input, chunks of 7, 64 and 300, 2 to 20 bands |
| `each_band.AtARatioItsFlushIsNestedParallelsAsFarAsItGoes` | at 1:2 the wait is rounded up to input frames once, where nested parallels round at every level: a chain's flush gives the same bits and may end sooner, its tail theirs or shorter |
| `each_band.PortsAreTheBandsSideBySide`, `OfOneIsItsStage` | the ports, the channel each band starts at, and one band as that stage |
| `each_band.ByTypeEveryBandWaitsForTheLatest`, `ByCallerNoBandWaits` | the two alignments: the exact latency is the latest's, nested parallels' too, or the deviation reaches the earliest |
| `each_band.ByCallerTheDeviationReachesTheEarliestBandOnce` | by the caller the deviation is the widest band's own and the frames from the earliest nominal to the latest: 20 at three bands of 0, 10 and 20 frames, where nested parallels add a level's spread to the next's and say 30, for the same bits |
| `each_band.CountsAndTailsAtARatio`, `AWaitAtARatioIsCountedInInputFrames` | at 1:2, counts, half-frame latencies, and a wait counted in output frames whose tail is in input frames, rounded up |
| `each_band.ATailCountsTheWait` | a band whose own tail is the longest and that waits: a FIR's 30 frames and a wait of 5 are 35, and at 1:2 a wait of 7 output frames is 4 of the input's |
| `each_band.InPlaceWhereEveryBandKeepsItsChannels` | equal totals are not enough: a band of 1 to 2 channels before one of 2 to 1 is not in place, and the holder says so |
| `each_band.ResidueAndViewsFollowTheBands` | the largest residue, the longest tail, and `holds_view` from any band |
| `each_band.ABandIsFoundAsAChainsStageIs` | by position, type and name, configuration and state |
| `each_band.ASteadyBandIsFoundByWhatItHolds`, `AHoldersNameBindsTheOneBackingInside`, `AnEventReachesABand` | the three of What is built |
| `each_band.CarriesPlanarPorts`, `CarriesBackings` | planar on either side and both, and out at 1:2; two backings of unlike sizes, each to its own band |
| `each_band_generic.*` | catenae's generic harness over the holder: 2 to 8 bands, 1 and 2 channels, `float` and `double`; what a band may be (a rate change, a backing, a holder in a band, a bursting stage in `steady`); q15, q31 and Q4.27 |
| `large.FiveLightBandsPass512Bytes` | five bands of `svf \| svf \| gain`: the holder is 760 bytes, a band 152, the multiband 848, and the harness passes |
| `multiband.IsAChainOfThreeStages`, `WithoutTheSumTheBandsLeaveSideBySide` | the type is the written chain's; the sum is optional |
| `multiband.UnityBandsAreTheCrossoversSumBitForBit`, `UnityBandsToTheEndOfAFlush` | with gains of 1 it is `crossover \| band_sum` bit for bit: 2, 3, 4, 5 and 8 bands, LR4 and LR8, both forms |
| `multiband.ItsCrossoverIsRedesignedByApplyDesign`, `ABandIsFoundByItsNameInTwoHops` | the two redesigns above, the second over three stages of one type, heard in one band alone |
| `multiband.TheReadmesExampleRuns` | the example above, the crossover found by its name |
| `multiband.CarriesItsBandsBackings` | a feedback delay in each of two bands, its line given at the chain's reset in either order: each is that delay alone on its band |
| `multiband.WithTwoInAChainEachIsReachedByItsNameOrItsHoldersType` | two multibands in one chain, a band of each redesigned |
| `multiband.AFilterBankMayStandInTheCrossoversPlace` | what may be a first part: a `filter_bank`, its type alone read, a crossover with a name, and a splitter of the test's own, run; a stage that says nothing, two stages side by side and a chain that ends in a crossover may not |
| `multiband.AStaticOneIsAConstant` | the static form from a table is `constexpr` |
| `multiband.ARampingOneIsAConstantOfTheLengthWritten` | so is the moving form, its ramp's length the third argument of `from_table()`: a new table in it is ramped to as the crossover alone ramps |
| `multiband.BandsOfNoExactLatencyAreAlignedByTheCaller` | a filter in a band: `multiband_of<align::by_caller>`, equal to the chain written out |
| `multiband.TheClassSpellingIsTheSameSound`, `multiband_generic.*` | the second spelling's bits; the harness over whole multibands, 2 to 8 bands, both forms |
| `dry_path.*`, `multiband_compressor.*` | below |

## The dry path

`dry_path.h` writes parallel compression three ways; `dry_path.*` measures the response of each at half dry
(24 points to the octave, so a null's depth is what the grid meets, not its bottom).

| Half dry | the input beside the multiband | a dry gain inside each band | the unprocessed bands' sum |
|---|---|---|---|
| 2 bands, 1 kHz, unity | -300.4 dB at 1 kHz | flat to 0.000000 dB | flat to 0.000000 dB |
| 3 bands, 250 Hz and 4 kHz, unity | -87.3 dB at 236 Hz | flat to 0.000000 dB | flat to 0.000000 dB |
| 4 bands, 125 Hz, 1 and 8 kHz, unity | -37.9 dB at 8724 Hz | flat to 0.000000 dB | flat to 0.000000 dB |
| 3 bands LR8, 250 Hz and 4 kHz, unity | -39.3 dB at 386 Hz | flat to 0.000000 dB | flat to 0.000000 dB |
| 3 bands at -12, 0 and -6 dB | least -17.26 dB | least -4.08 dB, the quietest band's own blend | the same |

In `float` the first null is -130.6 dB. The way to show is the second column,
`copies | parallel<gain, stage> | blend` inside each band, which is ordinary catenae code and needs
nothing of the holder. Where the stage in the band is late, `parallel` holds the dry arm back: flat
beside a stage 48 frames late too. The third column is the same sound from one blend for the whole, and
passes the crossover's bands on twice.

**Where the nulls are.** The multiband's sum is its input through an all-pass, and the input beside it
cancels wherever that all-pass turns the phase by an odd count of half turns. That is the crossover for
two bands at LR4 and not in general. `dry_path.TheNullsAreWhereThePhaseIsHalfATurn` finds each by the
multiband's own phase:

| Unity bands, half dry | at the crossovers | the nulls |
|---|---|---|
| 2, LR4, 1 kHz | -300.41 dB | 1000 Hz |
| 2, LR8, 1 kHz | -0.00 dB | 569 and 1753 Hz |
| 3, LR4, 250 Hz and 4 kHz | -21.27 dB at both | 236 and 4226 Hz |
| 3, LR8, 250 Hz and 4 kHz | -0.11 dB at both | 135, 387, 2616 and 7027 Hz |
| 3, LR4, 1 and 2 kHz | -3.31 dB at both | 686 and 2898 Hz |
| 3, LR8, 1 and 2 kHz | -13.36 dB at both | 395, 1042, 1919 and 4924 Hz |

An order of 4 k turns the phase by k turns a crossover, so there are k nulls a crossover: one at LR4, two at
LR8. An LR8 crossover is a whole turn where it crosses, and its nulls are either side; two crossovers near
one another turn the phase at each other's, and at LR4 the nulls move outward from both.

## The multiband compressor

`test_multiband_compressor.cpp`: catedyn's `compressor` a band, three and four bands, both forms, each
through catenae's generic harness, LR4 and LR8, `float` and `double`, one with a `gate` in its lowest
band, and one with catedyn's `limiter<float, Ch, 48>` in its middle band.

| A tone in | threshold | through the 3-band compressor | that compressor alone | its static curve |
|---|---|---|---|---|
| the low band, 40 Hz | -30 dB | -17.48 dB | -17.58 dB | -17.98 dB |
| the middle band, 900 Hz | -22 dB | -11.81 dB | -11.96 dB | -11.98 dB |
| the high band, 14 kHz | -14 dB | -5.92 dB | -5.98 dB | -5.98 dB |

The measure is the compressor alone, within 0.2 dB: at 40 Hz the detector lets go between the peaks, so
the compressor alone is already 0.4 dB off its curve, and what is left is the neighbours' skirts.

**A tone at a crossover is reduced less.** Three compressors alike (-22 dB, 4:1), split at 200 Hz and 4 kHz
(`multiband_compressor.AToneAtACrossoverIsReducedLess`), each figure the multiband's reduction and how much
less that is than one compressor alone:

| A tone at | LR4 | LR8 |
|---|---|---|
| 120 Hz | -8.79 dB, 3.03 less | -11.31 dB, 0.51 less |
| 200 Hz | -7.38 dB, 4.50 less | -7.38 dB, 4.50 less |
| 900 Hz | -11.81 dB, 0.15 less | -11.96 dB, 0.00 less |
| 2500 Hz | -8.64 dB, 3.33 less | -11.33 dB, 0.63 less |
| 4000 Hz | -7.40 dB, 4.58 less | -7.25 dB, 4.73 less |

Each side of a crossover hears the tone 6 dB down and reduces it less for that, and the two sums back.
Above a hard knee two equal shares leave 2^(1 - 1/r) times what one compressor would, 6.02 (1 - 1/r) dB:
4.5 dB at a ratio of 4. The figures past that at 4 kHz are the detector's, which reads samples, 12 a
cycle at 4 kHz. Threshold and ratio alike in every band is therefore not one wideband compressor.

`multiband_compressor.ALibrarysOwnAliasNamesIt` writes catedyn's alias over a count of bands
(`multiband_compressor<S, Ch, Bands, Order = 4, Form = redesign::steps>`) and finds it the type
`multiband_of` returns: the holder's alias takes a list of stages, and the count is that library's to expand.

A limiter that looks 48 frames ahead in the middle band: the other two wait, and below its ceiling the
whole is the multiband 48 frames later, bit for bit. Above it, with the input at 4 times full scale, the
whole is that limiter alone on the middle band and the other two 48 frames later, bit for bit
(`ALimiterAtWorkInABandIsThatLimiterAlone`). With no delay placed (`multiband_by_caller`) the
bands' sum falls by 12.4 dB at its least, where aligned it is flat to 0.0000 dB. Half dry with every
band below its threshold: flat to 0.0000 dB with the dry gain in each band, -36.7 dB at its least with
the input beside it.

## Sizes

`out/sizes.txt`, by `sketch_holder_sizes`; bytes, `float`, an empty struct counted as 0.

| Bands of gains | `each_band`: configuration, state, workspace | nested `parallel` |
|---|---|---|
| 2, mono | 16, 36, 260 | 16, 40, 1,028 |
| 2, stereo | 16, 36, 516 | 16, 40, 2,052 |
| 4, stereo | 32, 68, 520 | 32, 88, 9,228 |
| 8, stereo | 64, 132, 524 | 64, 184, 35,868 |

A band that does not run in place adds one buffer of the widest band's input (1,032 against 35,868 at
eight stereo matrices). The few bytes past the buffers are the stages' empty workspaces, a byte each. Whole multibands,
stereo, LR4:

| Bands | gains: configuration, state (`steps`; `ramps`) | compressors: configuration, state (`steps`; `ramps`) | workspace |
|---|---|---|---|
| 2 | 72, 96; 80, 112 | 128, 80; 136, 96 | 2,060 |
| 3 | 88, 176; 96, 204 | 168, 152; 176, 180 | 2,572 |
| 4 | 112, 256; 120, 296 | 224, 224; 232, 264 | 3,088 |
| 8 | 192, 640; 200, 728 | 416, 576; 424, 664 | 5,140 |

Most of the workspace is the chain's joint, a chunk of `Bands * Ch` channels that the crossover
writes and the holder runs in place, and two chunks of the stage's own width, the holder's and the
flush's zeros: at eight bands 4,096 bytes and 1,024, in 5,140.

A band with a workspace of its own adds it, one a band:

| A stereo band | its workspace | `each_band` of 1, 4 and 8 |
|---|---|---|
| `gain \| gain` | 516 | 1,032, 2,580, 4,644 |
| `steady<fft_fir>`, 257 taps | 3,080 | 3,340, 12,580, 24,900 |

## The size limit's patch

`../patch/d54.patch` is 16 files over the library: a trait, `is_size_exempt<T>`, says whether the limit of 512
bytes is on the stages a type holds and not on the type, and the assertion asks it in place of `is_chain`.

| Type | `is_size_exempt` |
|---|---|
| a chain, `oversample`, `planar_section` | true, as `is_chain` says today: the default |
| `parallel<A, B>`, `each_band<...>` | true: each stage held is held to 512 bytes itself |
| `steady<T>`, `named<Name, T>` | `T`'s |
| `feedback_delay<..., Loop, ...>` | `Loop`'s, as its `is_chain` is |
| anything else | false: a single stage stays at 512 bytes |

It is a trait of its own because `is_chain` says more than a size: a type it is true of may declare
`is_frame_synchronous`, and the harness reads a chain's arrival by it. A `parallel` that said `is_chain`
would be let through both. The patch changes the cards, `requirements/stage.sdoc` (CAT-STAGE-007),
`named.sdoc`, `chain.sdoc`, `feedback_delay.sdoc` and the glossary, and adds three tests and a compile-fail case.

**What follows a member in its `is_chain` must follow it here.** Without the `feedback_delay` line, a delay
whose loop is an `each_band` past 512 bytes compiles today, because the sketch's `each_band` says `is_chain`,
and would be refused once `each_band` says the new trait. catedyn has the same line four times, in
`compressor`, `expander`, `gate` (their detector's filter) and `agc` (its weighting), and each needs its second
line when catedyn's pin moves past the patch: `../patch/catedyn.patch`, proved here over a copy and not
proposed to catedyn yet.

`../patch/prove_d54.sh` applies both to copies and writes `../patch/out/prove-d54.txt`:

| | the libraries as they are | with the patches |
|---|---|---|
| a multiband of 848 bytes in one arm of a `parallel`, a dry `gain` in the other | refused: "a stage's configuration is at most 512 bytes" | compiles, 856 bytes, and runs |
| a `feedback_delay` whose loop is an `each_band` past 512 bytes | compiles, by `is_chain` | compiles, by `is_size_exempt` |
| the same, its loop a `parallel` past them, or one holding a `steady` of a chain | refused | compiles |
| the same, a stage of 516 bytes inside the loop | refused | refused |
| catedyn's `compressor`, its detector's filter an `each_band` past them | compiles, by `is_chain` | compiles; refused with catenae's patch alone |
| the same, its filter a `parallel` past them | refused | compiles |
| a single stage of 512 bytes | compiles | compiles |
| a single stage of 516 bytes, alone or in a band | refused in those words | refused in the same words |

Those are the same under g++ 13.3 and clang 18.1.3. catenae's whole battery over the patched copy
passes with g++ at both levels, 2,463 of 2,463 tests each, the compile-fail cases
`stage_configuration_too_large` and the patch's `parallel_arm_too_large` among them; so do the copy's
source checks (layout, budgets, the requirements' trace, the umbrella, the guards) and this part's 56
tests, one of which exists only there. The patched battery was not run with Clang, on a board or through waf,
and catedyn's own battery was not run over the patch.

**Proposed words**, for the design's records section.

- D54, its second and third sentences: "A single stage's own configuration is at most 512 bytes; anything
  larger is a table held by view. What holds stages (a chain, `oversample`, `planar_section`, the band
  holder, `parallel`, and `steady`, `named` or a `feedback_delay` around one of these) holds their
  configurations in a plain aggregate and is exempt from the size, each stage in it being held to the 512
  bytes, so a chain's configuration can be copied, posted through a mailbox and constant-initialised like a
  stage's."
- `PLAN.md` 3.3's bullet on D54: "unless it is a chain" becomes "unless it holds stages".
- CAT-STAGE-007, as the patch has it: "It is trivially copyable and, unless `is_size_exempt<T>` is true, at
  most `max_configuration_bytes` (512) bytes: 512 compiles, 516 does not. It is true of a chain,
  `oversample`, `planar_section` and `parallel`, and of a `steady`, a `named` or a `feedback_delay` when it
  is true of the stage they hold, or of the loop stage. Each stage such a type holds is held to the 512
  bytes itself, wherever it is held." The band holder's own name joins the list with it.

`oversample` and `planar_section` were exempt already, by saying `is_chain`; the patch leaves them so.

## Choices the design must record

Each was this sketch's, made where the answers left room, and numbered on from his last answer. They were
put to the maintainer on 2026-12-25 and he took every one as it was drafted: MB26's names, `multiband_of()`
among them, all kept; MB28, that a filter in a band is refused until `by_caller` is written; and MB27 and
MB29 to MB34 in one answer, MB30's two hops named to him. What follows is what he read: the choice, and
the alternatives he passed over.

**MB26. The multiband's spelling.** He had answered an alias `multiband<...>` for the chain; what makes one
was open.

| | Written | Its type | Cost |
|---|---|---|---|
| A, as built | `multiband_of(x, a, b, c)` | `multiband<X, A, B, C>`, the alias | a second name; else none: it is the written chain, and `\|` flattens it into another |
| A2 | `multiband(x, a, b, c)`, a function | an alias of another name | departs from his words: the name is the function's and not the alias's |
| B, a class | `multiband{x, a, b, c}` | a class over the chain, by a deduction guide | departs from "an alias"; not flattened: inside another chain 512 more bytes of workspace (stereo: 2,576 against 3,088 at two bands, 5,656 against 6,168 at eight); a header more; may offer `band<low>()`, one hop |
| C, written out | `x \| each_band{a, b, c} \| band_sum<float, 2, 3>{}` | the chain | the band count and the format said twice; a band of the wrong width with the right total is not refused |

The sketch recommended A, and he kept it. One name for both cannot be had in C++17: arguments are not deduced through an
alias, and a function and an alias cannot share a name.

**MB27. Two templates for the two alignments.** `parallel` takes `align` as a third argument; a pack leaves no
place for one, so `each_band_by_caller` and `multiband_by_caller` are second names, as `chunked_chain` is beside
`chain`. The maker takes it first, `multiband_of<align::by_caller>(...)`. The alternative is the argument
first in the types too, `each_band<align::by_type, A, B>`, which every use would write.

**MB28. By type is the default, so a filter in a band is refused** until the caller writes
`multiband_of<align::by_caller>`: an equaliser a band is an ordinary use and meets it first, and the message
names what to write. It is what `parallel` does, and the alternative (delay where exact, nothing where
not) would align some bands silently and not others.

**MB29. Backings are carried**, keys and controls refused. The answers name the refusals; nothing said a
backing's. `parallel` carries one, a feedback delay in a band is an ordinary use, and the cost is three members.

**MB30. The lookup takes two hops.** `latency_before<T>()` and `stage<T>()` on the chain end at the holder, as
at a `parallel`. A lookup that descends into holders would reach a band in one, and would change what a
chain's names mean for `parallel` too, so it is a change of the chain's contract and not of this holder.

**MB31. A wait is on the output**, as `parallel`'s is, and in the holder's state. For the crossover's use input
and output are one width; a band that widens its channels pays for its output's.

**MB32. The size trait's name and form**: `is_size_exempt<T>`, defaulting to `is_chain<T>`, public in `fwd.h`
beside it. An earlier form was `is_holder<T>`, which would clash with the glossary's *holder* (what holds one
stage or more, `steady` and `feedback_delay` among them): it was false of a `steady` of one stage, which is a
holder. The alternative keeps the glossary's word and is true of every holder, since each stage held is
held to the 512 bytes itself; it would also let a `feedback_delay` around one small stage grow its own design
without the limit, which no one asked for.

**MB33. What a first part may be.** The refusal asks that the first part write bands of its input's
channels side by side, so a `filter_bank` forms a multiband (the vocoder's other side is that chain) and a
`band_sum` or an `each_band` does not. The first sketch inferred it, from a member named `bands` and a
product of widths, and two mono stages each widened to stereo passed it, whose sum is left plus right on
both sides; now a stage says it, `splits_into_bands<T>`, as it says `is_stage`. The alternative is to ask for a `crossover` alone, whose sum is
all-pass where a bank's is not; the bank's chain would then be written out.

**MB34. One message a refusal.** The alias and the maker stop at the first thing wrong and form nothing, so
one text is printed; it costs a placeholder type and a ladder of thirteen cases in the header, the last five what the
holder would refuse next: a band of another sample format, a planar one, bands at unlike ratios, one that
bursts, and one whose exact latency has a fraction of a frame. Without it a
band of the wrong width prints the sum's or the joint's refusal too.

## Against catedyn's answers

What catedyn's design asks of these three stages, by his answers of the same day.

| catedyn's | Here |
|---|---|
| an alias over the chain and a maker from one spec (MC2) | an alias over a count of bands is the maker's type; the spec and its designer are catedyn's |
| 2 to 6 bands LR4, 3 at LR8 (MC3) | formed at 2, 3, 4, 5 and 8 bands with gains, LR4 and LR8; compressors at 3 and 4 LR4 and 3 at LR8 |
| steps by default, a constant (MC4) | a static multiband from a table is `constexpr` |
| `compressor \| gain` in a band (MC5) | a band may be a chain |
| no key (MC8) | refused, in the multiband's own words |
| a limiter aligned in a band (MC10) | pinned, below its ceiling and above it |
| the dry path's null, and what works (MC11) | both measured; the null is at a crossover only for two bands at LR4 |
| a gate in the low band (MC12) | `gate<float, 2>`, latency 0 and exact, through the harness |
| `float` and `double`, then Q4.27 (MC14) | the holder in every format; the compressor in a band in `float` and `double` |

## Limits

- A band of no exact latency is not aligned: `multiband_by_caller`'s bands sum as they arrive. With 48
  frames unplaced in the middle of three bands the sum's least gain is -12.4 dB
  (`multiband_compressor.ALookAheadLimiterInABandIsAligned`).
- The input beside a multiband nulls wherever the crossovers' all-passes together turn the phase by an odd
  count of half turns: for two bands at LR4 the crossover, -300.41 dB at half dry; at LR8 either side of it;
  with crossovers an octave apart at LR4, outside both (`dry_path.TheNullsAreWhereThePhaseIsHalfATurn`).
- A tone at a crossover is compressed less than one compressor would, by 6.02 (1 - 1/r) dB where two bands
  alike share it: 4.5 dB at a ratio of 4, and within 0.3 dB of that at 4 kHz, where the
  detector's samples are 12 a cycle (`multiband_compressor.AToneAtACrossoverIsReducedLess`).
- A tone well inside a band is not reduced by exactly that band's compressor's amount: the neighbours pass
  their skirts, 0.15 dB at most over the three tones above (`multiband_compressor.EachBandActsAloneAndIsFoundByItsName`).
- A chain written out does not check a band's width, only the total (`compile_fail/multiband_band_width.cpp`
  is refused by `multiband<...>` and `multiband_of()` alone).
- A band that has a tail without an end reports `tail_frames()` of the largest count there is, and with
  a wait added that count wraps: such a band beside a delay of 10 frames reports 10, the delay's own tail, and the chain's
  check, which would refuse a sum of tails past the largest, does not see it. It is `parallel`'s own
  behaviour, carried here and not changed: a finding for the library
  (`../audit/out/holder.txt`, E).
- The state holds the wait of every band that is not the latest: at eight bands, a look-ahead in one delays seven.

## For the counted rows

`shapes.cpp` builds and runs every type once, with static memory, a reset and buffers of 64 frames, and
prints a checksum a type; each pair below gives the same bits (`out/shapes.txt`).

```cpp
constexpr auto g = gain<float, 2>{0.5f, 0};
static constexpr auto flat = catenae::chain(each_band{g, g, g, g});                       // and of 8
static constexpr auto deep = catenae::chain(parallel{g, parallel{g, parallel{g, g}}});    // and of 8
constexpr catenae::svf_numbers numbers{8.0f, 8.0f, 1600, 210, 1.0e-33f};
constexpr auto split = crossover<float, 2, 4, 4, redesign::steps>{                        // gs by g_fit()
    crossover_design<float, 4, 4>::from_table(gs, numbers)};
constexpr auto moves = crossover<float, 2, 4>{                                            // redesign::ramps: a ramp's
    ramped_crossover_design<float, 4>::from_table(gs, numbers, 480)};                     // length is written, 0 to jump
constexpr auto mb = multiband_of(split, g, g, g, g);                                      // 2, 3, 4 and 8 bands
constexpr auto mbc = multiband_of(split, comp, comp, comp, comp);   // comp{example::bus_design}, catedyn's
```

`holder_support.h`'s `nested(...)` writes the nested parallels and `multiband_support.h`'s
`alike(crossover, stage)` one stage in every band.

## What was run, and where

The four host trees (g++ 13.3 and clang 18.1.3, each at both levels, under `STRICT=1`) pass the 55 tests, 53 of
GoogleTest's and the two programs, with the same recorded lines. The test sources and programs compile, syntax alone, at
C++17, 20 and 23 under both compilers (`out/standards.txt`); the battery itself is run at C++17. Under
QEMU the 53 pass on the Cortex-M4F at `-O3` at both levels, and at the boundary level on the M33, the M55 and the M4
without a floating-point unit at `-Os` (the two programs were not run there). The boards' lines are one another's, and
differ from the host's in the bytes of `svf | svf | gain` (a `size_t` is 4 bytes there: 560, 112 and 632) and in
which frequency a response flat to its last printed digit is least at. The tests at `-O3` do not fit the
M55's 2 MB of code, so that image is `-Os` alone. On the host they pass under g++'s address and undefined
sanitizers at the audit level too (`out/sanitized.txt`). There is no Hexagon toolchain on this machine, so nothing was built for it and no figure for it is
estimated. No instruction was counted here: the counts are another part's.

`compile_fail.sh` builds each of the 41 cases and its control, the case without its defect, under both compilers;
a case marked `// Alone` must print one error and no other.

`mutants.py` breaks one thing at a time in the three headers (53 of them: where a band reads and writes, the
waits, the reset, in place, the published numbers, the refusals) and runs the tests and the compile-fail
cases: none of the 53 survives (`out/mutants.txt`). A mutant whose defect a static assertion of a test
meets is recorded as a part that does not build. It is run with g++ at the boundary level.
