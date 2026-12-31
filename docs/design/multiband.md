<!-- Copyright 2026 Timothy Place -->

# Bands: a crossover, a holder of bands, a filter bank and a band meter: its design

**Status: decided on 2026-12-28.** Drafted on 2026-12-24 over the maintainer's answers and a throwaway sketch,
audited on 2026-12-25 (`docs/audits/2026-12-25-multiband-design.md`, 2 major findings among 48), revised by his
answers of 2026-12-26 and by every finding, and accepted with three more answers (section 1.4). On 2026-12-30 he
read the model of its fixed point and answered its six choices (section 1.5), and section 11 is written again by
them. On 2026-12-31 he chose that the bank and the meter are not built in fixed point and left the ramp of order
10 as it is (section 1.6), and with that the work is done. It is one decision, *Bands* (MB16), which
landed as D76, its work the milestone CQ (MB18), before C9 (MB17).

Section 1 is what the maintainer settled. Section 2 is the scope, the sources and what the work
changes. Sections 3 to 9 are the design, a part a section, and section 10 its Limits. Section 11 is
fixed point, section 12 the harness, the C ABI and the pages, section 13 the records the decision
rewords, section 14 what the revision settled, section 15 the pull requests, section 16 what would
stop the work and section 17 what this design has not done. A choice the maintainer made is marked
with its row, as (MB2). Where this document and `PLAN.md` disagree, `PLAN.md` is right.

It is written over catenae at `77766ea6`, which holds `main` as of `b6fbbae5`, and catedyn at `08e6c3df`
(`bench/out/versions.txt`). Its numbers come from `docs/sketches/multiband/`, committed with it, a
project that adds this checkout as an outside consumer does. The commands below run from that directory
unless a row says another, and its `README.md` says what each needs (`GTEST_SOURCE`, `PLUGIN`,
`CATEDYN_ROOT`, `PYTHON`). In the text a number is followed by the record that holds it; this table says
what writes each record. The audit's own programs, `audit/checks.sh` and `audit/longer.sh`, run over the
sketch as it was audited, and are quoted once, in section 11.

| Record | The command |
|---|---|
| `seam/out/tests-*`, `seam/out/proof-*` | `seam/prove.sh host`, or a board's key; `proof-parts.txt` by `seam/prove_parts.sh` |
| `seam/out/icount-*` | `./count.sh seam host`, or `m4f` |
| `crossover/out/tests-*` | `RECORD=1 ./build.sh crossover`, with `CXX=clang++-18` and `LEVEL=audit` for the other three host trees; a board's by `TYPE=Release crossover/boards.sh m4f`, with `LEVEL=audit` for the other, and `crossover/boards.sh m55` |
| `crossover/out/compile-fail.txt`, `mutants.txt` | `crossover/compile_fail.sh`, `python3 crossover/mutants.py` |
| `crossover/out/motion.txt`, `still.txt` | `"$(./build.sh -t)"/crossover/sketch_crossover_motion > crossover/out/motion.txt`, and `sketch_crossover_still` |
| `crossover/out/loud.txt`, `stack.txt` | `crossover/loud.sh`, an hour and a quarter; `crossover/stack.sh` |
| `crossover/out/flatness-vs-model.txt` | `python3 crossover/compare_with_model.py` |
| `crossover/out/sizes-host.txt`, `bounds.txt` | the two programs `crossover/README.md` names |
| `crossover/out/rest-loop.txt`, `paired-poles.txt`, `last-frame.txt` | `crossover/rest_loop.sh`, `crossover/paired_poles.sh`, `crossover/last_frame.sh` |
| `crossover/out/rest-board-*.txt` | `python3 crossover/rest_board.py host`, `m4f` or `m55` |
| `crossover/out/per-frame-*.txt`, `design-cost-*.txt` | `./count.sh crossover host`, then `python3 crossover/per_frame.py host` and `python3 crossover/design_cost.py host`, or `m4f` |
| `holder/out/tests-host-*`, `sizes.txt`, `shapes.txt`, `sanitized.txt`, `standards.txt` | `holder/prove.sh` |
| `holder/out/tests-*` of a board | `RECORD=1 KEY=m33 ./build.sh holder`, `m55` or `m4-softfp`; the M4F's with `TYPE=Release`, and `LEVEL=audit` for the other |
| `holder/out/compile-fail.txt`, `mutants.txt` | `holder/compile_fail.sh`, `python3 holder/mutants.py` |
| `patch/out/prove-d54.txt` | `patch/prove_d54.sh` |
| `bank/out/tests-host-*`, `proof-*`, `sizes-*`, `shapes-*`, `refusals-host.txt`, `contracted-host.txt`, `sanitized.txt` | `bank/prove.sh host`, or a board's key |
| `bank/out/tests-*` of a board | `BOARD_TESTS=1 bank/prove.sh m33`, or another key; at audit `LEVEL=audit KEY=m4f RECORD=1 ./build.sh bank`, or `m55` |
| `bank/out/motion.txt`, `between.txt` | `model/run.sh q9_bank_motion && bank/motion.sh`; `bank/between.sh`, three quarters of an hour |
| `bank/out/mutants.txt`, `same_bits.txt`, `mailbox_words.txt` | `python3 bank/mutants.py`, `bank/same_bits.sh`, `bank/mailbox_words.sh` |
| `bank/out/cost-*.txt` | `./count.sh bank host && python3 bank/cost.py host`, or a board's key |
| `bench/out/*`, `tables.txt` last | from `bench/`: `./apply.sh $COPY`, `./tables.sh $COPY`, `./run.sh $COPY KEY`, `python3 -B table.py`; `patched.txt` by `./patched.sh DIR`, `versions.txt` by `./versions.sh`, `loop-m4f.txt` by `python3 -B loop.py $COPY m4f`, `moved.txt` by `python3 -B moved.py 4df664a` |
| `model/out/q1_family.txt` to `q9_bank_motion.txt` | `model/run.sh`, or `model/run.sh q3_centres` for one |
| `model/out/kernel_check.txt` | `model/kernel_check.sh` |

A cost is in instructions, as the ratchet counts them, on five keys: the host, the Cortex-M4 without an
FPU, the M4F, the M33 and the M55. There is no figure for Hexagon, for want of its toolchain, and none
is estimated.

## 1. What was settled

### 1.1 On 2026-12-23

Each row was a choice among options put to the maintainer. A row is as recommended unless it says
otherwise; words in quotation marks are his. Before the choices he said: "I think we
should reconsider E12"; "a standalone crossover stage in the world (outside of this multiband
concept) should be changeable at runtime like svf."; and "I don't want the penalty in static
situations. I think we need a way to choose between dynamic and static implementations depending on
context."

| Row | What was settled |
|---|---|
| MB1 | The crossover, the band-pass filter bank, the holder of bands and the analyzer's meter are catenae's. The multiband compressor is catedyn's, a chain it ships on catenae's holder. E12 is amended by a new decision. |
| MB2 | The choice of form is a value template argument of two values on the stage, as `svf_control` and `biquad_overflow` are. A crossover standing alone ramps by default; a static context writes the argument; a holder takes the crossover's type. |
| MB3 | Three stages and an alias: `crossover \| each_band<...> \| band_sum`, `multiband<...>` an alias for that chain. Recombining is optional by leaving the sum off. |
| MB4 | One `Order` from 1 to 16: an odd order a Butterworth pair, an even one Linkwitz-Riley. LR4 and LR8 first; the rest when the one-pole section lands. |
| MB5 | The argument is `redesign::ramps` or `redesign::steps`, one enum shared by the crossover and the filter bank. |
| MB6 | Two values only. The static form has `design()` and `set_design()`; a new design steps under the memory, as `biquad`'s does, and its click is a stated Limit. |
| MB7 | The moving form's design is the static form's design and `ramp_frames`, as `ramped_biquad_design` holds a `biquad_design`. The static form knows nothing of ramps. |
| MB8 | A running ramp is in no tail, a Limit, as `svf`'s: latency and tails are the design's alone, so a chain's flush is the same whichever form it holds. |
| MB9 | "I would like to be able to say 10 bands, and then 31.5 and 16000 to get the standard iso frequencies of a graphic eq". So two makers: one takes a count and nominal ends and gives the exact IEC base-10 centres, refusing a count and ends that match no octave or third-octave series; the other spaces any count log-evenly through exactly the two numbers. Each returns the same list type. |
| MB10 | A crossover's bands are the same list of N centres as a bank's, its N - 1 crossovers at their geometric means. "N bands from A to B" has one meaning for the crossover, the bank, the analyzer and the graphic equaliser. |
| MB11 | No fewer bands at run time: `Bands` is the type's alone. |
| MB12 | A real-time analyzer is a full-rate filter bank: `band_meter` over `filter_bank` on IEC 61260-1's base-10 centres, a mean square a band with F and S, read as every analyzer is. No IEC class is claimed until the mask is read. A multirate form is the follow-up. |
| MB13 | The vocoder is a design of its own after the bank, where its home and the key into bands are decided. This work makes sure `filter_bank` can express it: a Q a band, 24 bands, a design that steps. |
| MB14 | The graphic equaliser is a design of its own, later, after the crossover and the bank and once the patent is read. This milestone ships the makers of band centres. *(Since 2026-12-31 its home is cateq, a companion library, and the patent's reading goes with it: `PLAN.md`, D77.)* |
| MB15 | A key into a band comes with catedyn's design. The holder refuses keys and controls at first, as `parallel` does. |
| MB16 | One decision and one design, in two runs of pull requests: the crossover and the holder, then the bank and the meter. |
| MB17 | Before C9, all of it. |
| MB18 | The milestone is CQ. |
| MB19 | catedyn's design of the multiband compressor is written beside this one, as an input to the holder; its implementation follows the holder's landing. Y11's and E34's order is amended to bring it forward. |
| MB20 | What holds stages follows its members in the 512 bytes: a chain, `oversample`, `planar_section`, the holder of bands, `parallel`, `steady` and `named`. A single stage stays at 512 bytes. D54 and CAT-STAGE-007 are reworded. |
| MB21 | The names `bands.h`, `crossover`, `band_sum`, `each_band`, `multiband`, `filter_bank`, `band_meter` and `redesign` were provisional until this design was reviewed, and are kept (section 1.2). Each new word gets its glossary row in the pull request that brings it. |
| MB22 | A linear-phase (FIR) crossover goes on catenae's roadmap after CQ, in the crossover's place, since a mastering mode will want it. It is no part of CQ. |
| MB23 | C9 waits for catedyn's first pull request on the holder, in `float` and `double`. |
| MB24 | catedyn promises `float` and `double` first, then Q4.27 between two `convert`s, with no q15 or q31 band port. So it asks a crossover and a band sum in Q4.27 of catenae. Whether catenae also builds q15 and q31 is MB66. |
| MB25 | catedyn's `multiband_compressor` defaults to `redesign::steps`: the short spelling is the cheap form, and held as a constant, every band compressing, it is 1.0 to 2.0 % cheaper on a Cortex-M with an FPU (section 5.7). So the static form's design is wanted as a constant expression, by `from_table()`, and a host that moves a crossover writes `redesign::ramps`. catenae's own default for a crossover alone stays ramps. *His own choice over the recommendation, which was ramps.* |

### 1.2 On 2026-12-25

He answered every choice the draft had left, four of them otherwise than drafted; a fifth, catedyn's MC40,
binds both libraries. Where a figure under an answer has changed since, the row carries the one now measured.

| Row | What was settled |
|---|---|
| MB26 | `multiband_of(x, a, b, c)` makes a `multiband<X, A, B, C>`, the alias. |
| MB27, MB28 | The two alignments are two templates, `each_band` and `each_band_by_caller`. By type is the default, so a filter in a band is refused until `by_caller` is written. |
| MB29, MB31 | A band's backing is carried, and a wait is on a band's output, in the holder's state. |
| MB30 | A band is found in two hops, the chain's lookup ending at the holder. |
| MB32, MB68 | The size rule's trait is `is_size_exempt<T>`, public, `is_chain<T>` by default. It lands in the first pull request; `feedback_delay` follows its loop, and catedyn's four lines go in when its pin moves. |
| MB33, MB34 | A multiband's first part is any stage that writes its bands side by side, a bank among them; one message a refusal. |
| MB35, MB36 | A list is in hertz, its unit in its type, and `at_rate()` converts it. Every maker of one is a constant expression. |
| MB37 | An end is found by its exact label, from 1 Hz to 100 kHz, in lists of two bands or more: 31.5 and 63 are labels, 32 and 64 are not. |
| MB38 | The plain maker's drift is a Limit. |
| MB39 | `svf_frame` is split and `svf` runs the shared advance. A requirement on a node says *in value*. |
| MB40 | `g` alone ramps, linearly, one count of frames for every crossover, so moving one starts again any ramp the others are running. |
| MB41 | **His choice over the draft.** A ramp's length is always written, `from_spec(spec, frames)`, 0 among them; without it nothing compiles, as `ramped_biquad`'s. |
| MB42 | **His choice over the draft.** The resting loop is a function of each form, out of line, which a compiler may copy. The two forms are promised the same bits with contraction off alone. In a chain it costs nothing on any of the five keys (section 5.7). |
| MB43 | The ramp's loop is left as it is, its figure stated as the compiler's: at most 2.44 times rest in stereo and 2.25 in mono, for a buffer of 64 frames in a chain, its ramp's last frame at rest, the harness counted (section 5.7). |
| MB44, MB45 | At 2, 6, 10 and 14 a side's two first-order sections run as one of Q 1/2. An odd order's high side is not inverted, and in phase is promised of even orders alone. |
| MB46, MB50 | Two crossovers are too close when their `g` is one word of the format. 2 to 16 bands. |
| MB47, MB60 | The default specs: a crossover log-even from 100 Hz to 10 kHz, a bank of bands side by side from 50 Hz to 20 kHz, at 48 kHz. |
| MB48, MB49 | The latency's deviation is over stated points, and the crossover's bound on its tails is its own. |
| MB51, MB53 | A crossover's design holds its derived words. A bank's holds five a section, by value to 512 bytes and by view beyond, the type deciding. |
| MB52 | **His choice over the draft.** The ramping filter bank is built in this milestone. The bank's default stays `steps` and the crossover's `ramps`. Between two unlike bands a ramp can be far louder than either, section 10.3's Limit, and MB76 is what a host does about it. |
| MB54, MB55, MB56 | A section's gain is at its output. Two fits, `edges` by default. A Q to 100 at one section, which comes back in the vocoder's design. |
| MB57 | **His choice over the draft.** By default the last band's upper edge is held at 0.49 of the rate, its reading stated low on the card. A band whose centre does not fit is still refused. Which bands that is said of is MB73. |
| MB58, MB59 | A bank's latency is the middle of its bands' delays and half their spread, its tails the slowest band's. A large design moves between threads as its table, checked where it is taken. |
| MB61 | A bank or a crossover in ROM is a table generator's output, checked by CTest. |
| MB62, MB63 | The meter's time constant is in its design, in frames, and its `Hop` in its type. `summed` adds the channels' mean squares. |
| MB64, MB65 | A level under the smallest normal value reads 0, taken where a result is, so that no result depends on how the input is split. A band's reading lags by that band's delay, a Limit. |
| MB66, MB67 | Q4.27 comes first. q15 and q31 do not compile, with a message that says to convert, and are decided once the Q4.27 model is measured. The bank's and the meter's formats wait for theirs. |
| MB69 | `holds_view<tap<Ch, A>>` follows its analyzer, and the meter runs the stage's harness as a `tap`. |
| MB70, MB21 | The names are kept, all of them. |
| MB71 | `from_spec()` works out its numbers every time; no cheaper maker is offered. |
| MC40 | **His choice over the draft.** `from_table()` on a form that ramps takes `ramp_frames`, and it must be written. |

### 1.3 On 2026-12-26

He answered the audit's five questions, each as it recommended, and took the audit's highest corner
beside the first. MB42 stands as he chose it, its five keys counted. MC44, an answer to catedyn's design,
asks a line of catenae.

| Row | What was settled |
|---|---|
| MB74 | A step stays what it is: the static form runs a new design over the memory the old one left, `redesign::ramps` stays a crossover's own default and `redesign::steps` catedyn's alias's, and the Limit says how loud a move is by where the old corner stood. A host that moves a crossover from high up ramps: 64 frames from a corner up to 20 kHz, 480 from one above it. He was told 20 kHz; that it is read as a fraction of the rate, 20 kHz as it stands at 44.1 kHz, 0.4535, is this design's reading, and so is what a crossover of more than two bands does (sections 10.1 and 14; MB78). |
| MB75 | A crossover's corner is at most 0.49 cycles per sample in every format, and a higher one is refused. |
| MB76 | The bank's ramp keeps its straight line of `g`, `k` and mix, its Limit stated, on the state-variable sections that hold low corners in `float`. A host makes a far move through about 16 designs between, and the bank makes none itself. Sixteen alone are enough where neither the Q nor the centre falls; where one does, the move also lasts as long as section 10.3's third rule says. |
| MB72 | A bank that ramps notices a new design by comparing every section's three words with its own copy, every call. |
| MB73 | Every band read by its edges whose upper edge would pass 0.49 of the rate is held there, wherever it stands in the list. |
| MC44 | A chain's state names its chain: `chain_type` in each of a chain's two states, in catenae's `chain.h`, with a requirement and a test of catenae's own (section 7.7). |

### 1.4 On 2026-12-28

He accepted the design as revised, section 14's readings with it, and three things beside.

| Row | What was settled |
|---|---|
| MB77 | **The design is accepted.** |
| MB78 | **A crossover of more than two bands ramps over 480 frames from any corner above 0.2083 of the rate**, 10 kHz at 48 kHz, and over 64 from lower. It takes the place, at more than two bands, of the 64 frames up to 20 kHz he was told under MB74 (section 10.1). |
| MB79 | **A bank's band has a Q of at least 1/16 at every count of sections**, and a lower one is refused at two and four as it is at one and three (sections 8.5 and 10.3). The sketch takes them still; the refusal and its test are the seventh pull request's. |

### 1.5 On 2026-12-30

He read the model of the crossover in Q4.27 (`docs/sketches/crossover_fixed/reading.md`), which the fifth pull
request waited for, and answered its six choices, each as it recommended.

| Row | What was settled |
|---|---|
| MB80 | **A move that passes the fixed kernel's limits is held by the kernel**, as `svf` holds one, and nothing is refused for it. The page says to ramp over 480 frames. A Limit gives one step's figures, the largest met, and says that steps closer than 128 frames add up, with no count of bands named and nothing promised of them. The static form, which has no ramp, has that Limit alone. This answers section 16's stop. |
| MB81 | **A ramp's `a1` in fixed point is the static form's quotient, every frame**, in place of two Newton steps from the frame before's. So section 5.4's promise, a ramping frame the static form of its words, holds in every format. |
| MB82 | The residue in fixed point is the closed form's bound: 0 in every layout run from 100 Hz up, and more than any run met at the lowest corners. |
| MB83 | q15 and q31 are not built: a crossover, its spec, its design and a band sum in either do not compile, and the message says to convert to Q4.27. This closes MB66's second half. |
| MB84 | A fixed-point Limit speaks of an input of peak 1.0, with the figures for one that fills Q4.27, 16.0, beside it. |
| MB85 | Orders 12 and 16 in Q4.27 come with the sixth pull request in every shape, a Limit giving the input's peak each holds at rest. |

### 1.6 On 2026-12-31

He was told what the model of the bank and the meter in fixed point found
(`docs/sketches/bank_fixed/reading.md`), and what order 10 costs as it ramps, and took the
recommendation on each.

| Row | What was settled |
|---|---|
| MB86 | **The filter bank and the band meter are not built in fixed point.** They are in `float` and `double`, and in a fixed-point chain a host converts before them and back after, as their messages say. On a core with an FPU that is about ten times cheaper than a bank in Q4.27: 31 third-octaves of three sections, mono, are 1,639.7 instructions a frame in `float` between two converts on the M4F, and 15,438.5 in Q4.27. Without one Q4.27 is 0.35 of `float`, and still some 745 million instructions a second at 48 kHz (`bank_fixed/out/cost.txt`). This closes MB67. |
| MB87 | **The ramp of order 10 stays as it is.** Four stereo bands ramp at 2.76 times their rest on the host, past MB43's 2.44; it has no row. |

## 2. Scope, sources, and what the work changes

### 2.1 Three structures, not one

The four things asked for are three structures.

| What was asked | Its structure | Do its bands sum to the input |
|---|---|---|
| Multiband dynamics | A crossover, a stage a band, a sum | Yes, through an all-pass |
| A real-time analyzer; a vocoder's two sides | A bank of band-pass filters over one input, side by side | No |
| A graphic equaliser | A cascade, one bell a band, its gains solved for how the bells overlap | It is no split |

What the first two share is a list of band frequencies made from a count and a range, a filter
section that gives several responses at once and holds low corners in `float`, and an order of
channels: band b's channel c is channel `b * Ch + c`, as `multitap`'s taps are laid out.

This design holds the lists of band centres (section 3), what the library's kernel lends (section 4),
`crossover` and `band_sum` (sections 5 and 6), `each_band` and `multiband` (section 7), `filter_bank` and
`band_meter` (sections 8 and 9), and D54's rule on size extended to what holds stages (section 7.6). Not in it,
each with its home:

| What | Where it goes |
|---|---|
| The multiband compressor | catedyn's own design, beside this one (MB1, MB19) |
| The vocoder | A design of its own after the bank (MB13). `docs/design/key.md` section 3.8 leaves room for it. |
| The graphic equaliser | A design of its own (MB14), cateq's (D77) |
| A key or a control into a band | Later: catedyn's compressor takes none, and the key's form, one in the bands' own layout, is designed with its ducker (MB15) |
| A linear-phase crossover | catenae's roadmap after CQ (MB22) |
| A multirate analyzer | The follow-up of `band_meter` (MB12) |
| A count of bands set at run time | Refused (MB11) |
| New sections in `biquad_design` | Not needed: every filter here is on state-variable sections. Its gaps are issue 170. |

E12 of `docs/design/breakout.md` says "No band split is asked of catenae". The record of that plan's audit
left a door to "a decision of its own" (`docs/audits/2026-12-16-breakout-plan.md`), and this decision is that
one. Section 13 lists each place that repeats E12.

### 2.2 Sources

- S. H. Linkwitz, "Active Crossover Networks for Noncoincident Drivers", J. Audio Eng. Soc. 24(1),
  1976, for the second and the fourth order; S. P. Lipshitz and J. Vanderkooy, "In-Phase Crossover
  Network Design", J. Audio Eng. Soc. 34(11), 1986, for the even orders beyond.
- P. Garde, "All-Pass Crossover Systems", J. Audio Eng. Soc. 28(9), 1980: the odd orders, a
  Butterworth pair whose sum is an all-pass.
- J. A. D'Appolito, "Active Realization of Multiway All-Pass Crossover Systems", J. Audio Eng. Soc.
  35(4), 1987: the tree whose branches are compensated.
- A. Simper, "Solving the continuous SVF equations using trapezoidal integration and equivalent
  currents", Cytomic, 2013: the section, as `docs/design/svf.md` cites it.
- V. Zavalishin, *The Art of VA Filter Design*, rev. 2.1.2, 2020: the trapezoidal one-pole and the
  band-pass transformation.
- A. V. Oppenheim and R. W. Schafer, *Discrete-Time Signal Processing*, section 7.2: the Butterworth
  prototype and the bilinear map. The bands' low-pass to band-pass map is the analogue one, s -> (s^2
  + 1) / (d s), taken before it; the book's table of transformations is in z.
- F. Carlson, "Une inegalite", Arkiv for Matematik, Astronomi och Fysik 25B, 1934: the inequality in
  the tails' bound (section 5.6).
- R. Bristow-Johnson, "Cookbook formulae for audio EQ biquad filter coefficients": the biquads the
  sections are compared with.
- IEC 61260-1:2014, octave-band and fractional-octave-band filters, and IEC 61672-1, sound level
  meters.

None of these was read against its text for this design: the papers' titles, issues and what each is cited
for are as recalled, or as the library's documents cite them, and the standards' base-10 centres, nominal
labels and time weightings F and S are from memory. The labels were to be read against IEC 61260-1 before
the first pull request lands (MB37). Building it, they were read against ISO 266:1997, the preferred
frequencies, whose table 1 has all ten of a decade and which of them name octaves, and none differs;
IEC 61260-1:2014's own table of them, its Annex E, was not read. The maintainer accepted the one in the
other's place on 2026-12-28. No patent was searched for beyond what MB14 names.

### 2.3 What the work changes in the library

New headers, each public: `catenae/bands.h`, `catenae/redesign.h`, `catenae/crossover_design.h`,
`catenae/crossover.h`, `catenae/splits_into_bands.h`, `catenae/band_sum.h`, `catenae/each_band.h`,
`catenae/multiband.h`, `catenae/filter_bank_design.h`, `catenae/filter_bank.h` and `catenae/band_meter.h`;
and two compiled designers, `src/crossover_design.cpp` and `src/filter_bank_design.cpp`. `splits_into_bands<T>`
is a public name the revision gave, accepted with the design (section 14).

New and private, with the first pull request: `catenae/detail/band_nodes.h`, a section's nodes, the one-pole,
and the lists of a split's sections and of its all-pass (section 4); and `src/svf_design_parts.h`, the
designer's tangent and the Butterworth Qs, which `src/svf_design.cpp` and the two new designers include.

Changed: `detail/svf_kernel.h` and `src/svf_design.cpp`, which hand out what they keep
private (section 4), with no bit of `svf` moving; the assertion of 512 bytes, which asks a new
trait (section 7.6); and `chain.h`, whose states name their chain (section 7.7). `svf.h`, what
`parallel` does and the rest of the chain's contract do not change.

Today's composition, `mix | parallel | mix`, as catedyn's `tests/test_multiband.cpp` writes it, stops
early: `parallel` has two arms, so more bands nest; its workspace multiplies by the level (section 7.3); and
it is held to 512 bytes itself, which five light bands pass (section 7.6). At two bands of gains it costs
1.26, 1.21, 1.51, 1.58 and 1.65 times the multiband on the five keys (`bench/out/tables.txt`, section 8, row e).

## 3. Band centres

### 3.1 The list and its makers

```cpp
template <typename R, std::size_t N, band_unit Unit>
struct band_list {
    std::array<R, N> centre;    // ascending
    std::array<R, N> q;         // each band's Q
    constexpr band_list with_q(R value) const noexcept;                    // every band
    constexpr band_list with_q(std::size_t band, R value) const noexcept;  // one band
};
template <typename R, std::size_t N> using bands            = band_list<R, N, band_unit::hertz>;
template <typename R, std::size_t N> using normalized_bands = band_list<R, N, band_unit::cycles_per_sample>;
```

| Maker | Gives | Refuses |
|---|---|---|
| `standard_bands<N>(low, high)` | The N exact base-10 centres from one nominal label to the other, on the octave or the third-octave series, whichever the count and the ends name | `invalid_argument`: an end that is no label from 1 Hz to 100 kHz; labels that are not N - 1 octaves or N - 1 third-octaves apart; ends the wrong way round |
| `spaced_bands<N>(low, high)` | N centres log-evenly from exactly the one number to exactly the other | `invalid_argument`: an end not finite or not above 0; ends that do not ascend, or that stand so near that a band between has no width in the format, or, as built, that a centre is not strictly between its band's two edges |
| `explicit_bands(centres)`, `(centres, qs)` | The centres given, each band's Q from the spacing or as given | `invalid_argument`: the same of the centres; a Q not finite or not above 0 |
| `at_rate<S>(list, rate)` | The list in cycles per sample, for a stage in the format `S` | `invalid_argument`: a rate not finite or not above 0, and, as built, centres so near that their quotients are no such list; `out_of_range`: a centre outside the corners the format's sections are designed within, so at Nyquist, past it or below the format's lowest |

Each returns `expected<..., status>`. Two functions read a list in either unit and answer in it:
`crossover_frequencies(list)`, the N - 1 geometric means of neighbouring centres (MB10), and
`band_edges(list)`, those with an outer edge at each end.

The maintainer's example (MB9), `standard_bands<10>(31.5, 16000.0)`, gives the ten centres 31.623,
63.096, 125.893, 251.189, 501.187, 1000, 1995.262, 3981.072, 7943.282 and 15848.932 Hz, and its
nine crossovers are 44.668, 89.125, 177.828, 354.813, 707.946, 1412.538, 2818.383, 5623.413 and
11220.185 Hz (`model/out/q3_centres.txt`). `standard_bands<31>(20.0, 20000.0)` gives the 31
third-octave centres, 19.953 to 19952.623 Hz. The labels are names and the centres are what the
filters are at: no label is more than 0.953 % from its centre (`seam/out/tests-host-g++-boundary.txt`).

It refuses 9 or 11 bands from 31.5 to 16000, 30 or 32 from 20 to 20000, four from 20 to 160 (octaves
apart, and 20 no octave's label), ten from 32 or from the exact centre 31.6227766, and fifteen of two thirds
of an octave, whose centres `explicit_bands` takes. And 64 bands from 1,000 to 1,000.002 Hz, where `float` has
32 numbers, are refused there and made in `double`. The seam's tests pin each.

A Q a band is in the list because a bank must be able to say one (MB13). A crossover reads the
centres alone. Each maker sets the Q its spacing implies, the centre over the width between its
edges: 1.4193 for an octave series and 4.3334 for a third-octave one.

### 3.2 Hertz in the list, cycles per sample in the design

A list holds hertz: the standard's centres are numbers of hertz whatever the rate, and one constant
list serves every rate. A design holds cycles per sample, as every design of the library's does, so
`at_rate` converts once, by `cycles_per_sample`, into a list of another type. A list in hertz given
where cycles per sample are asked for does not compile (MB35).

The 31 third-octave bands to 20 kHz are accepted at 40 and 44.1 kHz, the top centre being 19,952.6 Hz, and
refused at 32 kHz. At 384 kHz they are refused in `float`, whose lowest corner stands above 20 Hz there, and
accepted in `double` (the line that opens "31 third-octave centres from 20 Hz at a rate" in
`seam/out/tests-host-g++-boundary.txt`, printed by
`a_list_at_a_rate_is_cycles_per_sample_within_the_format_s_bounds`). What a bank makes of a band whose
centre fits and whose edge does not is section 8.5's.

### 3.3 Constant expressions, with no maths library

Every maker is `constexpr` (MB36). A list that is a constant is then in ROM, and a design made from
it can be one too. C++17 has no `constexpr` root or power, so the standard maker reads 10^(m/10) from
a table of 51 entries, each the nearest `float` or `double`, and the others take their roots by
Newton's iteration in the list's own type. So a list made at run time in `float` runs no `double`
operation: catenae's link-stage gate finds none in the seam's image on the boards
(`seam/out/proof-m4f.txt`, and the M4's without an FPU and the M33's).

| | `float` | `double` |
|---|---|---|
| Standard centres, over every series the labels name, 1,275 of third-octaves and 136 of octaves | within 0.4707 of a last place | 0.4976 |
| Crossover frequencies, six lists | 0.9088 | 0.8784 |
| Plain spacing, 10 bands from 31.5 to 16000 | 3.33 last places | 0.89 |
| Plain spacing, 31 bands from 20 to 20000 | 12.92 | 6.63 |
| Plain spacing, 200 bands from 20 to 20000 | 22.31 | 80.25 |

(`seam/out/tests-host-g++-boundary.txt`.) The plain maker's two ends are the numbers given, to the
bit. Its error between them is larger at larger counts, though not steadily: of the twelve lists tried in
`float` the most is 25.41 last places, 1.84e-06 of the centre, at 64 bands, and 200 bands stand at 22.31 and
1.57e-06. A Limit
(MB38, section 10.4).

These are the sketch's figures. The library takes its root otherwise, since the sketch's passed a `float`
in a constant expression of 31 bands under g++, and its plain spacing drifts otherwise in `float`: over the
same twelve lists the most is 34.59 last places, 2.34e-06 of the centre, at 64 bands, where 31 bands stand at
3.27 and 200 at 22.31. In `double` the most is the sketch's, 80.25 at 200 bands. CAT-BANDS-006 states them, and
`catenae_tests_crossover --gtest_filter='bands.ASpacedListDriftsBetweenItsEnds'` prints them.

## 4. The kernel's seam

The crossover and the bank run on the section `svf` runs on. A two-way LR4 at 20 Hz and 48 kHz in
`float` sums within 0.00061 dB of flat on it and within 0.1616 dB on the direct-form biquad; at 96
kHz, 0.00145 against 0.6288 dB (`model/out/q4_low_corners.txt`, and on the library's own two kernels
`model/out/kernel_check.txt`). One section gives low, band and high at once, so the two sides of a
split share their first section: a two-way LR4 is three sections and not four.

What the new stages take from the library, by name:

| Name | Where it is | What is asked |
|---|---|---|
| `svf_pair`, `svf_derived`, `svf_finite`, `svf_damped`, `svf_half_damping`, `k_svf_k_low`, `k_svf_k_high`, `k_svf_max_ramp_frames` | `detail/svf_kernel.h` | Used as they are |
| `k_svf_g_low`, `k_svf_g_high` | `catenae/svf_design.h`, in its `detail` | Used as they are |
| The first five statements of `svf_frame`, in its floating form and its two fixed overloads | `detail/svf_kernel.h` | Split in two: an advance that returns `v1` and `v2`, and the mix applied after, so `svf` and the new stages run one body (MB39) |
| `g_of`, the designer's tangent, and the Butterworth Qs | an anonymous namespace of `src/svf_design.cpp` | Shared, through `src/svf_design_parts.h`, the Qs for orders 1 to 16 |
| `svf_fit_g`, `svf_min_frequency`, `svf_max_frequency` | public already | Used as they are |

The seam's own, `catenae/detail/band_nodes.h`, are the nodes of a section, `two_pole_tick` returning low,
band and high; the all-pass `x - 2 k band` and the notch `x - k band`, which are the kernel's own forms; the
trapezoidal one-pole, one word `G = g / (1 + g)` and one value of memory a channel; and, for each order from
1 to 16, the constant lists of a side's sections and of the all-pass its two sides sum to.

`svf.h` is not edited and no bit of `svf` moves. In the sketch, over 294,912 frames a response and
144 states, no frame and no state of a node differs from `catenae::svf` of that response, except in
the sign of a zero: `svf` adds the products of its zero mixes, which turns a -0 into a +0, and a
node does not (11 low-pass and 1,297 band-pass frames in `float`). The words are the designer's to
the bit over 2,004 designs (`seam/out/tests-host-g++-boundary.txt`). So a requirement that says a
band or a node is `svf`'s output says *in value*, and says that it holds with contraction off.

Handing the nodes back costs less than the mixed form (`seam/out/icount-host.txt`). The audit's critic split
the library's own `svf_frame`, in `float`: the battery's checksums did not move, and `svf`'s rows counted
what they did but for one inside the ratchet's tolerance. So `svf`'s rows on every key, the fixed ones among
them, are a gate of the first pull request (section 16).

Built in the library, the split moves no bit of `svf`, in `float`, `double` or fixed point. The advance over
64-bit states is inlined by order under Clang and where the compiler chooses under GCC, since each asks for
its own: under GCC, forced, it put one of `svf`'s q31 rows past the ratchet's tolerance on three Cortex-M keys,
and under Hexagon's clang, left to choose, it put fourteen of the q31 and Q4.27 rows past it, by up to 5.31 %
(Bench run 52279055194). Either is what section 16 would have stopped at. Written so, no row rises past it on
any of the six keys, and Hexagon's q31 and Q4.27 rows count what they did before the split.

The library writes its table of Qs in each type. The sketch's was in `double`, so its `float` designer linked
software `double`, which catenae's link-stage gate refused; cast in a constant expression it passes, no number
moved (`bench/README.md`, "Bytes, stack and code"; `bench/out/patched.txt`).

## 5. The crossover

### 5.1 The stage

```cpp
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order = 4,
          redesign Redesign = redesign::ramps>
class crossover;              // port<S, Ch> in, port<S, Bands * Ch> out
```

Band b's channel c is output channel `b * Ch + c`, the lowest band first. `Order` is the slope of
each side, 6 dB an octave a step: 4 is the usual Linkwitz-Riley of 24 dB an octave. `Bands` is 2 to
16 (MB50). It is frame-synchronous, of ratio 1, and has no workspace.

```cpp
constexpr auto list = standard_bands<10>(31.5f, 16000.0f);           // expected<bands<float, 10>, status>
const auto     spec = crossover_spec<float, 10>::from_bands(*at_rate<float>(*list, 48000.0f));

const auto alone  = crossover<float, 2, 10>::from_spec(spec, 480);                      // LR4, moves over 480 frames
const auto jumps  = crossover<float, 2, 10>::from_spec(spec, 0);                        // the same form, which jumps
const auto within = crossover<float, 2, 10, 4, redesign::steps>::from_spec(spec);       // LR4, static
```

### 5.2 The family of orders

An odd order is a Butterworth pair, an even one Linkwitz-Riley, a Butterworth of half the order run
twice (MB4). At every order from 1 to 16 low plus high, the high side inverted at 2, 6, 10 and 14
and nowhere else, is an all-pass, to 1.7e-14 dB (`model/out/q1_family.txt`). The stage inverts the
high side itself, so what follows it always adds. The model holds an odd order all-pass with either
sign; the sketch takes the one that is not inverted (MB45).

| Order | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 12 | 16 |
|---|---|---|---|---|---|---|---|---|---|---|
| Sections a side | 1 | 2 | 2 | 2 | 3 | 4 | 4 | 4 | 6 | 8 |
| Values of memory a side a channel | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 12 | 16 |
| Sections of the all-pass | 0 | 1 | 1 | 1 | 1 | 2 | 2 | 2 | 3 | 4 |

(`seam/README.md`, section 4; pinned at every order by `the_lists_have_the_counts_the_orders_ask`.)

LR4 and LR8 landed first (MB4), and every other order with the sixth pull request. Orders 2, 6, 10 and 14 have two first-order
sections at one corner a side, which one second-order section of Q 1/2 stands for (MB44), though their
all-pass keeps its one-pole: at LR2 211.1 instructions a frame against 257.3 with g++, and 0.000101 dB
of flatness against 1.16e-05 (`crossover/out/paired-poles.txt`). The sketch builds and tests every
order. In Q4.27 one with no kernel does not compile, with a message that names those that do.

The most bands a design of 512 bytes holds, where the pointer is of 64 bits (CAT-CROSSOVER-060): 16 at every order
in Q4.27 but 14 at order 16, and

| Order | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `float`, static | 16 | 16 | 16 | 16 | 16 | 16 | 16 | 16 | 13 | 16 | 11 | 16 | 9 | 13 | 8 | 14 |
| `float`, ramping | 16 | 16 | 16 | 16 | 16 | 16 | 15 | 16 | 12 | 15 | 10 | 16 | 9 | 12 | 8 | 14 |
| `double`, static | 16 | 16 | 16 | 16 | 11 | 11 | 8 | 13 | 7 | 8 | 6 | 9 | 5 | 7 | 4 | 7 |
| `double`, ramping | 16 | 15 | 15 | 16 | 10 | 10 | 8 | 12 | 6 | 8 | 5 | 9 | 5 | 6 | 4 | 7 |

### 5.3 The tree

A range of crossovers is split at its middle one, the smaller half below; the low side then passes
the all-pass of each crossover above the middle one, and the high side that of each below; and each
side is split the same way. So each band has passed, at every crossover, either a side or the all-pass
the two sides sum to, and at an even order all the bands are in phase and their plain sum is one
all-pass (D'Appolito). Sections a channel:

| Bands | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|
| LR4 | 3 | 7 | 11 | 16 | 21 | 26 | 31 | 37 | 43 |
| LR8 | 7 | 16 | 25 | 36 | 47 | 58 | 69 | 82 | 95 |

(`model/out/q2_tree.txt`; the stage's own by `CrossoverPlan.SectionCountsAreTheModels`.) It is the
least of every tree of two-way splits that compensates in its branches, at every count to 10 and at
orders 1, 2, 3, 4 and 8. A chain that takes the lowest band off each time costs 63 at ten LR4 bands,
and 135 at LR8. The compensation is needed: with none, four LR4 bands an octave apart in this tree
dip 25.21 dB (the same file).

The order the sections run in is contract, since the bits follow it. A side runs the Butterworth's one-pole
first, where it has one, and then its pairs with the sharpest last; an even order runs that twice, and at 2, 6,
10 and 14 its two one-poles are one section of Q 1/2, first, with the pairs twice after it. The low side takes each section's low node
and the high side its high one, inverted after the last where the order inverts it. The two sides' first
sections are the same section of the same input, so one frame of it serves both. A side then passes its
all-passes in ascending order of their crossovers. An all-pass at an even order is the Butterworth of half the
order in the same order of sections, and at an odd one those of the pairs that its numerator's roots do not
cancel.

The sum's magnitude is flat. The worst departure from 0 dB on the stage, over 2 to 10 bands, 36 tones,
each alone, and four layouts of crossovers (`crossover/out/flatness-vs-model.txt`); what a constant
under a quiet tone does to it in `float` is a Limit (section 10.1):

| Order | `float` | `double` |
|---|---|---|
| LR4 | 0.000798 dB | 1.4e-12 dB |
| LR8 | 0.000925 dB | 7.57e-07 dB |
| LR2 | 0.000101 dB | 1.36e-12 dB |
| 3 | 0.000645 dB | 2.4e-11 dB |
| 1 | 3.42e-07 dB | 3.86e-15 dB |

LR8's figure in `double` is what 20,000 frames of settling leave of the start at 20 Hz. In phase,
neighbouring bands at four bands of LR4 and LR8 are within 0.00231 and 0.000395 degrees of each other where
they cross, in `float` (`crossover/out/tests-host-g++-boundary.txt`).

With one side of two bands 12 dB up, an even order's sum does not turn in phase and stands at 7.926 dB at
the crossover; an odd order's turns by up to 36.761 degrees and stands at 9.255 dB
(`model/out/q1_family.txt`). Neither leaves the range of the two gains, nor does an even order's at any
count of bands; past two bands an odd order's does, a Limit (section 10.1).

### 5.4 Two forms

One template, spec, designer and set of sections, in two forms.

| | `redesign::steps` | `redesign::ramps`, the default |
|---|---|---|
| Its design | `crossover_design<S, Bands, Order>` | `ramped_crossover_design<S, Bands, Order>`: that design and `ramp_frames` (MB7) |
| Its state | The sections' memory, `rests_at_zero` | That; for each crossover its goal, its step and the lower of the ramp's two ends; and the frames left |
| A design set between calls | Runs from the next frame over the memory left (MB6, MB74) | Is ramped to over `ramp_frames`, or jumped to at 0 |
| Made by | `from_spec(spec)`, `from_table(g, numbers)` | `from_spec(spec, ramp_frames)`, `from_table(g, numbers, ramp_frames)`, `{filter, ramp_frames}` |

One template takes two values (MB2) because the two forms share everything but the ramp, so the static form is
the moving one's oracle. A length of 0 cannot stand in for it: the state and the code of the ramp would be
there whatever the number.

What ramps is one word a crossover, `g`, the tangent of its corner, since every `k` is a constant of the
order (MB40). It moves linearly: a frame's `g` is the goal less the step times the frames left, held at or
above the lower of the two ends and never accumulated, and the other words are derived from it that frame by
the functions the designer uses. A ramp starts in the first call of a frame or more whose design's `g` are
not the ones the state is going to, from the words the last frame ran. A design set and replaced before a
frame ran is never ramped from, but for the one the stage was reset at: `reset()` takes the design in force
as where the state stands, so one set after it is ramped to
(`CrossoverRamp.ADesignSetAfterAResetIsRampedTo`), and a host that wants new corners from the first frame
sets them and then resets. A new `ramp_frames` alone starts nothing; a state whose word is not finite jumps.
One count of frames serves every crossover, so a design that moves one starts the others' ramps again from
where they are. A ramp that is running keeps the length it started with, whatever length is set after
(`CrossoverRamp.ALongerLengthSetWhileARampRunsIsTakenWhole`), as `svf`'s does and `ramped_biquad`'s does
not. A ramp's last frame is a frame at rest, run on the design's own words.

The battery holds the moving form to this: at rest, after a ramp and after a jump it is the static form bit
for bit, output and memory; every frame of a ramp is one frame of a static crossover of that frame's words,
run from the memory the frame before left (`CrossoverRamp.EveryRampFrameIsAStaticCrossoverOfItsWords`, at 14
shapes); and a ramp cut into calls of any lengths is the same output and state.

Both forms declare the rest of the stage's contract alike: one frame out for each in, as `one_to_one` has
it, with an input group of 1 and never behind or ahead; `is_in_place` false, since a frame out is wider than
a frame in, so `steady` holds either out of place (CAT-STEADY-001); `has_exact_latency` false; no workspace;
and, at the audit level, the check of the thread's flush-to-zero that `svf` makes. The static form
`rests_at_zero`. The moving one has a `reset()`, which puts it at its design with no ramp running and the
memory empty.

A crossover that never moves, or may step, writes the argument (MB2). A multiband takes the crossover's type,
and catedyn's `multiband_compressor` has the argument, `steps` by default, in every format (MB25, MC38).

A length is written every time (MB41, MC40): a form that ramps by default and was given none would jump in
silence, the static form's click at the moving form's price. So `from_spec(spec)`, `from_table(g, numbers)`,
and a static design given alone to the constructor or to `set_design()`, in braces or not, do not compile in
the moving form, and each says what to write, the constructor's "a crossover that ramps takes its ramp's
length: write {filter, ramp_frames}; 0 jumps". So the design has constructors and is no aggregate, which
would take `{filter}` and make the length 0. A deleted constructor would print no words, so there is none,
and `std::is_constructible` says yes of a filter alone, a Limit (section 10.1). The makers refuse a length
past 2^24, `out_of_range`, or `check::table_rejected` from a table; written by hand it runs as 2^24, which
the card says (`CrossoverStage.TheRampsLengthIsTheOneWritten`).

### 5.5 The design, the spec and what is refused

A static design holds, for each crossover, `g`, the word `G` of a real pole where the order has one,
and each pair's `a1` and `a2`, with the stage's numbers: three words a crossover at LR4 and five at
LR8 (MB51). `crossover_spec<S, Bands>` holds the N - 1 frequencies in cycles per sample, with
`with_frequency()` and `from_bands()`.

```cpp
template <typename S, std::size_t Bands, std::size_t Order = 4>
class crossover_design {      // no aggregate: made by these two alone
  public:
    static expected<crossover_design, status> from_spec(const crossover_spec<S, Bands>& spec) noexcept;
    static constexpr crossover_design from_table(const gs_type& g, const svf_numbers& numbers) noexcept;
    constexpr const words_type&  words() const noexcept;      // every crossover's, ascending
    constexpr gs_type            g() const noexcept;          // std::array<S, Bands - 1>
    constexpr const svf_numbers& numbers() const noexcept;    // and latency(), tail_frames(),
};                                                            // practical_tail_frames(), flush_residue()

template <typename S, std::size_t Bands, std::size_t Order = 4>
struct ramped_crossover_design {
    crossover_design<S, Bands, Order> filter;
    std::uint32_t                     ramp_frames;
    constexpr ramped_crossover_design(const filter_type& to, std::uint32_t frames) noexcept;
    static expected<ramped_crossover_design, status> from_spec(const spec_type& spec, std::uint32_t frames) noexcept;
    static constexpr ramped_crossover_design from_table(const gs_type& g, const svf_numbers& numbers,
                                                        std::uint32_t frames) noexcept;
    constexpr ramped_crossover_design with_filter(const filter_type& value) const noexcept;
    constexpr ramped_crossover_design with_ramp_frames(std::uint32_t value) const noexcept;
};
```

The numbers are the library's `svf_numbers`, which `svf`'s design holds too: the latency and its deviation, the
two tails and the residue.

`crossover_spec{}` is `Bands` bands log-evenly from 100 Hz to 10 kHz at 48 kHz, two bands crossing at 1
kHz (CAT-STAGE-027, MB47). It is made at every order and count whose design is within 512 bytes in the
moving form, 207 shapes in `float` and 136 in `double` (`crossover/out/tests-host-g++-boundary.txt`).

| `from_spec()` returns | When |
|---|---|
| `invalid_argument` | a frequency is not finite; the frequencies do not ascend |
| `out_of_range` | a frequency is under `svf_min_frequency<S>` or above `crossover_max_frequency<S>`; two neighbours have one `g` in the format (MB46); a pair the kernel does not accept; a ramp above 2^24 frames |

`crossover_max_frequency<S>` is the number of the format nearest 0.49 (MB75), 0.49000000953674316 in
`float`: 23,520 Hz at 48 kHz and 21,609 at 44.1. The next number above it is refused, by `from_spec()` and
by `from_table()` alike (`CrossoverStage.TheHighestCornerIsTakenAndTheNextAboveItIsNot`). A corner nearer
Nyquist splits nothing off a programme, and its `g`, 31.8 at 0.49, passes any bound on the way there. A table
gives a `g` and no frequency, so what it is held to is a `g`: from `svf`'s own lowest, `k_svf_g_low<S>`, to the
tangent halfway from that number to the next of the format, 31.82059376782597 in `float` and 31.820515953774018
in `double`. A step of the format there moves the tangent by some 50 of its last bits, so the highest corner's
`g` is taken whichever way it was made, by the maths library's tangent or by `svf_fit_g`, and the next corner's
is not.

What does not compile, each with its own words: the moving form with no length, by each of the ways of
section 5.4; a ramped design or a length given to the static form; one band; seventeen; an order of 0
or 17; no channel; a design past 512 bytes; and a format the stage does not have (MB66).

From the second pull request that last message says of each fixed format to convert to `float` or `double` and
back after. From the fifth Q4.27 compiles at LR4 and LR8, and in q15 and q31 it says to convert to Q4.27
(MB83). Q4.27 at another order does not compile until a pull request brings it, with a message that names the two that do
(section 15).

`from_table()` is a constant expression that derives the other words and checks what `from_spec()` checks of
them, so a crossover in either form, and a multiband of one, is `constexpr` (MB25); the moving form's length
is its last argument (MC40). `from_spec()` is not: it calls the maths library's tangent. The words and
numbers a table needs come from a generator, as the library's other tables do (MB61):
`tools/tablegen/band_tables.cpp`, over the generators' own `tan_pi`, writes `examples/three_bands_tables.h`
and `examples/third_octaves_tables.h`, which the probes, the rows and the examples view, and CTest compares
each with its output (`tablegen.ThreeBandsTablesAreTheGeneratorsOutput` and the other).

512 bytes holds 16 bands at LR4 and at LR8 in `float`; in `double` 16 at LR4, and at LR8 13 in the
static form and 12 in the moving one (`crossover/README.md`, "Sizes").

### 5.6 Latency and tails

A crossover's sum is an all-pass, whose delay rises from its value at DC to a peak near the corner and
falls to almost nothing at Nyquist: with one crossover at 100 Hz, from 4.502 ms to 5.434 at LR4 and
from 8.318 to 12.444 at LR8 (`model/out/q1_family.txt`). The stage publishes the delay at DC as its
nominal latency, its largest departure at Nyquist and at quarter-octaves two octaves either side of
each corner as the deviation, and `has_exact_latency` false (MB48). At three LR4 bands a third of an
octave apart it states 43.439770 frames where the sum measures 43.439768, with a deviation of 43.25; at
four LR8 bands from 40 Hz to 12 kHz, 1058.339600 frames. A corner high up has the longer delay at
Nyquist, a Limit (section 10.1).

The tails are the longest band's, the same in either form (MB8): a chain's flush at four LR4 bands in
`float` is 7,832 frames, practical, and 51,639, exact, whichever form it holds
(`CrossoverStage.AChainsFlushIsTheSameInEitherForm`). After the exact tail every band is within the
reported residue: at most 0.0343 of it in `float` at the shapes the battery runs, and a sixth at order 1
with a corner at 4.8 Hz (`crossover/out/still.txt`, E).

The bound that gives them is `svf`'s, changed where a path is long (MB49). A band's path is up to 68
sections, at 14 bands of order 16, where `svf` has four at most, and `svf`'s own bound multiplies a factor a
section: taken over such a path it passed `float`'s largest value. Three things are different
(`crossover/README.md`, "Latency and tails"; each bound against what it bounds in
`crossover/out/bounds.txt`):

- *A transition's powers.* With rho the larger magnitude of a section's poles and t the element above the
  diagonal of its transition A in Schur's form, |A^n| <= rho^n + n t rho^(n - 1). For this kernel t is exact and
  small: 2 h where the poles are complex, h being the kernel's half damping (`svf_half_damping`), and 4 `a2`
  where they are real. `svf`'s bound takes sqrt(2) for it.
- *The running sums*, what the sections before a section feed it, are kept in a scale of their own, taken down
  by 2^40 whenever they pass that.
- *What a flushed value can leave* goes through the rest of the path at once. The most a path makes of a bounded
  input is the sum of its impulse response's magnitudes, which is at most M + sqrt(pi M D), M being the largest
  magnitude of its response and D the largest of that response's derivative in frequency, by Carlson's
  inequality, (sum |h|)^4 <= pi^2 (sum h^2)(sum n^2 h^2) over n from 1, and Parseval's theorem. M is the product
  of the sections' own, and D follows by the product's rule. So an all-pass adds its delay and multiplies by
  nothing. The residue is the sum over the sections of what each can be held at times this of the sections
  after it, times the smallest normal number.

A tail n then solves n d = R + ln(2) / 2 + ln G(n), where d is the slowest section's decay in nepers
a frame, G(n) the growth the first two bound, and R is 120 dB, 13.8155 nepers, for the practical tail and the
format's range, 176.06 nepers in `float` and 1,418.18 in `double`, for the exact one. It is solved from G = 1 by
at most 64 passes, then rounded up with 1/1024 of itself and two frames a section added.

A host that keeps one set of numbers for a range (MB71) needs, for each number, the most that any design of
the range reports, and that is not always the lowest corner's: from 10 to 20 kHz the residue is 4.78 times
the lowest's at LR4 and 5.76 at LR8, the practical tail 2.07 and 1.96, and the deviation 5.48 and 3.41
(`still.txt`, F, for all of this). With two bands of LR4 or LR8 it is the larger of what the range's two
ends report: no corner between any two of 4,001 from 20 Hz to 23,520 reports more. With more bands it is
not, nor with two at orders 2, 6, 10 and 14, whose practical tail stands up to 1.013, 1.164, 1.118 and 1.107
times the larger end's between them in `float` (CAT-CROSSOVER-DESIGN-022 and 023). Four bands of LR4 moved from 252, 8,147 and 13,224 Hz to 291, 11,860 and 20,000 report
practical tails of 1,369 and 1,131 frames at the ends and 1,549 on the way. Over ranges drawn at three,
four, six and ten bands, 4,420 to 5,910 at a shape, a design between reported up to 1.22 times the larger
end's practical tail, 1.04 times its exact one and 1.02 times its deviation, and up to 1.18 times the
largest practical tail of nine designs spaced evenly over the range. So past two bands such a host takes the
largest of nine or more designs over its range and a quarter more, which held every range drawn and is no
bound, or makes each design's own numbers. A test of the second pull request holds the ends' rule at two
bands of LR4 and LR8, and pins the four bands above as a Limit.

### 5.7 What it costs

Instructions a stereo frame, `float`, in a chain, calls of 64 frames, less the harness, the static form
(`bench/out/tables.txt`, sections 3 and 4):

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 2 bands LR4 | 127.0 | 3,223.2 | 67.0 | 67.0 | 63.0 |
| 3 bands LR4 | 324.2 | 7,511.7 | 137.6 | 135.6 | 131.6 |
| 4 bands LR4 | 503.5 | 11,798.0 | 230.4 | 234.7 | 230.7 |
| 5 bands LR4 | 739.1 | 17,131.0 | 382.2 | 390.5 | 386.5 |
| 6 bands LR4 | 1,000.3 | 22,480.6 | 525.8 | 539.9 | 537.9 |
| 8 bands LR4 | 1,461.0 | 33,179.1 | 819.0 | 847.5 | 841.4 |
| 3 bands LR8 | 730.8 | 16,745.4 | 360.3 | 370.3 | 364.4 |
| 4 bands LR4, a mono frame | 252.9 | 5,891.7 | 114.4 | 116.5 | 115.4 |
| `svf` of four sections, for scale | 189.7 | 4,504.2 | 113.6 | 115.7 | 144.3 |

Eight bands cost 2.81 to 3.65 times four, since the all-passes grow with the tree.

These are the ratchet's builds, Release. At `MinSizeRel`, as catenae's own boards build, GCC does not inline
a section's function of itself, so the section asks to be inlined, `CATENAE_ALWAYS_INLINE`. Then a static
crossover costs at most 1.17 times its Release count on any key, over seven shapes, and a ramp at most 1.48
in stereo and 1.95 in mono (`bench/out/tables.txt`, section 9). Asking saves 58 to 78 % of a static
crossover there on the keys with hardware floats, and is not free at Release: a ramping stereo crossover of
two bands of LR4 costs the M55 32.2 % more for it (`bench/README.md`, "What moved since the sketch was last
counted").

**What a static context saves** is a comparison and a ramp's memory. The moving form at rest runs the
static form's sections and adds the comparison once a run of the stage. The most it adds in a chain,
whose run is 64 frames, over twelve shapes, as counted and less the harness (row b):

| A call of | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 1 frame, stereo | 10.63, 15.38 % | 2.16, 3.11 % | 11.84, 19.38 % | 11.61, 19.39 % | 12.08, 20.72 % |
| 1 frame, mono | 19.99, 32.26 % | 4.20, 6.22 % | 18.63, 37.57 % | 18.35, 38.78 % | 19.23, 42.94 % |
| 8 frames, stereo | 6.47, 8.02 % | 0.51, 0.73 % | 6.16, 8.04 % | 5.94, 8.04 % | 14.71, 16.43 % |
| 64 frames, stereo | 0.83, 1.33 % | 0.08, 0.11 % | 0.91, 1.59 % | 0.91, 1.59 % | 1.94, 2.18 % |
| 64 frames, mono | 1.18, 2.19 % | 0.14, 0.21 % | 1.73, 3.18 % | 1.73, 3.18 % | 2.19, 4.03 % |
| 64 frames, stereo, in a multiband of gains, and with the sum behind it | 1.29, 1.49 % | 0.05, 0.06 % | 0.75, 0.84 % | 2.33, 2.45 % | 1.86, 2.10 % |

So at 64 frames the saving is small in instructions, and there is memory and code besides: at four
bands stereo in `float` the state is 176 bytes against 216, and the code of a chain holding a
constant one at `-Os` on the M4F is 896 bytes against 2,048 (`crossover/out/sizes-host.txt`;
`bench/out/tables.txt`, section 7). Called bare, a frame at a time, the moving form is up to 136.33 %
dearer, because GCC folds the call's length into the static form's loop (row b).

**A ramp's cost**: a call of 64 frames, 63 of them ramping and the last at rest, over one at rest, in a chain
with the harness counted (row c):

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 4 bands LR4 | 1.02 | 1.12 | 1.46 | 1.43 | 1.55 |
| 5 bands LR4 | 2.23 | 1.11 | 1.27 | 1.26 | 1.44 |
| 3 bands LR8 | 2.24 | 1.10 | 1.27 | 1.27 | 1.44 |
| The most of twelve shapes, stereo | 2.24 | 1.48 | 1.46 | 1.43 | 2.44 |
| The same, GCC's vectorisers off | 1.23 | 1.48 | 1.46 | 1.43 | 1.46 |
| The most of twelve shapes, mono | 1.75 | 1.94 | 1.69 | 1.64 | 2.25 |

Less the harness the most are 2.62 in stereo and 2.60 in mono, and where every frame of the call ramps,
within a ramp of 4,096, 2.48 and 2.28 (`bench/out/tables.txt`, section 3). In stereo, above 2 the figures
are the compiler's: GCC vectorises the loop over the two channels inside a ramping frame and packs and
unpacks the state for it, and with the vectorisers off no shape passes 1.48. In mono a frame's words are
derived for one channel and not two, and the same without them is 1.94 at the most, on the M4 without an
FPU. The loop is left and the card states the figures (MB43): each of the two ways tried to mend it takes
the M4F's worst from 1.46 to 1.53 or 1.55 (`bench/README.md`, "The patches").

**The resting loop** is a function of each form, out of line, which a compiler may copy (MB42), so the
library's `CATENAE_NOINLINE` is enough. In a chain, which is how a stage is run, it counts what one function
of both forms counts, to the instruction, on every key, over seven shapes and twelve chains with a sum, the
design hidden or a constant (row i). The loop inlined into each form would save 2.6 % at most on a board,
and cost up to 69.1 % on the M4F and 61.5 % on the M55. Bare, GCC copies the function for the one call it
sees, and the keys part: a constant design of four bands of LR4 counts 2.8 % less than by the one function
on the host and 40.2 % more on the M4F (row i; `bench/out/loop-m4f.txt`).

**A constant design does not fold in a chain**: a crossover, and a multiband of gains to within 0.13 %, count
the same held as constants as hidden, on every key. A multiband of compressors held as a constant is 4.0 to
13.8 % cheaper with its bands at rest, all of it the compressors'. With every band compressing it is
6.0 to 8.7 % on the host, 1.3 to 1.9 on the M4 without an FPU, 1.2 to 1.5 on the M4F, 1.0 to 1.3 on the M33 and
1.4 to 2.0 on the M55.

**The bits.** With contraction off, as the battery is built, the moving form at rest is the static form
bit for bit however the calls are cut, and that alone is promised. With `-ffp-contract=fast -march=haswell`
the two forms at rest differed in none of 198 shapes, under g++ or clang; but under g++ the static
form's own output changes there with the cut of its calls in 6 of them, by 8.38e-09 at most in `float`
(`crossover/out/rest-loop.txt`).

### 5.8 What a design costs

A knob makes designs, on the control thread or the audio thread. Instructions a design in `float`, the
mean over 32 (`crossover/out/design-cost-host.txt`, `design-cost-m4f.txt`):

| | `from_spec()`, host | Of it the tails' bound | `from_table()` | `from_spec()`, M4F | The bound | `from_table()` |
|---|---|---|---|---|---|---|
| 2 bands LR4 | 6,101 | 60 % | 132 | 6,602 | 65 % | 130 |
| 3 bands LR4 | 17,681 | 52 % | 248 | 19,228 | 58 % | 228 |
| 4 bands LR4 | 33,093 | 45 % | 361 | 36,008 | 51 % | 328 |
| 10 bands LR4 | 218,118 | 30 % | 1,120 | 235,166 | 37 % | 1,089 |
| 4 bands LR8 | 59,269 | 54 % | 712 | 64,847 | 58 % | 641 |

At four bands of LR4 that is 1.0 buffers of 64 stereo frames of the crossover itself, in a chain, on the
host and 2.4 on the M4F. `svf`'s own `from_spec()`, a low-pass, is 18,246 on the host and 18,692 on the M4F.
Nearly all of a design's cost is the numbers it reports, which `run` does not read: the sum's delay at 17
points about each crossover, and the tails and the residue. So a host that turns a knob makes its designs
off the audio thread and posts them, or keeps one set of numbers for a range (section 5.6) and gives them to
`from_table()` with each `g` by `svf_fit_g`; the library offers no other maker (MB71).

A designer's stack grows with the bands and the order: at `-Os` on the M4F 944 bytes at four bands of LR4
and 2,320 at ten of LR8, against `svf`'s 984 (`bench/out/tables.txt`, section 10).

## 6. The band sum

```cpp
template <typename S, std::size_t Ch, std::size_t Bands>
class band_sum;               // port<S, Bands * Ch> in, port<S, Ch> out
```

Output channel c is the sum of input channels `b * Ch + c`, added from band 0 up. It has no gain, no
state, no latency and no tail, and its configuration and state are empty types. It is not `mix` with
a matrix of ones: a `mix` of `Bands * Ch` to `Ch` holds the matrix, and its ramp.

It stands alone because recombining is optional (MB3). `crossover | band_sum` is the input
through an all-pass; the bands left side by side are the chain without it. Joined to a crossover of
another count of bands it does not compile, in the chain's own words.

The order of the addition is contract, since the floating sum depends on it: after a crossover in a chain
the output is the bands added from band 0 up, bit for bit (`CrossoverStage.TheBandSumIsEveryBandAdded`). It
costs 9.1, 333.0, 20.0, 20.0 and 19.1 instructions a stereo frame at four bands on the five keys
(`bench/out/tables.txt`, section 4).

## 7. The holder of bands, and the multiband

### 7.1 `each_band`

```cpp
template <typename... Stages> class each_band;             // bands aligned by their types
template <typename... Stages> class each_band_by_caller;   // bands as they arrive
```

It runs its first stage on the first of its input's channels, its second on the next, and writes their
outputs side by side. It is `parallel` with one level in place of nested ones: its output is nested
parallels', bit for bit, from 2 to 20 bands, in every format, in calls of any lengths and to the last frame
of a flush (`each_band.IsNestedParallelsBitForBit`, `each_band.IsNestedParallelsToTheEndOfAFlush`). It knows
nothing of a crossover, and any stages may be its bands: a chain, a stage that changes its count of
channels, stages that change the rate, all by one L/1. Planar ports are carried. At a ratio a chain's flush
gives the same bits and may end sooner, since the wait is rounded up to input frames once and not at every
level.

Alignment is `parallel`'s, in both of its forms. By type, every band's latency is exact and a
whole count of frames, and each band ahead of the latest is held back by the difference, on its
output (MB31). A band of no exact latency, a filter among them, does not compile there, and the
message names `each_band_by_caller`, which delays nothing (MB28) and publishes the latest band's nominal
latency with a deviation that reaches the earliest. Nested parallels add a level's spread to the next's:
at three bands of 0, 10 and 20 frames they say 30 where the holder says 20. The two
are two templates because a pack leaves no place for `parallel`'s third argument (MB27).

A band's backing is carried: the holder publishes the bands' in order, and the chain around it is reset
with `backing<Stage>(values)` as any is (MB29); one backing alone also answers to a name on the holder
(CAT-NAMED-005). A key or a control in a band is refused, in the holder's own words (MB15). An event
reaches a band as a call does its state, between calls (`each_band.AnEventReachesABand`).

A band is found by its place, its type or its name: `stage<I>()`, `stage<T>()`,
`stage_state<T>(state)` and the library's free functions over them. A lookup on the chain ends at the
holder, as at a `parallel` today, so a band of a multiband is two hops away (MB30).

### 7.2 `multiband`

`multiband<Crossover, Stages...>` is an alias of `chain<Crossover, each_band<Stages...>, band_sum<...>>`
(MB3), and `multiband_by_caller<...>` the same over `each_band_by_caller`. A function makes one,
`multiband_of(crossover, stages...)`, or `multiband_of<align::by_caller>(crossover, stages...)`.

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

The places are those of a multiband that stands alone. In a longer chain its stages flatten and its holder is
found by its type or, where two are alike, by a name given to it written out
(`multiband.WithTwoInAChainEachIsReachedByItsNameOrItsHoldersType`). The test
`multiband.TheReadmesExampleRuns` runs those lines. The maker has a name of its own because C++17 does not
deduce arguments through an alias, and a function and an alias cannot share a name (MB26). A class in the
alias's place would not flatten into a chain around it, 3,088 bytes of workspace against 2,576 at two stereo
bands (`holder/out/sizes.txt`).

The alias and the maker add one thing to the chain written out: their refusals. A chain's joint
compares total channels, so bands of 1, 2 and 3 channels join a stereo crossover of three. The alias
and the maker refuse a band that is not the crossover's width, a count of stages that is not its count
of bands, a first part that does not write bands side by side, and what the holder would refuse next,
thirteen in all, one message each (MB33, MB34).

What writes bands side by side says so, by a trait in a header of its own: `splits_into_bands<T>`, the count
of bands of its input's channels a stage writes, and 0 for one that says nothing. The crossover, the bank and
a `named` of either say it, and a stage of a caller's own specialises it. Read from widths alone, two
mono stages each widened to stereo would pass.

With gains of 1 in its bands it is `crossover | band_sum` bit for bit, at 2, 3, 4, 5 and 8 bands, LR4
and LR8, in either form (`multiband.UnityBandsAreTheCrossoversSumBitForBit`).

### 7.3 Sizes

Bytes, `float`, stereo, LR4 (`holder/out/sizes.txt`):

| Bands of gains | `each_band`: configuration, state, workspace | Nested `parallel`: the same |
|---|---|---|
| 2 | 16, 36, 516 | 16, 40, 2,052 |
| 4 | 32, 68, 520 | 32, 88, 9,228 |
| 8 | 64, 132, 524 | 64, 184, 35,868 |

A band at a time is gathered into one buffer, run and put in its place, so the workspace is the widest
band's and not every band's at every level. A whole multiband's workspace is 2,060, 2,572, 3,088 and 5,140
bytes at 2, 3, 4 and 8 bands: the chunk of `Bands * Ch` channels that the crossover writes and the holder
runs in place, the holder's own, and a chunk of the stage's width for a flush's zeros. A band with a
workspace of its own adds it, one a band: stereo bands of `gain | gain`, 516 bytes each, make the holder's
1,032 at one, 2,580 at four and 4,644 at eight. One workspace that such bands would take in turn is left out: it
would be the widest band's bytes and no band's type, and nothing asked for it.

### 7.4 What it costs

Nested parallels over `each_band`, bands of a stereo gain, in a chain, less the harness
(`bench/out/tables.txt`, section 8, row d):

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 4 bands, nested one a level | 1.88 | 1.20 | 1.64 | 1.59 | 1.36 |
| 4 bands, nested in halves | 1.76 | 1.14 | 1.53 | 1.47 | 0.95 |
| 8 bands, nested one a level | 2.72 | 1.46 | 2.47 | 2.47 | 2.79 |
| 8 bands, nested in halves | 2.23 | 1.30 | 1.99 | 1.99 | 1.19 |

In one case, four gains in halves on the M55, the nested form is cheaper. On that core the case for
the holder is its workspace, 524 bytes against 24,592 in halves at eight bands.

The multiband with catedyn's compressor in every band, every band compressing (a threshold of -40 dB),
`float`, stereo, the static form, less the harness (row f), which is what catedyn's design starts from:

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 3 bands LR4 | 851 | 17,975 | 856 | 854 | 570 |
| 4 bands LR4 | 1,198 | 25,870 | 1,193 | 1,197 | 811 |
| 5 bands LR4 | 1,613 | 34,649 | 1,583 | 1,590 | 1,112 |
| 6 bands LR4 | 2,050 | 43,493 | 1,965 | 1,979 | 1,408 |
| 3 bands LR8 | 1,258 | 27,211 | 1,080 | 1,090 | 803 |
| Four bands LR4 at 48 kHz, millions of instructions a second | 57.5 | 1,241.8 | 57.3 | 57.4 | 38.9 |

At -18 dB, where the noise of the rows leaves the lowest band under its knee, the holder and its
compressors are 57, 51, 78, 78 and 69 % of the four-band case, so with a static crossover the bands' stages
are most of the price on a core with an FPU. Without one, `float` is no real-time target here: the
crossover alone is 566.3 million instructions a second.

### 7.5 The dry path

A multiband's sum is its input through an all-pass, so the input beside it cancels wherever that all-pass
turns the phase by an odd count of half turns. At half dry, two LR4 bands at 1 kHz null at 1 kHz, to -300.4
dB in `double` and -130.6 in `float`. The null is at the crossover only there: at LR8 the two nulls stand
either side of it, at 569 and 1,753 Hz, and three LR4 bands at 250 Hz and 4 kHz null at 236 and 4,226 Hz
(`holder/README.md`, "The dry path"; `dry_path.TheNullsAreWhereThePhaseIsHalfATurn`).

The chain is not given a dry arm. What works is a dry `gain` beside the stage inside each band, `mix |
parallel<gain, stage> | mix`, which with the bands at unity is flat to 0.000000 dB at each of the four
shapes tried, and beside a stage 48 frames late too, `parallel` holding the dry arm back. So a host that
bypasses a multiband under a signal bypasses each band, and keeps the crossover and the sum in the path.

### 7.6 The 512 bytes

D54 holds a stage's own configuration to 512 bytes and exempts a chain. `oversample` and
`planar_section` are exempt by saying `is_chain`; `parallel` is not, so a large multiband beside a
dry arm does not compile. By MB20 everything that holds stages follows its members.

The sketch's patch, `docs/sketches/multiband/patch/d54.patch`, is 16 files: a trait,
`is_size_exempt<T>`, says whether the limit is on the stages a type holds and not on the type, and
the assertion asks it in place of `is_chain` (MB32).

| Type | `is_size_exempt` |
|---|---|
| a chain, `oversample`, `planar_section` | true, by the default, `is_chain` |
| `parallel<A, B>`, `each_band<...>` | true: each stage held is held to 512 bytes itself |
| `steady<T>`, `named<Name, T>` | `T`'s |
| `feedback_delay<..., Loop, ...>` | `Loop`'s, as its `is_chain` is |
| anything else | false |

Five bands of `svf | svf | gain` make a holder of 760 bytes and a multiband of 848
(`large.FiveLightBandsPass512Bytes`), which in one arm of a `parallel` is refused today and compiles
with the patch, while a single stage of 516 bytes is refused before and after, alone or in a band.

The trait is an author's promise that nothing checks, a row of `docs/assumptions.md`: a type that says it is
exempt keeps no table of its own beside the stages it holds. catenae's whole battery over the patched copy
passes, 2,463 of 2,463 tests at each level with g++ (`patch/out/prove-d54.txt`).

`feedback_delay` must follow too: without its line a delay whose loop is an `each_band` past 512 bytes,
which `is_chain` lets through, would be refused. catedyn has the same line four times, in `compressor`,
`expander`, `gate` and `agc`, and needs its second line when its pin moves past the change:
`docs/sketches/multiband/patch/catedyn.patch` (MB68).

### 7.7 What catedyn's design asks of it

Each of catedyn's answers that bears on these stages was tried in the sketch (`holder/README.md`, "Against
catedyn's answers"): an alias over a count of bands is the type the maker returns; a multiband from a table is
`constexpr`; a band may be a chain, as `compressor | gain`; a gate stands in the low band; a look-ahead limiter
in one band is aligned by the holder, the other bands 48 frames later bit for bit; and a key is refused.

catedyn's `reductions(state)` is given a chain's state alone, a type nested in its chain, and C++ deduces no
chain from it. So a state names its chain (MC44), a line in each of the two states of catenae's `chain.h`:

```cpp
using chain_type = std::conditional_t<Chunk == default_chunk, chain<Stages...>, chunked_chain<Chunk, Stages...>>;
```

The states belong to `chain_body`, which both `chain` and `chunked_chain` derive from, so the state cannot
tell which of the two was written. The line names the chain of these stages and this chunk, and at the
default chunk that is `chain<Stages...>` whichever it was: `with_chunk<64>` makes a `chunked_chain<64,
...>`, whose state names `chain<...>`. The two have the same stages, state and calls, so what
`reductions(state)` reads is the same, and the test pins that case as it is. It is public, so it is a
requirement of `chain.sdoc`, a line of the chain's contract page and a test at both check levels, with the
third pull request.

## 8. The filter bank

### 8.1 The stage

```cpp
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections = 1,
          redesign Redesign = redesign::steps>
class filter_bank;            // port<S, Ch> in, port<S, Bands * Ch> out

const auto fixed = filter_bank<float, 2, 10>::from_spec(spec);                            // static
const auto moves = filter_bank<float, 2, 10, 1, redesign::ramps>::from_spec(spec, 480);   // moves over 480 frames
```

A band is a Butterworth band-pass of order `2 * Sections`, one to four state-variable sections read at
their band node, each scaled so that the band's peak is 0 dB. The bands overlap as Butterworth skirts
do and do not sum to the input: it is an analysis bank, and a crossover is not made of it. Its layout
is the crossover's. A band's edges are even in ratio about its centre, so an uneven list's bands do not meet:
of 100, 200, 1,000 and 4,000 Hz the 200 Hz band runs from 98.9 to 404.6 Hz where the list's edges are 141.4
and 447.2 (`bank.an_uneven_list_s_bands_do_not_meet_at_its_edges`).

A band is a row of the list, a centre and a Q, and `band_fit` says how the two are read (MB55):

- `edges`, the default, an analyzer's. The two -3 dB edges are the two frequencies whose geometric
  mean is the centre and whose difference is the centre over Q, each taken through the tangent, so
  the edges are where the list puts them at any rate.
- `centre`, a vocoder's. The peak is on the centre, and at one section the band is the cookbook's
  band-pass of 0 dB peak.

`filter_bank_spec{}` is `Bands` bands of one width side by side from 50 Hz to 20 kHz at 48 kHz, one
band the octave about 1 kHz (MB60). It is made up to 599, 423, 299 and 229 bands at one to four sections,
and refused from the next, whose bands are too sharp.

The 31 third-octave bands at 48 kHz in `float` are within 1.78e-03, 1.59e-03 and 3.61e-03 dB of the
Butterworth of the spec's own numbers at one, two and three sections, at their centres, edges and
neighbours' centres; in `double` within 5.77e-12 dB (`bank/out/tests-host-g++-boundary.txt`). A band of 1
kHz stands -7.03, -12.41 and -18.29 dB at the next band's centre below at one, two and three sections
(`model/out/q5_bank.txt`).

### 8.2 Two forms

The bank has the crossover's two forms by the crossover's enum (MB5), both built in this milestone, and
its default is the static one (MB52), since an analyzer sets its bank once.

| | `redesign::steps`, the default | `redesign::ramps` |
|---|---|---|
| Its design | `filter_bank_design<S, Bands, Sections>` | `ramped_filter_bank_design<S, Bands, Sections>`: that design and `ramp_frames` |
| Made by | `from_spec(spec)`, `from_spec(spec, table)`, `from_table()` | Each of them with `ramp_frames` last, always written (MB41, MC40); `{filter, ramp_frames}` |
| Its state | The sections' memory, `rests_at_zero` | That; for each section the goal and the step of its `g`, its `k` and its mix, and the lower end of its `g`'s ramp and of its `k`'s, eight words; and the frames left |
| A design set between calls | Runs from the next frame over the memory left | Is ramped to over `ramp_frames`, or jumped to at 0 |

**In the static form** a new design steps under the memory. A section's mix stands at its output, so
the state holds the old Q's level and a tone at the centre starts `20 log10(Q old / Q new)` from its new
level: from a Q of 20 to 5, 11.96 dB over it, and within 0.1 dB of it 432 frames on (`step:`, the same
record). With the gain at the input it would not jump there, and off the centre would overshoot by up
to 16.30 dB from a Q of 5 to 20, where the mix at the output overshoots by 1.17 (MB54;
`model/out/q6_motion.txt`, at 500 Hz).

**What a ramp moves** is each section's `g`, `k` and mix, linearly, by `svf`'s law and the crossover's:
each frame's word is the goal less the step times the frames left, `g` and `k` held at or above the
lower of their two ends, and `a1` and `a2` derived from them that frame. One count of frames serves the
bank. A ramp starts in the first call of a frame or more whose words are new, from the words the last
frame ran; a word that is not finite jumps; and the last frame runs by the resting loop, which is out
of line in each form (MB42). The crossover's other rules hold here as they stand (section 5.4), a design set
after a reset ramped to among them, and the rest of the stage's contract is the crossover's, form by form.

**How it notices a design** (MB72): each call compares three words of every section with the state's copy
of its goal, since the design may be a view of a table the caller writes again. A table a bank views is
written only between calls, by the thread that runs the bank or with it stopped, and `set_design()` with a
design of the new words and their numbers follows before the next call. That is the caller's to keep, an
assumption of use that the seventh pull request writes, and `set_design()` stays the one setter
(CAT-STAGE-014). Noticing the words is a safeguard for a caller that forgets it: they are ramped to and not
jumped to, but the latency, the tails and the residue stay the old design's until `set_design()`, and the
residue CAT-STAGE-019 promises is then of a filter that no longer runs.

**The bits.** The crossover's promises hold, at 12 shapes, with contraction off (`ramping_banks/*`).

What a ramp does to a tone, at one section and 48 kHz (`bank/out/motion.txt`, A, 84 rows equal to the
model's): the largest change of its envelope from a frame to the next, and how far it stands over the
louder of its two rests, the worst of 51 tones:

| What moves | A step | Over 64 frames | 480 | 4,800 |
|---|---|---|---|---|
| 1 kHz an octave up | -18.15, +4.84 dB | -25.76, +6.48 | -38.25, +9.42 | -55.66, +10.08 |
| 1 kHz to 8 kHz | -1.91, +8.88 | -14.45, +15.14 | -25.52, +18.73 | -40.19, +19.83 |
| Q 20 to 5 at 1 kHz | +9.43, +11.96 | -26.61, +9.51 | -44.11, +4.23 | -64.11, +1.02 |

So a ramp cures the click before the loudness, which waits for the sections' memory to fall, and a band
that moves passes what lies between its two places, as it must. Between two bands that are unlike in centre
and in Q the words between are no design's and can be far louder than either; section 10.3 states it, and how
a host makes such a move (MB76).

**In silence** the energy of a band's first section never rises, however its words move, by the kernel's own
argument, but for `float`'s rounding of 1.4e-07 of itself. The whole band's can at two sections and more,
even at one design, as a later section takes what the one ahead of it lets go, and the wider the band the
more. After an impulse, at 1 kHz and a Q of 4.32, it grows in a frame by 1.06e-02 of itself at three
sections and 1.52e-02 at four; from the memory that makes the most of it, over eight centres from 50 Hz to
20 kHz, by up to 4.1 times itself at that Q and four sections, 410 times at a Q of 1.41 and 1.3e7 at 0.1
(`bank/out/between.txt`, 8). So no bound in silence is claimed of a band of more than one section, but that
it comes to rest.

### 8.3 The design's size

A section is five words, `g`, `k`, a mix, `a1` and `a2`. The 31 third-octave bands do not fit 512
bytes so held at any count of sections:

| Format | Bands | Sections | Bytes, five words a section |
|---|---|---|---|
| `float` | 10 | 1, 2 | 220, 420 |
| `float` | 24 | 1 | 500 |
| `float` | 31 | 1, 2, 3 | 640, 1,260, 1,880 |
| `double` | 10 | 1 | 424 |
| `double` | 24 | 1 | 984 |
| `double` | 31 | 1, 2, 3 | 1,264, 2,504, 3,744 |

(`bank/out/sizes-host.txt`.) So the design is a value where its table is at most 512 bytes, and a view of
a table the caller keeps beyond, as `fir_design` is; the type decides, not the caller (MB53). This is D54
as it stands, a table held by view, and needs nothing of MB20. `from_spec(spec)` makes a design held by
value; `from_spec(spec, table)` writes the caller's table and views it, judging the whole spec before it
writes a word, so a refused spec leaves a table a running bank still views as it was. An accepted one
writes every row, so no bank that views the table runs during that call: the caller designs into a second
table and swaps, or stops the bank. And `from_table()` takes words made elsewhere and is a constant
expression in either form.

The moving form's state is where its size is. Bytes in `float`, static and moving: 160 and 484 for ten
bands of one section in stereo, 496 and 1,492 for 31, and 1,488 and 4,468 for 31 of three
(the same record).

A design that views crosses no mailbox. Its table does: `filter_bank_table` owns its words, and the
audio thread takes it into storage of its own and makes the design over it (MB59). The table has no ramp
in it, so where the bank ramps the caller posts the two together, or keeps the length on the audio
thread. Between calls, there:

```cpp
struct bank_message {                  // the caller's own, posted by the control thread
    design_t::table_type table;
    std::uint32_t        ramp_frames;
};

s_new_bank.take([](const bank_message& next) noexcept {
    s_table = next.table;              // the storage the bank views, the audio thread's alone
    s_bank.set_design(design_t::from_table(s_table.sections, s_table.numbers, next.ramp_frames));
});
```

So one table on the audio thread serves every design of a bank that moves, beside the mailbox's three.
`from_table()` checks every section there, `a1` and `a2` held to within four epsilon of their row's own, 4
to 7 last bits: 15,031.1 instructions on the host and 15,617.6 on the M4F for 31 bands at three sections,
8.8 and 16.3 frames of the mono bank (`bank/out/cost-host.txt`, `cost-m4f.txt`). Making the table is the
control thread's: `from_spec(spec, table)` designs each band twice, once to judge and once to write,
3,720,756 instructions there on the host, 34 buffers of 64 frames of the mono bank, and 3,767,708 on the
M4F, 62 (MB71).

### 8.4 What it costs

Instructions a frame, `float`, in a chain, the harness included (`bench/out/tables.txt`, section 5):

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 10 octave bands of 1 section, stereo | 471.5 | 9,722.3 | 344.8 | 345.1 | 324.7 |
| 31 third-octave bands of 1 section, stereo | 1,410.0 | 29,654.6 | 1,029.3 | 1,030.2 | 971.1 |
| 31 third-octave bands of 3 sections, stereo | 3,339.7 | 87,744.2 | 2,033.0 | 2,033.9 | 2,403.0 |
| 24 bands of Q 20 of 1 section, mono | 547.3 | 11,479.6 | 352.2 | 352.2 | 329.0 |

The 20 Hz band runs at the rate the 20 kHz one needs; a multirate form is the follow-up (MB12). A constant
bank counts what a hidden one does. At `MinSizeRel` one of three sections costs 2.0 to 2.6 times this on the
M4F, the M33 and the M55, since GCC unrolls the loop over a band's sections at Release alone (the same,
section 9).

The moving form at rest over the static, in a chain, the most of six shapes; and a call that ramps over
one at rest (section 8, row k):

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| At rest, a call of 1 frame | 60.78 % | 3.61 % | 70.88 % | 70.76 % | 65.78 % |
| 8 frames | 12.21 % | 0.49 % | 16.62 % | 16.61 % | 16.73 % |
| 64 frames | 1.66 % | 0.06 % | 2.33 % | 2.33 % | 2.43 % |
| Ramping, 10 bands of 1 section, mono | 2.28 | 2.45 | 2.55 | 2.56 | 2.74 |
| The same, stereo | 1.50 | 1.72 | 1.47 | 1.41 | 1.74 |
| Ramping, 31 bands of 3 sections, mono | 2.38 | 2.44 | 3.50 | 3.25 | 3.86 |
| The same, stereo | 1.80 | 1.72 | 2.05 | 2.06 | 2.21 |

At rest it adds the comparison, 1,223 to 1,613 instructions a run at 31 mono bands of three sections. In the
library GCC 13 at `-O3` vectorized one form's copy of the loop as straight-line code and not the other's,
and the moving form at rest counted 6.76 % over the static one at that shape on the host, past section 16's
stop, and 16.83 % under it on the M55. The loop is kept from that under GCC, the maintainer's choice of
2026-12-30, no output moving, and the library's two shapes stand at 1.70 % (ten bands of one section) and
1.06 % on the host, 2.18 and 2.33 on the M4F, 2.16 and 2.33 on the M33, 2.32 and 2.40 on the M55 and 1.88 and
1.88 in packets on Hexagon, mono (Bench run 52677943089, the `rest` rows over the `steps`; `bench/README.md`).

A ramping frame derives two words a section, which mono pays alone and two channels share.

### 8.5 What it refuses, and what a rate holds

`from_spec()` returns `invalid_argument` for a centre or a Q that is not finite or not above 0, and
`out_of_range` for an edge or a section's corner outside the format's frequencies, a damping outside
the kernel's 1/100 to 16, a centre at or past 0.49 of the rate read by its edges, or a ramp above 2^24
frames. `refused_band(spec)` says which band. The moving form without its length, a length or a moving
design given to the static form, no band, more than four sections, a format the stage does not have, a
maker of the other size's design and a mailbox of a design that views do not compile, each in its own
words (`bank/out/refusals-host.txt`). Of a fixed format they say that a bank is in `float` and `double`,
so convert before it and back after, and that stays: neither the bank nor the meter is built in Q4.27
(MB86).

**The held edge** (MB57, MB73). Read by its edges, a band whose upper edge would pass 0.49 of the rate has
it held there, its lower edge where the list puts it, wherever it stands in the list, so a list of the
caller's own may have two held. So the standard 31 bands to 20 kHz are one type at 44.1
and at 48 kHz. The other thirty are, bit for bit, what a bank of those thirty alone holds
(`held_edges_in/*.both_lists_are_designed_at_44_1_khz`).

A band whose centre is at or past 0.49 is refused however sharp it is, since nothing of it is left under the
held edge: a band centred at 0.490245, 0.491018 or 0.492500 of the rate, at a Q of 87.7, 55.5 or 100, whose
own edges are both in the format's range, among them (`bank/out/same_bits.txt`). Read by its centre it is
made.

At 48 kHz no band of either list is held, the highest edge asked being 0.4664 of the rate. At 44.1 kHz
the last band of each list is (`held:`, `bank/out/tests-host-g++-boundary.txt`):

| | The 31 bands, 20 to 20,000 | Ten bands, 31.5 to 16,000 |
|---|---|---|
| The held band's -3 dB edges | 17,783 and 21,609 Hz | 11,220 and 21,609 Hz |
| Its width, of the width asked | 3,826 of 4,604 Hz | 10,389 of 11,167 Hz |
| Its Q, and the list's | 5.1233, 4.3334 | 1.4988, 1.4193 |
| Its peak | 20,661 Hz | 19,620 Hz |
| Its gain at the list's centre, at 1, 2 and 3 sections | -0.38, -0.04, 0.00 dB | -0.75, -0.15, -0.03 dB |
| Pink noise in it, under the middle band's reading | 0.75, 0.69, 0.71 dB | 0.61, 0.34, 0.27 dB |

The card states the last row, and that it grows as the centre nears 0.49 of the rate: at 40.75 kHz the
20 kHz band reads 2.81, 2.94 and 2.96 dB low (`model/out/q5_bank.txt`, D3). Nothing but the card says that a
band was held (MB57).

By rate, the 31 bands by their edges (`rates:`) are designed from 48 to 176.4 kHz with no band held. At 22.05
and 32 kHz `at_rate()` refuses the list. At 192 kHz the 20 Hz band is refused in `float`, its edge under the
format's lowest corner, and at 384 kHz the list is; `double` designs both.

By its centre a band at 1 kHz holds a Q to 100, 70.70, 49.99 and 38.26 at one, two, three and four sections,
and by its edges one at 10 kHz to 135.51, 95.82, 67.75 and 51.85 (`range:`). The lowest Q depends on whether
the count is odd. At one and three sections one section is as wide as the band, and its damping passes the
kernel's 16 under a Q of 1/16 by the centre; by the edges the lowest at 10 kHz is 0.2. At two and four
sections none is so wide, and the sketch takes a Q of 0.01, the lowest that test asks, by either reading; the
searches of section 10.3 met one of 0.0003 at 12 kHz in `float`, whose words on the way to a sharp band are
the loudest there are. **So a Q under 1/16 is refused, `out_of_range`, at every count and by either reading**
(MB79), which the sketch does not do. CatTools' vocoder takes a Q up to 200, so its sharpest are refused, and the range comes back in the
vocoder's design (MB56).

### 8.6 Latency and tails

The bands' delays differ a thousandfold, so no number is right for them all. The stage states the
middle of the delays across the pass bands and half their spread, `has_exact_latency` false, each delay a
scan's at 66 frequencies a band, so its largest is a little under the true one: 1,665.27
frames and 1,664.14 for the 31 third-octave bands at one section and 48 kHz (`latency:`). Its tails
are the slowest band's: 47,437 frames, practical, a second of the 20 Hz band, and 551,977 exact in
`float` (`tail:`) (MB58).

### 8.7 That it can say a vocoder

MB13 asks that the bank be able to express one; it does not ask for one. A vocoder's two sides are two banks
of one list read by its centres, a Q a band by `with_q()`, 24 bands in 500 bytes by value in `float` and a
view of 984 in `double`, and a design that steps, or ramps. CatTools' vocoder holds its centres to 0.45 of
the rate, so at a low one several share a centre, which `explicit_bands` refuses and a spec written as an
aggregate does not (`bank.two_bands_of_one_centre_are_made`). A bank also stands in the crossover's place in
a multiband, whose sum is then a sum of bands (`multiband.AFilterBankMayStandInTheCrossoversPlace`, MB33). A
Q above 100, a follower and a gain a band, and a key into the bands are that design's.

## 9. The band meter

```cpp
template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections = 1,
          std::size_t Hop = 480, meter_channels Channels = meter_channels::each>
class band_meter;             // an analyzer: held by tap, read as every analyzer is

template <typename S, std::size_t Bands>
struct band_meter_spec {      // with_bank() and with_time_constant_frames()
    filter_bank_spec<S, Bands> bank;
    S                          time_constant_frames = 6000;   // F at 48 kHz
};

template <typename S, std::size_t Bands, std::size_t Sections = 1>
class band_meter_design {     // the bank's design and the step's coefficient
  public:
    static expected<band_meter_design, status> from_spec(const spec_type& spec) noexcept;
    static expected<band_meter_design, status> from_spec(const spec_type& spec, span<...> table) noexcept;
    static constexpr band_meter_design from_table(const bank_type& bank, S coefficient) noexcept;
    static expected<S, status> coefficient_of(S time_constant_frames) noexcept;
    constexpr const bank_type& bank() const noexcept;
    constexpr S                coefficient() const noexcept;
};
```

`band_meter` has the design's two `from_spec()`s, `design()` and `set_design()`, and a static
`decibels(mean_square)`.

It is an analyzer, so it changes nothing of the signal: a chain with `tap{meter}` in it writes the
bits the chain without it writes. It holds the static bank's design and memory, runs the bank's own
kernel, and keeps for each band and channel a mean square under an exponential time weighting, `m +=
(y^2 - m) a` with `a = 1 - exp(-1 / T)`. Every `Hop` frames it takes its result, one level a band and a
channel, or a band's levels added over the channels where `summed` is written (MB63). `result_type` is a
`std::array<S, Bands * lanes>`, mean squares, band b's lane c at `b * lanes + c`, `lanes` being `Ch` or 1.
It rests at zero.

`T` is in frames and in the design, so F and S are a `set_design()` between calls and a rate known
at run time needs no new type (MB62). `time_weighting_fast(rate)` is 0.125 s and
`time_weighting_slow(rate)` 1 s, 6,000 and 48,000 frames at 48 kHz.

The design holds `a`, not `T`. `coefficient_of()` returns `invalid_argument` for a `T` that is not finite or
not above 0, and `out_of_range` for one under a frame or above `longest_time_constant_frames`, 1,048,576 in
`float` and 2^49 in `double`; `from_spec()` returns that status before it designs a band, or the bank's; and
`from_table()` refuses one that no such `T` has, further than four epsilon past one frame's or the longest's
(`check::table_rejected`), which leaves a maths library's rounding room. A change from F to S keeps the bank's design, so it designs no
band: it is one `expm1` and a copy of the design, between calls:

```cpp
const auto slow = design_t::coefficient_of(time_weighting_slow<float>(rate));
if (slow) {
    meter.set_design(design_t::from_table(meter.design().bank(), *slow));
}
```

A level under the smallest normal value reads 0. That is asked at a result and not at a frame, so with whole
hops counted from the reset no result of a falling level depends on the split (MB64;
`meter.a_split_changes_no_result_where_nothing_flushes`).

What it reads (`bank/out/tests-host-g++-boundary.txt`):

| Input | Reading |
|---|---|
| A tone of amplitude 0.5 at 1 kHz | -9.0305 dB in its band, -9.0309 being half its amplitude squared |
| White noise, the 1 kHz band | 1.902, 0.465 and 0.211 dB above the power between its edges at one, two and three sections, over the battery's 60 s of one noise (`catenae_tests_filter_bank --gtest_filter='band_meter_limits.ALowOrder*'`); 1.886, 0.448 and 0.193 over the sketch's own. A Butterworth's noise bandwidth is 1.961, 0.456 and 0.200 dB over its width |
| Pink noise, the 24 bands from 50 Hz to 10 kHz | Within 0.269 dB of each other at one section, 0.208 at three |
| The same at 44.1 kHz, the held band, over 120 s | 0.73 and 0.67 dB under the middle one, of the 31 bands at one and three sections; 0.62 and 0.29 of the ten |
| A tone that starts | Within 0.1 dB of its reading after 0.475 s with F and 3.783 s with S |
| A tone that stops | Falls 4.319 dB a time constant with F and 4.340 with S, an exponential's being 4.343 |

A band of low order reads white noise high, by its noise bandwidth, so an analyzer that is to read
levels between edges takes three sections.

No class of IEC 61260-1 or 61672-1 is claimed (MB12), and neither standard was read.

A band of the meter over the bank's, which stores a level where the bank writes an output, is 0.1 to 0.3 of an
instruction a frame more on the boards with an FPU, 173.3 to 175.1 more without one, and from 0.9 fewer to 3.0
more on the host, mono (Bench run 52704125502, the `band_meter` rows over the `steps`; `bench/README.md`). An
analyzer of 31 bands of three sections in mono is 960.9 instructions a frame on the M4F, which at 48 kHz is 46.1
million a second by multiplication. The sketch counted other shapes too, and 2,049.0 a frame there in stereo
(`bench/out/tables.txt`, section 8, row h).

It needs one thing of the library. `holds_view<tap<Ch, A>>` does not follow its analyzer today, so a
`tap` of a meter that views its table would cross a mailbox with it; the trait follows its analyzer in
the pull request that brings the meter (MB69).

## 10. Limits

Each is a requirement of kind Limit, but for the row on contraction, which is a sentence of the card. The
requirement states the domain and the number of its row; what a row says besides, that a thing was measured
and not proven or what a host does about it, is the card's prose. The last column names the sketch's test
that holds it, which the library's battery carries, but for two of section 10.2 that are catedyn's. Where it
says *owed*, a program of the sketch measured the figure and the pull request of that number (section 15)
writes the test.

### 10.1 The crossover's

| Limit | Measured | Pinned by |
|---|---|---|
| A running ramp is in no tail (MB8) | From 40 Hz toward 8 kHz over 48,000 frames the design's practical tail is 32 frames, and after them the output is 27.6 dB below its peak. Waiting the ramp and then the tail was enough in each of 8 ramps: measured, not proven. | `CrossoverNumbers.ARunningRampIsNotInTheTail`, `.TheRampsFramesAndThenTheTailWereEnough` |
| A new design clicks in the static form (MB6) | LR4, 500 to 2,000 Hz under a 1 kHz sine of peak 1, by the sine's phase at the move: the largest step between two frames is 0.1308 at rest, and 0.1891 to 0.4602 at the new design; over ramps of 64, 480 and 4,800 frames at most 0.1593, 0.1359 and 0.1313 (`loud.txt`, E) | `CrossoverNumbers.ANewDesignIsAStepInTheStaticFormAndSmallerOverARamp`, at one phase |
| A move down from high up is loud (MB74) | The tables below. At two bands of LR4 and 48 kHz a step from 20 kHz reaches 12.65 times the input's peak and one from the highest corner 99.1; with more bands a step is louder, up to 594.8 at ten of LR4 and 1,081.7 at ten of LR8 from corners evenly spaced, and up to 1,035.9 and 1,935.9 from corners crowded at 0.49 (`docs/sketches/crossover_fixed/out/step-lr4.txt`, `step-lr8.txt`). A move of two bands up is no louder than the louder of its two rests. | `CrossoverLimits.AStepFromTheTopIsLoudAndARampBringsItDown`, `.TheTwoLengthsAreOfTheCornersFractionOfTheRate` |
| A ramp is not always the gentler | From 8,000 to 200 Hz under 1 kHz the sum reaches 2.34 after a step and 1.97 over 480 frames at LR4, 2.25 and 2.61 at LR8 (`loud.txt`, E) | Owed, 2 |
| Of a move with an input no bound is claimed | In silence the energy of each crossover's first section never rises, however the corners move, and the rest come to rest after it; under an input the figures here are the most met | `CrossoverSilence.NothingRisesHoweverTheCornersMove` |
| One count of frames serves every crossover | A design that moves one crossover starts the others' ramps again: an upper one sent at frame 0 over 4,800 frames, the lower sent at 2,400, lands at 7,200. Under a design every 64 frames, a knob from 200 to 4,000 Hz in a second, the crossover runs behind by up to 0.037 octaves with 480 frames and 0.373 with 4,800. (`motion.txt`, D and E) | Owed, 2 |
| A tone near a moving crossover moves in level | An octave at 1 kHz over 480 frames: from +0.43 to -0.22 dB at LR4 and from +1.53 to -0.73 dB at LR8, over 49 tones (`model/out/q6_motion.txt`) | Owed, 2 |
| At an odd order past two bands the sum leaves the range of the bands' gains | Each band at 0 or 12 dB, order 1's sum runs from -2.24 to +12.82 dB at three bands and -7.87 to +13.21 at four, order 3's from -1.26 to +12.43 and -3.35 to +12.67, order 7's from -0.15 to +12.04 and -0.20 to +12.05. Two bands, and every even order, stay within 0 and 12. (`still.txt`, A, and the test's own, which scans finer) | `CrossoverLimits.AtAnOddOrderPastTwoBandsTheSumLeavesTheGainsRange` |
| At an odd order the bands are not in phase | At 4 bands an octave apart neighbours stand 53.24, 14.35, 3.62 and 0.91 degrees off a quarter turn at orders 1, 3, 5 and 7; a third of an octave apart 76.9, 53.1, 35.0 and 22.5 | `CrossoverResponse.TheBandsArePhasedAsTheirOrderIs` |
| Order 1's sum is its input in value and not in bits, and its latency of 0 is no band's own delay | At rest, and in a ramp of 64 frames or more, within 2.4e-07 in `float` and 4.5e-16 in `double` for an input within 0.5. A jump or a shorter ramp down from the top leaves bands many times the input, rounded as numbers of that size: 6.82e-06 and 1.75e-14 at 16 bands (CAT-CROSSOVER-059). The lowest band is 202.0045 frames late at 4 bands from 40 Hz | `CrossoverResponse.AtOrderOneTheSumIsTheInput`, `CrossoverNumbers.TheLatencyIsTheSumsDelay` |
| The latency's deviation is over stated points | Between them the delay departs by up to 1.088 times it, at order 11 with three corners by 11 Hz (CAT-CROSSOVER-DESIGN-024): the largest tried, not a bound. At orders 3, 7, 11 and 15 the deviation can stand above the delay at DC, 1.088 to 1.783 times it at four bands from 40 Hz to 12 kHz (019). And with a high corner it is of the delay at Nyquist: LR4 at 20 kHz states 0.379 frames and 6.182 of deviation, 5.278 being the delay at Nyquist, and at the highest corner 0.044 and 54.118 (`still.txt`, B) | `CrossoverResponse.TheLatencyIsTheSumsDelayAtEveryOrder` |
| A ramp's frames are the static form of their words only with contraction off | With fused arithmetic (`-ffp-contract=fast -march=haswell`) a frame inside a ramp differs in 119 of 198 shapes under clang and in 3 under g++, where a ramp's last frame does in 1 (`rest-loop.txt`) | No test: the battery is built with contraction off. The program is `crossover/rest_probe.cpp`, and the library says it in a sentence of the card. |
| The practical tail is a bound | 1.06 to 16.72 times what an impulse takes to fall 120 dB, over every order (CAT-CROSSOVER-DESIGN-025) | `CrossoverResponse.ThePracticalTailCoversTheDecay` |
| A low corner in `float` | Two bands crossing at 5 Hz leave the sum of a constant 0.0012, 0.0041 and 0.0044 dB off at LR4, LR8 and LR16, and ten to thirteen of LR4 a third of an octave apart from there up to 0.0115 (`still.txt`, C) | `CrossoverNumbers.ALowCornerInFloatHoldsAConstantLess` |
| A constant stalls short in `float` | At 20 Hz an LR4 rests 83.5 dB under a constant short of it, at 100 Hz 101.7 dB (`model/out/q7_limits.txt`, `kernel_check.txt`) | Owed, 2 |
| A quiet low tone on a constant is lost in `float` | On a constant of 0.5 a tone of 20 Hz through four LR4 bands, the lowest crossing at 100 Hz, is 0.137 dB low at -80 dBFS and 10.683 at -100; at -60 dBFS, or with no constant, within 0.005 dB. Ten octave bands, the lowest crossing at 45 Hz, lose 0.253 at -80 and 44.7 at -100 at LR4, 0.242 and 78.4 at LR8 (`motion.txt`, F). At -100 two bands crossing at 1 kHz lose 0.29, and four of LR4 crossing at 100, 200 and 400 Hz 52.36 (`still.txt`, C) | Owed, 2 |
| `float`'s own noise is highest at the ends of the range | The sum's error under white noise stands, at LR4, 110 dB under it at a corner of 5 Hz, 124 at 100 Hz, 135 at 1 kHz and 125 at 23 kHz (`still.txt`, G) | Owed, 2 |
| A type trait does not see that a filter alone is refused | `std::is_constructible` and `std::is_convertible` say that a moving design, and `std::is_constructible` that a moving crossover, is made from a static design alone; writing it does not compile (section 5.4). | `CrossoverStage.TheRampsLengthIsTheOneWritten` |
| A sample that is not finite stays until a reset | One in a channel leaves every band of that channel not finite; the other channels never see it | `CrossoverStage.AValueThatIsNotFiniteStaysUntilAReset` |
| Peaks rise | Every band at unity, a full-scale square reaches 12.14 dB over full scale at ten LR4 bands a third of an octave apart from 22.4 Hz, where the bound over every input is 19.85 dB. At ten bands the largest bound of the four layouts of `model/out/q7_limits.txt` is 20.01 dB at LR4 and 22.88 at LR8, an octave apart, and the largest met at rest in any layout tried 21.0 (11.25 full scales, `loud.txt`, I) and 24.1 (16.08, `still.txt`, D) | Owed, 2 |

**A move's peak** (MB74): the largest value of the sum of two bands under any input of peak 1, the most over
ten goals from 10 Hz to 16 kHz below the old corner (`crossover/out/loud.txt`, A). At rest at 1 kHz it is 3.36
at LR4 and 4.26 at LR8.

| The old corner | LR4: a step, over 64 frames, over 480 | LR8 |
|---|---|---|
| 5 kHz at 48 kHz | 3.82, 3.70, 3.69 | 5.53, 4.86, 4.83 |
| 10 kHz at 48 kHz | 4.60, 3.71, 3.69 | 7.42, 4.90, 4.84 |
| 15 kHz at 48 kHz | 6.11, 3.73, 3.70 | 10.92, 4.98, 4.85 |
| 20 kHz at 48 kHz | 12.65, 3.79, 3.70 | 23.69, 5.29, 4.88 |
| 20 kHz at 44.1 kHz | 22.03, 3.87, 3.71 | 41.70, 5.60, 4.92 |
| The highest, 0.49 of any rate | 99.1, 5.31, 3.77 | 190.7, 14.58, 5.27 |

So a host that moves a crossover of two bands from high up ramps: over 64 frames from a corner of at most 0.4535
of the rate, which is 20 kHz at 44.1 kHz, and over 480 from one above it. Two bands then stay within 1.4 times
the louder rest at orders 1 to 10 and 1.9 times at 11 to 16 (`loud.txt`, H). At 32 kHz the highest corner,
15,680 Hz, takes the 480.

**With more bands a step is louder**, as every crossover adds to the sum. The largest over 36 moves of
crossovers evenly spaced in the logarithm, at 48 kHz (`loud.txt`, C):

| Bands | LR4: at rest, a step from 10 kHz, from 20 kHz, from the highest corner | LR8 |
|---|---|---|
| 3 | 5.6, 7.4, 22.9, 145.3 | 7.4, 12.3, 43.2, 274.5 |
| 4 | 6.6, 10.0, 33.6, 208.6 | 8.9, 17.2, 63.1, 392.4 |
| 6 | 8.0, 15.0, 54.9, 338.1 | 10.9, 26.5, 101.0, 630.1 |
| 10 | 10.3, 25.1, 96.5, 594.8 | 14.0, 43.5, 175.1, 1,081.7 |

At 44.1 kHz a step from 20 kHz comes to 57.6 at four bands of LR4 and 302.8 at ten of LR8. catedyn's multiband
compressor steps by default (MB25), so this table, at its count of bands, is what its default does: a stage in a
band hears the step.

A ramp of 64 frames is short for them from lower down, the more so where the corners crowd. Climbing over every
corner, old and new, to the largest sum, beside the louder of its two rests (`loud.txt`, I; climbs, and no
bounds):

| Bands | 64 frames from 10 kHz at 48 kHz | 64 from 20 kHz at 48, at 44.1 kHz | 480 from 20 kHz at 48, at 44.1 | 480 from the highest |
|---|---|---|---|---|
| 4, LR4 | | 8.95 (6.91), 9.08 (6.99) | 8.92 (6.96), 8.97 (6.89) | 9.22 (6.97) |
| 10, LR4 | 16.96 (11.41) | 18.98 (10.90), 20.28 (9.26) | 16.92 (11.25), 17.19 (11.09) | 19.05 (11.14) |
| 3, LR8 | 9.47 (6.43) | 9.74 (6.67), 10.11 (6.74) | | |
| 4, LR8 | 11.91 (9.42) | 13.57 (9.18), 15.45 (9.17) | 11.73 (9.44), 11.95 (9.17) | 13.79 (9.22) |
| 10, LR8 | 24.83 (15.79) | 35.14 (14.35), 67.20 (14.25) | 23.80 (15.43), 24.62 (14.90) | 46.14 (14.42) |

So a crossover of more than two bands, with any corner above 0.2083 of the rate, which is 10 kHz at 48 kHz,
ramps over 480 frames, and over 64 from lower (MB78). That holds four bands within 1.5 times the louder rest, and
ten of LR4 within 1.72. Ten of LR8 it holds to 1.7 times from 20 kHz and 3.2 from the highest corner, and no
length tried brought every such move near its rest: a Limit.

Tones meet less. Under those to 20 kHz a move of two octaves from a corner of 8 kHz or lower reaches 2.76 at
most by a step (`motion.txt`, A). A step from 15 kHz at LR8 and 48 kHz reaches 6.90 by them and 8.66 by any
tone; from 20 kHz 7.96 at LR4 and 48 kHz and 13.71 at 44.1, and by any tone, at LR8, 20.14 and 35.84; and from
the highest corner up to 165.87, by a tone at Nyquist's edge. Over 64 frames from 20 kHz the most is 3.91 at
48 kHz and 4.15 at 44.1 (`loud.txt`, D).

A knob is gentler. With two bands, turned from 200 to 4,000 Hz and back in a second, by steps, the sum stays
within 1.05 of a tone's peak; from 1 to 20 kHz, with a design every 512 frames, it reaches 1.24 at 48 kHz and
1.53 at 44.1, and 1.02 where each is ramped over the buffer. Turned in a fifth of a second it is 2.12 and 3.32,
and 1.04 ramped (`loud.txt`, F).

### 10.2 The holder's and the multiband's

| Limit | Measured | Pinned by |
|---|---|---|
| The input beside a multiband nulls | Section 7.5 | `dry_path.TheNullsAreWhereThePhaseIsHalfATurn` |
| Bands of no exact latency sum as they arrive | 48 frames unplaced in the middle of three bands leave a least gain of -12.4 dB | `multiband_compressor.ALookAheadLimiterInABandIsAligned`; the library's own over a `delay` |
| A stage that acts on level acts less on a tone at a crossover | Each side hears it 6 dB down. Above a hard knee it is about 6.02 (1 - 1/r) dB, 4.52 at 4:1, and 4.73 the most met there (`holder/out/tests-host-g++-boundary-strict.txt`) | `multiband_compressor.AToneAtACrossoverIsReducedLess`, which is catedyn's to carry |
| The bands' skirts reach their neighbours | A tone well inside a band is within 0.15 dB of that band's compressor alone | `multiband_compressor.EachBandActsAloneAndIsFoundByItsName`, the same |
| A chain written out checks total channels alone | The alias and the maker refuse what it does not | `docs/sketches/multiband/holder/compile_fail/multiband_band_width.cpp` |
| The waits are in the state | A band that looks ahead delays every other: at eight bands, seven | A size |
| A band whose tail has no end, beside a wait, reports the wait alone | The largest count there is, a wait of 10 frames added, wraps to 10, as `parallel`'s does today; a finding for the library | Owed, 3 |

A band stage holds no ceiling of the sum: the bands' sum passes what each band is held to. catedyn's
design carries that Limit, with its measurement, since the limiter is its own.

### 10.3 The bank's and the meter's

| Limit | Measured | Pinned by |
|---|---|---|
| A design set under a signal clicks in the static form | Section 8.2: 11.96 dB from a Q of 20 to 5 at one centre and one section, by the law stated there | `step:` in `bank/test_filter_bank.cpp` |
| A step from another centre, or to another list, is louder still, and the static form is the bank's default | The table of steps below: +11.65 dB from 20 kHz to 1 kHz at one section, +22.78 at three, and up to +43.99 from 23,900 Hz | Owed, 7 |
| A ramp takes the click first, and the loudness only where it is longer than the band's own memory | Section 8.2: +9.51 dB over 64 frames and +1.02 over 4,800 | `ramping_bank.a_ramp_holds_a_sharp_band_s_leap_down` |
| A running ramp is in no tail (MB8) | One section at 1 kHz, its Q taken from 20 to 5, is within a hundredth of a tone's level 4,816 frames after a ramp of 4,800 began, and 436 after a step. Over the 21 rows of 4,800 frames it is 4,800 to 9,400 (`bank/out/motion.txt`, A) | Owed, 7 |
| Between two designs a band can be far louder than either (MB76) | The table below. At one section the words between are never loud, nor where both ends have one damping, which by centres is one Q. Between a standard list's held band and its others, 0.00. | The rule below by `ramping_bank.a_rising_q_is_loud_through_designs_of_64_frames_and_not_of_480`; the largest, owed, 7 |
| Words that move have no bound with an input | In silence, section 8.2 | Owed, 7 |
| A held band reads low (MB57) | Section 8.5: 0.27 to 0.75 dB at 44.1 kHz, and 2.81 to 2.96 dB at 40.75 kHz, its centre at 0.4896 of the rate | `held:` in `bank/test_held_edge.cpp` |
| The top bands near Nyquist | The 20 kHz third-octave band by its edges at 48 kHz is -0.4153 dB at its centre at one section (`nyquist:` in `bank/out/tests-host-g++-boundary.txt`). Its lower skirt is 1.60, 3.83 and 6.12 dB short of the analogue filter's at the 16 kHz centre at one, two and three sections (`model/out/q5_bank.txt`) | `nyquist:` |
| A Q read by the centre is in the tangent's domain | At 48 kHz a Q of 20 is a centre over width of 31.422 at 12 kHz (`model/out/q5_bank.txt`) | Owed, 7 |
| The list is refused at both ends of the rates | Section 8.5 | `the_rates_that_hold_the_third_octave_list` |
| A type trait does not see that a filter alone is refused | As the crossover's (section 10.1) | `ramping_bank.a_design_and_its_bank_are_constants_and_stand_in_a_chain` |
| The latency is no band's | Section 8.6 | `the_latency_spans_the_bands_group_delays` |
| The practical tail is a sum of sections, a bound past one | At three sections 238,235 frames stated and 102,926 measured | `tail:` |
| A band is `svf` of its words with contraction off, but for a zero's sign | With fused arithmetic 90,056 of 126,976 values differ at two sections in `float`, by at most 2.09e-07 (`bank/out/contracted-host.txt`) | `a_band_is_svf_of_the_same_words` |
| A reading lags by its band's delay | 3,318 frames at the 20 Hz band's centre at one section, and up to 10,060 across its pass band at three (CAT-BAND-METER-014), which no time weighting removes. A tone at that centre reads as one that started later than the delay and stopped sooner, 5,054 and 1,658 frames at one section, their mean near it | `f_and_s_rise_and_decay_as_an_exponential_does` |
| A long time constant stops short in `float`, and has a longest | At 1,048,576 frames, the longest, a level that rose to a steady one stops up to 0.2633 dB under it and one that fell 0.2803 above; at 48,000, 0.0124 | `meter.a_level_stops_short_of_a_steady_square_by_its_dead_band` |
| An input that is not a number stays in the reading until a reset | | `an_input_that_is_not_a_number_stays_in_the_reading_until_a_reset` |

**A band that moves far** (MB76): the largest gain of the words between two designs, at rest on them, dB over
the band's 0, at two, three and four sections (`bank/out/between.txt`, 1). A longer ramp does not help, since
the words are what is loud. With MB79 the second row is the most a bank in `float` can be asked for;
the last two are what the refusal of a Q under 1/16 takes away.

| The two designs | Read by the centre | By the edges |
|---|---|---|
| 20 Hz to 20 kHz at 48 kHz, Q 0.35 to 20 | +14.49, +21.14, +34.49 | +21.80, +24.21, +46.30 |
| Any centre `float` takes, Q 1/16 to 100 | +42.21, +48.26, +90.43 | +62.00, +48.13, +125.48 |
| Every band the sketch accepts in `float`, a Q under 1/16 among them | +130.05, +48.26, +261.42 | +90.03, +48.26, +181.40 |
| The same in `double` | +170.05, +48.26, +341.41 | +110.03, +48.26, +221.40 |

There is a second cause, at one section too: a band's sections hold what their old words left, for about Q over
the centre in frames, and where the Q or the centre falls the new words pass more of it. Sixteen designs over
one such memory from a Q of 20 to 0.35 at one centre are +4.97 dB, and over two +3.10 (6).

A move a list makes is less. What any tone comes out at, dB over the louder band's own, at two, three and four
sections, in `float` at 48 kHz (3):

| The move, by edges but for the last | One ramp of 7,680 frames | Sixteen designs of 480 | A step |
|---|---|---|---|
| An octave at 125 Hz to a third at 8 kHz | +4.46, +7.70, +10.73 | +0.12, +0.40, +0.73 | +0.38, +0.70, +0.92 |
| A third at 8 kHz to an octave at 125 Hz | +4.79, +8.29, +11.57 | +1.51, +2.46, +3.16 | +8.07, +9.78, +10.73 |
| Ten octaves' list to ten thirds' | +4.15, +7.40, +10.41 | +0.31, +0.69, +1.02 | +5.82, +6.96, +7.62 |
| Ten thirds' list to ten octaves' | +5.12, +8.90, +12.38 | +1.90, +2.85, +3.50 | +12.87, +15.80, +17.76 |
| 24 bands from a Q of 20 to 5, by centre | +4.95, +6.72, +8.06 | +4.41, +6.31, +7.99 | +11.58, +11.83, +12.47 |

At one section a step is +9.24 dB in the second of these, +9.68 in the fourth and +12.03 in the last.

So a host that moves a band far makes the designs between:

1. Even in the logarithms of the centre and of Q, one for each third of an octave of the larger change, about
   16 for a far move, each set when the last has landed.
2. Each ramped to over 480 frames or more at 48 kHz: over 64, a low band whose Q rises comes to +10.58 dB.
3. Where the Q or the centre falls, the whole move lasts at least the memory of the band it leaves, the
   sharper Q over the lower centre: 960 frames for a Q of 20 at 1 kHz at 48 kHz, 48,000 at 20 Hz.

The loudest moves a search found over 20 Hz to 20 kHz at 48 kHz and a Q of 0.35 to 20, in `float`, dB at one to
four sections (5):

| How the move is made | The loudest found |
|---|---|
| One ramp of 480 frames, any move | +26.08, +35.06, +42.36, +50.05 |
| Sixteen designs of 480, any move: rules 1 and 2 alone | +13.43, +17.00, +22.05, +25.13 |
| Sixteen designs of 480, where the Q does not fall | +1.28, +3.25, +4.30, +4.94 |
| All three rules, any move | +4.96, +7.50, +10.32, +12.59 |
| A design a third of an octave, 480 each, where the Q does not fall: rules 1 and 2 | +0.72, +2.56, +3.83, +4.82 |

The third rule is what holds a Q that falls at a low centre. A move by the centre at one Q needs no design
between for its words, which are never loud there; by the edges, where one edge is held under Nyquist, they
reach +2.32, +2.45 and +4.64 dB at two, three and four sections (1). It does need the third rule's length:
over one ramp of 480 frames either comes to +3.71, +4.48, +5.48 and +6.22 dB.

The rule does not cover a centre above 20 kHz. From near the top to 1 kHz at one Q, a tone's most, dB (7):

| Sections, from, Q | A step | One ramp of 64 frames | 480 | 4,800 | A design of 480 a third of an octave |
|---|---|---|---|---|---|
| 1, by centre, 20 kHz, 4.32 | +11.65 | +0.91 | 0.00 | +0.02 | +0.02 |
| 1, by edges, 20 kHz, 1.41 | +12.76 | 0.00 | +0.04 | +0.11 | +0.04 |
| 3, by edges, 20 kHz, 1.41 | +22.78 | +1.10 | +1.24 | +1.39 | +0.44 |
| 1, by centre, 23,520 Hz, 4.32 | +29.97 | +17.92 | +1.05 | 0.00 | +0.96 |
| 1, by centre, 23,900 Hz, 4.32 | +43.44 | +40.41 | +14.21 | 0.00 | +11.00 |
| 3, by centre, 23,900 Hz, 4.32 | +43.99 | +43.94 | +32.48 | +2.54 | +26.96 |

So a bank left in its default form is set anew only in silence, or where a step of these sizes is heard as one:
**a host that moves a bank under a signal writes `redesign::ramps`** and follows the rules above, and from a
centre above 20 kHz it takes 4,800 frames.

### 10.4 The seam's

| Limit | Measured | Pinned by |
|---|---|---|
| The plain maker's centres between its two ends are off by more last places in a longer list, though not steadily (MB38) | Section 3.3, over the twelve lists tried in `float`: 12.92 last places at 31 bands, 25.41 at 64, which is 1.84e-06 of the centre and the most, and 22.31 at 200. The library's own are 3.27, 34.59 (2.34e-06) and 22.31 (section 3.3, CAT-BANDS-006) | `any_count_is_spaced_evenly_through_exactly_the_two_numbers` |

## 11. Fixed point

Q4.27 comes first, for the crossover and the band sum. As `delay_line`'s, `feedback_delay`'s and `svf`'s were,
each part is written after a model of its own, whose numbers the maintainer reads first. The crossover's is
`docs/sketches/crossover_fixed/`, read and answered on 2026-12-30 (section 1.5). It runs the tree in exact integers over the
library's own fixed kernel, bit for bit the same (`agree.txt`); a record named in this section without a directory
is of its `out/`, and `./measure.sh BIN NAME` there writes it. Every peak below is for an input of peak 1.0
(MB84), the worst of every input for one design or one move, and over the designs and moves the largest a search
met, which is no bound.

The headroom, first, of a design at rest (`rest-lr4.txt`, `rest-lr8.txt`):

| | LR4 | LR8 |
|---|---|---|
| A band's port, 2 to 16 bands | 9.96 | 14.73 |
| A state, 2 to 16 bands | 69.0 | 146.3 |
| What one section hands the next | 9.95 | 14.73 |
| The bands' sum, 4 bands | 7.5 | 9.7 |
| The bands' sum, 10 bands | 12.2 | 16.92 |
| The bands' sum, 16 bands | 15.45 | 21.84 |

All but the sums at 4 bands and LR4's at 10 are a later and longer search's (`room-lr4.txt`, `room-lr8.txt`;
CAT-CROSSOVER-055).

`svf`'s fixed kernel saturates its states at 180 of the format's full scales in q31 and Q4.27 and at 45 in q15, and
what one section hands the next at 64 and 16. In Q4.27 a signal within 1.0 has sixteen times those, 2,880 and
1,024. So at rest nothing passes the kernel's limits, whether the signal stays within 1.0 or fills Q4.27.

As a design is set, nodes do pass them (`step-lr4.txt`, `step-lr8.txt`, `ramp-lr4.txt`, `ramp-lr8.txt`, `turn-lr4.txt`,
`turn-lr8.txt`, `witness.txt`):

| A move from corners crowded at 0.49 of the rate to the lowest | LR4 | LR8 |
|---|---|---|
| One step: a joint passes for a signal within 1.0 | from 12 bands, 11 within 0.2 % of it | from 7 |
| One step: the largest joint, 16 bands | 1,576 | 2,932 |
| One step: a joint passes for a signal that fills Q4.27 | from 2 bands | from 2 |
| Steps no closer than 16 frames: a joint passes within 1.0 | from 7 bands or fewer | from 5 or fewer |
| A step every frame | from 6 or fewer | from 4 or fewer |
| Over 64 frames: the largest joint, 16 bands | 1,030, past it | 2,384, past it |
| Over 480 frames, once or again at 16 frames or more: the largest joint | 23 | 142 |

A designer sees one design and not the one before it, so it has nothing to refuse, and the kernel holds what
passes (MB80), as it does in `svf`: the output is then wrong until the memory has died away, and never wraps. A band's
port, which ends at 16.0, is passed sooner: from two bands at either order for a signal within 1.0, the band held there
for 1,335 frames in a move played at LR4 and 2,410 at LR8, where every joint and state is whole
(`crossover_fixed_limits.AStepFromTheTopPassesTheKernelsLimits`). The page says to ramp over 480 frames, which holds
nothing in the kernel; a port it can still pass with more bands, 19.8 at seven of LR8 (the same tests). The Limit gives one step's figures, says that steps closer than 128 frames add up, and
names no count of bands as safe. A longer search has 12 bands of LR4 pass the port over 480 frames too, 16.26, where 11
were not met passing (CAT-CROSSOVER-051). From 20 kHz at 48 kHz or lower one step was not met passing for a signal
within 1.0 (`caps-lr4.txt`, `caps-lr8.txt`).

By format:

- **Q4.27** has 16 full scales at a port for a signal within 1.0, which hold at rest every band measured. This is
  what catedyn asks (MB24). The sum of LR8 can pass them on the worst input from 10 bands, 16.92 there, and
  LR8's at 9 bands, 15.91, and LR4's at 16, 15.45, are too near to promise. Such a shape is made, with a Limit (MC39,
  in catedyn's design).
- **q15 and q31** have one full scale at a port, and a band passes it in every layout run, up to 14 times. So they
  are not built (MB83): a crossover, its spec, its design and a band sum in either do not compile, and the message
  says to convert to Q4.27.

What the fifth pull request builds, at LR4 and LR8 alone:

- The tree of section 5.3 over `svf`'s fixed kernel with int64 states, 24 bits below the sample's last. A
  node is formed exactly, rounded once and held at what one section may hand the next; a band is rounded half up
  and saturated once, at the port.
  A side that still splits at three crossovers or more is a function of its own there, so from 7 bands: forced
  into one, 16 bands of LR8 took Clang 476 s and 6.4 GB under the address sanitizer, and take 21 s and 0.5 GB so. Up
  to 6 bands the code is the model's, and at 8 it counts from 6.2 % fewer instructions to 1.5 % more.
- The designer works in `float`, rounds each `g` to Q5.26 and derives `a1` and `a2` from the word in integers. It does not
  count the sums of magnitudes and refuse, as `svf`'s does: over a tree's nodes that took 25 million
  instructions at four bands of LR4 and 12,358 million at ten of LR8 (the audit's `rest`, I). Its exact tail is from
  the states' limit to a 1,024th of the sample's last bit, as `svf`'s fixed designer has it.
- The residue is a bound in closed form (MB82), of what each section's roundings can hold its node at, taken through the rest
  of its band's path: 0 where that is under half the sample's last bit. It is 0 in the layouts run from 100 Hz up, and
  at the lowest corners up to 9 of the sample's last bits at LR4 and 212 at LR8, -116 dB, where every run came to 0
  (`tails.txt`, `settle.txt`).
- `band_sum` is exact and saturates once.
- The ramp moves `g` in integers by the law of `docs/design/svf.md` 10.7, the goal less the step times the frames left, and
  derives the other words each frame by the static form's own quotient (MB81): closer than two Newton steps from the
  frame before's, 1.001 of `a1`'s last bits against 1.177 (`reciprocal.txt`), at most 3.4 % dearer on a Cortex-M key
  (`cost.txt`). So a ramping frame is the static form of its words, as in `float`.

What it gives (`error.txt`, `flat.txt`, `quiet.txt`, `cost.txt`): the integers lose a band's own rounding and no more, 0.5
of the last bit; the bands sum flat within 0.0007 dB, where `float`'s do within 0.020; a tone of 20 Hz at -120 dB on a constant of
0.5 passes within 0.02 dB, where `float` loses 7 dB or all of it; and silence reaches 0. It is dear: four stereo bands of LR4 at rest
take 4,177 instructions a frame on the M4F, 16.8 times `float`'s. An M4 with no FPU takes a third of `float`'s.

Orders 12 and 16 need no one-pole either, and came in Q4.27 with the sixth in every shape that 512 bytes hold, 14 bands
at the most at order 16, a Limit giving the input's peak each holds at rest (MB85, CAT-CROSSOVER-064). The largest
met for an input of peak 1.0 (`room.cpp`, `room-lr12.txt`, `room-lr16.txt`, and a second search's in
`tests/support/crossover_fixed_peaks.h`, which the battery plays):

| | LR12 | LR16 |
|---|---|---|
| A band passes 16.0 at rest | from 12 bands, 16.13 | from 9, 16.07 |
| The sum passes it | from 7, 16.70 | from 6, 17.36 |
| The most, a band and the sum | 18.57 and 26.65, at 16 bands | 20.49 and 28.36, at 14 |
| Over 480 frames from the top a band passes it | at 5 bands, 18.7 | at 4, 20.7 |
| One step from the top passes the kernel's limits | from 5 bands | from 4 |

2, 6, 10 and 14, whose all-pass has a one-pole, and the odd orders need the
one-pole in fixed point, which has no kernel, and stay in `float` and `double` until a pull request that has a model of
it. The bank and the meter were modelled too (`docs/sketches/bank_fixed/`) and are not built in fixed point (MB86).

## 12. The harness, the C ABI and the pages

### 12.1 Requirements, batteries and what does not compile

| Header | Requirements | Prefix | Battery image |
|---|---|---|---|
| `bands.h`, `redesign.h` | `requirements/bands.sdoc`, `redesign.sdoc` | CAT-BANDS, CAT-REDESIGN | `catenae_tests_crossover` |
| `splits_into_bands.h` | `splits_into_bands.sdoc` | CAT-SPLITS-INTO-BANDS | `catenae_tests_crossover`, and the holder's use of it in `catenae_tests_each_band` |
| `crossover_design.h`, `crossover.h` | `crossover_design.sdoc`, `crossover.sdoc` | CAT-CROSSOVER-DESIGN, CAT-CROSSOVER | `catenae_tests_crossover`; `catenae_tests_crossover_orders` for the orders beside 4 and 8, and `catenae_tests_crossover_fixed` for Q4.27 |
| `band_sum.h` | `band_sum.sdoc` | CAT-BAND-SUM | `catenae_tests_crossover` |
| `each_band.h`, `multiband.h` | `each_band.sdoc`, `multiband.sdoc` | CAT-EACH-BAND, CAT-MULTIBAND | `catenae_tests_each_band` |
| `filter_bank_design.h`, `filter_bank.h`, `band_meter.h` | `filter_bank_design.sdoc`, `filter_bank.sdoc`, `band_meter.sdoc` | CAT-FILTER-BANK-DESIGN, CAT-FILTER-BANK, CAT-BAND-METER | `catenae_tests_filter_bank` |

The images are separate for the boards' sake: the sketch's crossover tests need two images on a board,
2,534,156 and 2,743,628 bytes of the M4F's 4 MB at `-O3` (`crossover/out/tests-m4f-boundary-Release.txt`).
The library's boards build at `-Os`, where on the M55 they are 1,366,176 and 1,718,568 of its 2 MB
(`tests-m55-boundary.txt`), and the sweeps over orders run on the hosts alone.

Each battery carries the sketch's tests, written again, and the Limits of section 10. A pin of a
crossover's, a bank's and a multiband's output is recorded as the other stages' are. The compile-fail
cases are the sketch's: 20 of the crossover's and the sum's, 41 of the holder's, 24 of the bank's and
the meter's, less what the library's own messages make one, and one for each fixed format refused
(MB66, section 5.5).

`tests/consumer/` gets one test with the holder: a stage of another library in a band of a `multiband`.

### 12.2 The ratchet, the probes and the link gate

Rows, each at the ratchet's 1,000 buffers of 64 frames, and in a chain, where the two forms compare
(section 5.7):

| Program | Rows |
|---|---|
| `bench/icount/crossover_main.cpp` | The static form, and the moving one at rest and ramping: 2, 4 and 5 bands LR4 and 3 LR8, stereo `float`; the first two mono besides; the moving one ramping alone, 3 bands LR4 and 2 LR8; the band sum behind one. With the sixth pull request, at 4 bands, orders 2, 3 and 16 and order 16 in Q4.27, each static, at rest and ramping, and order 8 static |
| `bench/icount/multiband_main.cpp` | `each_band` of 4 and 8 gains; a multiband of 3 and 5 bands of gains |
| `bench/icount/filter_bank_main.cpp` | 10 octave and 31 third-octave bands, one and three sections; the moving form at rest and ramping, 10 bands of one section and 31 of three, mono; the meter over them |
| `bench/icount/design_main.cpp` | `callmax_design_crossover`, `callmax_design_filter_bank`; and `callmax_design_crossover_pole` and `_lr16` |

Five bands LR4 and three LR8 are there because a ramp costs most in them on the host, 2.23 and 2.24 times
its rest, and three LR4 because it does on the M55, 2.44 (section 5.7). Hexagon's first figures are the
first Bench run's.

Probe sets: `crossover`, a static one from a table and a moving one made on the target, whose card carries the
designer's stack at that shape (section 5.8); `multiband`;
and `filter_bank`, the 31-band analyzer and a moving bank from a table. Each has its link-stage gate, as
`link_gate.CrossoverImageHasNoSoftwareDouble`; the first is the one the sketch's designer failed
(section 4). Bytes in the sketch, `.text` over the image that holds no stage, at `-Os`
(`bench/out/tables.txt`, section 7):

| | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|
| A static crossover of 4 LR4 bands from a table | 1,856 | 896 | 904 | 908 |
| The same in the moving form | 4,160 | 2,048 | 2,064 | 2,064 |
| The static one made on the target | 13,696 | 10,304 | 10,184 | 9,276 |
| A static multiband of 4 gains from a table | 3,520 | 1,984 | 2,028 | 2,136 |
| The 31-band bank of 3 sections from a table | 768 | 384 | 396 | 408 |
| The same in the moving form | 2,944 | 1,856 | 1,820 | 1,828 |

Of the third row the C library's part is 53, 51, 51 and 46 % (the same, section 8, row j).

### 12.3 The C ABI, the examples, the notebooks and the pages

No new kind of row is needed. A crossover, a multiband and a bank held by value are `X` rows with an `M` row
that makes them from numbers and, called again, sets a new design with the state kept, as
`capi/filter_sweep.cpp`'s does; a bank that views is a `D` row, a design made into the caller's table; and
the meter is read by an `R` row.

| | The first run | The second |
|---|---|---|
| Example | `examples/three_bands.h` and `.cpp`: a multiband of three gains with a dry gain inside each band, its crossovers moved by a host between calls | `examples/third_octaves.h` and `.cpp`: the 31-band analyzer in a `tap`, F and S |
| C ABI section | `capi/three_bands.cpp` | `capi/third_octaves.cpp` |
| Notebook | `notebooks/three_bands.ipynb`: the bands and their flat sum, orders 2, 3, 4, 8 and 16 side by side, an odd order past two bands, the click against the ramp, the dry path's null and the way that works | `notebooks/third_octaves.ipynb`: the bands on the standard centres, noise and tones read, the ballistics |
| Guide page | Splitting into bands, after A filter an LFO sweeps | A real-time analyzer, after the meters' page |

The pages are written by D53's rule, each in the change that brings its code. The first stands before A
key, the second between Loudness and true peak and Test signals. The analyzer's example is at 48 kHz, and its
chain is the same type at 44.1, where the designer holds the last edge: the notebook draws the 20 kHz band at
both rates and says how low it reads.

The glossary gets rows for *band*, *crossover*, *band centre*, *nominal label*, *redesign*, *band sum*,
*multiband*, *filter bank*, *band meter*, *fit* and *time weighting*, each in the pull request that
brings the word, and *holder*'s row names `each_band` (MB21). Three words take a second sense: *split*,
a crossover's two-way split; *edge*, a band's -3 dB frequency; and *analyzer*, beside which stands the
*real-time analyzer*, a `band_meter` in a `tap`.

### 12.4 The files the work touches besides

Every pull request that brings a public header also touches the umbrella, `include/catenae/catenae.h`, and every
one that brings a battery image or a compile-fail case both builds' lists, `tests/CMakeLists.txt` and `wscript`.
The table has the rest.

| Pull request | Files |
|---|---|
| 1 | `include/catenae/detail/svf_kernel.h`, `detail/band_nodes.h`, `src/svf_design_parts.h` and `src/svf_design.cpp`, for the seam (sections 2.3 and 4); `docs/assumptions.md` and `docs/contracts/stage.md`, for the author's promise of section 7.6 |
| 2 | `CMakeLists.txt` and `wscript` for the designer; `tools/tablegen/` and its check; `bench/CMakeLists.txt`, `bench/baselines.json`, `bench/ceilings.json` and `workshop.toml`'s `[ceilings]` |
| 3 | `include/catenae/chain.h`, `requirements/chain.sdoc`, `docs/contracts/chain.md` and `tests/test_chain.cpp`, for a state's `chain_type` (section 7.7); `requirements/stage.sdoc`, `requirements/control.sdoc` and `docs/contracts/control.md`, for the holder; `tests/consumer/`, for its stage in a band, with `docs/contracts/outside.md` and `requirements/outside.sdoc`, which say the outside project has two stages; `requirements/mailbox.sdoc` and `table_view.sdoc`, for the holder's view; the bench's three files and `workshop.toml` again |
| 4 | `capi/exports.txt`, the manifest, `capi/CMakeLists.txt`, `tests/capi/test_capi.cpp`, `wscript`, `notebooks/catenae_py.py`, `examples/CMakeLists.txt`, `guide/src/SUMMARY.md` |
| 5, 6, 9 | The bench's records, and the C ABI's and the notebook's where a page shows the new form |
| 7 | As the second; `docs/assumptions.md`, for when a table a bank views is written (section 8.2); `docs/contracts/mailbox.md`, `requirements/mailbox.sdoc`, `mailbox.h` and `table_view.h`, for a table that crosses whole (section 13) |
| 8 | As the fourth, with the bench's; `include/catenae/tap.h`, `requirements/tap.sdoc`, `table_view.sdoc` and `mailbox.sdoc`, and `docs/contracts/analyzer.md` and `mailbox.md`, for `holds_view` of a `tap` (MB69) |

No code is carried, so `NOTICE.md` is unchanged.

## 13. What this decision rewords

Each row keeps its words until the pull request that changes the header or the page it describes.

| Where | What it says today | What it becomes |
|---|---|---|
| `docs/design/breakout.md`, E12 (section 1) | "No band split is asked of catenae." | Amended by this decision: the crossover, the filter bank, the holder of bands and the meter are catenae's; the multiband compressor is catedyn's (MB1). The plan keeps its text, with a sentence that names the decision. |
| The same, section 2's rule 6, L9, F13, Q12's row and section 8's row 4 | "A band split made of catenae's sections is one (E12)"; "by E12 the question waits" | The same sentence at each; and at F13, that the question waits for the ducker's design |
| The same, E34 | The order gate, broadcast chain, ducker, multiband compressor | The multiband compressor comes forward, after the holder lands (MB19) |
| `PLAN.md`, D66 | "No band split is asked of catenae, and whether `parallel` carries a key waits for the multiband compressor's design" | The first half by this decision; the second waits for the ducker's design in place of the multiband compressor's, which takes no key (MB15) |
| `PLAN.md`, D54 | "A stage's own configuration is at most 512 bytes; anything larger is a table held by view. A chain holds its stages' configurations in a plain aggregate and is exempt from the size" | "A single stage's own configuration is at most 512 bytes; anything larger is a table held by view. What holds stages (a chain, `oversample`, `planar_section`, the holder of bands, `parallel`, and `steady`, `named` or a `feedback_delay` around one of these) holds their configurations in a plain aggregate and is exempt from the size, each stage in it being held to the 512 bytes", its last clause as it is (MB20) |
| `PLAN.md` 3.3, the bullet on D54 | "unless it is a chain" | "unless it holds stages" |
| `PLAN.md` section 2, "Out" | Two signals meet "as groups of channels (`parallel`)" | "(`parallel`, the holder of bands)", in the third pull request |
| `PLAN.md` section 4, on controls | "`parallel`, `planar_section`, `oversample`, `feeding` and `fed_by` refuse a stage with one", and its list of combinators | Each names `each_band`, in the third |
| `PLAN.md` 7.1, the compiled designers | Kaiser, Nyquist, Butterworth, biquad, `svf`'s | The crossover's and the bank's with them, in the second and the seventh |
| `requirements/stage.sdoc`, CAT-STAGE-007 | "unless ``is_chain<T>`` says it is a chain, at most ``max_configuration_bytes`` (512) bytes: 512 compiles, 516 does not" | "unless ``is_size_exempt<T>`` is true, at most ``max_configuration_bytes`` (512) bytes: 512 compiles, 516 does not. It is true of a chain, ``oversample``, ``planar_section`` and ``parallel``, and of a ``steady``, a ``named`` or a ``feedback_delay`` when it is true of the stage they hold, or of the loop stage. Each stage such a type holds is held to the 512 bytes itself, wherever it is held." `each_band` joins the list with its header. |
| `include/catenae/stage_traits.h`, `fwd.h`, `parallel.h`, `steady.h`, `named.h`, `feedback_delay.h`; `requirements/chain.sdoc`, `named.sdoc`, `feedback_delay.sdoc`; the glossary's configuration | The exemption is a chain's | As the sketch's patch has them |
| CAT-CONTROL-008, 010 and 016, CAT-CHAIN-017 (and `PLAN.md` 3.3's sentence on a const stage), 018, 030 and 031, CAT-STAGE-024, CAT-MAILBOX-004 and CAT-TABLE-VIEW-003; `docs/contracts/control.md`, `chain.md` and `mailbox.md` | Sentences and tables that name each holder | Each names `each_band`, in the third pull request: an event reaches a band through `stage<I>()` and its state; the holder refuses a control, a key and a const stage's type, compares residues by their bits, carries a backing and says its sizes, and holds a view when a band does |
| `requirements/chain.sdoc` and `docs/contracts/chain.md` | Nothing of a state's own type | A requirement and a line: a state names its chain as `chain_type` (MC44), in the third |
| CAT-MAILBOX-004 and CAT-TABLE-VIEW-003; `docs/contracts/mailbox.md`, on views; `docs/contracts/analyzer.md` | A chain, `steady<>` and `parallel<>` hold a view when a stage does; nothing of a `tap`; the analyzer's page does not say it | A bank's two designs, the bank and the meter's design and meter hold a view where the table is past 512 bytes, in the seventh and eighth pull requests; and a `tap` when its analyzer does, in the eighth, which the analyzer's page says (MB69) |
| `docs/contracts/mailbox.md`, "A table design", the same paragraph of `PLAN.md` 6.3, `mailbox.h`'s comment, `table_view.h`'s two and CAT-MAILBOX-004's reason | A table design "is replaced through an acknowledgement" | A second way, in the seventh pull request (MB59): a table that owns its words, as `filter_bank_table` does, crosses by value, and the audio thread copies it into the storage its design views and sets the design, between calls. It stands beside the acknowledgement, or beside D74's `exchange<T>` where that has landed. The refusal's message keeps the opening that `mailbox_holds_view.cpp` pins and names both ways (`bank/mailbox_words.patch`). |
| `PLAN.md` section 10 | No row | CQ's, and C9's row says that it waits for CQ and for catedyn's first pull request on the holder (MB17, MB23) |
| `PLAN.md` section 13 | The deferred designs | With these: a linear-phase crossover (MB22), a multirate analyzer (MB12), the vocoder (MB13), the graphic equaliser (MB14; since D77 cateq's, and not deferred there), and a key into a band, one in the bands' own layout, with the ducker (MB15) |
| `CLAUDE.md` | "No band split is asked of catenae", and the roadmap's order | A paragraph on CQ that says what amends them |
| `docs/design/breakout_names.md` | Its table excuses the files that name the dynamics, and its search finds `taps.md` and `schroeder.md` today | A row for each of the two and for this document, in the first pull request |
| catedyn's `PLAN.md`, Y11 and section 8 | The multiband compressor fourth | catedyn's own change, by its own decision (MB19). |

## 14. What the revision settled

Nothing awaits the maintainer. In answering the audit's findings the revision settled what no answer of his
words, and he accepted each with the design on 2026-12-28 (MB77), two of them by a row of their own:

| What the revision settled | Where |
|---|---|
| `splits_into_bands<T>`, a public trait in a header of its own, which he was not told of by name | 2.3, 7.2 |
| His 20 kHz read as a fraction of the rate, as it stands at 44.1 kHz, 0.4535 | 10.1 |
| A crossover of more than two bands ramps over 480 frames from any corner above 0.2083 of the rate, 10 kHz at 48 kHz, where he was told 64 up to 20 kHz (MB78) | 10.1 |
| MB76's 16 designs made a rule of three parts, the third a length where the Q or the centre falls | 10.3 |
| The figure he was given under MB76 has moved. He was told up to 80 dB in the range searched; it is 46.30 dB over 20 Hz to 20 kHz and a Q of 0.35 to 20, 125.48 over any centre and a Q of 1/16 to 100, and 261.42 over every band `float` accepts. An octave at 125 Hz to a third at 8 kHz, +8 to +11 dB as he was told, is +0.73 through 16 designs, and the worst list move tried +3.50. | 10.3 |
| The sketch took a Q of 0.01 and lower at two and four sections, where one and three stop at 1/16. He chose the floor of 1/16 at every count (MB79), which takes the last of those figures to 125.48. | 8.5, 10.3 |
| `spaced_bands()` refuses ends so near that a band between has no width in the format | 3.1 |
| `from_table()` of the meter refuses a coefficient no time constant has | 9 |
| A section is always inlined, which saves 58 to 78 % at `-Os` and costs 32.2 % at one shape on the M55 at `-O3` | 5.7 |
| Q4.27 at orders 4 and 8 with the fifth pull request, 12 and 16 with the sixth, and the rest after the milestone | 11, 15 |

## 15. Pull requests

CQ's row in `PLAN.md` lists them, in two runs (MB16). Each has its requirements, its battery, its
compile-fail cases, its rows and probes and its glossary rows. Each is green on every leg.

The first run, the crossover and the holder:

1. **The seam.** The kernel's advance apart from its mix, with `svf` over it and no bit moving; the tangent
   and the Butterworth Qs shared, each in its own type; `bands.h` and `redesign.h`, the labels read against
   the standard; the private headers of section 2.3; the size rule, D54, 3.3 and CAT-STAGE-007 in their new
   words; and this decision's row and CQ's.
2. **The crossover and the band sum** in `float` and `double`, LR4 and LR8, both forms, the static one the
   moving one's oracle, every other order and every fixed format refused (sections 5.2 and 5.5), its section
   always inlined (section 5.7); `splits_into_bands.h`, which the crossover specialises (section 7.2); and
   the table generator, its first output and its check (section 5.5). E12's sentence and its repetitions are
   reworded here, where the crossover lands.
3. **The holder and the multiband**, with the consumer project's test, and a chain's state that names its
   chain (MC44). From here catedyn's own design can be built (MB19), and C9 waits for its first pull request
   (MB23).
4. **The pages.** The example, the C ABI's section, the notebook and the guide's page.
5. **Fixed point**, after its model and the maintainer's reading of it: Q4.27 at LR4 and LR8, the static
   form and then the ramp; from here q15's and q31's message says to convert to Q4.27, and they are not
   built (MB83).
6. **The remaining orders** (written), with the one-pole section: orders 1 to 16 in `float` and `double`, their
   Limits, and the page's paragraph on them, and orders 12 and 16 in Q4.27, which need no one-pole, in every
   shape (MB85). catedyn's even orders but 4 and 8 come from here. It means its Q4.27 for
   every even order it offers (MC3, MC14), so 2, 6, 10 and 14 there wait for the one-pole in fixed point, a
   pull request after this milestone's nine with a model of its own, and until it lands catedyn refuses them
   in Q4.27, in its own words.

The second run, the bank and the meter:

7. **The filter bank** in `float` and `double`, both forms, the static one the moving one's oracle as
   the crossover's is, every fixed format and a Q under 1/16 refused (MB79), and the generator's second
   output.
8. **The band meter**, with the analyzer's example, its C ABI section, its notebook and its page, and
   `holds_view` of a `tap`.
9. **Fixed point**, which was to follow its model: the model was made, and the bank and the meter are not built
   in it (MB86). The pull request is this record and the model, and the message stays as section 8.5 has it.

The two runs share the first pull request alone. After the ninth comes the vocoder's design; the
graphic equaliser's is cateq's (D77).

## 16. What would stop the work

- A bit of `svf`'s, `biquad`'s or any stage's that moves in the first pull request, or an `svf` row
  that rises past the ratchet's tolerance on any key with the kernel split. MB39 then goes back to him,
  since the way left is the advance copied beside `svf_frame` and `svf` as it is.
- The nominal labels found to differ from the standard's when it is read: the list changes before it lands.
- A moving form at rest not its static form bit for bit, or a ramp's frame not the static form of its words,
  on any leg, all of which build with contraction off, in `float`, `double` and Q4.27 (MB81). The two forms
  are then two filters, and the static one is no oracle.
- A moving form at rest costing more than 3 % over the static form at 64 frames in a chain on any key.
  At orders 1 to 16 the library's most is 2.28 %, order 1 at four mono bands on the M55, on the five keys counted here.
  As counted, the sketch's most is 2.33 % for the crossover, in a multiband on
  the M33, and 2.43 % for the bank, on the M55. In Q4.27 the model counts the stage called bare, at most 0.3 %
  over on every Cortex-M key and on the host 7.7 % in mono and 5.7 % in stereo at two bands, or 0.2 % where GCC
  may not clone a call (`docs/sketches/crossover_fixed/out/cost.txt`, `cost-ipa.txt`). In a chain, as the stop is
  worded, the ratchet's rows stand at most 0.19 % over, on the six keys (Bench run 52806836737, `scripts/icount.py` over
  `crossover_rest_*_q4_27` and `crossover_steps_*_q4_27`).
- A crossover's ramp above 2.44 times its rest in stereo or 2.25 in mono, in a chain, at a shape that has a
  row, on Hexagon or on a compiler not counted here, by the same count: a call of 64 frames with the ramp's last
  at rest, the harness counted. The loop was left on the figures of section 5.7 (MB43),
  so the count goes to him before the pull request lands. Order 10, which has no row, passes the first: four stereo
  bands ramp at 2.76 times their rest on the host, and at 1.03 with GCC's vectorisers off.
  **Met, and left as it is** (MB87).
- A `float` image of a designer that links software `double` on a Cortex-M leg.
- catedyn's design finding that the holder must carry a control from the start, which would reopen
  MB15 and CAT-CONTROL-008: it goes to him, and the third pull request waits.
- `each_band` not nested parallels bit for bit, as far as both flushes go (section 7.1).
- The fixed-point model finding a layout whose nodes pass the kernel's limits in Q4.27, at rest or as
  a design is set, which the designer would have to refuse: the numbers go to him first. **Met, as a design is
  set and not at rest, and answered** (MB80, section 11).
- A claim in force found on what is built here. None is known, and no search was made.

## 17. What this design has not done

- The revision has not been audited, and nothing was built or counted for Hexagon.
- No standard and no paper was read against its text (section 2.2). No class is claimed.
- The bank and the meter are modelled in fixed point (`docs/sketches/bank_fixed/`) and not built in it (MB86).
  The crossover and the band sum are both, at orders 4, 8, 12 and 16 (`docs/sketches/crossover_fixed/`), their
  peaks the largest a search met and no bound but at the first frame of a step.
- The split of the library's own `svf_frame` was built by the audit's critic in `float` and not in the sketch;
  its two fixed overloads were not.
- Costs are in `float`. `double` was counted at one shape of the crossover, on the host and the M4F
  (`crossover/out/per-frame-host.txt`, `per-frame-m4f.txt`). Nothing was counted with clang on a
  board, and no instruction count is a count of cycles.
- The sketch was not built with MSVC or AppleClang, or through waf, and the holder's sources alone were
  compiled at C++20 and 23. The holder's and the bank's tests ran under g++'s address and undefined
  sanitizers (`holder/out/sanitized.txt`, `bank/out/sanitized.txt`), and the others' under none. The
  crossover's tests did not run on the M33 or the M4 without an FPU.
- catenae's battery over the size rule's patch ran with g++ alone, and catedyn's was not run over it.
- Section 10's peaks and levels are the most a search met, and nothing was listened to.
- The patent MB14 names was not read, and none was searched for.
