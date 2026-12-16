<!-- Copyright 2026 Timothy Place -->

# The dynamics in a library of their own: the plan

**Status: a draft, of 2026-12-16, revised the same day by the maintainer's answers to its
assessment (section 1, E4 to E9), and not yet audited. Nothing in it is decided but section 1.**
It plans CB (`PLAN.md` section 10): `compressor`, `limiter`, `expander` and `agc`, with `detect`
and everything of theirs, leaving catenae for `tap/catedyn`. The work has two purposes, the
maintainer's: a catenae that is more focused, and a proof that a library outside catenae can be
written on its contracts. Section 2 proposes the statement that draws the line, section 3 applies
it to every component the dynamics touch, section 4 says what the two spikes found a library
outside needs, section 5 proposes the pull requests and section 6 what shows the work is done.
Section 7 is what is open, each question with a recommendation, section 8 catedyn's roadmap and
section 9 what this plan has not done. Where this document and `PLAN.md` disagree, `PLAN.md` is
right.

It is written over `main` at `893ec57` with the seam (E3) applied. Each number comes from
`docs/sketches/breakout/`, throwaway evidence whose `README.md` gives every command in full, or
from the command beside it. In this document (`lift`) and (`carry`) are that sketch's two
scripts, and *the dynamics* are the four stages and what is theirs alone.

## 1. What is settled

The maintainer's choices of 2026-12-16 (`PLAN.md`, D66). E1 to E3 were made before the plan was
written; E4 to E9 are his answers to an assessment of its first draft, which found that focus
alone would not pay for a second repository and that four things in the draft should change.

| | |
|---|---|
| E1 | catedyn starts fresh: no history is carried, and its `NOTICE.md` names the commit of catenae each file came from. |
| E2 | Its namespace is `catedyn::`. A trait of catenae's is specialised in plain `namespace catenae`, as any author outside does. |
| E3 | What the dynamics reached for in `catenae::detail` is made public in catenae: the seam. |
| E4 | **catedyn is to grow.** It is the home of the dynamics that are not yet written, and four are on its roadmap: a noise gate, a multiband compressor, a ducker and a broadcast chain (section 8). This is what justifies a library of its own. |
| E5 | **The proof is separate from the removal.** The seam, what the build offers a consumer, and catedyn seeded with the library and its batteries are the proof. Taking the stages out of catenae serves focus alone and is the costly part; a decision of the maintainer's stands between them (5.2). |
| E6 | **catenae's tooling is not made a product.** What is proved is the contracts and the build targets an author links. The source checks, the bench's harness, the notebooks' bridge and the C ABI's manifest are the maintainer's workshop: catedyn uses them from a checkout of catenae at its pin, by path, and catenae promises no author anything of them. |
| E7 | **The key keeps a client inside catenae.** A small keyed stage of a reader's own, as the guide's controlled amplifier is for a control, so that the key's contract is not held by fixtures alone once the stages that it was designed for have left. |
| E8 | **One stage is written new in catedyn** as part of this work, wholly outside catenae: the noise gate, the roadmap's first. Carried code was written by authors who knew the inside, and shows the surface is enough for stages already written; a new one shows whether it is enough for the next. |
| E9 | **This plan is audited** before its second pull request is written. |

E3 is written, on this branch, and is the first of section 5's pull requests. Over `893ec57` the
dynamics name twelve things of `detail` (`lift --list`); with those public they build outside
catenae with none (`lift --public`: "seam: none"). The names that change chose their public
spellings (`one_q7_24`, `one_q4_27`, `ieee_fields`' `exponent` and `magnitude`, the headers
`shift.h`, `log_domain.h` and `ieee_fields.h`): those spellings are the change's, and Q1 asks
for them.

## 2. The line (proposed)

The maintainer brought a note to this plan that draws the line by what a component is for, not
by how hard it is. In catenae's words it would read:

> catenae provides the fundamental operations of audio signal processing and the means of
> composing them: what a portable, deterministic, real-time system is built from. A library of
> specialised processing builds on it, with stages, generators, analyzers and chains of its own.

The note's test for a borderline component is whether it would serve someone with no interest
in the outside library's subject. Applied to this tree it does not sort cleanly: a limiter and
a leveler serve nearly every output path, and it does not say why a loudness meter stays. So
this plan proposes a second test beside it, and says plainly that the line is a choice of where
catenae stops, not a fact about the components:

> catenae transforms a signal and measures one. A stage that *decides* how to treat a signal
> from the signal's own content (it measures, decides and acts) belongs outside.

That sorts the four stages one way (each is a detector, a gain computer and a gain) and the
meters, the filters, the converters and the generators the other. It would sort a spectral gate
and an adaptive filter outside too. The asynchronous converter's servo decides from two clocks,
not from the signal's content, and is the means of joining them.

Seven rules follow. The first six are the note's; the seventh is this plan's, and is what makes
the others checkable.

1. **Fundamental is not simple.** A transform, a filter, a change of rate, a measurement, a
   gain, a delay belong in catenae however hard they are to write, because every application
   uses them. A compressor is one application of several of them to one purpose, and belongs
   outside however short it is.
2. **A borderline component is asked the two questions above.** A clear answer to either
   places it; where they disagree the maintainer chooses, and the choice is recorded.
3. **An outside library is a library, not a mechanism.** There is no registration, no base
   class and no header for extensions: it meets the public contracts, and neither the compiler
   nor catenae knows where a stage came from. So whatever a stage needs of the contracts and
   cannot reach is a defect of catenae's public surface, mended there, in general terms, for
   any author.
4. **Shared mathematics is not shared meaning.** catenae offers the smallest primitive that is
   general (a logarithm, a shift), not a detector with a general name. A meter and a dynamics
   stage's detector may compute alike and still be two things, each with its own contract and,
   in fixed point, its own rounding.
5. **An outside library may write its own kernels.** Its public interface meets the contracts;
   how it gets its bits is its own.
6. **It may ship chains**, not stages alone: a composition is expertise, and belongs with the
   subject.
7. **catenae names no outside library.** No header, test, example, requirement, guide page or
   record of catenae's needs catedyn in order to build, pass or be read. Its prose may say
   that catedyn exists.

What remains is catenae, not a core: it is whole without the dynamics.

## 3. The line applied

Counts are of lines unless a row says otherwise, by `wc -l` over the files named.

### 3.1 Goes to catedyn

| Component | Where it is now | Size |
|---|---|---|
| The four stages, their designs and designer | `agc.h`, `agc_design.h`, `compressor.h`, `limiter.h`, `expander.h`, `dynamics_design.h`, `src/dynamics_design.cpp` | 2,854 |
| The detector's forms | `detect.h` | 362 |
| The kernel: the gain computers, the knee, the ballistics, a frame's level | `detail/dynamics_kernel.h` | 236 |
| Their batteries, in two images | `tests/test_agc*.cpp`, `test_dynamics*.cpp`, `test_detect.cpp`, `test_keyed_dynamics.cpp`, `detect_support.h` | 6,443 |
| Their compile-fail cases | `tests/compile_fail/`: 28 named for them and 4 more (`control_in_agc_weighting`, `control_in_detect_filter`, `key_in_agc_weighting`, `key_in_detect_filter`) | 32 cases |
| Their requirements | `requirements/agc.sdoc`, `compressor.sdoc`, `limiter.sdoc`, `expander.sdoc`, `dynamics_design.sdoc`, `detect.sdoc` | 129 requirements |
| The examples and their tables | `examples/dynamics.cpp`, `dynamics_tables.h`, `leveling.cpp`, `leveling.h`, `leveling_tables.h` | 5 files |
| The guide's pages and their notebooks | `guide/src/dynamics.md`, `leveling.md`; `notebooks/dynamics.ipynb`, `leveling.ipynb` | 2 and 2 |
| The C ABI's sections | `capi/dynamics.cpp`, `capi/leveling.cpp`, and 35 of the 784 lines of `capi/exports.txt` (`grep -ciE 'dynamics\|leveling\|compress\|limiter\|expander\|agc' capi/exports.txt`) | 2 files |
| The harness's rows | `bench/icount/agc_main.cpp`, `dynamics_main.cpp`, `dynamics_design_main.cpp`: 29 rows of `bench/baselines.json`; the probe sets `dynamics`, `dynamics_fixed`, `agc`, `agc_fixed` and their link gates | 29 rows, 4 sets |
| The key's pages about keyed dynamics (ducking, a de-esser), of D65's fourth pull request, not yet written | CC's row | Q4 |

`detect` is here by both tests: its four forms name what a *dynamics stage* takes its level of,
and nothing else in catenae uses one. The kernel is here by rules 4 and 5: its one-pole step and
its rise and fall are the ballistics of Giannoulis, Massberg and Reiss in a log domain, with a
hold that is the expander's, not an envelope follower a meter could use.

### 3.2 Stays in catenae

| Component | Why |
|---|---|
| The integer log domain (`log_domain.h`), the shifts, the two checks, `ieee_fields`, `held_t` | General arithmetic and the means of writing a stage. The log domain has a client that stays, `octaves_to_frequency`. Rule 3 made them public. |
| `peak_meter`, `rms_meter`, the PPM, true peak, loudness and K-weighting | Measurement. The leveler takes K-weighting as its weighting: catedyn uses it as any chain would. |
| `gain`, its ramps and its Q4.27 level | A fundamental transformation. |
| The key's contract (`key_port`, `key<Stage>(values)`, `has_key`, the chain's entry and refusals) and the control's | Composition. It is held by its fixtures (`tests/fixtures/catenae_fixtures/keyed.h`), by the 24 of its 26 compile-fail cases that stay, and, by E7, by a keyed stage among the examples that the battery runs. |
| `one_to_one`, `made`, `with`, `named` | The means of writing a stage. |

### 3.3 Borderline, each with a recommendation

| | Component | Recommendation |
|---|---|---|
| L1 | An envelope follower. The note names it as a thing that may be general. catenae has none: the dynamics' ballistics are their kernel's. | Nothing is promoted in this work. If catenae wants an `envelope` stage it is written for catenae with a contract of its own (rule 4), and catedyn is free not to use it (rule 5). |
| L2 | The guide's Fixed point page. Its running example is the dynamics' channel strip in q31 (`examples/dynamics_tables.h:q31`), its cost table is the rows `dynamics` and `dynamics_q31`, and it has a section "The dynamics need no libm". | By rule 7 the page is rewritten around a path that stays (unpack, the biquad, a gain, pack, and `octaves_to_frequency` for the log domain), by the guide's own process; the section on the dynamics goes to catedyn's guide. This is the removal's largest cost inside catenae. Q5. |
| L3 | `README.md`'s paragraph that lists the four stages. | Replaced by a sentence that the dynamics are catedyn's. Rule 7 allows the mention. |
| L4 | Tests of catenae's that use a compressor as a stand-in for "a stage with a designer": `tests/test_designs.cpp`, `test_one_to_one.cpp`, `test_control_holders.cpp`, `q31_traits.cpp`, `tests/capi/test_capi.cpp`. | Each takes a stage that stays (`biquad`, `svf`) or a fixture; the dynamics' own rows of `test_designs.cpp` go with them. |
| L5 | Requirements of catenae's that name the stages: CAT-STAGE-014 names `agc`, and `requirements/control.sdoc` names `agc`'s weighting and a detector's filter among what refuses a control or a key. | Each is reworded to the rule it states (a stage that holds another by value refuses what that stage may not take), and the dynamics' instance of it becomes a requirement of catedyn's. No requirement's meaning changes. |
| L6 | The glossary's rows *leveler* and a leveler's *gate*, and `docs/contracts/stage.md`'s examples that write `compressor<float, 2>::from_spec`. | The rows go to catedyn's glossary; the contract page's examples take a stage that stays. |
| L7 | The probes `designers` and `designers_fixed`, which link every designer in one image. | Split: catenae's keep catenae's designers, and their ceilings are measured again; catedyn has its own. |
| L8 | The key's client in catenae (E7). The keyed stages are the contract's only shipping clients, and they go. | An example of the reader's own, the simplest stage that reads a key (a gain that follows a key's level), with its battery in the main image and a section of the guide's Writing a controlled stage or a page beside it. It is catenae's part of D65's fourth pull request. It is an example, not a library stage: a ducker is catedyn's (section 8). |
| L9 | A band split. A multiband compressor (section 8) needs one, and catenae has none (`grep -rliE 'crossover\|linkwitz' include src examples` finds nothing). | By both tests it is catenae's: a loudspeaker's crossover serves someone with no interest in dynamics, and it transforms without deciding. It is not this work's; it is a design and a decision of its own when the multiband compressor is taken up. |

## 4. What a library outside needs: findings

The work is meant to find these. Each is a thing catenae does not yet offer an author outside,
with what showed it. By E6 they are of two kinds.

### 4.1 What any author outside needs

| | Finding | Shown by |
|---|---|---|
| F1 | **The seam.** Twelve names of `detail`. Mended (E3). | `lift --list`, `lift --public` |
| F2 | **The move is mechanical.** The nine library files, the two examples and the nine test files, rewritten by one script into namespace `catedyn` with every name of catenae's qualified (62 names, `names.txt`), build against a built checkout: the three images pass 87, 144 and 82 tests, and both examples print what catenae's print. | `carry` |
| F3 | **The check level does not reach an outside library's symbols.** catenae spells the level into an inline namespace so that two levels never link (CAT-ABI-001); its macros are "the library's own". The carried designer defines 9 functions and none names the level. | `nm --defined-only WORK/obj/dynamics_design.cpp.o \| grep ' T _ZN7catedyn' \| grep -c boundary` prints 0 of 9, after `carry` |
| F4 | **The test support is not a target.** The carried battery compiles two sources out of catenae's `tests/support/catenae_test/` by path and includes its harness and analysis headers by directory. `add_subdirectory` gives a consumer `catenae::catenae` and `catenae::trap_handler` and nothing of the battery's. The generic harness is how any author shows a stage meets the contract, so it is part of what is proved. | `carry.sh`, its compile lines |
| F5 | **The flags are not targets a consumer gets by contract.** The battery is built with contraction off, no exceptions and the warning sets, by targets (`catenae_contraction`, `catenae_no_exceptions`, `catenae_test_warnings`, `catenae_library_warnings`) that exist when catenae is a subdirectory but that nothing promises. | `grep -n 'add_library' CMakeLists.txt cmake/*.cmake` |
| F6 | **The compile-fail and link harnesses are CMake code inside catenae's `tests/`**, not functions a consumer can call. | `tests/compile_fail/CMakeLists.txt`, `tests/link/CMakeLists.txt:60` |
| F7 | **The carried tests still name two of `detail`**: `k_audit_level` and `converter`. Each has a public form (`CATENAE_CHECKS`, `convert<From, To, 1>::value`); the tests are rewritten to them at the seed. | `grep -rhoE 'catenae::detail::[a-z_0-9]+' WORK/out/tests`, after `carry` |

### 4.2 The workshop

These are catenae's own tools. By E6 catedyn uses them from a checkout of catenae at its pin, by
path, and they are not made a surface. A row here asks only that the tool can be pointed at a
second tree.

| | Finding | Shown by |
|---|---|---|
| F8 | **The source checks take another tree but not another name.** Every `scripts/check_*.py` has `--root`; the guard's prefix `CATENAE_` and the requirements' `CAT-` are written into them. Two options mend it. | `scripts/check_guards.py:23`, `scripts/check_requirements.py:35` |
| F9 | **The C ABI and the notebooks' bridge are catenae's own.** A notebook measures through `capi/catenae_manifest.h`'s rows and `notebooks/catenae_py.py`. How a second library's rows are added is not yet known. | `capi/`, `notebooks/` |
| F10 | **The cross targets are in catenae's tree.** A toolchain file is read before CMake can fetch anything, so a library that takes catenae by `FetchContent` cannot name `cmake/arm-cortex-m4-mps2.cmake` from it, nor the board's start-up under `platform/`. A checkout beside catedyn serves (Q3). | `cmake/`, `platform/` |
| F11 | **The harness is catenae's own**: `scripts/icount.py`, `ceilings.py` and `link_gate.py` over `bench/baselines.json` and `bench/ceilings.json`. Whether each takes a second tree's workloads and records is not yet known. | `bench/README.md` |

What the spikes did not try is section 9.

## 5. The pull requests (proposed)

### 5.1 The proof

Each is one pull request, in this order. Through all of them the dynamics are still built and
tested in catenae, unchanged: a fix in that time is made in catedyn, and catenae's copy is only
ever removed.

| | Where | What |
|---|---|---|
| CB1 | catenae | **The seam** (F1). Written on this branch: the twelve names public, four requirements and a compile-fail case, no bit moved; the battery passes (2,170 tests, GCC 13, `boundary`). |
| CB2 | catenae | **What the build offers an author** (F3 to F6): the level's word and the check macros stated public; targets a consumer may name for the test support, the flags and the warning sets; the compile-fail and link cases as functions in `cmake/`. Proved inside catenae by a small project that consumes it as an outside library would (`tests/consumer/`: one stage in another namespace, its test through the generic harness, one compile-fail case), which CTest configures and builds, so that the surface is tested without catenae naming catedyn (rule 7). With it, the two options of F8. |
| CB3 | catenae | **The key's client** (E7, L8): the keyed example, its battery and its page. Independent of CB2, and may come before it. |
| CB4 | catedyn | **The seed**: the library, its batteries and compile-fail cases, its requirements and their trace, `NOTICE.md`, the style checks, and CI on the hosted, sanitizer, Cortex-M and Hexagon legs, against catenae at a pinned commit. No `catenae/detail/` header and no `catenae::detail` name anywhere in it. |
| CB5 | catedyn | **The noise gate** (E8), written new from the literature, wholly outside: its design, its stage, its battery and its requirements. Everything it needs of catenae and cannot reach is a finding, recorded here and mended in catenae in general terms. |
| CB6 | catedyn | **The harness** (F11): the 29 rows and the four probe sets with their link gates, their numbers from a Bench run of catedyn's own, set beside catenae's last for the same rows. |

### 5.2 The decision

After CB6 the proof is whole, and the maintainer decides the removal with what it found in
hand: every finding, what each cost catenae, the same bits and the costs side by side (section
6), and what keeping two repositories in step has been like. Either answer leaves both
libraries sound:

- **The stages leave** (5.3). catedyn holds them and what follows.
- **The stages stay.** catedyn drops its copies of the four and holds the gate and the
  roadmap's stages, built on catenae's own; catenae keeps the seam, the consumer's project and
  the key's client, each of which it wanted anyway.

By E4 the first is expected. The decision is kept because the removal is the one part that
serves focus alone, and its cost inside catenae (L2 to L7) is better weighed after the proof
than before it. The time two copies exist is kept short: CB4 to CB6 follow one another, and
nothing else is taken up in the dynamics meanwhile.

### 5.3 The removal

| | Where | What |
|---|---|---|
| CB7 | catedyn | **The pages**: the examples, the C ABI's sections and the notebooks (F9), the guide's Dynamics and Leveling, the Fixed point page's section on the dynamics, and the pages on keyed dynamics (Q4). |
| CB8 | catenae | **The removal**: 3.1's files and rows go; 3.3's L2 to L7 are done; `PLAN.md`, `CLAUDE.md` and `NOTICE.md` say so; the umbrella, the amalgamation and `capi/exports.txt` shrink; the ceilings that covered the dynamics are measured again. |

## 6. What shows it is done

The first five are the proof's, judged at 5.2; the sixth is the removal's.

1. **No private name.** `check_detail.py`'s rule holds over the whole of catedyn, library
   included: stricter than catenae holds its own examples to.
2. **The same bits.** Every pin and fingerprint of the dynamics' batteries is the value it was
   in catenae, on every leg; each example prints what it printed; each workload prints the
   checksum catenae's baseline records.
3. **The same cost.** Each of the 29 rows is within the ratchet's tolerance of catenae's
   baseline on every key, or the difference is explained and the maintainer has read it.
4. **A stage written outside.** The gate meets the stage contract through the generic harness
   on every leg, and nothing was added to catenae that only the gate could use.
5. **The list.** Every change the work asked of catenae is a row of section 4 with the pull
   request that made it. That list, and that each row of 4.1 was general, is the proof the
   architecture is extensible; a row that could only be mended by a special case for catedyn
   is a failure, reported and not worked around.
6. **Rule 7.** After CB8, `grep -rniE 'compressor|limiter|expander|\bagc\b'` over catenae's
   headers, sources, tests, examples, requirements and bench finds nothing but prose that says
   where they went and the notices of what was carried.

## 7. What is open

| | Question | Recommendation |
|---|---|---|
| Q1 | The seam's public spellings: `one_q7_24` and `one_q4_27` (were `k_log_one`, `k_gain_one`), `ieee_fields<S>` with `bits`, `exponent` and `magnitude`, `held_t`, and the headers `catenae/shift.h`, `log_domain.h` and `ieee_fields.h`. | As written. They are named as `q7_24` and `q4_27` are, and public constants take no `k_`. |
| Q2 | Section 2: the statement, the second test (a stage that decides from the signal's content is outside), and rule 7. | All three, recorded in D66 when chosen. |
| Q3 | How catedyn takes catenae. | A full commit pinned in one file. `FetchContent` for a reader who clones catedyn alone; a checkout beside it, named by a cache variable, for CI and for work on both, which E6 and F10 need. No submodule: catenae has none. |
| Q4 | The split of D65's fourth pull request, the key's pages. | catenae's part is CB3: the keyed example and its page, the contract shown on the simplest stage. catedyn's part is in CB7: ducking and a de-esser. CC's row is amended to say so. |
| Q5 | The guide: one or two, and the Fixed point page (L2). | Two. catedyn's has Dynamics, Leveling and keyed dynamics, and opens by pointing at catenae's for the contracts. catenae's Fixed point page is rewritten around what stays, in CB8. |
| Q6 | The requirements' identifiers in catedyn. | `CDY-` with each number kept (`CAT-COMPRESSOR-013` becomes `CDY-COMPRESSOR-013`), so `NOTICE.md` maps them by one rule and an old citation is still found. |
| Q7 | Where CB stands to C9's freeze. | The proof (5.1) before it, whole: the seam and CB2 add to the public surface that C9 freezes, and the proof is the test of that surface. The removal may fall either side. |
| Q8 | Whether catenae's CI builds catedyn. | No (rule 7). catedyn's nightly builds against catenae's `main` beside its pin, and reports; a break found there is raised in catenae. Until C9 freezes the contracts this is the one guard against a change in catenae that breaks catedyn unseen, so it is part of CB4. |
| Q9 | catedyn's own files and builds. | Its own `CLAUDE.md`, `PLAN.md` (with section 8 as its roadmap), `.clang-format` and workflows. CMake alone until waf is asked for. |
| Q10 | catedyn's first commit. The repository is empty, and the first branch pushed to it becomes its default. | The maintainer makes `main` (or says it may be seeded with a first commit of `README.md` and `NOTICE.md` alone), and CB4 arrives by a pull request to it. |
| Q11 | The licence. | As catenae's (D33): none chosen, no identifier, the banner alone. |
| Q12 | The roadmap's order after the gate, and whether a band split is catenae's (L9). | Section 8's order; yes. |

## 8. catedyn's roadmap

The maintainer put these four on it (E4). None is designed: each is a line here, and gets a
design and a decision of its own in catedyn, as a stage does in catenae. The third column is
what each would show of the architecture that the carried stages do not, which is why the order
is proposed as it is; the fourth is what it is expected to ask of catenae, to be found out and
not assumed.

| | What | What it shows | What it may ask of catenae |
|---|---|---|---|
| 1 | **A noise gate.** A gain that closes below a threshold: two thresholds for hysteresis, a hold, a range it closes to, and a key (the gate that a kick drum opens). Part of this work (E8, CB5). | A stage written wholly outside, with a designer, a compiled source, fixed point and a key. | Unknown: finding it is the point. |
| 2 | **A ducker.** A gain that a key takes down by a set depth: a voice over music. `compressor` under `detect::key<K>` ducks already; a ducker states the depth and the hold a ducker is asked for. | Whether a second stage shares catedyn's kernel and detector as the four do (rule 5), and the key's contract from a stage not designed with it. | Nothing expected. |
| 3 | **A multiband compressor.** A band split, a compressor a band, and their sum. | Whether catenae's holders compose outside stages into one stage that is still a chain: the split, a compressor on each band's channels, the sum. | A band split (L9), which catenae does not have and which by the line is catenae's; perhaps a holder that runs one stage a band, as `planar_section` runs one a channel. |
| 4 | **A broadcast chain.** A high-pass, the leveler, a compressor and the look-ahead limiter, as one named thing with its designs. `examples/leveling.h`'s two strips are its nearest relatives. | Rule 6: how a library ships a chain, which is a type the caller writes, with the designs that make it what it is. | A way to name and document a shipped chain, if the examples' way (a constant in a header) is not enough. |

## 9. What this plan has not done

- catedyn is untouched: nothing has been written or pushed there.
- The seam is verified on x86-64 Linux with GCC 13 at `boundary` (the whole battery), with
  clang-tidy over the files it touched and the source checks. The `audit` level, Clang's and
  MSVC's builds, waf, the cross legs and the site were not run here; CI will.
- `carry` shows the library, its examples and its batteries. It did not carry the compile-fail
  cases, the C ABI, the notebooks or the bench, and it ran on one host with one compiler.
- `FetchContent` was not tried, nor a build of catenae as a subdirectory of another project
  beyond what `PROJECT_IS_TOP_LEVEL` already guards (`CMakeLists.txt:14` to `27`).
- No cost was measured. Section 6's third test is CB6's.
- F9 and F11 say what is not known of the workshop: neither the notebooks' bridge nor the
  bench's scripts were pointed at a second tree.
- Section 4 is what two spikes found. Writing the seed and the gate will find more; each
  becomes a row.
- The roadmap's four are named, not designed. No literature was read for them here.
