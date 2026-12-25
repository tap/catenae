<!-- Copyright 2026 Timothy Place -->

# Bands: a crossover, a holder of bands, a filter bank and a band meter: its design

**Status: a draft of 2026-12-24, over the maintainer's answers of 2026-12-23 (MB1 to MB25) and a
throwaway sketch, revised by his answers of 2026-12-25 to the choices it had left open (MB26 to MB71).
It has not been audited, and it awaits his decision. Section 14 lists two choices the revision raised,
MB72 and MB73. Nothing in the library has changed for it.** It is one decision, *Bands* (MB16),
numbered when it lands (D73 is the next free number today), its work the milestone CQ (MB18), before C9
(MB17).

Section 1 is what the maintainer settled. Section 2 is the scope, the sources and what the work
changes. Sections 3 to 9 are the design, a part a section, and section 10 its Limits. Section 11 is
fixed point, section 12 the harness, the C ABI and the pages, section 13 the records the decision
rewords, section 14 the choices that await him, section 15 the pull requests, section 16 what would
stop the work and section 17 what this design has not done. A choice the maintainer made is marked
with its row, as (MB2). Where this document and `PLAN.md` disagree, `PLAN.md` is right.

It is written over `main` at `1cad190`. Its numbers come from `docs/sketches/multiband/`, committed with
it, a project that adds this checkout as an outside consumer does. The commands below run from that
directory unless a row says another, and `docs/sketches/multiband/README.md` says what each
needs (`GTEST_SOURCE`, `PLUGIN`, `CATEDYN_ROOT`, `PYTHON`). In the text a number is followed by the
record that holds it; this table says what writes each record.

| Record | The command |
|---|---|
| `seam/out/tests-*`, `seam/out/proof-*` | `seam/prove.sh host`, or a board's key; `proof-parts.txt` by `seam/prove_parts.sh` |
| `seam/out/icount-*` | `./count.sh seam host`, or `m4f` |
| `crossover/out/tests-*` | `RECORD=1 ./build.sh crossover`, with `CXX=clang++-18` and `LEVEL=audit` for the other three host trees; a board's by `TYPE=Release crossover/boards.sh m4f` and `crossover/boards.sh m55` |
| `crossover/out/compile-fail.txt`, `mutants.txt` | `crossover/compile_fail.sh`, `python3 crossover/mutants.py` |
| `crossover/out/motion.txt` | `"$(./build.sh -t)"/crossover/sketch_crossover_motion > crossover/out/motion.txt` |
| `crossover/out/flatness-vs-model.txt` | `python3 crossover/compare_with_model.py` |
| `crossover/out/sizes-host.txt`, `bounds.txt` | the two programs `crossover/README.md` names |
| `crossover/out/rest-loop.txt`, `paired-poles.txt`, `last-frame.txt` | `crossover/rest_loop.sh`, `crossover/paired_poles.sh`, `crossover/last_frame.sh` |
| `crossover/out/rest-board-*.txt` | `python3 crossover/rest_board.py host`, `m4f` or `m55` |
| `crossover/out/per-frame-*.txt`, `design-cost-*.txt` | `./count.sh crossover host`, then `python3 crossover/per_frame.py host` and `python3 crossover/design_cost.py host`, or `m4f` |
| `holder/out/tests-host-*`, `sizes.txt`, `shapes.txt`, `sanitized.txt`, `standards.txt` | `holder/prove.sh` |
| `holder/out/tests-*` of a board | `RECORD=1 KEY=m33 ./build.sh holder`, `m55` or `m4-softfp`; the M4F's with `TYPE=Release` |
| `holder/out/compile-fail.txt`, `mutants.txt` | `holder/compile_fail.sh`, `python3 holder/mutants.py` |
| `patch/out/prove-d54.txt` | `patch/prove_d54.sh` |
| `bank/out/tests-host-*`, `proof-*`, `sizes-*`, `shapes-*`, `refusals-host.txt`, `contracted-host.txt`, `sanitized.txt` | `bank/prove.sh host`, or a board's key |
| `bank/out/tests-*` of a board | `BOARD_TESTS=1 bank/prove.sh m33`, or another key; at audit `LEVEL=audit KEY=m4f RECORD=1 ./build.sh bank`, or `m55` |
| `bank/out/motion.txt` | `model/run.sh q9_bank_motion && bank/motion.sh` |
| `bank/out/mutants.txt`, `same_bits.txt` | `python3 bank/mutants.py`, `bank/same_bits.sh` |
| `bank/out/cost-*.txt` | `./count.sh bank host && python3 bank/cost.py host`, or a board's key |
| `bench/out/*`, `tables.txt` last | from `bench/`: `./apply.sh $COPY`, `./tables.sh $COPY`, `./run.sh $COPY KEY`, `python3 -B table.py`; `patched.txt` by `./patched.sh DIR`, `versions.txt` by `./versions.sh`, `loop-m4f.txt` by `python3 -B loop.py $COPY m4f` |
| `model/out/q1_family.txt` to `q9_bank_motion.txt` | `model/run.sh`, or `model/run.sh q3_centres` for one |
| `model/out/kernel_check.txt` | `model/kernel_check.sh` |

A cost is in instructions, as the ratchet counts them, on five keys: the host, the Cortex-M4 without an
FPU, the M4F, the M33 and the M55. There is no figure for Hexagon, for want of its toolchain, and none
is estimated.

## 1. What was settled

### 1.1 On 2026-12-23

Each row was a choice among options put to the maintainer. A row is as recommended unless it says
otherwise; words in quotation marks are his. Before the choices he said three things: "I think we
should reconsider E12"; "a standalone crossover stage in the world (outside of this multiband
concept) should be changeable at runtime like svf."; and "I don't want the penalty in static
situations. I think we need a way to choose between dynamic and static implementations depending on
context."

| Row | What was settled |
|---|---|
| MB1 | The crossover, the band-pass filter bank, the holder of bands and the analyzer's meter are catenae's. The multiband compressor is catedyn's, a chain it ships on catenae's holder. E12 is amended by a new decision. |
| MB2 | The choice of form is a value template argument of two values on the stage, as `svf_control` and `biquad_overflow` are. A crossover standing alone ramps by default; a static context writes the argument; a holder takes the crossover's type. *Twin stages, in either order of names, were the other options.* |
| MB3 | Three stages and an alias: `crossover \| each_band<...> \| band_sum`, `multiband<...>` an alias for that chain. Recombining is optional by leaving the sum off. *One fused holder was the other option.* |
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
| MB14 | The graphic equaliser is a design of its own, later, after the crossover and the bank and once the patent is read. This milestone ships the makers of band centres. |
| MB15 | A key into a band comes with catedyn's design. The holder refuses keys and controls at first, as `parallel` does. |
| MB16 | One decision and one design, in two runs of pull requests: the crossover and the holder, then the bank and the meter. |
| MB17 | Before C9, all of it. |
| MB18 | The milestone is CQ. *His choice among CK, CQ and CE.* |
| MB19 | catedyn's design of the multiband compressor is written beside this one, as an input to the holder; its implementation follows the holder's landing. Y11's and E34's order is amended to bring it forward. |
| MB20 | What holds stages follows its members in the 512 bytes: a chain, `oversample`, `planar_section`, the holder of bands, `parallel`, `steady` and `named`. A single stage stays at 512 bytes. D54 and CAT-STAGE-007 are reworded. |
| MB21 | The names `bands.h`, `crossover`, `band_sum`, `each_band`, `multiband`, `filter_bank`, `band_meter` and `redesign` were provisional until this design was reviewed, and are kept (section 1.2). Each new word gets its glossary row in the pull request that brings it. |
| MB22 | A linear-phase (FIR) crossover goes on catenae's roadmap after CQ, in the crossover's place, since a mastering mode will want it. It is no part of CQ. *"Confirmed, and add linear phase to catenae's roadmap".* |
| MB23 | C9 waits for catedyn's first pull request on the holder, in `float` and `double`. |
| MB24 | catedyn promises `float` and `double` first, then Q4.27 between two `convert`s, with no q15 or q31 band port. So it asks a crossover and a band sum in Q4.27 of catenae. Whether catenae also builds q15 and q31 is MB66. |
| MB25 | catedyn's `multiband_compressor` defaults to `redesign::steps`: the short spelling is the cheap form, and a constant design folds into it. So the static form's design is wanted as a constant expression, by `from_table()`, and a host that moves a crossover writes `redesign::ramps`. catenae's own default for a crossover alone stays ramps. *His own choice over the recommendation, which was ramps.* |

MB25's second reason does not hold in a chain, where a constant design counts what a hidden one does
(section 5.7). The first does.

### 1.2 On 2026-12-25

He answered every choice the draft had left. Four are his choice over the draft, MB41, MB42, MB52 and
MB57, and a fifth, catedyn's MC40, binds both libraries; MB66, which the draft put as a question, he
decided. The rest are as drafted.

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
| MB42 | **His choice over the draft.** The resting loop is a function of each form, out of line, which a compiler may copy. The two forms are promised the same bits with contraction off alone. *He was told that the host alone had been counted and that the five keys would be before it is settled. They are, in section 5.7.* |
| MB43 | The ramp's loop is left as it is, its figure stated as the compiler's. |
| MB44, MB45 | At 2, 6, 10 and 14 a side's two first-order sections run as one of Q 1/2. An odd order's high side is not inverted, and in phase is promised of even orders alone. |
| MB46, MB50 | Two crossovers are too close when their `g` is one word of the format. 2 to 16 bands. |
| MB47, MB60 | The default specs: a crossover log-even from 100 Hz to 10 kHz, a bank of bands side by side from 50 Hz to 20 kHz, at 48 kHz. |
| MB48, MB49 | The latency's deviation is over stated points, and the crossover's bound on its tails is its own. |
| MB51, MB53 | A crossover's design holds its derived words. A bank's holds five a section, by value to 512 bytes and by view beyond, the type deciding. |
| MB52 | **His choice over the draft.** The ramping filter bank is built in this milestone. The bank's default stays `steps` and the crossover's `ramps`. |
| MB54, MB55, MB56 | A section's gain is at its output. Two fits, `edges` by default. A Q to 100 at one section, which comes back in the vocoder's design. |
| MB57 | **His choice over the draft.** By default the last band's upper edge is held at 0.49 of the rate, its reading stated low on the card. A band whose centre does not fit is still refused. *Section 8.5 says how "the last band" was read, which is MB73.* |
| MB58, MB59 | A bank's latency is the middle of its bands' delays and half their spread, its tails the slowest band's. A large design moves between threads as its table, checked where it is taken. |
| MB61 | A bank or a crossover in ROM is a table generator's output, checked by CTest. |
| MB62, MB63 | The meter's time constant is in its design, in frames, and its `Hop` in its type. `summed` adds the channels' mean squares. |
| MB64, MB65 | A level under the smallest normal value reads 0. A band's reading lags by that band's delay, a Limit. |
| MB66, MB67 | Q4.27 comes first. q15 and q31 do not compile, with a message that says to convert, and are decided once the Q4.27 model is measured. The bank's and the meter's formats wait for theirs. |
| MB69 | `holds_view<tap<Ch, A>>` follows its analyzer, and the meter runs the stage's harness as a `tap`. |
| MB70, MB21 | The names are kept, all of them. |
| MB71 | `from_spec()` works out its numbers every time; no cheaper maker is offered. |
| MC40 | **His choice over the draft.** `from_table()` on a form that ramps takes `ramp_frames`, and it must be written. |

## 2. Scope, sources, and what the work changes

### 2.1 Three structures, not one

Four things were asked for: multiband dynamics, a vocoder, a real-time analyzer and a graphic
equaliser. They are three structures.

| What was asked | Its structure | Do its bands sum to the input |
|---|---|---|
| Multiband dynamics | A crossover, a stage a band, a sum | Yes, through an all-pass |
| A real-time analyzer; a vocoder's two sides | A bank of band-pass filters over one input, side by side | No |
| A graphic equaliser | A cascade, one bell a band, its gains solved for how the bells overlap | It is no split |

What the first two share is a list of band frequencies made from a count and a range, a filter
section that gives several responses at once and holds low corners in `float`, and an order of
channels: band b's channel c is channel `b * Ch + c`, as `multitap`'s taps are laid out.

In this design:

- the lists of band centres and their makers (section 3);
- what the library's state-variable kernel lends the new stages (section 4);
- `crossover`, in a static and a moving form (section 5), and `band_sum` (section 6);
- `each_band`, the holder, and the alias `multiband` (section 7);
- `filter_bank`, in the same two forms (section 8), and `band_meter` (section 9);
- D54's rule on size, extended to what holds stages (section 7.6).

Not in it, each with its home:

| What | Where it goes |
|---|---|
| The multiband compressor | catedyn's own design, beside this one (MB1, MB19) |
| The vocoder | A design of its own after the bank (MB13). `docs/design/key.md` section 3.8 leaves room for it. |
| The graphic equaliser | A design of its own (MB14) |
| A key or a control into a band | Later: catedyn's compressor takes none, and the key's form, one in the bands' own layout, is designed with its ducker (MB15) |
| A linear-phase crossover | catenae's roadmap after CQ (MB22) |
| A multirate analyzer | The follow-up of `band_meter` (MB12) |
| A count of bands set at run time | Refused (MB11) |
| New sections in `biquad_design` | Not needed: every filter here is on state-variable sections. Its gaps are issue 170. |

E12 of `docs/design/breakout.md` says "No band split is asked of catenae". The record of that
plan's audit left a door: "If a `crossover` is wanted for its own sake it is catenae's by the first
test, by a decision of its own" (`docs/audits/2026-12-16-breakout-plan.md`). This decision is that
one, and section 13 lists each place that repeats E12.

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

None of these was read against its text for this design. The papers' titles, issues and what each is
cited for are as recalled, or as the library's documents cite them, until they are read. The two
standards were not to hand: the base-10 centres, the nominal labels and the time weightings F and S
are from memory, and no mask or class is quoted. The labels are to be read against IEC 61260-1 before
the first pull request lands (MB37). No patent was searched for beyond what MB14 names.

### 2.3 What the work changes in the library

New headers, each public: `catenae/bands.h`, `catenae/redesign.h`, `catenae/crossover_design.h`,
`catenae/crossover.h`, `catenae/band_sum.h`, `catenae/each_band.h`, `catenae/multiband.h`,
`catenae/filter_bank_design.h`, `catenae/filter_bank.h` and `catenae/band_meter.h`; and two compiled
designers, `src/crossover_design.cpp` and `src/filter_bank_design.cpp`.

Changed: `detail/svf_kernel.h` and `src/svf_design.cpp`, which hand out what they keep
private (section 4), with no bit of `svf` moving; and the assertion of 512 bytes, which asks a new
trait (section 7.6). `svf.h`, `parallel.h`'s behaviour and the chain's contract do not change.

Today's composition, `mix | parallel | mix`, as catedyn's `tests/test_multiband.cpp` writes it, stops
early: `parallel` has two arms, so more bands nest; its workspace multiplies by the level, 9,228 bytes
at four stereo gains and 35,868 at eight where the holder's is 520 and 524 (`holder/out/sizes.txt`);
and it is held to 512 bytes itself, which five light bands pass (section 7.6). At two bands of gains it
costs 1.26, 1.21, 1.51, 1.58 and 1.65 times the multiband on the five keys (`bench/out/tables.txt`,
section 8, row e).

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
| `spaced_bands<N>(low, high)` | N centres log-evenly from exactly the one number to exactly the other | `invalid_argument`: an end not finite or not above 0; ends that do not ascend |
| `explicit_bands(centres)`, `(centres, qs)` | The centres given, each band's Q from the spacing or as given | `invalid_argument`: the same of any centre or Q |
| `at_rate<S>(list, rate)` | The list in cycles per sample, for a stage in the format `S` | `invalid_argument`: a rate not finite or not above 0; `out_of_range`: a centre outside the corners the format's sections are designed within, so at Nyquist, past it or below the format's lowest |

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
apart, and 20 no octave's label), and ten from 30, from 32 or from the exact centre 31.6227766. It
refuses the fifteen bands of two thirds of an octave from 25 to 16000 too, a series a graphic
equaliser may have: `explicit_bands` takes its centres. The seam's tests pin each.

A Q a band is in the list because a bank must be able to say one (MB13). A crossover reads the
centres alone. Each maker sets the Q its spacing implies, the centre over the width between its
edges: 1.4193 for an octave series and 4.3334 for a third-octave one.

### 3.2 Hertz in the list, cycles per sample in the design

A list holds hertz: the standard's centres are numbers of hertz whatever the rate, and one constant
list serves every rate. A design holds cycles per sample, as every design of the library's does, so
`at_rate` converts once, by `cycles_per_sample`, into a list of another type. A list in hertz given
where cycles per sample are asked for does not compile (MB35).

The 31 third-octave bands to 20 kHz are accepted at 40 and 44.1 kHz, the top centre being 19,952.6 Hz,
and refused at 32 kHz. At 384 kHz they are refused in `float`, whose lowest corner stands above 20 Hz
there, and accepted in `double` (the line that opens "31 third-octave centres from 20 Hz at a rate" in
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
| Standard centres, over the 374 series the labels name | within 0.4707 of a last place | 0.4976 |
| Crossover frequencies, six lists | 0.9088 | 0.8784 |
| Plain spacing, 10 bands from 31.5 to 16000 | 3.33 last places | 0.89 |
| Plain spacing, 31 bands from 20 to 20000 | 12.92 | 6.63 |
| Plain spacing, 200 bands from 20 to 20000 | 22.31 | 80.25 |

(`seam/out/tests-host-g++-boundary.txt`.) The plain maker's two ends are the numbers given, to the
bit. Its error between them is larger at larger counts, though not steadily: of the twelve lists tried in
`float` the most is 1.84e-06 of the centre, at 64 bands, and 200 bands stand at 1.57e-06. A Limit
(MB38).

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
| The first five statements of `svf_frame` | `detail/svf_kernel.h` | Split in two: an advance that returns `v1` and `v2`, and the mix applied after, so `svf` and the new stages run one body (MB39) |
| `g_of`, the designer's tangent, and the Butterworth Qs | an anonymous namespace of `src/svf_design.cpp` | Shared, the Qs for orders 1 to 16 |
| `svf_fit_g`, `svf_min_frequency`, `svf_max_frequency` | public already | Used as they are |

The seam's own are the nodes of a section, `two_pole_tick` returning low, band and high; the all-pass
`x - 2 k band` and the notch `x - k band`, which are the kernel's own forms; the trapezoidal one-pole,
one word `G = g / (1 + g)` and one value of memory a channel; and, for each order from 1 to 16, the
constant lists of a side's sections and of the all-pass its two sides sum to.

`svf.h` is not edited and no bit of `svf` moves. In the sketch, over 294,912 frames a response and
144 states, no frame and no state of a node differs from `catenae::svf` of that response, except in
the sign of a zero: `svf` adds the products of its zero mixes, which turns a -0 into a +0, and a
node does not (11 low-pass and 1,297 band-pass frames in `float`). The words are the designer's to
the bit over 2,004 designs (`seam/out/tests-host-g++-boundary.txt`). So a requirement that says a
band or a node is `svf`'s output says *in value*, and says that it holds with contraction off.

Handing the nodes back costs nothing against the mixed form. Four sections of a Butterworth of order
8 over 1,000 buffers of 64 mono frames count 5,132,109 instructions by the nodes and 8,575,138
through `svf` on the host, and 2,713,759 and 4,185,137 on the M4F, the same checksum
(`seam/out/icount-host.txt`, `icount-m4f.txt`). Splitting the library's own `svf_frame` was not
prototyped, so `svf`'s rows on every key are a gate of the first pull request (section 16).

The library writes its table of Qs in each type. The sketch's was in `double` and cast where it was
read, so a `float` designer that learns its order at run time linked software `double`, and catenae's
link-stage gate refused the four images that make a crossover's design on the target
(`bench/README.md`, "Bytes and code"). Cast in a constant expression it passes, every number the tests
print unchanged (`bench/out/patched.txt`).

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

LR4 and LR8 land first (MB4). Orders 12 and 16 need no one-pole either; they come with the rest, since
a promise of an order is its battery and its Limits. Orders 2, 6, 10 and 14 have two first-order
sections at one corner a side, which one second-order section of Q 1/2 stands for (MB44), though their
all-pass keeps its one-pole: at LR2 211.1 instructions a frame against 257.3 with g++, and 0.000101 dB
of flatness against 1.16e-05 (`crossover/out/paired-poles.txt`). The sketch builds and tests every
order. Until one lands it does not compile, with a message that names those that do; so catedyn, which
takes any even order the crossover has, has 2, 6, 10 and 14 from the sixth pull request.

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

LR8's figure in `double` is the layout from 20 Hz alone and is what 20,000 frames of settling leave
of the start; the other three stand at 1.1e-12 dB or under. In phase, neighbouring bands at four
bands of LR4 and LR8 are within 0.00231 and 0.000395 degrees of each other where they cross, in
`float` (`crossover/out/tests-host-g++-boundary.txt`).

With one side 12 dB up, an even order's sum does not turn in phase and stands at 7.926 dB at the
crossover; an odd order's turns by up to 36.761 degrees and stands at 9.255 dB. Neither leaves the
range of the two gains (`model/out/q1_family.txt`).

### 5.4 Two forms

One template, one spec, one designer and one set of sections, in two forms.

| | `redesign::steps` | `redesign::ramps`, the default |
|---|---|---|
| Its design | `crossover_design<S, Bands, Order>` | `ramped_crossover_design<S, Bands, Order>`: that design and `ramp_frames` (MB7) |
| Its state | The sections' memory, `rests_at_zero` | That; for each crossover its goal, its step and the lower of the ramp's two ends; and the frames left |
| A design set between calls | Runs from the next frame over the memory left (MB6) | Is ramped to over `ramp_frames`, or jumped to at 0 |
| Made by | `from_spec(spec)`, `from_table(g, numbers)` | `from_spec(spec, ramp_frames)`, `from_table(g, numbers, ramp_frames)`, `{filter, ramp_frames}` |

One template takes two values (MB2) because the two forms share everything but the ramp,
so the static form is the moving one's oracle, as `biquad` is `ramped_biquad`'s. The static form's
state is the filters' memory alone, and `set_design()` on it is an assignment. A length of 0 cannot do
the same: the state and the code of the ramp would be there whatever the number.

What ramps is one word a crossover, `g`, the tangent of its corner, since every `k` is a constant of the
order (MB40). It moves linearly: a frame's `g` is the goal less the step times the frames left, held at
or above the lower of the two ends and never accumulated, and the other words are derived from it that
frame by the functions the designer uses. The word itself is not in the state. A ramp starts in the first
call of a frame or more whose design's `g` are not the ones the state is going to, from the words the
last frame ran. A design set and replaced before a frame ran is never ramped from; a new `ramp_frames`
alone starts nothing; a state whose word is not finite jumps. One count of frames serves every crossover,
so a design that moves one starts the others' ramps again from where they are. A ramp that is running
keeps the length it started with, whatever length is set after, as `svf`'s does and `ramped_biquad`'s
does not (CAT-RAMPED-BIQUAD-006), which no tail counts on here (MB8). A ramp's last frame is a frame at
rest, run on the design's own words by the function that runs at rest.

The battery holds the moving form to this: at rest it is the static form bit for bit, output and
memory; a ramp of 0 frames is the static form's step; every frame of a ramp is one frame of a static
crossover of that frame's words, which the test computes itself, run from the memory the frame
before left (`CrossoverRamp.EveryRampFrameIsAStaticCrossoverOfItsWords`, 540 ramp frames at each of
14 shapes); after the ramp the two are the same bits; and a ramp cut into calls of any lengths is
the same output and state.

Both forms declare the rest of the stage's contract alike: one frame out for each in, as `one_to_one`
has it, with an input group of 1 and never behind or ahead; `is_in_place` false, since a frame out is
wider than a frame in, so `steady` refuses either; `has_exact_latency` false; no workspace; and, at the
audit level, the check of the thread's flush-to-zero that `svf` makes. The static form
`rests_at_zero`. The moving one has a `reset()`, which puts it at its design with no ramp running and
the memory empty.

A crossover alone is the form that can ramp, and one that never moves, or may step, writes the
argument (MB2, MB25). A multiband takes the crossover's type, so nothing about it is hidden. catedyn's
`multiband_compressor` has the argument, `steps` by default, in every format (MC38).

A length is written every time (MB41, MC40): a form that ramps by default and was given none would jump
in silence, the static form's click at the moving form's price. So `from_spec(spec)`, `from_table(g,
numbers)`, and a static design given alone to the constructor or to `set_design()`, in braces or not, do
not compile in the moving form, and each says what to write, the constructor's "a crossover that ramps
takes its ramp's length: write {filter, ramp_frames}; 0 jumps". The design therefore has constructors and
is no aggregate, where `ramped_biquad_design` is one: an aggregate takes `{filter}` and makes the length
0. A deleted constructor would print no words, so there is none, and `std::is_constructible` says yes of
a filter alone, a Limit (section 10.1). The design's setters are `with_filter()`, which keeps its length,
and `with_ramp_frames()` (CAT-STAGE-015). The makers refuse a length past 2^24, `out_of_range`, or
`check::table_rejected` from a table; written by hand it runs as 2^24, which the card says
(`CrossoverStage.TheRampsLengthIsTheOneWritten`).

### 5.5 The design, the spec and what is refused

A static design holds, for each crossover, `g`, the word `G` of a real pole where the order has one,
and each pair's `a1` and `a2`, with the stage's numbers: three words a crossover at LR4 and five at
LR8 (MB51). `crossover_spec<S, Bands>` holds the N - 1 frequencies in cycles per sample, with
`with_frequency()` and `from_bands()`.

`crossover_spec{}` is `Bands` bands log-evenly from 100 Hz to 10 kHz at 48 kHz, two bands crossing at 1
kHz (CAT-STAGE-027, MB47). It is made at every order and count whose design is within 512 bytes in the
moving form, 207 shapes in `float` and 136 in `double` (`crossover/out/tests-host-g++-boundary.txt`).

| `from_spec()` returns | When |
|---|---|
| `invalid_argument` | a frequency is not finite; the frequencies do not ascend |
| `out_of_range` | a frequency is outside `svf_min_frequency<S>` to `svf_max_frequency<S>`; two neighbours have one `g` in the format (MB46); a pair the kernel does not accept; a ramp above 2^24 frames |

What does not compile, each with its own words: the moving form with no length, by each of the ways of
section 5.4; a ramped design or a length given to the static form; one band; seventeen; an order of 0
or 17; no channel; a design past 512 bytes; and a format the stage does not have (MB66).

That last message changes as the formats land, since it may name only what the stage has. From the second
pull request it is the same for each fixed format: a crossover is in `float` and `double`, so convert
before it and back after. From the fifth Q4.27 compiles, and in q15 and q31 it says to convert to Q4.27.
The sketch's says the first half alone, "a crossover is float's or double's".

`from_table()` is a constant expression that derives the other words and checks what `from_spec()`
checks of them, so a crossover in either form, and a multiband of one, is `constexpr` (MB25); the
moving form's length is its last argument (MC40). `from_spec()` is not: it calls the maths library's
tangent. The words and numbers a table needs come from a generator, as the library's other tables do
(MB61): `tools/tablegen/band_tables.cpp`, over the generators' own `tan_pi`, writes
`examples/three_bands_tables.h` and `examples/third_octaves_tables.h`, which the probes, the rows and
the examples view, and CTest compares each with its output
(`tablegen.ThreeBandsTablesAreTheGeneratorsOutput`,
`tablegen.ThirdOctavesTablesAreTheGeneratorsOutput`).

512 bytes holds 16 bands at LR4 and at LR8 in `float`; in `double` 16 at LR4, and at LR8 13 in the
static form and 12 in the moving one (`crossover/README.md`, "Sizes").

### 5.6 Latency and tails

A crossover's sum is an all-pass, whose delay rises from its value at DC to a peak near the corner and
falls to almost nothing at Nyquist: with one crossover at 100 Hz, from 4.502 ms to 5.434 at LR4 and
from 8.318 to 12.444 at LR8 (`model/out/q1_family.txt`). The stage publishes the delay at DC as its
nominal latency, its largest departure at Nyquist and at quarter-octaves two octaves either side of
each corner as the deviation, and `has_exact_latency` false (MB48). At three LR4 bands a third of an
octave apart it states 43.439770 frames where the sum measures 43.439768, with a deviation of 43.25; at
four LR8 bands from 40 Hz to 12 kHz, 1058.339600 frames.

The tails are the longest band's, the same in either form (MB8): a chain's flush at four LR4 bands in
`float` is 7,832 frames, practical, and 51,639, exact, whichever form it holds
(`CrossoverStage.AChainsFlushIsTheSameInEitherForm`). After the exact tail every band is within the
reported residue, at most 0.0343 of it in `float`.

The bound that gives them is `svf`'s, changed where a path is long (MB49). A band's path is up to 76
sections where `svf` has four at most, and `svf`'s own bound multiplies a factor a section: taken over
such a path it passed `float`'s largest value. Three things are different: a transition's powers are
bounded through its Schur form, the running sums carry a scale of their own, and what a flushed value
can leave is taken through the rest of the path at once, by Carlson's inequality
(`crossover/README.md`, "Latency and tails"; each bound against what it bounds in
`crossover/out/bounds.txt`).

### 5.7 What it costs

Instructions a stereo frame, `float`, in a chain, calls of 64 frames, less the harness, the static form
(`bench/out/tables.txt`, sections 3 and 4):

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 2 bands LR4 | 127.0 | 3,223.2 | 67.0 | 67.0 | 63.0 |
| 3 bands LR4 | 324.0 | 7,515.7 | 137.6 | 135.6 | 131.6 |
| 4 bands LR4 | 501.2 | 11,802.0 | 230.4 | 234.5 | 230.5 |
| 5 bands LR4 | 738.5 | 17,133.0 | 382.2 | 390.7 | 386.7 |
| 6 bands LR4 | 1,000.1 | 22,486.5 | 525.4 | 539.5 | 537.5 |
| 8 bands LR4 | 1,461.0 | 33,179.1 | 819.0 | 847.5 | 841.4 |
| 3 bands LR8 | 730.4 | 16,745.3 | 360.2 | 370.3 | 364.3 |
| `svf` of four sections, for scale | 189.7 | 4,504.2 | 113.6 | 115.7 | 144.3 |

The cost grows faster than the bands, since the all-passes grow with the tree: eight bands cost 2.81 to
3.65 times four.

These are the ratchet's builds, Release. At `MinSizeRel`, as catenae's own boards build, GCC calls the
section's function a section at a time and does not inline it, and the crossover costs 3.46 to 5.18
times as much with an FPU, 2.14 to 2.84 on the host and 1.15 to 1.21 without one: 1,046.5 instructions
a frame against 228.2 at four bands of LR4 on the M4F (section 3). The second pull request counts it
always inlined, which the sketch did not try.

**What a static context saves** is a comparison and a ramp's memory. The moving form at rest runs the
static form's sections and adds the comparison once a run of the stage. The most it adds in a chain,
whose run is 64 frames, over twelve shapes (row b):

| A call of | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 1 frame | 10.63 % | 2.16 % | 11.84 % | 11.61 % | 12.08 % |
| 8 frames | 6.48 % | 0.51 % | 10.24 % | 10.10 % | 14.71 % |
| 64 frames | 0.83 % | 0.08 % | 1.37 % | 1.35 % | 1.94 % |
| 64 frames, in a multiband of gains, and with the sum behind it | 1.29 % | 0.05 % | 2.23 % | 2.33 % | 1.86 % |

So at 64 frames the saving is small in instructions, and there is memory and code besides: at four
bands stereo in `float` the state is 176 bytes against 216, and the code of a chain holding a
constant one at `-Os` on the M4F is 1,536 bytes against 3,072 (`crossover/out/sizes-host.txt`;
`bench/out/tables.txt`, section 7). Called bare, a frame at a time, the moving form is up to 136.33 %
dearer, because GCC folds the call's length into the static form's loop (row b).

**A ramp's cost**: a call whose frames ramp, over one at rest (row c):

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 4 bands LR4 | 1.02 | 1.12 | 1.46 | 1.43 | 1.55 |
| 5 bands LR4 | 2.23 | 1.11 | 1.26 | 1.26 | 1.45 |
| 3 bands LR8 | 2.25 | 1.10 | 1.27 | 1.26 | 1.44 |
| The most of twelve shapes | 2.25 | 1.47 | 1.46 | 1.43 | 2.34 |
| The same, GCC's vectorisers off | 1.23 | 1.47 | 1.46 | 1.43 | 1.46 |

Above 2 the figures are the compiler's: GCC vectorises the loop over the two channels inside a ramping
frame and packs and unpacks the state for it. With the vectorisers off no shape passes 1.47. The loop
is left and the card states the figure (MB43): each of the two ways tried to mend it takes a worst of
1.43 or 1.46, the M33's or the M4F's, to 1.54 (`bench/README.md`, "Three patches").

**The resting loop** is a function of each form, out of line, which a compiler may copy (MB42), so the
library's `CATENAE_NOINLINE` is enough. He asked that the five keys be counted before that is settled,
and they agree in a chain and not bare. In a chain, which is how a stage is run, it counts what one
function of both forms counts, to the instruction, on every key, over seven shapes and twelve chains with
a sum, the design hidden or a constant (row i). The loop inlined into each form saves 2.6 % at most on a
board and can cost far more; inlined over the function, the least and the most:

| In a chain | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| Seven shapes, the design hidden | -12.4, +11.9 % | 0.0, +0.6 % | -2.6, +14.4 % | -2.6, +26.0 % | -0.2, +61.2 % |
| The same, a constant | -13.0, +9.5 % | -0.1, +0.3 % | -2.6, +68.8 % | -2.6, +25.4 % | -0.3, +26.8 % |

Bare, GCC copies the function for the one call it sees, and the keys part. A constant design of four
bands of LR4 counts 512.9 a frame on the host against the one function's 525.5, and on the M4F 349.0
against 248.9, 40.2 % more, and up to 50.6 % at three bands of LR8; on the M33 and the M55 at most 6.0
and 6.8 % more. With the design hidden the M55's copy costs 19.8 % more at two bands of LR4, and no other
key's at any of the seven shapes more than 3.4 %. The copy does the same arithmetic with more loads and
stores (`bench/out/loop-m4f.txt`): it is GCC's code for that core, and with `-fno-ipa-cp` it goes.

**A constant design does not fold in a chain**: a crossover and a sum behind it count the same held as
constants as hidden, on every key, and a multiband of gains the same to within 0.13 %. Bare it folds, to
no reliable gain: at best 5.95 % less on the host, at four bands of LR8, and 16.7 % on the M55, at the
two bands of LR4 whose hidden form is the slow one, and up to 51.4 % more on the M4F. A multiband of
compressors held as a constant is 4.0 to 13.8 % cheaper, all of it the compressors' (section 4).

**The bits.** With contraction off, as the battery is built, the moving form at rest is the static form
bit for bit however the calls are cut, and that alone is promised. Where a compiler may fuse a multiply
and an add nothing holds one function's fusing to another's. With `-ffp-contract=fast -march=haswell`
the two forms at rest differed in none of 198 shapes, under g++ or clang; but under g++ the static
form's own output changes there with the cut of its calls in 4 of them, by 3.73e-09 at most in `float`
(`crossover/out/rest-loop.txt`).

### 5.8 What a design costs

A knob makes designs, on the control thread or the audio thread. Instructions a design in `float`, the
mean over 32 (`crossover/out/design-cost-host.txt`, `design-cost-m4f.txt`):

| | `from_spec()`, host | Of it the tails' bound | `from_table()` | `from_spec()`, M4F | The bound | `from_table()` |
|---|---|---|---|---|---|---|
| 2 bands LR4 | 7,144 | 66 % | 132 | 8,792 | 74 % | 130 |
| 3 bands LR4 | 19,506 | 56 % | 248 | 22,713 | 64 % | 228 |
| 4 bands LR4 | 35,820 | 49 % | 361 | 40,944 | 57 % | 328 |
| 10 bands LR4 | 229,706 | 34 % | 1,120 | 251,940 | 41 % | 1,089 |
| 4 bands LR8 | 61,939 | 56 % | 712 | 69,575 | 60 % | 641 |

At four bands of LR4 that is 1.1 buffers of 64 stereo frames of the crossover itself on the host.
`svf`'s own `from_spec()`, a low-pass, is 18,246 on the host and 18,692 on the M4F. Nearly all of a
design's cost is the numbers it reports, which `run` does not read: the sum's delay at 17 points about
each crossover, and the tails and the residue. So a host that turns a knob makes its designs off the
audio thread and posts them, or keeps one set of numbers for a range and gives them to `from_table()`,
and the library offers no other maker (MB71).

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

The order of the addition is contract, since the floating sum depends on it: after a crossover in a
chain the output is the bands added from band 0 up, bit for bit
(`CrossoverStage.TheBandSumIsEveryBandAdded`). It costs 9.1, 333.0, 20.0, 20.0 and 19.1 instructions
a stereo frame at four bands on the five keys (`bench/out/tables.txt`, section 4).

## 7. The holder of bands, and the multiband

### 7.1 `each_band`

```cpp
template <typename... Stages> class each_band;             // bands aligned by their types
template <typename... Stages> class each_band_by_caller;   // bands as they arrive
```

It runs its first stage on the first of its input's channels, its second on the next, and writes
their outputs side by side. It is `parallel` with one level in place of nested ones: its output is
nested parallels', bit for bit, from 2 to 20 bands, in every format, in calls of any lengths and to
the last frame of a flush (`each_band.IsNestedParallelsBitForBit`,
`each_band.IsNestedParallelsToTheEndOfAFlush`). It knows nothing of a crossover, and any stages may
be its bands: a chain, a stage that changes its count of channels, stages that change the rate, all
by one L/1. Planar ports are carried.

Alignment is `parallel`'s, in both of its forms. By type, every band's latency is exact and a
whole count of frames, and each band ahead of the latest is held back by the difference, on its
output (MB31). A band of no exact latency, a filter among them, does not compile there, and the
message names `each_band_by_caller`, which delays nothing and says so in its latency (MB28). The two
are two templates because a pack leaves no place for `parallel`'s third argument (MB27).

A band's backing is carried: the holder publishes the bands' in order, and the chain around it is reset
with `backing<Stage>(values)` as any is (MB29). A key or a control in a band is refused, in the
holder's own words (MB15).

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

The test `multiband.TheReadmesExampleRuns` runs those lines. The maker has a name of its own because
C++17 does not deduce arguments through an alias, and a function and an alias cannot share a name
(MB26). A class in the alias's place would not flatten into a chain around it, 3,088 bytes of workspace
against 2,576 at two stereo bands (`holder/out/sizes.txt`).

The alias and the maker add one thing to the chain written out: their refusals. A chain's joint
compares total channels, so bands of 1, 2 and 3 channels join a stereo crossover of three. The alias
and the maker refuse a band that is not the crossover's width, a count of stages that is not its count
of bands, and a first part that does not write bands side by side, one message each (MB33, MB34).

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
band's and not every band's at every level. A whole multiband's workspace is 2,060, 2,572, 3,088 and
5,140 bytes at 2, 3, 4 and 8 bands: the one chunk of `Bands * Ch` channels that the crossover writes
and the holder runs in place, 2,048 of the 3,088 at four, then the holder's own and a chunk of the
stage's width for a flush's zeros.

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

The multiband with catedyn's compressor in every band, `float`, stereo, the static form, less the
harness (row f), which is what catedyn's design starts from:

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 3 bands LR4 | 857 | 17,363 | 837 | 837 | 574 |
| 4 bands LR4 | 1,203 | 24,998 | 1,163 | 1,168 | 814 |
| 5 bands LR4 | 1,623 | 33,671 | 1,546 | 1,556 | 1,114 |
| 6 bands LR4 | 2,064 | 42,209 | 1,922 | 1,939 | 1,414 |
| 3 bands LR8 | 1,263 | 26,626 | 1,064 | 1,075 | 806 |
| Four bands LR4 at 48 kHz, millions of instructions a second | 57.7 | 1,199.9 | 55.8 | 56.1 | 39.1 |

The holder and its compressors are 58, 51, 78, 78 and 69 % of the four-band case (row f), so with a
static crossover the bands' stages are most of the price on a core with an FPU. Without one, `float`
is no real-time target here: the crossover alone is 565.6 million instructions a second.

### 7.5 The dry path

A multiband's sum is its input through an all-pass, so the input beside it cancels wherever that
all-pass turns the phase by an odd count of half turns. At half dry, two LR4 bands at 1 kHz null at
1 kHz, to -300.4 dB in `double` and -130.6 in `float`. The null is at the crossover only there: at LR8
the two nulls stand either side of it, at 569 and 1,753 Hz, and three LR4 bands at 250 Hz and 4 kHz
null at 236 and 4,226 Hz (`holder/README.md`, "The dry path";
`dry_path.TheNullsAreWhereThePhaseIsHalfATurn`).

The chain is not given a dry arm. What works is a dry `gain` beside the stage inside each band, `mix |
parallel<gain, stage> | mix`, which with the bands at unity is flat to 0.000000 dB at each of the four
shapes tried, and beside a stage 48 frames late too, `parallel` holding the dry arm back. The page
shows it. For the same reason a host that bypasses a whole multiband under a signal keeps the crossover
and the sum in the path, and bypasses each band.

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

The trait is an author's promise that nothing checks: a type that says it is exempt keeps no table of
its own beside the stages it holds. The contract page says so, and `docs/assumptions.md` has a row for
it. catenae's whole battery over the patched copy passes, 2,408 of 2,408 tests at each level with g++
(`patch/out/prove-d54.txt`).

`feedback_delay` must follow too: without its line a delay whose loop is an `each_band` past 512 bytes,
which `is_chain` lets through, would be refused. catedyn has the same line four times, in `compressor`,
`expander`, `gate` and `agc`, and needs its second line when its pin moves past the change:
`docs/sketches/multiband/patch/catedyn.patch` (MB68).

### 7.7 What catedyn's design asks of it

catedyn's answers of the same day bear on these three stages, and each was tried in the sketch
(`holder/README.md`, "Against catedyn's answers"): an alias over a count of bands is the type the
maker returns; a multiband from a table is `constexpr`; a band may be a chain, as
`compressor | gain`; a gate stands in the low band; a look-ahead limiter in one band is aligned by the
holder, the other bands 48 frames later bit for bit; and a key is refused. A compressor in a band
does what it does alone to a tone well inside the band, within 0.15 dB, and a tone at a crossover is
reduced less (section 10).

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
is the crossover's.

A band is a row of the list, a centre and a Q, and `band_fit` says how the two are read (MB55):

- `edges`, the default, an analyzer's. The two -3 dB edges are the two frequencies whose geometric
  mean is the centre and whose difference is the centre over Q, each taken through the tangent, so
  the edges are where the list puts them at any rate.
- `centre`, a vocoder's. The peak is on the centre, and at one section the band is the cookbook's
  band-pass of 0 dB peak.

`filter_bank_spec{}` is `Bands` bands of one width side by side from 50 Hz to 20 kHz at 48 kHz, one
band the octave about 1 kHz (MB60).

The 31 third-octave bands at 48 kHz in `float` are within 1.78e-03, 1.59e-03 and 3.61e-03 dB of the
Butterworth of the spec's own numbers at one, two and three sections, at their centres, edges and
neighbours' centres; in `double` within 5.77e-12 dB. The 20 Hz band at one section is +0.00178 dB at
its centre (`bank/out/tests-host-g++-boundary.txt`). A band of 1 kHz stands -7.03, -12.41 and -18.29
dB at the next band's centre below at one, two and three sections (`model/out/q5_bank.txt`).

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
to 5.09 dB in the same step, and by up to 16.30 dB from a Q of 5 to 20, where the mix at the output
overshoots by 1.17 (MB54; `model/out/q6_motion.txt`, at 500 Hz).

**What a ramp moves** is each section's `g`, `k` and mix, linearly, by `svf`'s law and the crossover's:
each frame's word is the goal less the step times the frames left, `g` and `k` held at or above the
lower of their two ends, and `a1` and `a2` derived from them that frame. One count of frames serves the
bank. A ramp starts in the first call of a frame or more whose words are new, from the words the last
frame ran; a word that is not finite jumps; and the last frame runs by the resting loop, which is out
of line in each form (MB42). The crossover's other rules hold here as they stand (section 5.4): a new
`ramp_frames` alone starts nothing; a design set and replaced before a frame ran is never ramped from; a
running ramp keeps its length; one written by hand past 2^24 runs as 2^24; and the rest of the stage's
contract is the crossover's, form by form.

**How it notices a design**: each call compares three words of every section with the state's copy of its
goal, since the design may be a view of a table the caller writes again. A table a bank views is written
only between calls, by the thread that runs the bank or with it stopped, and `set_design()` with a design
of the new words and their numbers follows before the next call. That is the caller's to keep, an
assumption of use that the seventh pull request writes, and `set_design()` stays the one setter
(CAT-STAGE-014). Noticing the words is a safeguard for a caller that forgets it: the words written are
ramped to and not jumped to, but the latency, the tails and the residue stay the old design's until
`set_design()`, and the residue CAT-STAGE-019 promises is then of a filter that no longer runs. Whether
to notice so is MB72.

**The bits.** At rest, after a jump, at a ramp's last frame and after it the moving form is the static
form bit for bit, every frame of a ramp is one frame of a static bank of that frame's words, and any
split of a ramp is the same output and state, at 12 shapes, with contraction off
(`ramping_banks/*`).

What a ramp does to a tone, at one section and 48 kHz (`bank/out/motion.txt`, A, 84 rows equal to the
model's): the largest change of its envelope from a frame to the next, and how far it stands over the
louder of its two rests, the worst of 51 tones:

| What moves | A step | Over 64 frames | 480 | 4,800 |
|---|---|---|---|---|
| 1 kHz an octave up | -18.15, +4.84 dB | -25.76, +6.48 | -38.25, +9.42 | -55.66, +10.08 |
| 1 kHz to 8 kHz | -1.91, +8.88 | -14.45, +15.14 | -25.52, +18.73 | -40.19, +19.83 |
| Q 20 to 5 at 1 kHz | +9.43, +11.96 | -26.61, +9.51 | -44.11, +4.23 | -64.11, +1.02 |

So a ramp cures the click before the loudness, which waits for the sections' memory to fall, and a band
that moves passes what lies between its two places, as it must.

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
expression in either form. The view is 32 bytes on the host and 24 on the boards, and a ramp's length
adds 8 and 4.

The moving form's state is where its size is. Bytes in `float`, static and moving: 160 and 484 for ten
bands of one section in stereo, 496 and 1,492 for 31, and 1,488 and 4,468 for 31 of three
(`bank/out/sizes-host.txt`).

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
`from_table()` checks every section there, `a1` and `a2` held to within four last bits of their row's
own: 14,998.2 instructions on the host and 15,617.6 on the M4F for 31 bands at three sections, 8.3 and
16.3 frames of the mono bank (`bank/out/cost-host.txt`, `cost-m4f.txt`). Making the table is the control
thread's: `from_spec(spec, table)` designs each band twice, once to judge and once to write, 3,720,756
instructions there on the host, 32 buffers of 64 frames of the mono bank, and 3,767,708 on the M4F, 62
(MB71).

### 8.4 What it costs

Instructions a frame, `float`, in a chain, the harness included (`bench/out/tables.txt`, section 5):

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| 10 octave bands of 1 section, stereo | 471.5 | 9,722.3 | 344.8 | 345.1 | 324.7 |
| 31 third-octave bands of 1 section, stereo | 1,410.0 | 29,654.6 | 1,029.3 | 1,030.2 | 971.1 |
| 31 third-octave bands of 3 sections, stereo | 3,597.5 | 87,803.8 | 2,033.5 | 2,034.4 | 1,975.3 |
| 24 bands of Q 20 of 1 section, mono | 547.3 | 11,479.6 | 352.2 | 352.2 | 329.0 |

The 20 Hz band runs at the rate the 20 kHz one needs; a multirate form is the follow-up (MB12). A
constant bank counts what a hidden one does.

The moving form at rest over the static, in a chain, the most of six shapes; and a call that ramps over
one at rest (section 8, row k):

| | Host | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|---|
| At rest, a call of 1 frame | 59.40 % | 3.61 % | 70.88 % | 70.76 % | 65.78 % |
| 8 frames | 12.55 % | 0.49 % | 16.62 % | 16.61 % | 16.73 % |
| 64 frames | 1.71 % | 0.06 % | 2.33 % | 2.33 % | 2.40 % |
| Ramping, 10 bands of 1 section, mono | 2.28 | 2.46 | 2.56 | 2.56 | 2.74 |
| The same, stereo | 1.50 | 1.71 | 1.47 | 1.47 | 1.80 |
| Ramping, 31 bands of 3 sections, mono | 2.35 | 2.45 | 3.53 | 3.28 | 3.83 |
| The same, stereo | 1.72 | 1.72 | 2.05 | 2.04 | 2.67 |

What it adds at rest is the comparison: 1,223, 1,613, 1,425, 1,424 and 1,424 instructions a run at 31
mono bands of three sections, in a chain. A ramping frame derives two words a section, which mono pays
alone and two channels share.

### 8.5 What it refuses, and what a rate holds

`from_spec()` returns `invalid_argument` for a centre or a Q that is not finite or not above 0, and
`out_of_range` for an edge or a section's corner outside the format's frequencies, a damping outside
the kernel's 1/100 to 16, a centre at or past 0.49 of the rate read by its edges, or a ramp above 2^24
frames. `refused_band(spec)` says which band. The moving form without its length, a length or a moving
design given to the static form, no band, more than four sections, a format the stage does not have, a
maker of the other size's design and a mailbox of a design that views do not compile, each in its own
words (`bank/out/refusals-host.txt`). Of a fixed format they say that a bank is in `float` and `double`,
so convert before it and back after; they name Q4.27 only from the ninth pull request, if the bank is
built in it once its model is read (MB67).

**The held edge** (MB57). Read by its edges, a band whose upper edge would pass 0.49 of the rate has it
held there, its lower edge where the list puts it. So the standard 31 bands to 20 kHz are one type at
44.1 and at 48 kHz. The other thirty are, bit for bit, what a bank of those thirty alone holds
(`held_edges_in/*.both_lists_are_designed_at_44_1_khz`), and of 96 designs of the two lists the 84 that
were made before an edge was held are the bits they were (`bank/out/same_bits.txt`).

His answer says the last band, which is the one a standard list reaches it with. The sketch applies the
rule to every band read by its edges, wherever it stands, so a list of the caller's own may have two held.
And it refuses a band whose centre is at or past 0.49 however sharp it is, since nothing of the band is left
under the held edge: a band centred at 0.490245, 0.491018 or 0.492500 of the rate, at a Q of 87.7, 55.5 or
100, whose own edges are both in the format's range, was designed before and is refused now (the same
record). Read by its centre it is still made. Whether the rule should reach past the last band is MB73.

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
20 kHz band reads 2.81, 2.94 and 2.96 dB low (`model/out/q5_bank.txt`, D3). A band whose centre does not
fit is refused. Read by its centre the 20 kHz band is 477 Hz wide at 44.1 kHz and, at three
sections, 9.64 dB under the pink noise between the edges the list asks of it (the same, D2). Nothing but
the card says that a band was held, as he answered (MB57).

By rate, the 31 bands by their edges (`rates:`):

| Rate | `float` | `double` |
|---|---|---|
| 22.05 and 32 kHz | No list: `at_rate()` refuses it | The same |
| 44.1 kHz | Designed, the last band held | The same |
| 48 to 176.4 kHz | Designed | Designed |
| 192 kHz | Refused at the 20 Hz band, whose edge is under `float`'s lowest corner | Designed |
| 384 kHz | No list | Designed |

By its centre a band holds a Q of 0.0625 to 100 at one section, and to 70.70, 49.99 and 38.26 at two,
three and four (`range:`). CatTools' vocoder takes a Q up to 200, so its sharpest are refused, and
the range comes back in the vocoder's design (MB56).

### 8.6 Latency and tails

The bands' delays differ a thousandfold, so no number is right for them all. The stage states the
middle of the delays across the pass bands and half their spread, `has_exact_latency` false: 1,665.27
frames and 1,664.14 for the 31 third-octave bands at one section and 48 kHz (`latency:`). Its tails
are the slowest band's: 47,437 frames, practical, a second of the 20 Hz band, and 551,977 exact in
`float` (`tail:`) (MB58).

### 8.7 That it can say a vocoder

MB13 asks that the bank be able to express one; it does not ask for one. A vocoder's two sides are two
banks of one list read by its centres, a Q a band by `with_q()`, 24 bands in 500 bytes by value in
`float` and a view of 984 in `double`, and a design that steps, or ramps. CatTools' vocoder holds its
centres to 0.45 of the rate, so at a low one several share a centre, which `explicit_bands` refuses:
its caller gives fewer bands there. A bank also stands in the crossover's place in a multiband, whose
sum is then a sum of bands (`multiband.AFilterBankMayStandInTheCrossoversPlace`, MB33). What it does
not give, and that design decides: a Q above 100, a follower and a gain a band, and a key into the
bands.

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

`Ch`, `Bands`, `Sections`, `Hop` and `Channels` are the type's; the bands, how each is read and the time
constant are the design's. `band_meter` has the design's two `from_spec()`s, `design()` and
`set_design()`, and a static `decibels(mean_square)`.

It is an analyzer, so it changes nothing of the signal: a chain with `tap{meter}` in it writes the
bits the chain without it writes. It holds the static bank's design and memory, runs the bank's own
kernel, and keeps for each band and channel a mean square under an exponential time weighting, `m +=
(y^2 - m) a` with `a = 1 - exp(-1 / T)`. Every `Hop` frames it takes its result, one level a band and a
channel, or a band's levels added over the channels where `summed` is written (MB63). `result_type` is a
`std::array<S, Bands * lanes>`, mean squares, band b's lane c at `b * lanes + c`, `lanes` being `Ch` or 1.
The state is the bank's memory, a level a band and a channel, the latest result, the frames into the hop and
the count of results; it rests at zero.

`T` is in frames and in the design, so F and S are a `set_design()` between calls and a rate known
at run time needs no new type (MB62). `time_weighting_fast(rate)` is 0.125 s and
`time_weighting_slow(rate)` 1 s, 6,000 and 48,000 frames at 48 kHz.

The design holds `a`, not `T`. `coefficient_of()` returns `invalid_argument` for a `T` that is not finite or
not above 0, and `out_of_range` for one under a frame or above `longest_time_constant_frames`, 1,048,576
in `float` and 2^49 in `double`; `from_spec()` returns that status before it designs a band, or the
bank's; and `from_table()` refuses a coefficient that no such `T` has (`check::table_rejected`). A change
from F to S keeps the bank's design, so it designs no band: it is one `expm1` and
a copy of the design, between calls:

```cpp
const auto slow = design_t::coefficient_of(time_weighting_slow<float>(rate));
if (slow) {
    meter.set_design(design_t::from_table(meter.design().bank(), *slow));
}
```

`from_spec()` in its place would design the bank again, 3,720,756 instructions on the host at 31 bands of
three sections (section 8.3).

What it reads (`bank/out/tests-host-g++-boundary.txt`):

| Input | Reading |
|---|---|
| A tone of amplitude 0.5 at 1 kHz | -9.0305 dB in its band, -9.0309 being half its amplitude squared |
| White noise, the 1 kHz band | 1.886, 0.448 and 0.193 dB above the power between its edges at one, two and three sections |
| Pink noise, the 24 bands from 50 Hz to 10 kHz | Within 0.269 dB of each other at one section, 0.208 at three |
| The same at 44.1 kHz, the held band, over 120 s | 0.73 and 0.67 dB under the middle one, of the 31 bands at one and three sections; 0.62 and 0.29 of the ten |
| A tone that starts | Within 0.1 dB of its reading after 0.475 s with F and 3.783 s with S |
| A tone that stops | Falls 4.319 dB a time constant with F and 4.340 with S, an exponential's being 4.343 |

A band of low order reads white noise high, by its noise bandwidth, so an analyzer that is to read
levels between edges takes three sections.

No class of IEC 61260-1 or 61672-1 is claimed (MB12). Neither standard was read. The readings
above say what a Butterworth band of each order reads, not whether that is inside a mask.

A band of a channel of the meter over the bank's, which stores a level where the bank writes an output,
is at most 2.1 instructions more on the host and 1.2 on the boards with an FPU, and 172.6 to 177.6
without one (`bench/out/tables.txt`, section 8, row h). The analyzer whole, 31 bands of three sections
in stereo, is 2,047.8 instructions a frame on the M4F, which at 48 kHz is 98.3 million a second by
multiplication.

It needs one thing of the library. `holds_view<tap<Ch, A>>` does not follow its analyzer today, so a
`tap` of a meter that views its table would cross a mailbox with it; the trait follows its analyzer in
the pull request that brings the meter (MB69).

## 10. Limits

Each is a requirement of kind Limit. The last column names the sketch's test that holds it, which the
library's battery carries. Where it says *owed*, a program of the sketch measured the figure and the
pull request of that number (section 15) writes the test.

### 10.1 The crossover's

| Limit | Measured | Pinned by |
|---|---|---|
| A running ramp is in no tail (MB8) | From 40 Hz toward 8 kHz over 48,000 frames the design's practical tail is 32 frames, and after them the output is 27.6 dB below its peak. Waiting the ramp and then the tail was enough in each of 8 ramps, at least 229.8 dB down: measured, not proven. | `CrossoverNumbers.ARunningRampIsNotInTheTail`, `.TheRampsFramesAndThenTheTailWereEnough` |
| A new design clicks in the static form (MB6) | LR4, 500 to 2,000 Hz under a 1 kHz sine of peak 1: the largest step between two frames is 0.1308 before and 0.3110 at the new design; over ramps of 64, 480 and 4,800 frames 0.1578, 0.1358 and 0.1313 | `CrossoverNumbers.ANewDesignIsAStepInTheStaticFormAndSmallerOverARamp` |
| A redesign's output can pass its input's peak, in either form | No bound is claimed. Under a tone the most met is 6.68 times (the table below, at 2 and 4 bands); under any input within full scale 45.25, a step at 10 bands of LR8 (section 11). At one tone a ramp can be the larger: from 8,000 to 200 Hz under 1 kHz the sum reaches 1.40 after a step and 1.97 over 480 frames. | The last by the same test; the table owed, 2 |
| One count of frames serves every crossover | A design that moves one crossover starts the others' ramps again: an upper one sent at frame 0 over 4,800 frames, the lower sent at 2,400, lands at 7,200. Under a design every 64 frames, a knob from 200 to 4,000 Hz in a second, the crossover runs behind by up to 0.037 octaves with 480 frames and 0.373 with 4,800, so a length near the time between designs suits a knob. (`motion.txt`, D and E) | Owed, 2 |
| A tone near a moving crossover moves in level | An octave at 1 kHz over 480 frames: from +0.43 to -0.22 dB at LR4 and from +1.53 to -0.73 dB at LR8, over 49 tones (`model/out/q6_motion.txt`) | Owed, 2 |
| At an odd order the bands are not in phase | At 4 bands an octave apart neighbours stand 53.2, 14.3, 3.62 and 0.91 degrees off a quarter turn at orders 1, 3, 5 and 7; a third of an octave apart 76.9, 53.1, 35.0 and 22.5 | `CrossoverResponse.TheBandsArePhasedAsTheirOrderIs` |
| Order 1's sum is its input in value and not in bits, and its latency of 0 is no band's own delay | 833 of 49,152 frames differ, by at most 2.980e-08 (`seam/out/tests-host-g++-boundary.txt`); the lowest band is 202.0045 frames late at 4 bands from 40 Hz | `CrossoverResponse.AtOrderOneTheSumIsTheInput`, `CrossoverNumbers.TheLatencyIsTheSumsDelay` |
| The latency's deviation is over stated points | Between them the delay departs by up to 1.0715 times it, at order 13, over 108 layouts an order: the largest tried, not a bound | `CrossoverResponse.TheLatencyIsTheSumsDelayAtEveryOrder` |
| A ramp's frames are the static form of their words only with contraction off | With fused arithmetic they differ in 117 of 198 shapes under clang and 3 under g++ | No test: the battery is built with contraction off. The program is `crossover/rest_probe.cpp`, and the library says it in a sentence of the card. |
| The practical tail is a bound | 1.23 to 8.11 times what an impulse takes to fall 120 dB, over 21 shapes | `CrossoverResponse.ThePracticalTailCoversTheDecay` |
| A low corner in `float` | Crossing at 5 Hz the sum of a constant is off by 0.0012, 0.0041 and 0.0044 dB at LR4, LR8 and LR16 | `CrossoverNumbers.ALowCornerInFloatHoldsAConstantLess` |
| A constant stalls short in `float` | At 20 Hz an LR4 rests 83.5 dB under a constant short of it, at 100 Hz 101.7 dB (`model/out/q7_limits.txt`, `kernel_check.txt`) | Owed, 2 |
| A quiet low tone on a constant is lost in `float` | On a constant of 0.5 a tone of 20 Hz through four LR4 bands, the lowest crossing at 100 Hz, is 0.137 dB low at -80 dBFS and 10.683 at -100; through ten from 45 Hz 0.253 and 44.748, and through ten of LR8 0.242 and 78.385. At -60 dBFS, or with no constant, within 0.005 dB. (`motion.txt`, F) | Owed, 2 |
| A type trait does not see that a filter alone is refused | `std::is_constructible` and `std::is_convertible` say that a moving design, and `std::is_constructible` that a moving crossover, is made from a static design alone; writing it does not compile (section 5.4). Code that chooses by the trait chooses the refusal. | `CrossoverStage.TheRampsLengthIsTheOneWritten` |
| A sample that is not finite stays until a reset | One in a channel leaves every band of that channel not finite; the other channels never see it | `CrossoverStage.AValueThatIsNotFiniteStaysUntilAReset` |
| Peaks rise | Every band at unity, a full-scale square reaches 12.14 dB over full scale at ten LR4 bands a third of an octave apart from 22.4 Hz, where the bound over every input is 19.85 dB; the largest bound at ten bands, an octave apart, is 20.01 dB at LR4 and 22.88 at LR8 (`model/out/q7_limits.txt`) | Owed, 2 |

A redesign's peak: the largest value of the sum, and after it of a single band, that one new design
met under a tone of peak 1, over 111 tones, every phase and either way, in `double`
(`crossover/out/motion.txt`, A).

| What moves | A step | Over 64 frames | 480 | 4,800 |
|---|---|---|---|---|
| 2 bands LR4, two octaves | 2.12, 2.03 | 1.91, 1.62 | 1.38, 1.23 | 1.06, 1.00 |
| 4 bands LR4, two octaves | 2.27, 2.21 | 1.96, 1.36 | 1.56, 1.26 | 1.12, 1.00 |
| 4 bands LR8, two octaves | 2.76, 2.76 | 2.55, 1.94 | 2.28, 1.82 | 1.41, 1.30 |
| 2 bands LR8, from 15,000 to 100 Hz | 6.68, 6.68 | 3.68, 3.02 | 3.36, 2.77 | 2.81, 2.35 |
| 4 bands LR4, from 2,000 to 16,000 Hz down to 60 to 600 | 5.61, 5.35 | 3.18, 2.11 | 2.66, 1.58 | 1.60, 1.06 |
| 4 bands LR8, the same | 5.54, 5.51 | 3.56, 2.90 | 3.47, 2.27 | 2.28, 1.59 |

A knob is gentler: a design every 64 frames from 200 to 4,000 Hz and back in a second leaves the sum
at 1.03 at most with a step or a ramp, while 500 and 2,000 Hz in turn every 64 frames reach 2.01
stepped and 1.52 over 64 (the same, B). catedyn's multiband compressor steps by default (MB25), so the
first column is its own: a stage in a band hears the step.

### 10.2 The holder's and the multiband's

| Limit | Measured | Pinned by |
|---|---|---|
| The input beside a multiband nulls | Section 7.5 | `dry_path.TheNullsAreWhereThePhaseIsHalfATurn` |
| Bands of no exact latency sum as they arrive | 48 frames unplaced in the middle of three bands leave a least gain of -12.4 dB | `multiband_compressor.ALookAheadLimiterInABandIsAligned`; the library's own over a `delay` |
| A stage that acts on level acts less on a tone at a crossover | Each side hears it 6 dB down. Three compressors alike at 4:1 reduce 200 Hz, a crossover, 4.50 dB less than one does, and 4 kHz 4.58 less at LR4 and 4.73 at LR8, the most met; above a hard knee it is about 6.02 (1 - 1/r) dB, 4.52 at 4:1 (`holder/out/tests-host-g++-boundary-strict.txt`) | `multiband_compressor.AToneAtACrossoverIsReducedLess`, which is catedyn's to carry |
| The bands' skirts reach their neighbours | A tone well inside a band is within 0.15 dB of that band's compressor alone | `multiband_compressor.EachBandActsAloneAndIsFoundByItsName`, the same |
| A chain written out checks total channels alone | The alias and the maker refuse what it does not | `docs/sketches/multiband/holder/compile_fail/multiband_band_width.cpp` |
| The waits are in the state | A band that looks ahead delays every other: at eight bands, seven | A size |

A band stage holds no ceiling of the sum: the bands' sum passes what each band is held to. catedyn's
design carries that Limit, with its measurement, since the limiter is its own.

### 10.3 The bank's and the meter's

| Limit | Measured | Pinned by |
|---|---|---|
| A design set under a signal clicks in the static form | Section 8.2: 11.96 dB from a Q of 20 to 5, by the law stated there | `step:` in `bank/test_filter_bank.cpp` |
| A ramp takes the click first, and the loudness only where it is longer than the band's own memory | Section 8.2: +9.51 dB over 64 frames and +1.02 over 4,800 | `ramping_bank.a_ramp_holds_a_sharp_band_s_leap_down` |
| A running ramp is in no tail (MB8) | One section at 1 kHz, its Q taken from 20 to 5, is within a hundredth of a tone's level 4,816 frames after a ramp of 4,800 began, and 436 after a step. Over the 21 rows of 4,800 frames it is 4,800 to 9,400, the latest three sections at 100 Hz moved a third of an octave up, which take 5,484 after a step (`bank/out/motion.txt`, A) | Owed, 7 |
| Between two designs a band of two sections or more can be louder than either | At one section never, nor where both have one damping, which by centres is one Q. Of unlike dampings up to +11.60, +18.15 and +28.21 dB at two, three and four sections (`model/out/q9_bank_motion.txt`, B), and +18.06 on the stage, 30 Hz at Q 0.45 to 13,545 Hz at 7.51. By edges a held band's damping differs at one Q: up to +2.91 dB at three sections and +5.52 at four, a Q of 0.353 moved from 7,986 to 23,218 Hz. At four sections neither end need be held: a Q of 1.618 from 17,329 to 15,172 Hz passes by +0.35 dB in the model. Between a standard list's held band and its others, 0.00. | Owed, 7 |
| Words that move have no bound with an input | In silence a band's energy grows by at most 1.42e-07 of itself a frame in `float`, new words every frame (`bank/out/motion.txt`, C) | Owed, 7 |
| A held band reads low (MB57) | Section 8.5: 0.27 to 0.75 dB at 44.1 kHz, and some 3 dB as its centre nears 0.49 of the rate | `held:` in `bank/test_held_edge.cpp` |
| The top bands near Nyquist | The 20 kHz third-octave band by its edges at 48 kHz: -0.4153 dB at its centre at one section, its peak at 20,783.5 Hz. Its lower skirt is 1.60, 3.83 and 6.12 dB short of the analogue filter's at the 16 kHz centre at one, two and three sections (`model/out/q5_bank.txt`) | `nyquist:` |
| A Q read by the centre is in the tangent's domain | At 48 kHz a Q of 20 is a centre over width of 31.422 at 12 kHz (the same) | Owed, 7 |
| The list is refused at both ends of the rates | Section 8.5 | `the_rates_that_hold_the_third_octave_list` |
| A type trait does not see that a filter alone is refused | As the crossover's (section 10.1) | `ramping_bank.a_design_and_its_bank_are_constants_and_stand_in_a_chain` |
| The latency is no band's | Section 8.6 | `the_latency_spans_the_bands_group_delays` |
| The practical tail is a sum of sections, a bound past one | At three sections 238,235 frames stated and 102,926 measured | `tail:` |
| A band is `svf` of its words with contraction off, but for a zero's sign | With fused arithmetic 90,056 of 126,976 values differ at two sections in `float`, by at most 2.09e-07 (`bank/out/contracted-host.txt`) | `a_band_is_svf_of_the_same_words` |
| A reading lags by its band's delay | 3,318 frames at the 20 Hz band's centre at one section, and up to 10,059 across its pass band at three (`latency:`), which no time weighting removes | `f_and_s_rise_and_decay_as_an_exponential_does` |
| A time constant has a longest | 1,048,576 frames in `float`, 21.8 s at 48 kHz, where the reading is 0.0390 dB low | `a_long_time_constant_in_float_is_right_to_its_bound` |
| A level under the smallest normal value reads 0 | Where a thread does not flush, 4 of 6,004 results of a level falling through it depend on the split; where it flushes, none | `where_nothing_flushes_a_level_under_the_smallest_normal_depends_on_the_split` |
| An input that is not a number stays in the reading until a reset | | `an_input_that_is_not_a_number_stays_in_the_reading_until_a_reset` |

## 11. Fixed point

Nothing of the sketch is in fixed point but the holder, which moves samples and passes in every
format. What is here is what the first look found and the order the work takes. As `delay_line`'s,
`feedback_delay`'s and `svf`'s were, each part is written after a model of its own, whose numbers the
maintainer reads first.

The headroom, first, of a design at rest: the most a node reaches under any input within full scale,
in full scales, the largest over the layouts run (`model/out/q8_headroom.txt`):

| | LR4 | LR8 |
|---|---|---|
| A band's port, 2 to 10 bands, crossovers an octave apart | 3.58 | 4.86 |
| The same, a third of an octave apart from 22.4 Hz | 4.93 | 7.00 |
| A sixth of an octave apart | 5.63 | 8.25 |
| The bands' sum, ten bands | 10.01 | 13.93 |
| A state of a two-way split, a corner of 10 kHz or under | 1.325 | 1.905 |
| A state of a two-way split, a corner of 23 kHz | 17.301 | 21.878 |
| The largest state of a tree, three bands between 40 Hz and 12 kHz | 3.28 | 4.77 |

None is a bound over every layout. Against `svf`'s fixed kernel, whose states saturate at 180 full
scales in q31 and 45 in q15 and whose joints at 64 and 16, the least margins are 7.8 times in q31 and
1.9 in q15, at a joint with crossovers a sixth of an octave apart.

A design that moves passes these. The most met under any input within full scale when one design takes
another's place, the largest over the moves of each row (the same file, E):

| What moves | A band's port: a step | Over 64 frames or 480 | The bands' sum: a step | Over 64 or 480 | At rest |
|---|---|---|---|---|---|
| 4 bands LR4, two octaves | 3.29 | 2.53 | 6.95 | 6.21 | 2.51, 6.18 |
| 4 bands LR8, two octaves | 4.81 | 3.33 | 9.40 | 8.15 | 3.28, 8.08 |
| 4 bands LR4, from 2,000 to 20,000 Hz down to 30 to 300 | 13.97 | 3.26 | 14.60 | 6.98 | 3.25, 6.44 |
| 4 bands LR8, the same | 24.99 | 4.54 | 26.54 | 9.40 | 4.37, 8.64 |
| 10 bands LR4, the same | 23.31 | 4.52 | 26.25 | 11.17 | 4.52, 9.98 |
| 10 bands LR8, the same | 40.49 | 6.32 | 45.25 | 15.73 | 6.32, 13.49 |

A joint reaches 35.70 in the last of these. So a step between distant designs can saturate a Q4.27
port and a q15 joint, which 64 frames of ramp did not in any row, and the page says to ramp there, the
default forms staying what they are in every format (MC38). It is a Limit of the fifth pull request, for
a step; over a ramp it is what was met and no bound.

What follows from it, by format:

- Q4.27 has 16 full scales at a port for a signal within 1.0, which hold at rest every port measured,
  the largest 8.25, and the sums of the table. This is what catedyn asks (MB24). A design set under a
  signal is another matter, below.
- q15 and q31 have one full scale at a port. The largest band's port at unity passes it in every layout
  run, 1.42 to 8.25 times, so on the worst input a band saturates with every stage at unity. So they do
  not compile, and from the fifth pull request the message says to convert to Q4.27 (section 5.5);
  whether they are built, and with what, is decided once the Q4.27 model is measured (MB66).
- From 14 bands of LR8 the sum of idle bands can pass 16 full scales in Q4.27, 16.44 there and 17.85 at
  16 bands, on the worst input catedyn's sketch tried. Such a shape is made, with a Limit (MC39, in
  catedyn's design, section 7).

Q4.27 comes first, and in it the static form: the crossover's sections on `svf`'s fixed kernel, its
designer in `float` counting the sums of magnitudes as `svf`'s does and refusing what the kernel
cannot hold, and `band_sum` exact and saturating once. Then the ramp, `g` moved in integers by the
law of `docs/design/svf.md` 10.7, after a model of its own. LR4 and LR8 alone: the one-pole has no
fixed kernel, and gets one with the orders that need it. The bank and the meter are the last pull
request, after theirs (MB67).

## 12. The harness, the C ABI and the pages

### 12.1 Requirements, batteries and what does not compile

| Header | Requirements | Prefix | Battery image |
|---|---|---|---|
| `bands.h`, `redesign.h` | `requirements/bands.sdoc`, `redesign.sdoc` | CAT-BANDS, CAT-REDESIGN | `catenae_tests_crossover` |
| `crossover_design.h`, `crossover.h` | `crossover_design.sdoc`, `crossover.sdoc` | CAT-CROSSOVER-DESIGN, CAT-CROSSOVER | `catenae_tests_crossover` |
| `band_sum.h` | `band_sum.sdoc` | CAT-BAND-SUM | `catenae_tests_crossover` |
| `each_band.h`, `multiband.h` | `each_band.sdoc`, `multiband.sdoc` | CAT-EACH-BAND, CAT-MULTIBAND | `catenae_tests_each_band` |
| `filter_bank_design.h`, `filter_bank.h`, `band_meter.h` | `filter_bank_design.sdoc`, `filter_bank.sdoc`, `band_meter.sdoc` | CAT-FILTER-BANK-DESIGN, CAT-FILTER-BANK, CAT-BAND-METER | `catenae_tests_filter_bank` |

The images are separate for the boards' sake: the sketch's crossover tests need two images on a board,
2,265,124 and 2,703,908 bytes of the M4F's 4 MB at `-O3`
(`crossover/out/tests-m4f-boundary-Release.txt`). The library's boards build at `-Os`, and the sweeps
over orders run on the hosts alone.

Each battery carries the sketch's tests, written again, and the Limits of section 10. A pin of a
crossover's, a bank's and a multiband's output is recorded as the other stages' are. The compile-fail
cases are the sketch's: 19 of the crossover's and the sum's, 33 of the holder's, 24 of the bank's and
the meter's, less what the library's own messages make one, and one for each fixed format refused:
q15, q31 and Q4.27 in the second and the seventh pull requests, and Q4.27's case goes in the one that builds
it, where the other two take their new words (MB66, section 5.5).

`tests/consumer/` gets one test with the holder: a stage of the namespace `outside` in a band of a
`multiband`, which proves that a holder takes a stage from another library, as catedyn's will be.

### 12.2 The ratchet, the probes and the link gate

Rows, each at the ratchet's 1,000 buffers of 64 frames, and in a chain, where the two forms compare
(section 5.7):

| Program | Rows |
|---|---|
| `bench/icount/crossover_main.cpp` | The static form, and the moving one at rest and ramping: 2, 4 and 5 bands LR4 and 3 LR8, stereo `float`; the moving one ramping alone, 3 bands LR4 and 2 LR8; the band sum behind one |
| `bench/icount/multiband_main.cpp` | `each_band` of 4 and 8 gains; a multiband of 3 and 5 bands of gains |
| `bench/icount/filter_bank_main.cpp` | 10 octave and 31 third-octave bands, one and three sections; the moving form at rest and ramping, 10 bands of one section and 31 of three, mono; the meter over them |
| `bench/icount/design_main.cpp` | `callmax_design_crossover`, `callmax_design_filter_bank` |

Five bands LR4 and three LR8 are there because they are where a ramp costs most on the host, 2.23 and
2.25 times its rest, and three LR4 and two LR8 because they are on the M55, 2.22 and 2.34
(`bench/out/tables.txt`, section 3). Hexagon's first figures are the first Bench run's.

Probe sets: `crossover`, a static one from a table and a moving one made on the target; `multiband`;
and `filter_bank`, the 31-band analyzer and a moving bank from a table. Each has its link-stage gate, as
`link_gate.CrossoverImageHasNoSoftwareDouble`; the first is the one the sketch's designer failed
(section 4). Bytes in the sketch, `.text` over the image that holds no stage, at `-Os`
(`bench/out/tables.txt`, section 7):

| | M4, no FPU | M4F | M33 | M55 |
|---|---|---|---|---|
| A static crossover of 4 LR4 bands from a table | 1,472 | 1,536 | 1,560 | 1,700 |
| The same made on the target | 13,312 | 11,008 | 10,908 | 10,120 |
| A static multiband of 4 gains from a table | 3,136 | 2,688 | 2,684 | 2,924 |
| The 31-band bank of 3 sections from a table | 768 | 384 | 396 | 408 |
| The same in the moving form | 2,624 | 1,664 | 1,632 | 1,644 |

Of the second row the C library's part is 55, 48, 47 and 42 % (the same, section 8, row j).

### 12.3 The C ABI, the examples, the notebooks and the pages

No new kind of row is needed. A crossover, a multiband and a bank held by value are `X` rows with an
`M` row that makes them from numbers and `P` rows for what is set between calls; a bank that views is
a `D` row, a design made into the caller's table; and the meter is read by an `R` row, as
`capi/meters.cpp` reads its own.

| | The first run | The second |
|---|---|---|
| Example | `examples/three_bands.h` and `.cpp`: a multiband of three gains with a dry gain inside each band, its crossovers moved by a host between calls | `examples/third_octaves.h` and `.cpp`: the 31-band analyzer in a `tap`, F and S |
| C ABI section | `capi/three_bands.cpp` | `capi/third_octaves.cpp` |
| Notebook | `notebooks/three_bands.ipynb`: the bands and their flat sum, orders side by side, the click against the ramp, the dry path's null and the way that works | `notebooks/third_octaves.ipynb`: the bands on the standard centres, noise and tones read, the ballistics |
| Guide page | Splitting into bands, after A filter an LFO sweeps | A real-time analyzer, after the meters' page |

The pages are written by D53's rule, each in the change that brings its code. The first stands before A
key, the second between Loudness and true peak and Test signals. A band's stages there
are catenae's own.

The analyzer's example is at 48 kHz, as the library's examples are, and its chain is the same type at
44.1 kHz, where the designer holds the last edge. The C ABI's maker takes the rate and returns the
designer's status, and the notebook draws the 20 kHz band at both rates and says how low it reads.

`docs/contracts/chain.md`, `control.md` and `mailbox.md` get the holder in their tables of holders; the
glossary gets rows for *band*, *crossover*, *band centre*, *nominal label*, *redesign*, *band sum*,
*multiband*, *filter bank*, *band meter*, *fit* and *time weighting*, each in the pull request that
brings the word, and *holder*'s row names `each_band` (MB21). Three words take a second sense: *split*,
a crossover's two-way split; *edge*, a band's -3 dB frequency; and *analyzer*, beside which stands the
*real-time analyzer*, a `band_meter` in a `tap`. The umbrella header names every new header;
`catenae/stage.h` brings none of them.

### 12.4 The files the work touches besides

| Pull request | Files |
|---|---|
| 1 | `tests/CMakeLists.txt`, `wscript`, the umbrella; `docs/assumptions.md`, for the author's promise of section 7.6; `bench/baselines.json` if a row of `svf` moves within its tolerance |
| 2 | `CMakeLists.txt` and `wscript` for the designer; `tools/tablegen/` and its check; `bench/CMakeLists.txt`, `bench/baselines.json`, `bench/ceilings.json` and `workshop.toml`'s `[ceilings]` |
| 3 | `docs/contracts/outside.md` and `requirements/outside.sdoc`, which say the outside project has two stages; `requirements/mailbox.sdoc` and `table_view.sdoc`, for the holder's view; the bench's three files and `workshop.toml` again |
| 4 | `capi/exports.txt`, the manifest, `capi/CMakeLists.txt`, `notebooks/catenae_py.py`, `examples/CMakeLists.txt`, `guide/src/SUMMARY.md` |
| 5, 6, 9 | The bench's records, and the C ABI's and the notebook's where a page shows the new form |
| 7 | As the second; `docs/assumptions.md`, for when a table a bank views is written (section 8.2); `docs/contracts/mailbox.md` and `requirements/mailbox.sdoc`, for a table that crosses whole |
| 8 | As the fourth, with the bench's; `include/catenae/tap.h`, `requirements/tap.sdoc`, `table_view.sdoc` and `mailbox.sdoc`, and `docs/contracts/analyzer.md` and `mailbox.md`, for `holds_view` of a `tap` (MB69) |

No code is carried, so `NOTICE.md` is unchanged.

## 13. What this decision rewords

Each row keeps its words until the pull request that changes the header or the page it describes.

| Where | What it says today | What it becomes |
|---|---|---|
| `docs/design/breakout.md`, E12 (section 1) | "No band split is asked of catenae. A split is a composition of sections catenae has, and catedyn ships it with its multiband compressor." | Amended by this decision: the crossover, the filter bank, the holder of bands and the meter are catenae's; the multiband compressor is catedyn's (MB1). A plan already carried out keeps its text, with a sentence that names the decision. |
| The same, section 2's rule 6, L9, F13, Q12's row and section 8's row 4 | "A band split made of catenae's sections is one (E12)"; L9 "withdrawn (E12)"; "by E12 the question waits" | The same sentence at each; and at F13, that the question waits for the ducker's design |
| The same, E34 | The order gate, broadcast chain, ducker, multiband compressor | The multiband compressor comes forward, after the holder lands (MB19) |
| `docs/audits/2026-12-16-breakout-plan.md` and its response | The question E12 answered | Unchanged: they are the record |
| `PLAN.md`, D66 | "No band split is asked of catenae, and whether `parallel` carries a key waits for the multiband compressor's design" | The first half by this decision; the second waits for the ducker's design in place of the multiband compressor's, which takes no key (MB15) |
| `PLAN.md`, D54 | "A stage's own configuration is at most 512 bytes; anything larger is a table held by view. A chain holds its stages' configurations in a plain aggregate and is exempt from the size" | "A single stage's own configuration is at most 512 bytes; anything larger is a table held by view. What holds stages (a chain, `oversample`, `planar_section`, the holder of bands, `parallel`, and `steady`, `named` or a `feedback_delay` around one of these) holds their configurations in a plain aggregate and is exempt from the size, each stage in it being held to the 512 bytes", its last clause as it is (MB20) |
| `PLAN.md` 3.3, the bullet on D54 | "unless it is a chain" | "unless it holds stages" |
| `requirements/stage.sdoc`, CAT-STAGE-007 | "unless ``is_chain<T>`` says it is a chain, at most ``max_configuration_bytes`` (512) bytes: 512 compiles, 516 does not" | "unless ``is_size_exempt<T>`` is true, at most ``max_configuration_bytes`` (512) bytes: 512 compiles, 516 does not. It is true of a chain, ``oversample``, ``planar_section`` and ``parallel``, and of a ``steady``, a ``named`` or a ``feedback_delay`` when it is true of the stage they hold, or of the loop stage. Each stage such a type holds is held to the 512 bytes itself, wherever it is held." `each_band` joins the list with its header. |
| `include/catenae/stage_traits.h`, `fwd.h`, `parallel.h`, `steady.h`, `named.h`, `feedback_delay.h`; `requirements/chain.sdoc`, `named.sdoc`, `feedback_delay.sdoc`; the glossary's configuration | The exemption is a chain's | As the sketch's patch has them |
| CAT-CONTROL-008 and CAT-CONTROL-012 | The holders that refuse a control; what a key is | Unchanged until the ducker's design (MB15). The holder's own refusals are requirements of its own. |
| CAT-CONTROL-016, CAT-CHAIN-030, CAT-CHAIN-031, CAT-MAILBOX-004 and CAT-TABLE-VIEW-003 | The holders that refuse a key; `backing_sizes()`; the holders of a backing; what holds a view, in the last two | Each names `each_band`, in the third pull request: it refuses a key, carries a backing and says its sizes, and holds a view when a band does |
| `docs/contracts/control.md`, "Where a control may enter"; `docs/contracts/chain.md`, on backings; `docs/contracts/mailbox.md`, on views | Tables and sentences that name each holder | `each_band` named in each: refuses a control and a key, carries a backing, holds a view when a band does |
| CAT-MAILBOX-004 and CAT-TABLE-VIEW-003; `docs/contracts/mailbox.md`, on views; `docs/contracts/analyzer.md` | A chain, `steady<>` and `parallel<>` hold a view when a stage does; nothing of a `tap`; the analyzer's page does not say it | A bank's two designs, the bank and the meter's design and meter hold a view where the table is past 512 bytes, in the seventh and eighth pull requests; and a `tap` when its analyzer does, in the eighth, which the analyzer's page says (MB69) |
| `docs/contracts/mailbox.md`, "A table design", and the same paragraph of `PLAN.md` 6.3 | "a mailbox cannot carry the table itself. It is replaced while the audio thread runs only with an acknowledgement" | A second way beside it, in the seventh pull request: a table that owns its words, as `filter_bank_table` does, crosses by value, and the audio thread copies it into the storage its design views and calls `set_design()`, between calls. No acknowledgement is needed, since the control thread never writes what the bank views (MB59). |
| `PLAN.md` section 10 | No row | CQ's, and C9's row says that it waits for CQ and for catedyn's first pull request on the holder (MB17, MB23) |
| `PLAN.md` section 13 | The deferred designs | With these: a linear-phase crossover (MB22), a multirate analyzer (MB12), the vocoder (MB13), the graphic equaliser (MB14), and a key into a band, one in the bands' own layout, with the ducker (MB15) |
| `CLAUDE.md` | "No band split is asked of catenae", and the roadmap's order | A paragraph on CQ that says what amends them |
| `docs/design/breakout_names.md` | Its table excuses the files that name the dynamics, and its search finds `taps.md` and `schroeder.md` today | A row for each of the two and for this document, in the first pull request |
| catedyn's `PLAN.md`, Y11 and section 8 | The multiband compressor fourth | catedyn's own change, by its own decision (MB19).  |

## 14. What awaits the maintainer

The revision raised two choices that no answer covers, and one count he asked for is in for him to read.

| Row | Chosen | The alternative | What was measured |
|---|---|---|---|
| MB72 | **A moving bank notices a design by comparing three words a section with the state's copy, every call.** A table written again without `set_design()`, which section 8.2 asks for, is then ramped to all the same, and its reported latency, tails and residue are the old design's until `set_design()` is called. One table on the audio thread, filled from the mailbox between calls, serves a bank that moves | One 64-bit word in the design, hashed by its maker, 8 bytes. It does not see a table written again under a design that was not made again, whose new words would run at once with no ramp, and a table written and then set is noticed as here | At 31 mono bands of three sections 1,223 instructions a call on the host and 1,425 on the M4F in a chain (section 8.4); the comparison counted alone is 1,223 and 1,504, against 12 and 20 for the word (`bank/out/cost-host.txt`, `cost-m4f.txt`). Of a call, in a chain, at most 2.40 % at 64 frames, 16.73 % at eight and 70.88 % at one |
| MB73 | **The held edge is every band's that is read by its edges, wherever it stands in the list.** His answer says the last band (MB57). A list of the caller's own may then have two held, and a sharp band whose centre is at or past 0.49 is refused though its own edges fit | The last band's alone, any other whose edge passes 0.49 being refused as it was before; and a sharp band past 0.49 made where the list puts it | With the standard lists the two are one: only the last band is held, at 44.1 kHz, and none at 48 (section 8.5). Of a list of four whose second and third both pass, both are held (`held_edges_in/*.any_band_by_its_edges_is_held_and_none_whose_centre_is_past_the_edge`) |

**The count he asked for** (MB42). He chose a resting loop that a compiler may copy on the host's figure
and asked that the five keys be counted before it is settled. In a chain the copy costs nothing on any
of them. Called bare it saves 5.5 % at most on the host, and on the M4F a constant design costs 40.2 %
more at four bands of LR4 and 50.6 % at three of LR8, and on the M55 a hidden one 19.8 % more at two of LR4
(section 5.7). The design stands on his choice; this is what it was to wait for.

The sketch's `bank/README.md` also names an addition that no answer asks for and that is not built:
`held_band(spec)`, the first band held, beside `refused_band(spec)`. It can come later and break nothing.

## 15. Pull requests

CQ's row in `PLAN.md` lists them, in two runs (MB16). Each has its requirements, its battery, its
compile-fail cases, its rows and probes and its glossary rows. Each is green on every leg.

The first run, the crossover and the holder:

1. **The seam.** The kernel's advance apart from its mix, with `svf` over it and no bit moving; the
   tangent and the Butterworth Qs shared, each in its own type; `bands.h` and `redesign.h`, the labels
   read against the standard; the size rule, D54, 3.3 and CAT-STAGE-007 in their new words; and
   this decision's row and CQ's.
2. **The crossover and the band sum** in `float` and `double`, LR4 and LR8, both forms, the static one
   the moving one's oracle, every other order and every fixed format refused (sections 5.2 and 5.5), its
   section counted inlined and not at `MinSizeRel` (section 5.7); and the table generator, its first
   output and its check (section 5.5). E12's sentence and its repetitions are reworded here, where the
   crossover lands.
3. **The holder and the multiband**, with the consumer project's test. From here catedyn's own
   design can be built (MB19), and C9 waits for its first pull request (MB23).
4. **The pages.** The example, the C ABI's section, the notebook and the guide's page.
5. **Fixed point**, after its model and the maintainer's reading of it: Q4.27, the static form and then
   the ramp; from here q15's and q31's message says to convert to Q4.27. They are decided on the same
   reading (MB66).
6. **The remaining orders**, with the one-pole section: orders 1 to 16, their Limits, and the page's
   paragraph on them. catedyn's even orders but 4 and 8 come from here.

The second run, the bank and the meter:

7. **The filter bank** in `float` and `double`, both forms, the static one the moving one's oracle as
   the crossover's is, every fixed format refused, and the generator's second output.
8. **The band meter**, with the analyzer's example, its C ABI section, its notebook and its page, and
   `holds_view` of a `tap`.
9. **Fixed point**, after its model and his reading of it, which decides whether the bank's message may name
   Q4.27 (section 8.5).

The two runs share the first pull request alone. The first is taken first, since catedyn and C9 wait on
the third. After the ninth come the vocoder's design, then the graphic equaliser's.

## 16. What would stop the work

- A bit of `svf`'s, `biquad`'s or any stage's that moves in the first pull request, or an `svf` row
  that rises past the ratchet's tolerance on any key with the kernel split. MB39 then goes back to him,
  since the way left is the advance copied beside `svf_frame` and `svf` as it is.
- The nominal labels found to differ from the standard's when it is read. The list changes before it
  lands, and nothing is built on one that has not been read.
- A moving form at rest not its static form bit for bit, or a ramp's frame not the static form of its
  words, on any leg, all of which build with contraction off. The two forms are then two filters, and
  the static one is no oracle.
- A moving form at rest costing more than 3 % over the static form at 64 frames in a chain on any key.
  The sketch's most is 2.33 % for the crossover, in a multiband on the M33, and 2.40 % for the bank.
  Hexagon has no figure, and its first Bench run is where this can fail.
- A crossover's ramp above 2.34 times its rest at a shape that has a row, on Hexagon or on a compiler
  not counted here. The loop was left on the figures of section 5.7 (MB43), so the count goes to him
  before the pull request lands.
- A `float` image of a designer that links software `double` on a Cortex-M leg.
- catedyn's design finding that the holder must carry a control from the start, which would reopen
  MB15 and CAT-CONTROL-008: it goes to him, and the third pull request waits.
- `each_band` not nested parallels bit for bit.
- The fixed-point model finding a layout whose nodes pass the kernel's limits in Q4.27, at rest or as
  a design is set, which the designer would have to refuse: the numbers go to him first. A port that
  saturates on a step is section 11's, known.
- A claim in force found on what is built here. None is known, and no search was made.

## 17. What this design has not done

- It has not been audited, and section 14's two choices have not been put to the maintainer.
- Nothing was built or counted for Hexagon.
- No standard and no paper was read against its text (section 2.2). No class is claimed.
- Nothing of the crossover, the band sum, the bank or the meter is in fixed point. The headroom of
  section 11 is `double` arithmetic over the layouts run; rounding, saturation and the ramp in
  integers are not modelled.
- The split of the library's own `svf_frame`, and `svf`'s rows over it, were not built.
- Costs are in `float`. `double` was counted at one shape of the crossover, on the host and the M4F
  (`crossover/out/per-frame-host.txt`, `per-frame-m4f.txt`). Nothing was counted with clang on a
  board, and no instruction count is a count of cycles.
- The crossover was not counted with its section inlined at `MinSizeRel`, nor were the moving forms
  counted there at all.
- The sketch was not built with MSVC or AppleClang, or through waf. The holder's sources were compiled
  at C++20 and 23, syntax alone, and nothing else's were. The holder's and the bank's tests ran under
  g++'s address and undefined sanitizers (`holder/out/sanitized.txt`, `bank/out/sanitized.txt`), and the
  others' under none. The crossover's tests ran on the host, the M4F and the M55, and not on the M33 or
  the M4 without an FPU, where its rows alone ran.
- catenae's battery over the size rule's patch ran with g++ alone, and catedyn's was not run over it.
- A multirate analyzer, a linear-phase crossover, the vocoder and the graphic equaliser were not
  sketched.
- The patent MB14 names was not read, and none was searched for.
