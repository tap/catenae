<!-- Copyright 2026 Timothy Place -->

# The dynamics in a library of their own: the plan

**Status: of 2026-12-16, audited that day, revised by the maintainer's thirteen choices of the
audit's record (section 1, E10 to E22) and then by his answers to its own questions (E23 to
E34). Section 1 is decided, and no question is open. On 2026-12-17, the proof whole, he decided
that the stages leave (E36), and sent the gate's findings in the carried code to catedyn (E37).**
It plans CB (`PLAN.md` section 10):
`compressor`, `limiter`, `expander` and `agc`, with `detect` and everything of theirs, leaving
catenae for `tap/catedyn`. The work has two purposes, the maintainer's: a catenae that is more
focused, and a proof that a library outside catenae can be written on its contracts. Section 2 is the statement that draws the line, section 3 applies it
to every component the dynamics touch, section 4 says what the spikes and the audit found a
library outside needs, section 5 is the pull requests and section 6 what shows the work is done.
Section 7 is what was open and where each answer is, section 8 catedyn's roadmap and section 9
what this plan has not done. Where this document and `PLAN.md` disagree, `PLAN.md` is
right.

It is written over `main` at `893ec57` with the seam applied. Each number comes from
`docs/sketches/breakout/`, throwaway evidence whose `README.md` gives every command in full, or
from the command beside it. In this document (`lift`) and (`carry`) are that sketch's two
scripts, (`checks` *section*) is a section of `docs/sketches/breakout/audit/checks.sh`, and *the
dynamics* are the four stages and what is theirs alone. The audit is
`docs/audits/2026-12-16-breakout-plan.md`, and `2026-12-16-breakout-plan-response.md` beside it
says what was done here for each of its findings.

## 1. What is settled

The maintainer's choices of 2026-12-16 (`PLAN.md`, D66). E1 to E3 were made before the plan was
written. E4 is his answer to an assessment of its first draft: "Yes, and I would like the 4 you
mentioned to be put on its roadmap." The first revision read four more rows out of that sentence
(E5 to E8) and worded them as his; the audit found that they were the author's wording, and asked
of each he confirmed E4 alone. E5 to E8 are withdrawn, and E13, E16, E19 and E11 are what he
chose in their place. E9, that the plan is audited before its second pull request, is done. E10
to E22 are his choices of the audit's record, its Q13 to Q25 in that order, twelve as recommended.
E23 to E34 are his answers to this plan's own questions (section 7), asked of him one by one the
same day. Nine are as recommended. E26, E28 and E34 are his own choices over the recommendation,
each made after he asked what the other ways cost. E36 and E37 are his decision after the proof
(5.2) of 2026-12-17, each as recommended.

| | |
|---|---|
| E1 | catedyn starts fresh: no history is carried, and its `NOTICE.md` names the commit of catenae each file came from. |
| E2 | Its namespace is `catedyn::`. A trait of catenae's is specialised in plain `namespace catenae`, as any author outside does. |
| E3 | What the dynamics reached for in `catenae::detail` is made public in catenae: the seam. |
| E4 | **catedyn is to grow.** It is the home of the dynamics that are not yet written, and four are on its roadmap: a noise gate, a multiband compressor, a ducker and a broadcast chain (section 8). This is what justifies a library of its own. |
| E10 | **What his sentence meant.** "The 4" were those four stages, and "Yes" agreed to the assessment's four changes in substance (the proof apart from the removal, the tooling no product, a client for the key in catenae, a stage written new). Their wording is E13, E16, E19 and E11. |
| E11 | **The stage written new is the gate, by a design of its own, and a composition is tested beside it.** The gate stays the roadmap's first and is said to be what it is: `expander`'s sibling, whose one new behaviour is hysteresis. It gets catedyn's first design, audit and decision, after the seed. And the seed's battery composes a compressor of two bands from catenae's holders and catedyn's stages, as a test. |
| E12 | **No band split is asked of catenae.** A split is a composition of sections catenae has, and catedyn ships it with its multiband compressor. Whether `parallel` carries a key is raised with D65 when that stage's design needs a keyed band, and not before. *Amended on 2026-12-28 by D76, Bands (`docs/design/multiband.md`): the crossover, the filter bank, the holder of bands and the meter are catenae's, and the multiband compressor is catedyn's, a chain it ships on catenae's holder. It takes no key, so a key into a band waits for the ducker's design.* |
| E13 | **The decision after the proof is a way out, not a fork.** The stages are expected to leave. The decision exists to stop the removal if the proof fails; then catedyn keeps only what composes catenae's public stages and gives up its copies. |
| E14 | **`tap/catedyn` stays.** The alternative, a second library inside catenae's tree, is not weighed again; this plan says what the repository buys and costs (1.1). |
| E15 | **The check level reaches a library outside by a public word.** catenae publishes the level's word as the macro `CATENAE_CHECKS_NAMESPACE`; a library outside opens its namespace through a macro of its own that spells that word into an inline namespace, as catenae does, so an object of one level does not link into an image of the other. |
| E16 | **The workshop takes a second tree.** catenae's source checks and its ratchet read a tree's names from a small file at the tree's root, by one pull request in catenae before the seed. They stay catenae's workshop, promised to no one. The ceilings, the C ABI's manifest and the notebooks' bridge wait until after the decision. |
| E17 | **The test support is offered, provisionally.** A target for the generic harness, the check trap and the instruments; the function that makes a test image on each leg; the flags' targets; the compile-fail and link cases as functions. Each is public and provisional, outside C9's freeze, having had one consumer. The fixtures stay catenae's. |
| E18 | **D66 names what it amends**, and each row and section it amends keeps its words until the removal's pull request. It says once that the stages leave by his decision after the proof. |
| E19 | **The key's last part is split, and catenae's half is done now.** catenae's: the generic harness's checks of a key, a keyed example with its battery, page and notebook, the C ABI's eighth kind of row, the probe set `key`. catedyn's: ducking, the de-esser, and Leveling in the `detect` form. catenae's half is taken up ahead of the MIDI queue. |
| E20 | **catenae's copy is the source while there are two.** Until the removal, catedyn's copy of the carried files is a script's output from catenae at the pin, made again when the pin moves and never edited by hand. A fix is made in catenae. |
| E21 | **The same cost is measured exactly, in one job.** catedyn's Bench builds catenae's rows at the pin and its own with one toolchain and compares counts and checksums exactly. |
| E22 | **The line's second test, and the four together.** "A stage that measures a level, of its input or of a key, computes a gain from that level and applies it belongs outside." `limiter` and `agc` leave with `compressor` and `expander`, his recorded choice where the two tests disagree. |
| E23 | **The seam's spellings stand**: `one_q7_24` and `one_q4_27`, `ieee_fields<S>` with `bits`, `exponent` and `magnitude`, `held_t`, and the headers `catenae/shift.h`, `log_domain.h` and `ieee_fields.h`. |
| E24 | **The statement of the line** is section 2's, in its words, recorded in D66. The charter (`PLAN.md` section 2) keeps its own words. |
| E25 | **catenae names no outside library**: section 2's rule 7, in its words. |
| E26 | **catedyn builds against a checkout of catenae, at a pin.** No submodule and no `FetchContent`. The checkout is found beside catedyn (`../catenae`) or named by a cache variable; where the including project already has catenae's target, that one is used and no other is looked for; the commit is one file in catedyn, and configure stops when the checkout is not at it, with one option that turns the check off for work on both and for the nightly. A script fetches catenae at the pin, as catenae's own fetch CMSIS-DSP and Hexagon's toolchain. His own choice: the recommendation was `FetchContent` beside the checkout, and a submodule was weighed (D3 speaks of DspTap and SampleRateTap, and forbids catedyn nothing). One root then serves the library, CB2's functions and CB4's tools (F10). |
| E27 | **Two guides.** catedyn's has Dynamics, Leveling and keyed dynamics, and opens by pointing at catenae's for the contracts. catenae's Fixed point example and page are rewritten around what stays, in CB9. |
| E28 | **The requirements are `CDY-`, their numbers kept while the script runs and closed up once at the removal.** `CAT-COMPRESSOR-013` is `CDY-COMPRESSOR-013` by a rule of the carry script. When the script is retired the gaps are closed by hand, once, and `NOTICE.md` lists each identifier that moved. Today that is one gap: there is no `CAT-AGC-031`, so `AGC-032` to `070` each move down by one. A carried test that cites a requirement of catenae's that stays keeps its `CAT-` citation. His own choice over numbers kept for good. |
| E29 | **The proof comes before C9's freeze, whole**: the seam and CB2 add to the public surface, and the proof is the test of that surface. What CB2 offers for tests is outside the freeze (E17). The removal may fall either side. |
| E30 | **catenae's CI does not build catedyn.** catedyn's nightly builds against catenae's `main` beside its pin and reports; a break found there is raised in catenae. |
| E31 | **catedyn's own files and rules.** Its own `CLAUDE.md`, `PLAN.md` (section 8 its roadmap), `.clang-format`, `.clang-tidy` and workflows; CMake alone until waf is asked for; the legs of section 6, all of them from the seed. Its `PLAN.md` adopts catenae's rules by name or says which it does not. |
| E32 | **catedyn's `main` is seeded with two files**, by his permission for that one push: `README.md` and `NOTICE.md` alone, commit `ca412f1` of `tap/catedyn`, its default branch. Everything after it arrives by pull request. |
| E33 | **The licence is as catenae's**: none chosen, no identifier, no licence file. |
| E34 | **The roadmap's order**: the gate, then the broadcast chain, then the ducker, then the multiband compressor (section 8). His own choice over the ducker second. *Amended on 2026-12-28 by D76: the multiband compressor comes forward, ahead of the ducker, after catenae's holder of bands lands.* |
| E35 | **catenae's keyed example is a ring modulator**, his choice of 2026-12-16 once CB2 was written, from two of his own suggestions. The example D65's fourth part wrote in catenae, a voice-over ducking music with a de-esser, is built on `compressor`, so it leaves with the stages, as E19 already sent ducking, the de-esser and Leveling in the `detect` form. In its place a stage of the reader's own (`examples/ring_modulator.h`) multiplies its input by its key, frame by frame, a mono key across a stereo input: frame-synchronous, of ratio 1 and of no latency, so it meets the key's rule (`key.md` K9) as it stands, and it shows a key that is not a level. It carries what the ducking example carries in catenae: the C ABI's eighth kind of row, the notebook, the probe set `key` and the guide's page A key. His other suggestion, a cross-synthesis or convolution of the two signals' spectra, is not taken up here: a stage of transforms is segmented, and the traits refuse a key at an input group above 1 (`key.md` 3.4), so it waits for a design of its own that hands a key to a segmented stage a group at a time, outside this work. |
| E36 | **The stages leave.** The proof is whole (5.1): the seam, the consumer's project, the key's client, the seed, the rows equal to the instruction and the checksum on six keys, and the gate written outside with no name of `catenae::detail`. The removal (5.3) goes ahead: CB7, CB8, then CB9. |
| E37 | **The carried code's findings are catedyn's to mend, after the removal.** F14, F15 and the question 4.3 adds, the fixed-point attack's first step, move to catedyn's plan as its own, and are mended there once CB9 makes its copy the source. Until then E20 holds: catenae's copy is not changed for them, and catedyn's is the script's output. |

E3 is written, on this branch, and is the first of section 5's pull requests. Over `893ec57` the
dynamics name twelve things of `detail` (`lift --list`); eleven are now public and the twelfth,
`converter`, stays private, its two callers moved to `convert<From, To, Ch>::value`, which was
public already. With that they build outside catenae naming none (`lift --public`: "seam: none").
The names that changed chose their public spellings (`one_q7_24`, `one_q4_27`, `ieee_fields`'
`exponent` and `magnitude`, the headers `shift.h`, `log_domain.h` and `ieee_fields.h`): those
spellings are the change's, and E23 accepts them.

### 1.1 What the repository buys, and what it costs (E14)

Focus alone is small. The nine files of the dynamics are 3,452 of the 36,586 lines of `include/`
and `src/` that no generator writes, 7 of 103 public headers, 129 of 792 requirements and 2 of
24 test images (`checks focus`). A second library inside catenae's own tree, built as `trial/` is
and held to the public surface by `scripts/check_detail.py`, would prove the same surface with
none of the cost below, and the maintainer chose the repository over it.

What the repository buys: a roadmap of its own (section 8), which is E4's reason; a pin, so that
catedyn says which catenae it is built on and catenae may move without it; a version and a CI
budget of its own; and a catenae whose requirements, guide, C ABI and ratchet no longer carry a
subject that is one application of its stages. What it costs: catenae's tools taught a second
tree (E16, and again after the decision for the ceilings, the manifest and the bridge); two
copies for a time, kept in step by a script (E20); a second CI; and the removal's work inside
catenae (3.3). The audit's record has a reviewer's estimate of the CI (its note 44).

## 2. The line

The maintainer brought a note to this plan that draws the line by what a component is for, not
by how hard it is. In catenae's words it reads (E24):

> catenae provides the fundamental operations of audio signal processing and the means of
> composing them: what a portable, deterministic, real-time system is built from. A library of
> specialised processing builds on it, with stages, generators, analyzers and chains of its own.

The note's test for a borderline component is whether it would serve someone with no interest
in that library's subject. Applied to this tree it does not sort cleanly: a limiter and
a leveler serve nearly every output path, and it does not say why a loudness meter stays. So
there is a second test beside it (E22), and the line is a choice of where catenae stops, not a
fact about the components:

> A stage that measures a level, of its input or of a key, computes a gain from that level and
> applies it belongs outside.

It sorts the four stages one way, keyed or not, and the meters, the filters, the converters and
the generators the other. It leaves in catenae what treats a sample by its own value with no
level and no gain computer: `sanitize`, a soft clip, a saturating section. It sorts a spectral
gate outside; catenae's is an example (`examples/spectral_gate.h`) and may stay one. The
asynchronous converter's servo measures two clocks, not a level.

For `limiter` and `agc` the two tests disagree: an output path wants both whatever its subject,
and each is a level, a gain computer and a gain. By E22 they go, with the other two, because the
four share one kernel, one detector and one designer.

Seven rules follow. The first six are the note's; the seventh is this plan's (E25).

1. **Fundamental is not simple.** A transform, a filter, a change of rate, a measurement, a
   gain, a delay belong in catenae however hard they are to write, because every application
   uses them. A compressor is one application of several of them to one purpose, and belongs
   outside however short it is.
2. **A borderline component is asked the two questions above.** A clear answer to either
   places it; where they disagree the maintainer chooses, and the choice is recorded, as E22
   records `limiter`'s and `agc`'s.
3. **A library built on catenae is a library, not a mechanism.** There is no registration, no base
   class it must derive from and no header for extensions: it meets the public contracts.
   Whatever a stage needs of the contracts and cannot reach is a defect of catenae's public
   surface, mended there, in general terms, for any author. One thing the language asks of
   another namespace: catenae's `|` is found by argument-dependent lookup only for a type with
   a catenae type among its bases or arguments, so such a library writes
   `using catenae::operator|;` in its namespace (`checks adl`).
4. **Shared mathematics is not shared meaning.** catenae offers the smallest primitive that is
   general (a logarithm, a shift), not a detector with a general name. A meter and a dynamics
   stage's detector may compute alike and still be two things, each with its own contract and,
   in fixed point, its own rounding.
5. **A library built on catenae may write its own kernels.** Its public interface meets the contracts;
   how it gets its bits is its own.
6. **It may ship chains**, not stages alone: a composition is expertise, and belongs with the
   subject. A band split made of catenae's sections is one (E12). By D76 the crossover, the
   filter bank, the holder of bands and the meter are catenae's, and the multiband compressor on
   them is catedyn's.
7. **catenae needs no library built on it.** No header, test, example, requirement, guide page or
   record of catenae's needs one in order to build, pass or be read. Its prose may say that they
   exist, and the guide's About page lists the companion libraries. (Until D77 of 2026-12-31 this
   read *catenae names no outside library*, as E25 has it.)

What remains is catenae, not a core: it is whole without the dynamics.

The [Schroeder section proposal](schroeder.md) applies this distinction to phase.
The fixed filter and the lagged sums have uses across subjects. Choosing a phase
response from those measurements to control speech peaks belongs with the dynamics.

## 3. The line applied

Counts are of lines unless a row says otherwise, by `wc -l` over the files named.

### 3.1 Goes to catedyn

| Component | Where it is now | Size |
|---|---|---|
| The four stages, their designs and designer | `agc.h`, `agc_design.h`, `compressor.h`, `limiter.h`, `expander.h`, `dynamics_design.h`, `src/dynamics_design.cpp` | 2,854 |
| The detector's forms | `detect.h` | 362 |
| The kernel: the gain computers, the knee, the ballistics, a frame's level | `detail/dynamics_kernel.h` | 236 |
| Their batteries: two images of their own, `catenae_tests_agc` and `catenae_tests_detect`, and three files of the main image (`tests/CMakeLists.txt:127`) | `tests/test_agc*.cpp`, `test_dynamics*.cpp`, `test_detect.cpp`, `test_keyed_dynamics.cpp`, `detect_support.h`; the fixture `short_writer`, which `test_agc.cpp` alone uses | 6,443 |
| Their compile-fail cases | `tests/compile_fail/`: 28 named for them (`ls tests/compile_fail \| grep -cE '^(agc\|compressor\|limiter\|expander\|detect\|dynamics)_'`) and 4 more (`control_in_agc_weighting`, `control_in_detect_filter`, `key_in_agc_weighting`, `key_in_detect_filter`) | 32 cases |
| Their requirements | `requirements/agc.sdoc`, `compressor.sdoc`, `limiter.sdoc`, `expander.sdoc`, `dynamics_design.sdoc`, `detect.sdoc` | 129 requirements (`checks focus`) |
| The examples and their tables | `examples/dynamics.cpp`, `dynamics_tables.h`, `leveling.cpp`, `leveling.h`, `leveling_tables.h`; `wscript:276` and `283` | 5 files |
| The guide's pages, figures and notebooks | `guide/src/dynamics.md`, `leveling.md`, their lines of `SUMMARY.md`, the figures under `guide/src/figures/dynamics/` and `leveling/`, and their part of `library_map.svg`; `notebooks/dynamics.ipynb`, `leveling.ipynb` | 2 and 2 |
| The C ABI's sections | `capi/dynamics.cpp`, `capi/leveling.cpp`, their rows of `capi/catenae_manifest.h` and the exports of those rows in `capi/exports.txt` | 2 files |
| The harness's rows | `bench/icount/agc_main.cpp`, `dynamics_main.cpp`, `dynamics_design_main.cpp`: 29 rows of `bench/baselines.json` on each QEMU key and 21 on the host, which has no `callmax_` row (`checks ratchet`) | 29 rows |
| The probe sets `dynamics`, `agc`, `agc_fixed` and their link gates, and the dynamics' half of `dynamics_fixed` (below); their entries in `workshop.toml`'s `[ceilings.probes]` (`scripts/ceilings.py:69` to `77` before CB7) | `bench/probe/` | 3 sets and a half |
| The glossary's seven rows (leveler, weighting, detector, envelope, gate, gain asked for, carry) | `docs/contracts/glossary.md:67` to `73` | 7 rows |
| The assumption AOU-016, which is `agc`'s | `docs/assumptions.md` | 1 |
| The keyed dynamics' example, written in catenae by D65's fourth part: a voice-over ducking music, with a de-esser (`examples/ducking.h`, `ducking.cpp`, `capi/ducking.cpp` and its rows of the manifest and the exports, `notebooks/ducking.ipynb`, the duck's table checked in `tests/test_detect.cpp`), and its page, Ducking and de-essing (`guide/src/ducking.md`), since CB3 made the page A key the ring modulator's | `examples/`, `capi/`, `notebooks/`, `guide/src/` | E19, E35 |

`detect` is here by both tests: its four forms name what a *dynamics stage* takes its level of,
and nothing else in catenae uses one. The kernel is here by rules 4 and 5: its one-pole step and
its rise and fall are the ballistics of Giannoulis, Massberg and Reiss in a log domain, with a
hold that is the expander's, not an envelope follower a meter could use.

The probe set `dynamics_fixed` is not the dynamics' alone: it is also where fixed-point `gain`
and `mix` are measured and held to no software double (`workshop.toml`'s `[ceilings.probes]`, its calls
`gain_q31` and `mix_q31`). It is split as L7 splits the designers': catenae keeps a set with
those two calls, measured again at the removal, and catedyn takes the rest.

### 3.2 Stays in catenae

| Component | Why |
|---|---|
| The integer log domain (`log_domain.h`), the shifts, the two checks, `ieee_fields`, `held_t` | General arithmetic and the means of writing a stage. Rule 3 made them public. After the removal `exp2_q31` keeps a caller (`octaves_to_frequency.h`) and `apply_q4_27` one (`gain.h`); `log2_q7_24`, `exp2_q4_27` and the two ones have none in catenae (`checks clients`) and are held by their own tests and their stated accuracy (CAT-LOG-DOMAIN-006 and 007). |
| `peak_meter`, `rms_meter`, the PPM, true peak, loudness and K-weighting | Measurement. The leveler takes K-weighting as its weighting: catedyn uses it as any chain would. |
| `gain`, its ramps and its Q4.27 level | A fundamental transformation. |
| The key's contract (`key_port`, `key<Stage>(values)`, `has_key`, the chain's entry and refusals) and the control's | Composition. It is held by its fixtures (`tests/fixtures/catenae_fixtures/keyed.h`), by the 24 of its 26 compile-fail cases that stay (`ls tests/compile_fail/key_*.cpp \| wc -l`, less the two of 3.1), and, by E19, by the generic harness's checks of a key and a keyed example the battery runs. |
| `one_to_one`, `made`, `with`, `named` | The means of writing a stage. |

### 3.3 Borderline, and what the removal does inside catenae

| | Component | What is done |
|---|---|---|
| L1 | An envelope follower. The note names it as a thing that may be general. catenae has none: the dynamics' ballistics are their kernel's. | Nothing is promoted in this work. If catenae wants an `envelope` stage it is written for catenae with a contract of its own (rule 4), and catedyn is free not to use it (rule 5). |
| L2 | Fixed point. The guide's page has the dynamics' channel strip in q31 as its running example, its cost table is the rows `dynamics` and `dynamics_q31`, and it has a section "The dynamics need no libm". And the example is code: `examples/fixed_point.h:26` includes `dynamics_tables.h`, with `examples/fixed_point.cpp`, `capi/fixed_point.cpp`, `notebooks/fixed_point.ipynb` and `wscript:275`, and `tests/test_biquad_fixed.cpp:29` includes the example. | By rule 7 the example, its C ABI section, its notebook and its page are rewritten around a path that stays (unpack, the biquad, a gain, pack, and `octaves_to_frequency` for the log domain), the page by the guide's own process, in the removal's pull request, so that the test never breaks; the section on the dynamics goes to catedyn's guide. This is the removal's largest cost inside catenae. Q5. |
| L3 | `README.md`'s paragraph that lists the four stages, and `guide/src/about.md`. | Replaced by a sentence that the dynamics are catedyn's. Rule 7 allows the mention. |
| L4 | Tests of catenae's that use a compressor as a stand-in for "a stage with a designer": `tests/test_designs.cpp`, `test_one_to_one.cpp`, `test_control_holders.cpp`, `q31_traits.cpp`, `tests/capi/test_capi.cpp`. And `include/catenae/with.h:5`, whose example is a `compressor_spec`. | Each takes a stage that stays (`biquad`, `svf`) or a fixture; the dynamics' own rows of `test_designs.cpp` go with them. |
| L5 | Requirements and pages of catenae's that name the stages: CAT-STAGE-014 names `agc`, the one stage that holds another by its design; `requirements/control.sdoc` and `docs/contracts/control.md:107` name `agc`'s weighting and a detector's filter among what refuses a control or a key; `requirements/log_domain.sdoc:11`; AOU-007 names `agc`. | Each is reworded to the rule it states (a stage that holds another by value refuses what that stage may not take), with a fixture as its instance in catenae, and the dynamics' instance becomes a requirement of catedyn's. No requirement's meaning changes. |
| L6 | `docs/contracts/stage.md`'s examples that write `compressor<float, 2>::from_spec`. | They take a stage that stays. The glossary's seven rows are 3.1's. |
| L7 | The probes `designers` and `designers_fixed`, which link every designer in one image, and `dynamics_fixed` (3.1). | Split: catenae's keep catenae's, and their ceilings are measured again; catedyn has its own. |
| L8 | The key's client in catenae (E19). The keyed stages are the contract's only shipping clients, and they go, and the example D65's fourth part wrote is theirs. | An example of the reader's own, a ring modulator (E35): its input times its key, a mono key across a stereo input. Its battery runs the generic harness's checks of a key, and sees the key's silence in the held form as the fixtures do; ahead of it in the example's chain a stage with a latency shows `latency_before<T>()`, and a flush, its key silent, gives silence. It is an example, not a library stage, and no level is measured: a ducker is catedyn's (section 8). |

A band split, which the first revision listed here as L9, is withdrawn (E12). By D76 it is
catenae's after all: the crossover, the filter bank, the holder of bands and the meter are, and the
multiband compressor is catedyn's.

## 4. What a library outside needs: findings

The work is meant to find these. Each is a thing catenae does not yet offer an author outside,
with what showed it. They are of two kinds.

### 4.1 What any author outside needs

| | Finding | Shown by |
|---|---|---|
| F1 | **The seam.** Twelve names of `detail`. Mended (E3). | `lift --list`, `lift --public` |
| F2 | **The move builds by a script, and the script leaves things undone.** The nine library files, the two examples and the nine test files, rewritten by one script into namespace `catedyn` with every name of catenae's qualified (62 names, `names.txt`), build against a built checkout: the three images pass 87, 144 and 82 tests, and both examples print what catenae's print. The audit carried the 32 compile-fail cases the same way: each still fails, and 7 match their `// Expect:` only once `catenae:` reads `catedyn:`, the script rewriting a message and not the line that expects it. Its output is not yet the seed: the carried `detect.h` uses `CATENAE_ALWAYS_INLINE`, three carried files include `catenae/namespace.h`, the examples keep `CATENAE_EXAMPLES_` guards, each `@reqref{CAT-...}` is as it was, and `check_layout.py` has findings. E20 makes the script the seed's instrument, so each of these is mended in catenae first or by a rule of the script. | `carry`; the audit's record, 33 and 34 |
| F3 | **The check level does not reach an outside library's functions.** catenae spells the level into an inline namespace so that two levels never link (CAT-ABI-001). A function of `catedyn::` that takes and returns integers carries no word of catenae's in its name, so it is the same symbol at both levels, and an object built at `boundary` links into an image built at `audit` and runs unchecked. Five functions of the dynamics are of that kind: `narrow`, an audit check, at `detail/dynamics_kernel.h:143`, `149`, `165` and `172` and at `agc.h:414`. Members that take a `catenae::span`, and the fixed-point stages, are protected already by their arguments. Mended by E15. | `checks level`: "plain: an audit image over the boundary object links, and prints: design_word(-1) returned -1: no check ran"; "tagged: an audit image over the boundary object does not link"; `checks kernel` |
| F4 | **The test support is not a target.** The carried battery takes from catenae's tree, by path: two sources and the headers of `tests/support/catenae_test/` (the generic harness, the check trap, the instruments); the function that makes a test image, with GoogleTest's pinned commit, its definitions for bare metal and the bare-metal `main` (`tests/CMakeLists.txt:35` to `103`, `tests/bare_metal_main.cpp`); a fixture (`catenae_fixtures/stages.h`); the legs' definition `CATENAE_TEST_EMULATED`; and for its examples `examples/loudness.h` and `examples/flush_to_zero.h`. `add_subdirectory` gives a consumer `catenae::catenae` and `catenae::trap_handler` and none of these. Mended by E17, but for the fixture and the two example headers, which catedyn writes for itself. | `carry.sh`, its compile lines; `checks order` |
| F5 | **The flags are not targets a consumer gets by contract.** The battery is built with contraction off, no exceptions and the warning sets, by targets (`catenae_contraction`, `catenae_no_exceptions`, `catenae_test_warnings`, `catenae_library_warnings`) that exist when catenae is a subdirectory but that nothing promises. The coverage and RTSan options stop at catenae's own directory. | `grep -n 'add_library' CMakeLists.txt cmake/*.cmake` |
| F6 | **The compile-fail and link harnesses are CMake code inside catenae's `tests/`**, not functions a consumer can call, and they pass `${PROJECT_BINARY_DIR}`, so moved as they are they fail in a project that is not the top one. | `tests/compile_fail/CMakeLists.txt:53`, `tests/link/CMakeLists.txt:75` |
| F7 | **The carried tests still name two of `detail`**: `k_audit_level` and `converter`. Each has a public form (`CATENAE_CHECKS`, `convert<From, To, 1>::value`); by E20 catenae's tests are rewritten to them before the seed. | `grep -rhoE 'catenae::detail::[a-z_0-9]+' WORK/out/tests`, after `carry` |
| F12 | **`\|` between two stages of another namespace.** It is found only through a catenae base or argument. The carried stages join because each derives from `catenae::one_to_one`; one written without that base does not. catedyn's namespace header holds `using catenae::operator\|;`. | `checks adl`: "adl.cpp : error: no match for 'operator\|'", "adl.cpp -DUSING: compiles" |
| F13 | **A keyed stage is refused by `parallel`.** A compressor of two bands composes from `mix`, `parallel`, the cookbook's sections and `compressor`, flat to 0.005 dB with the compressors out; a band whose compressor is keyed does not compile. By D65 `parallel` carries no key; by E12 the question waited for the multiband compressor's design, which takes no key, and by D76, which makes the crossover and the holder of bands catenae's, it waits for the ducker's. | `checks multiband`: "the multiband is a chain: configuration 384 bytes, state 312, workspace 4624"; "static assertion failed: catenae: parallel<> carries no key" |

### 4.2 The workshop

These are catenae's own tools. By E16 they are taught a second tree and stay catenae's: nothing
of them is promised to an author.

| | Finding | Shown by |
|---|---|---|
| F8 | **Five source checks fail on a second tree.** `check_guards.py` writes in the prefix `CATENAE_` and the directory `include/catenae/`; `check_layout.py` the namespace macros' names; `check_umbrella.py` the umbrella's path; `check_detail.py` the directories it reads (`examples`, `bench`, `trial`), so it cannot be asked of a library; `check_requirements.py` the prefix `CAT-`, and it has no way to find a requirement of catenae's that a test of catedyn's cites. `scripts/tidy.sh` takes no root, and needs catenae's `.clang-tidy` beside the tree. `check_links.py` takes the built site and no root. | `checks scripts` |
| F9 | **The C ABI and the notebooks' bridge are catenae's own.** `capi/catenae_c.h:174` expands one manifest; `notebooks/catenae_py.py:146` opens one library by name; `scripts/notebooks.py:37` and `scripts/build_site.sh:17` fix their root. After the decision (E16). | `checks workshop` |
| F10 | **The cross targets are in catenae's tree.** A toolchain file is read before CMake can fetch anything, so a library that takes catenae by `FetchContent` cannot name `cmake/arm-cortex-m4-mps2.cmake` from it, nor the board's start-up under `platform/`. A checkout beside catedyn serves, and by E26 it is how catedyn takes catenae. | `cmake/`, `platform/` |
| F11 | **The harness is catenae's own.** `scripts/icount.py:52` gates the prefix `catenae_icount_` alone; `scripts/ceilings.py` holds the probe sets and their calls as a table (`:63`), the core's archive (`:186`), its call graphs (`:468`), the probes' roots (`:87`) and the record's page; the functions that build a workload and a probe are `bench/CMakeLists.txt`'s. The ratchet's part is E16's first pull request; the ceilings' waits. | `checks workshop` |
| F16 | **The link gate needs nothing.** `scripts/link_gate.py` reads the image it is given, whoever built it, and refuses software double by the symbols the image defines; `outside`'s probe passes it as catenae's do. | `outside.ProbeHasNoSoftwareDouble` |
| F17 | **A probe's build is the tree's own.** The functions that build a probe and its stack image, and the flags that make GCC write each unit's frames and call graph (`-fstack-usage -fcallgraph-info=su`), are `bench/CMakeLists.txt`'s, not a function an outside project calls; `outside` writes its two images and those flags itself, and includes the stack meter, `tools/probe/stack_meter.h`, by path. The script measures what it finds under the names `workshop.toml` gives. | `tests/consumer/CMakeLists.txt`, `outside.ProbesAreMeasured` on the M4F: `reset` 8 bytes of stack, `process` 16, 62 bytes of code |
| F18 | **The C ABI's names were catenae's by paste.** Every declaration and definition pasted `catenae_c_` to the row's name, and `catenae_c.cpp` expanded `CATENAE_C_MANIFEST` alone; the prefix is now a macro the header or the definitions are given, and catenae's is spelled once. A caller passes the layout's sizes, not its storage's: an `_init` given its buffer's capacity as the configuration's size is refused, as catenae's own C program already knew. The bridge named no `int64_t`, which a maker may take; it does now. | `outside.ItsCAbiRunsFromC`, `outside.ItsCAbiRunsFromPython`; `ctest -L capi`, 27 tests, catenae's exports unchanged |
| F19 | **The site's build is tried from outside its tree, not on a second one.** `scripts/build_site.sh` runs this tree's scripts from wherever it is asked to build, and built catenae's site from another directory with every link checked; catedyn has no `Doxyfile` and no guide until CB8, so a second tree's site is first built there. Built there, it found two things, mended in CB7: StrictDoc refuses a test citing a requirement it has not read, so the site takes each cited tree's documents into a folder of their own, `build-docs/cited/`, beside the tree's own, and the link check read every site as served from `/catenae/`, so it takes the base from the guide's `site-url`. A second tree's notebook ran and checked with `scripts/notebooks.py --root`, loading `outside_c` by its prefix. | `scripts/build_site.sh` run outside the tree: 2276 pages, 0 broken links |

### 4.3 What the gate found

The gate's design (catedyn's `docs/design/gate.md`, decided as catedyn's Y12) stands on the carried
expander, and its audit (catedyn's `docs/audits/2026-12-17-gate-design.md`, findings 5 and 33) found
two things in catenae's code, which the gate cannot mend from outside: the carried files are
catenae's. By E37 neither is mended here: both are catedyn's, mended there after the removal, with
a question its fixed-point pull request raised and did not measure: in q15, q31 and Q4.27 the
attack is a floored one-pole too, so a long attack beside a small range may hold a close short of
it, as F14's release holds an opening. The gate's sketch, which shows both findings, went with its
last pull request; its paths below are read at catedyn's `876cc06`.

| | Finding | Shown by |
|---|---|---|
| F14 | **A fixed-point expander whose release's first step floors to 0 never releases.** In q15, q31 and Q4.27 the release is a floored one-pole in Q7.24, so its first step from y1 = 0 toward the range is floor((2^31 - release) range / 2^31), which is 0 where the release, in frames, is at least about the range in steps of Q7.24: 2.787e5 frames at a range of 0.1 dB, 2.787e6 at 1 dB, 1.671e7 at 6 dB, 1.101e8 at 40 dB. y1 then stays at 0 and the expander cuts nothing, on silence too, where the float expander closes. `expander_design<S>::from_spec()` makes such a spec, refusing only a coefficient that rounds to 1, and the card does not state it. At a range of a few dB it needs a release of a minute, a setting a drum's gate can use. catedyn's gate refuses such a spec (its G15, in its fixed-point pull request). | catedyn's `docs/sketches/gate/audit/lead.cpp`, `build/lead stall`: "range 1.0 dB release 3e+06: open on 2000000 of 2000000 silent frames in q31, 0 in float"; `docs/sketches/gate/measure.txt`, measure 5 |
| F15 | **The ratchet's comment on the dynamics' workload is false.** `bench/icount/dynamics_main.cpp` says its signal steps "so every detector attacks, holds and releases"; at the expander's hold of 2400 frames over steps of 512 the expander's rows never release. The counts are what they are; the comment misdescribes what they count. | catedyn's `docs/sketches/gate/audit/lead.cpp`, `build/lead workload` |

### 4.4 What the broadcast chain found

The broadcast chain's design (catedyn's `docs/design/broadcast.md`, decided as catedyn's Y17) holds
a limiter's ceiling on Annex 2's interpolated points, read by catenae's `true_peak_meter`, and
asks catenae for the interpolator itself (its 5.8). This is the one thing the chain needs of catenae.

| | Finding | Shown by |
|---|---|---|
| F20 | **Annex 2's interpolator was the meter's `detail`.** The taps (`detail::k_true_peak_phases`, `detail::true_peak_taps<S>()`) and the type a point is summed in (`detail::true_peak_t<S>`) were held in `true_peak_meter.h`'s `detail`, and the dot of a row with 12 frames inside the meter's private `largest_point`. A stage outside the library could therefore not read the points the meter reads, bit for bit, without copying the table and its order of summing. Mended: `catenae/true_peak_interpolator.h` publishes `true_peak_interpolator<S>`, its `point_type`, its `taps` and `points(span<const storage_t<S>, 12>)` (CAT-TRUE-PEAK-INTERPOLATOR-001 to 004), and the meter reads its `taps` in its own loop, each point compared as it is summed, so its instructions are what they were on every key. | catedyn's `docs/sketches/broadcast/annex2.h`, which wrote the type out because catenae held it in its `detail`; `TheMeterReadsThroughIt` in `catenae_tests_analyzers` |

What the spikes and the audit did not try is section 9.

## 5. The pull requests

### 5.1 The proof

In this order, but that CB3 may come at any point before the decision. Through all of them the
dynamics are built and tested in catenae, and catenae's copy is the source (E20).

| | Where | What |
|---|---|---|
| CB1 | catenae | **The seam** (F1). Written on this branch: eleven names public and the twelfth's callers moved, four requirements and a compile-fail case, no bit moved. With the audit's corrections: `check_audit`'s condition is said to be evaluated at either level, the log domain's accuracy is two Limits with their numbers and its edges are stated, checked or refused (CAT-LOG-DOMAIN-006 to 008, with a second compile-fail case), and the words it had left behind are changed. The battery passes (2,173 tests, GCC 13, `boundary`; `ctest --test-dir build`). |
| CB2 | catenae | **What the build offers an author** (F3 to F6, E15, E17). `CATENAE_CHECKS_NAMESPACE`, the level's word, and `namespace.h`'s sentence that the macros are catenae's and the word is anyone's. A target for the test support; the function that makes a test image on each leg, with its `main` for bare metal; the flags' targets; the compile-fail and link cases as functions in `cmake/` that take the calling project's directories. Each stated public and provisional on its page. Proved inside catenae by a small project that consumes it as an outside library would (`tests/consumer/`: one stage in another namespace opened by a level-named macro of its own, its test through the generic harness, one compile-fail case, and a link test that its object at one level does not link into an image at the other), which CTest configures and builds, so that the surface is tested without catenae naming catedyn (rule 7). Written on this branch: the private `CATENAE_DETAIL_NAMESPACE_LEVEL` is the public `CATENAE_CHECKS_NAMESPACE` (CAT-ABI-003, `tests/test_namespace.cpp`); `CATENAE_TEST_SUPPORT` includes `cmake/catenae_testing.cmake`, with `catenae::test_support`, `catenae::check_trap` apart from it (the C ABI's image keeps its own handler, `OWN_HANDLER`), `catenae_add_test_image`, `catenae_add_compile_fail_cases` and `catenae_add_link_case`, the link cores at each level made there, and `catenae::` aliases for the flags and the warning sets; the page is `docs/contracts/outside.md`, its requirements CAT-OUTSIDE-001 to 003. The consumer's project, `outside`, has nine tests (four through its image, one compile-fail case, four link cases); CTest runs it as `consumer.BuildsAndPassesItsTests` with the build's toolchain and choices. Two things it found: GoogleTest's module keeps its discovery script's path in a variable of the directory that included it, so the image function includes it again where it is called; and the coverage and realtime sanitizer options instrument catenae's own directory alone (F5), so they are not passed to the consumer and an outside library turns them on for itself. The battery passes (2,179 tests, GCC 13, `boundary`, `ctest --test-dir build`), and at `audit` the consumer, the link tests and the compile-fail cases (`ctest --test-dir build-audit -L 'consumer|^link$|compile_fail'`, 264 tests). |
| CB3 | catenae | **The key's last part, catenae's half** (E19, E35, L8). D65's fourth part wrote the generic harness's checks of a key, the C ABI's eighth kind of row and the probe set `key`, over a ducking example that leaves with the stages. What remains: the ring modulator (`examples/ring_modulator.h` and `.cpp`) with its battery; the guide's page A key rewritten around it by the guide's own process; its notebook; the C ABI's section of the eighth kind over it, beside `ducking`'s until the removal; and the probe set `key` taken over to it, with its ceilings and link gate from a Bench run. The ducking example, its section, its notebook and its part of the guide become 3.1's, and leave in CB8 and CB9. CC's row is amended in it. Written on this branch: `examples/ring_modulator.h`, the stage `ring_modulator<Ch>`, a stereo input times a mono key, and the example's chains, fir_tables.h's low-pass ahead of it (`modulated`) and the key's delay of its 31 frames (`key_path`), which `latency_before<T>()` matches; `examples/ring_modulator.cpp`, the chord and the key's sums and differences, the folded sum gone with the low-pass and a flush that is silence; its battery, `examples/ring_modulator_battery.cpp`, in the main image (the four generic tests and the key checks of the harness, a steady key against `gain` bit for bit, the card's tests and the chains'); the C ABI's section `key` (`capi/key.cpp`: `modulated` and `modulator_alone`, rows of the eighth kind, and `key_delayed`), over which the C ABI's key-length test now runs, the voice-over's keyed test renamed `AKeyedEntryMadeFromNumbersIsItsChain`; `notebooks/key.ipynb`, its two figures under `guide/src/figures/key/`; the page A key, `guide/src/key.md`, by the guide's process, and `ducking.md` the page Ducking and de-essing after it; and the probe set `key` over the ring modulator's chains, its ceilings Bench run 49879716563's. |
| CB4 | catenae | **The workshop takes a second tree, and the dynamics are made ready to carry** (E16, E20, F8, F11). Each source check reads a tree's names from one small file at the tree's root: its guard prefix and include directory, its namespace macros, its umbrella, the directories held to the public surface, its requirements' prefix, and the checkout in which a cited requirement of catenae's is found. `icount.py` gates the prefix it is given. And what the script cannot carry is mended here: the two `detail` names in the dynamics' tests (F7), the fixture `short_writer` moved into the one test that uses it, and whatever else of F2's list is better changed in catenae than taught to the script. Written on this branch: `workshop.toml` at catenae's root names its guard prefix and include directory, its umbrella, the prefix of its namespace macros, the directories held to catenae's public surface and the guide, and its requirements' prefix, with each other prefix its tests may cite and the checkout whose documents declare it (none for catenae); `scripts/checks_common.py` reads it, and a tree without one, as the scripts' battery writes, is read by catenae's. `check_guards.py`, `check_umbrella.py`, `check_layout.py`, `check_detail.py` and `check_requirements.py` are written in its names, the last taking `--checkout PREFIX=DIR` for a checkout found elsewhere, a requirement of another checkout declared there and its citation that checkout's trace's to count; the battery checks a second tree by each (`SecondTree`). `icount.py` gates the prefix it is given (`Icount`, over a valgrind that stands in). F7's two are gone from the dynamics' tests: `CATENAE_CHECKS == CATENAE_CHECKS_AUDIT` for `k_audit_level`, `convert<q31, q4_27, 1>::value` for `converter`. `short_writer` is `test_agc.cpp`'s, with a weighting that holds a view written beside it for the one test that used `table_gain`, so the dynamics' tests include no fixture of catenae's. The rest of F2's list is the script's: the guards, the namespace macros and the include of `catenae/namespace.h` are renamed by its rules and each `@reqref` by its prefix, and `CATENAE_ALWAYS_INLINE` is `compiler.h`'s, a public macro. `scripts/tidy.sh` and `check_links.py` are not taught a root here. Since pull request 195, of 2026-12-31, `check_fft_namespace.py --root` reads a second tree by the same file, a sixth source check to do so. |
| CB5 | catedyn | **The seed** (E20, E11). A carry script, written for the purpose over the sketch's, with a `--check` that CI runs: the library, its batteries, its 32 compile-fail cases and the examples' table headers, which the batteries and the rows include (`checks order`), are its output from catenae at the pin, and nothing of them is edited by hand. Written by hand: the build over catenae's targets, taken from a checkout at the pin (E26: the pin's file `catenae.pin`, the checkout at `../catenae` or where `CATEDYN_CATENAE_ROOT` says, the including project's own target used where it has one, configure stopping off the pin unless told not to, and `scripts/fetch_catenae.sh`), the namespace's macros over `CATENAE_CHECKS_NAMESPACE` with `using catenae::operator\|;`, the requirements as `CDY-` with their numbers kept (E28) and their trace, a K-weighting table and a flush-to-zero helper for the examples' headers, `NOTICE.md`, the tree's file for the source checks, and CI on catedyn's legs (section 6) against catenae at the pin, with a nightly against catenae's `main` (E30). And the composition test: a compressor of two bands from `mix`, `parallel`, the cookbook's sections and `catedyn::compressor`, the split flat and each band on its curve. No `catenae/detail/` header and no `catenae::detail` name anywhere in it. Written on catedyn's branch: `scripts/carry.py`, whose `--check` CI runs and whose `--list` names the carried files, carrying 63 files from catenae at `7e224fb` (the seven headers, the kernel and the designer; eight test files and their support header; 34 compile-fail cases, two more than when this row was written, CL's backing having added `backing_in_agc_weighting` and `backing_in_detect_filter`; four table headers; six requirement documents and the grammar), its names in `scripts/carry_names.txt`, which `--discover` finds again by compiling, and `NOTICE.md`'s list between two markers; the build (`cmake/catedyn_catenae.cmake`, `catenae.pin`, `scripts/fetch_catenae.sh`), three images and four link cases, the designer's object at each level into a probe at each, the other level's refused by name; `include/catedyn/namespace.h` and the umbrella; fixtures of catedyn's own for the cases that take a control, a key or a backing; `examples/loudness.h`, the K-weighting table, with `tests/test_tables.cpp`; `workshop.toml`, by which the five source checks, `check_naming.py`, `check_shifts.py` and the trace (129 requirements, 178 tests) pass over the tree; `tests/test_multiband.cpp`, its split flat to 0.001 dB and each band within 0.5 dB of its curve, the limits its two tests hold; and `.github/workflows/ci.yml`, every leg at both levels against the pin, a job of the carry, the source checks, the trace, clang-format and clang-tidy, and a nightly of Linux GCC 13 and Clang 18 against `main`. The flush-to-zero helper waits for CB8: only the examples' programs include it, and none is carried here. |
| CB6 | catedyn | **The rows** (E21): the three workloads carried by the script, built in one Bench job beside catenae's at the pin with one toolchain, counts and checksums compared exactly (`scripts/icount.py --record`, then `--compare-json`) on each key for the rows the key has. A difference of one instruction is a finding. Written on catedyn's branch: the three workloads carried by `scripts/carry.py`, their binaries `catedyn_icount_`, 66 files carried in all; `bench/CMakeLists.txt` building the same 29 rows under `CATEDYN_BUILD_BENCH` and writing their names; and `.github/workflows/bench.yml`, one job on each of catenae's six keys that builds catenae's rows of those names at the pin and catedyn's with one toolchain, records catenae's with `icount.py --report-only --record` and gates catedyn's with `--compare-json`. On the host all 21 rows are equal, counts and checksums (catedyn's `CLAUDE.md` gives the commands); the five QEMU keys are counted by that job. |
| G | catedyn | **The gate** (E11), by catedyn's first design: a design document from the literature, its audit, the maintainer's decision, then its pull requests, the first its stage and battery in `float` and `double`. It is written by hand and wholly outside catenae; what it needs of catenae and cannot reach is a finding, recorded in section 4 and mended in catenae in general terms. Decided as catedyn's Y12 on 2026-12-17; its first pull request, catedyn's 3, reached its `main`: `gate<S, Ch, Detect, Chunk>` and `gate_design<S>` with its compiled designer, the battery `catedyn_tests_gate` (CDY-GATE-001 to 018), and its own rows gated against catedyn's `bench/baselines.json`, apart from the 29 compared. It needed no name of `catenae::detail`; its audit found two things in the carried code, F14 and F15 (section 4.3). Its second, fixed point (q15, q31 and Q4.27, refusing a release whose first step floors to 0), is catedyn's pull request 4. |

### 5.2 The decision

Decided on 2026-12-17: the stages leave (E36), and the gate's findings in the carried code are
catedyn's, mended after the removal (E37). What follows is the decision as it was put to him.

After CB6, and after the gate's first pull request, the proof is whole, and the maintainer
decides the removal with what it found in hand: every finding and what each cost catenae, the
same bits and the same cost (section 6), and what keeping two repositories in step by a script
has been like. By E13 the stages are expected to leave, and the decision is the way out if the
proof failed:

- **The stages leave** (5.3). catedyn's copy becomes the source: the script is retired,
  `NOTICE.md` names the pin its files were last made from, and the requirements' numbers are
  closed up once, `NOTICE.md` listing each that moved (E28).
- **The removal is stopped.** catedyn gives up its carried copies and keeps what composes
  catenae's public stages (a compressor of bands, a broadcast chain); a gate's hysteresis is
  then `expander`'s to gain, in catenae. Nothing was lost in catenae, which was the source
  throughout, and it keeps the seam, the consumer's project and the key's client.

### 5.3 The removal

| | Where | What |
|---|---|---|
| CB7 | catenae | **The workshop's second part** (E16, F9, F11): the ceilings and the link gate take a second tree's probes and record, the C ABI a second manifest, and the notebooks' bridge and the site's build a second root. Each is a finding when it is tried, and still promised to no one. Written: the probe sets and their calls, the probes' prefix and roots' namespace, the libraries whose archives are the core and whose call graphs are read, the calls whose code includes the core, the set whose start-up is unbounded, the record and its page are `workshop.toml`'s `[ceilings]`, catenae's in the order the table had, and `scripts/ceilings.py measure` and `docs` take `--root` (`Ceilings` in the scripts' battery); `link_gate.py` takes any image and needed nothing (F16). The C ABI's names are pasted under a prefix, `catenae_c_` for catenae's: `capi/catenae_c_abi.h` holds what any library's header needs, `catenae_c_entries.h` expands a manifest under the prefix it is given, `catenae_c_definitions.h` defines under it and `catenae_c.cpp` compiles the library's five functions for another manifest by `CATENAE_C_HEADER`, `CATENAE_C_LIBRARY_PREFIX`, `CATENAE_C_LIBRARY_MANIFEST` and `CATENAE_C_LIBRARY_NAME` (F18); catenae's exports and its battery did not move. `notebooks/catenae_py.py` loads a library by its path and prefix (`load(path, prefix=...)`), `scripts/notebooks.py` runs another tree's notebooks with `--root`, the bridge on their kernel's path, and `scripts/build_site.sh DIR` builds another tree's site (F19). The proof is the consumer's project: `outside` measures a probe set of its own, `trim`, by its own `workshop.toml` and record on the Cortex-M legs, and its image is held to no software double (`outside.ProbesAreMeasured`, `outside.ProbeHasNoSoftwareDouble`, F17); on a host it builds a shared target of its own, `outside_c`, its manifest a row of `outside::trim` under the prefix `outside_c_`, run from C11 (`outside.ItsCAbiRunsFromC`) and through the bridge where numpy is found (`outside.ItsCAbiRunsFromPython`). |
| CB8 | catedyn | **The pages and the probes**: the examples' programs, the C ABI's sections and the notebooks, catedyn's own guide (E27) with Dynamics and Leveling, the Fixed point page's section on the dynamics, ducking, the de-esser and Leveling in the `detect` form (E19), and the probe sets with their ceilings and link gates, from a Bench run of catedyn's own. |
| CB9 | catenae | **The removal**: 3.1's files and rows go; 3.3's L2 to L8 are done, the Fixed point example and its test in this pull request; the probe set `dynamics_fixed` is split and catenae's half measured again; D66's amended rows change their words (E18); `PLAN.md`, `CLAUDE.md`, `NOTICE.md`, `wscript` and `workshop.toml` say so; the umbrella, the amalgamation and `capi/exports.txt` shrink. Written on this branch: the files and rows of 3.1 removed, `fdbd0bb` the last commit of `main` that holds them; L2's example a codec path of the unpack, the 20 Hz high-pass, a trim of 0.5 in Q4.27 and the pack, with three corners taken from octaves to frequencies by `log2_q7_24` and `octaves_to_frequency` in q7_24, its C ABI row `octaves_q31`, its notebook executed again and its page rewritten by the guide's process, and its rows `codec_path_q31` and `codec_path_f32`; L3 to L8 reworded; `dynamics_fixed` split, catenae's half the probe set `gain_fixed`, measured with `designers` and `designers_fixed` by Bench run 50377860390; and the list of section 6's test 6, `breakout_names.md`. The private header of the traits' member detection is `detail/detector.h`, so that the word is the dynamics' alone. |

## 6. What shows it is done

*catedyn's legs* are Linux GCC 13 and Clang 18, MSVC, AppleClang, ASan with UBSan, the four
Cortex-M legs and Hexagon, at both levels (E31). The first five tests are
the proof's, judged by the maintainer at 5.2; the sixth is the removal's.

1. **No private name.** `scripts/check_detail.py`, given catedyn's tree and told by its file to
   read the library, the tests, the examples and the bench (E16), passes: stricter than catenae
   holds its own examples to.
2. **The same bits.** The carried files are the script's output from catenae at the pin (its
   `--check` passes in CI), so each pin and fingerprint is catenae's by construction; the
   carried batteries pass on each of catedyn's legs; each example prints what catenae's prints;
   and each workload's checksum equals catenae's, measured in the same job (CB6).
3. **The same cost.** Each row's count equals catenae's at the pin, measured in the same job
   with the same toolchain, on each key for the rows the key has (29, and 21 on the host), or
   the difference is explained and the maintainer has read it.
4. **A stage written outside.** The gate passes the generic harness on each of catedyn's legs.
   Every change its work asked of catenae is a row of section 4, and the maintainer reads each
   and says whether an author of another subject would have needed it too.
5. **The list.** Every change the work asked of catenae is a row of section 4 with the pull
   request that made it. The maintainer reads the list at 5.2: a row of 4.1 that could only be
   mended by a special case for catedyn is a failure, reported and not worked around.
6. **Rule 7.** After CB9 a search of catenae's whole tree for the dynamics' names
   (`git grep -nwiE 'compressor|limiter|expander|agc|leveler|leveling|dynamics|detect'` and the
   same for a name that begins `agc_`, `compressor_`, `limiter_`, `expander_` or `dynamics_`)
   finds only lines of a list checked in beside it, each with its reason: prose that says where
   they went, the notices of what was carried, citations of the literature
   (`src/pink_noise_design.cpp:11`), the decisions, audits and designs that record what
   happened, and `bench/README.md`'s record of runs that were made.

## 7. What was open

Nothing is. The maintainer answered each of this plan's questions on 2026-12-16, and section 1
holds the answers in full. Q4, the second half of Q12 and Q2's second test were settled by the
audit's choices before that.

| | Question | Answer |
|---|---|---|
| Q1 | The seam's public spellings. | E23: they stand. |
| Q2 | Section 2's statement, its second test, and rule 7. | E24, E22 and E25: each as written. |
| Q3 | How catedyn takes catenae. | E26: a checkout at a pin, found beside it; no submodule, no `FetchContent`. His own choice. |
| Q4 | The key's last part. | E19: split, catenae's half now. |
| Q5 | The guide: one or two, and the Fixed point page. | E27: two. |
| Q6 | The requirements' identifiers in catedyn. | E28: `CDY-`, numbers kept while the script runs, closed up at the removal. His own choice. |
| Q7 | Where CB stands to C9's freeze. | E29: the proof before it. |
| Q8 | Whether catenae's CI builds catedyn. | E30: no; catedyn's nightly. |
| Q9 | catedyn's own files, builds and rules. | E31: its own files, catenae's rules by name, CMake, every leg. |
| Q10 | catedyn's first commit. | E32: `main` seeded with `README.md` and `NOTICE.md`, `ca412f1`. |
| Q11 | The licence. | E33: as catenae's, none chosen. |
| Q12 | The roadmap's order, and a band split. | E34: the gate, the broadcast chain, the ducker, the multiband compressor. E12: no split is asked of catenae. D76 amends both: the crossover, the filter bank, the holder of bands and the meter are catenae's, and the multiband compressor, catedyn's, comes ahead of the ducker. |

## 8. catedyn's roadmap

The maintainer put these four on it (E4), in this order (E34), of which D76 brings the fourth
ahead of the third. None is designed: each is a line here, and gets a design and a decision of
its own in catedyn, as a stage does in catenae. The third column is what each would show of the
architecture that the carried stages do not; the fourth is what it is expected to ask of
catenae, to be found out and not assumed.

| | What | What it shows | What it may ask of catenae |
|---|---|---|---|
| 1 | **A noise gate.** `expander` at a ratio of infinity is a gate already, with its range, its hold and its key (`expander.h`: "at a ratio of infinity a gate, with a range and a hold"). What a gate of its own adds is hysteresis, two thresholds. Part of this work (E11). | A stage taken through the whole method outside catenae: a design, an audit, a decision, a designer, fixed point, a key. It shares catedyn's kernel and detector, so it tries little of catenae's surface that the carried stages did not, and is not claimed to. | Unknown, and perhaps nothing. |
| 2 | **A broadcast chain.** A high-pass, the leveler, a compressor and the look-ahead limiter, as one named thing with its designs. `examples/leveling.h`'s two strips are its nearest relatives. | Rule 6: how a library ships a chain, which is a type the caller writes, with the designs that make it what it is. | Perhaps nothing: catenae ships chains by name already, as alias templates over a chain's type (`rational_chain.h:144`). |
| 3 | **A ducker.** A gain that a key takes down by a set depth: a voice over music. `compressor` under `detect::key<K>` ducks already; a ducker states the depth and the hold a ducker is asked for. | Whether a second stage shares catedyn's kernel and detector as the four do (rule 5), and the key's contract from a stage not designed with it. | Nothing expected. |
| 4 | **A multiband compressor.** A band split, a compressor a band, and their sum. Two bands compose today from catenae's holders (F13), and the seed tests it (E11). By D76 the crossover, the holder of bands and the sum are catenae's, and the compressor a chain catedyn ships on them. | Rule 6 and the holders: how many bands, a split that sums flat, each band's design, the whole a chain catedyn ships. | A key in a band: `parallel` refuses one, by D65. Asked when the design needs it (E12): this one takes none, and by D76 a key into a band is designed with the ducker. |

## 9. What this plan has not done

- catedyn's `main` holds its first commit alone (E32, `ca412f1`: `README.md` and `NOTICE.md`); the
  seed is on its branch (CB5's row).
- The seam and its corrections are verified on x86-64 Linux with GCC 13 at `boundary` (the
  whole battery), and the tests of the files the corrections touch at `audit`, with the source
  checks. Clang's and MSVC's builds, waf, the cross legs and the site were not run here; CI
  will.
- `carry` shows the library, its examples and its batteries, with GCC 13 at `-O2`; the audit
  ran it under Clang 18, at C++20 and 23 and against a library at `audit`, carried the
  compile-fail cases, and ported eight rows of the ratchet. Nothing carried the C ABI or the
  notebooks, and nothing ran on a leg that is not x86-64 Linux.
- `add_subdirectory` and `FetchContent` were tried by the audit with a small consumer, not with
  catedyn. E26's way is the first of them, over a checkout; its pin's check and its fetch
  script are written on catedyn's branch (CB5).
- No cost was measured under QEMU. Section 6's third test is CB6's.
- F9 and F11 say where the ceilings, the manifest and the bridge are written to catenae's
  names; none was changed or pointed at a second tree.
- Section 4 is what two spikes and an audit found. Writing the seed and the gate will find
  more; each becomes a row.
- The roadmap's four are named, not designed. No literature was read for them here.
