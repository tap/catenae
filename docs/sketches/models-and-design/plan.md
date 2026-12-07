<!-- Copyright 2026 Timothy Place -->

# An architecture model and design notebooks: the plan

2026-12-07, at `77d0171` (main after PR #58). A proposal: nothing here is decided until the
maintainer accepts it into `PLAN.md`, and where the two differ `PLAN.md` is right. It records the
maintainer's choices of 2026-12-07 (section 2), says what would be built on them and in what order,
and lists what is still his to decide (section 13). It is written to be audited, so each claim of
the repository is quoted with the command that reproduces it (section 14).

In one line: **SysML v2 for the architecture, executed notebooks for the detailed design of the
units**, each checked against the code by CI, and requirements in StrictDoc at two levels.

Contents: 1 what it answers; 2 what was chosen; 3 the levels; 4 the library's requirements; 5 the
architecture model; 6 the design notebooks; 7 what a requirement states; 8 what changes in the
rules; 9 the milestone, pull request by pull request; 10 what it costs; 11 what it does to an
assessment; 12 what would stop it; 13 what is open; 14 the numbers.


## 1. What it answers

A question of 2026-12-07 asked how an Automotive SPICE 4.0 assessment would read this repository,
and then how it would rate SWE.2 (software architectural design) and SWE.3 (software detailed
design and unit construction). The answer, from the repository alone and per base practice
(N, P, L, F: not, partly, largely, fully achieved), was a guess of L for most practices, with
these findings:

| Practice | Finding | Guess |
|---|---|---|
| SWE.2 BP1, static aspects | No architecture overview. The parts are described across `PLAN.md` (1,746 lines that mix decisions, milestones and measurements), seven contract pages and 91 cards; nothing lists the headers and sources by layer or says what may depend on what. | L |
| SWE.2 BP2, dynamic aspects | A state's lifecycle and the threads are described in D49, D9, D19, D44 and the contract pages, but not in one place, and there is no state or sequence view. | L |
| SWE.2 BP4, traceability to requirements | There are no software requirements above the components: the charter (section 2) has no identifiers and the 94 requirement documents have 0 Parent relations, so the requirements come from the architecture instead of being allocated to it. | P |
| SWE.3 BP1, static design | "Software unit" is not defined, and the depth is uneven: two stages had design documents and the rest have a card and their requirements. | L |
| SWE.3 BP2, dynamic design | Apart from those two documents, how a stage, its kernel and its designer work together is visible mostly in the code. | P to L |
| SWE.3 BP4, consistency and traceability | Requirements and detailed design are one artifact and the levels are not defined; and design documents are deleted. `docs/designs/agc.md` (1,361 lines, audited three times) was removed with PR #58, as `CLAUDE.md` required, and stands only in history at `e35c621`. | P |

It does not answer the process findings of the same assessment: no recorded approvals or
independent review (SUP.1, PA 2.2), no baselines and test evidence that expires with GitHub's 90
days (SUP.8, SWE.4 to 6), no problem or change records (SUP.9, SUP.10), no estimates (MAN.3).
Those need branch protection, tags with their reports and issues, and are outside this plan.


## 2. What was chosen

The maintainer's choices of 2026-12-07, by interview. Each was the recommended option.

| # | Question | Chosen |
|---|---|---|
| 1 | Is a detailed design kept? | Yes: design notebooks are a kept kind of document, changed with the code they describe. The rule that deletes a design when its stage's last pull request lands goes. |
| 2 | What are a component and a unit? | A component is one public header. Its units are the parts inside it with a design of their own: the designer's `make()`, the kernel, the run loop and state. The model describes components; the notebooks describe units. |
| 3 | Which components get a notebook? | Those that meet written criteria (section 6.2), about 10 to 15, backfilled in order of priority; the rule is written so an assessor sees why the rest have none. |
| 4 | What does a requirement state? | Only what is observable at the component's interface (section 7). A formula stays where its result is observable; internal structure moves to the notebook, in one sweep. |
| 5 | How does a notebook reach a unit? | Through a test-only shared library that may call `catenae::detail`, built by the notebooks job, never installed or exported. The public C ABI and `capi/exports.txt` do not change. |
| 6 | What does the SysML v2 model own? | Structure and behaviour: parts and ports per header, grouped by family; the dependencies allowed between them; the junction's two threads; a state's lifecycle; the build's variants; which library requirement each part serves. No equations and no numbers. |
| 7 | Which SysML v2 tool? | Chosen in the pilot: two candidates run on the same slice and one is pinned against written criteria (section 5.5). |
| 8 | Requirements above the headers? | `requirements/library.sdoc`: the charter's promises and the cross-cutting rules, with identifiers. Every component requirement gets a Parent among them, and the model allocates each to the parts that serve it. |
| 9 | The first notebook | `svf`: `docs/design/svf.md` and its numpy model, `docs/sketches/svf/model.py`. |
| 10 | The notebook's file | MyST Markdown as the source, paired by jupytext with the executed `.ipynb`, both committed; CI checks the pair and re-executes. |
| 11 | Where | `design/` at the root, beside `models/`. `docs/design/svf.md` moves into it. |
| 12 | When | The pilots first, ahead of what remains of CS (its harness and pages, a signal-rate cutoff) and of CG (the generators' ratchet rows, C ABI section and notebook), so CS's next pull request changes the notebook. |
| 13 | Published? | Yes: the site gains a Design section and the model's views. |


## 3. The levels

ASPICE asks that each level be defined, that each have its work product, and that the levels
trace to one another in both directions. catenae's, after this plan:

| Level | What it is | Its specification | Its design | Its verification |
|---|---|---|---|---|
| The library | catenae as built: the headers, the compiled core (`src/`), the C ABI (`capi/`) | `requirements/library.sdoc`, `CAT-LIB-nnn` (section 4) | The architecture model, `models/` (section 5) | The battery on every leg, the compile-fail and link tests, the ratchet and the ceilings |
| A component | One public header in `include/catenae/` (91 today), with the detail headers and compiled sources it owns, or a contract page's concept (stage, chain, junction, mailbox, analyzer, generator, the C ABI) | Its document in `requirements/`, as today, each requirement with a Parent in `library.sdoc` | Its card; its part in `models/`; its notebook in `design/` where section 6.2 gives one | Its battery: tests that cite its requirements with `@relation` |
| A unit | A part of a component with a design of its own: a designer's `make()` and the source that computes it, a kernel, the run loop and the state it keeps, a table and the generator that writes it | Its design element in the component's notebook, with an identifier `CAT-<AREA>-U<nn>` (section 6.4) | The same notebook; below the depth rule, the card and the code | Tests that cite its identifier with `@design`, and the notebook's assertions of the C++ against the design |

**Ownership.** Each of the 23 detail headers, the 29 sources and headers of `src/` and the files of
`capi/` belongs to exactly one component, recorded in the model (section 5.3). One that several
components use (`detail/bits.h`, `detail/shift.h`, `detail/log_domain.h`) belongs to the component
that defines its contract and is a dependency of the others. `tools/tablegen/` and
`tools/reference/` are not library code: a generator's method is the design of the table it writes
and is described in the notebook of the component that owns the table.

**The trace**, every arrow checked by a script (sections 4.3, 5.4, 6.4):

```
CAT-LIB-nnn  <--Parent--  CAT-<AREA>-nnn  <--@relation--  a test
     ^                         ^      \--@reqref--  the header's card
     | satisfies               | names its document
models/ part  --owns-->  header, detail headers, sources
     ^
     | "where it sits"
design/<name>.md  --declares-->  CAT-<AREA>-Unn  <--@design--  a test, a notebook assertion
```


## 4. The library's requirements

### 4.1 What `library.sdoc` holds

A new StrictDoc document under the existing grammar (`requirements/catenae.sgra`), with
identifiers `CAT-LIB-nnn`, each a WHEN and a THEN with its reason in words, as every other
requirement is. It is written from what `PLAN.md` already decides; it decides nothing new, and
each requirement's RATIONALE names the decision it comes from (a requirement may: rule 3 of
section 11.2 bars decision numbers from a header, not from a requirement's reason).

A draft of its titles, to be written in full in the first pull request:

| Group | Requirements (draft) | From |
|---|---|---|
| Scope | 1:1 stages (filters, gain, delay, mixing, nonlinearities, dynamics without a side chain); stages that change rate by a compile-time L/M; format, layout and wire conversion; transform-domain regions; the chain and its combinators; analyzers; generators and test signals; junctions, the asynchronous converter among them; mailboxes; conversion within a rate family and between 44.1 and 48 kHz | section 2 "In", D16, D55 |
| Memory and failure | No heap, ever; builds and runs with `-fno-exceptions -fno-rtti`; what can fail returns a `status` or an `expected`, outside the audio path; processing neither allocates, waits nor fails | D21, D22 |
| Shape | Channel counts, formats, ratios and layouts are compile-time; a chain is a type and its joints are proven when it is formed; a stage publishes how its output arrives | D6, D10, D13, D29, D35, D42 |
| State | A configuration is a small trivially copyable constant; state and workspace are plain aggregates, in `.bss` when static; all-zero storage means not yet reset | D34, D49, D50, D54 |
| Checks | Checks where a caller's buffers enter, always on; the library's own promises at a level the build chooses | D27 |
| Threads | Two threads meet only through a junction or a mailbox, one thread on each side | D19, D44 |
| Numbers | Each format's numeric contract is stated as numbers and pinned; `double` is the golden model, `float` the default, fixed point a tag over integers | D24, D36 |
| Build | Strict C++17, the same files clean at 17, 20 and 23; templates whose numbers matter are headers and the rest one static library; FFT back ends chosen per sample type at build time; the C ABI is a manifest | D2, D4, D28, D45 |
| Targets and cost | The battery passes on each leg of section 8; each stage's instruction count, size and stack are measured and gated | section 8 |

About 30 requirements. The charter's "Out" list is not a set of requirements (it states what the
library is not, not a failure mode); it becomes a `[TEXT]` node of the same document.

### 4.2 Parent links

Every one of the 650 requirements in today's 94 documents gets at least one `Parent` relation to
a `CAT-LIB` requirement, the three of `measure.sdoc` among them (they are the battery's
instruments', `tests/support/catenae_test/analysis.h`, and their parent is the requirement that
each format's numbers are pinned). The grammar already declares the relation and no document uses it. StrictDoc shows
each library requirement with its children on the site.

The links are written family by family by agents in one pull request (section 9, PR 5), and the
maintainer reviews each family's list before it is committed. Most are mechanical: a gain
requirement's parent is the scope requirement for 1:1 stages and, for its ramp, the one that
processing does not fail.

### 4.3 What the trace checks

`scripts/check_requirements.py` gains: every Parent resolves to a `CAT-LIB` identifier; once PR 5
lands, every component requirement has one; every `CAT-LIB` requirement has at least one child and
is satisfied by at least one part of the model (read from section 5.4's check). Before PR 5 the
first two are reported and not failed.


## 5. The architecture model

### 5.1 What it owns and what it does not

| It owns | It does not own |
|---|---|
| A `part def` for each component, its ports typed by the contract layer's `port def`s, its template parameters as attributes without values | A number: a latency, a Q format, a count, a tolerance (the cards and the tests) |
| Which files each component owns (section 3) | A requirement's text (StrictDoc); the model holds identifiers only |
| The families as packages, and the `dependency` relations allowed between parts and packages | An equation or an algorithm (the notebooks) |
| A state's lifecycle as a `state def`: all-zero, reset, processing, flushing, and a design set between calls | A chain a caller writes: C++'s types already prove every joint, and modelling chains would add nothing |
| The two threads of a junction and of a mailbox, as occurrences with their messages | The build's mechanics; only its variation points |
| The variation points: the check level, the FFT back end per format, flush-to-zero | |
| Which `CAT-LIB` requirement each part satisfies | |

### 5.2 Files

```
models/
  catenae.sysml          the root package: the library as a part, its families, its variation points
  contracts.sysml        the port defs, sample formats, stage, chain, junction, analyzer, generator, mailbox
  lifecycle.sysml        a state's lifecycle; a design set between calls
  threads.sysml          a junction's and a mailbox's two threads
  families/<family>.sysml  one per family, a part def per component with its files and its requirements
  requirements.sysml     generated from library.sdoc: one requirement usage per CAT-LIB, its id and title only
```

`requirements.sysml` is generated, as the tables are, and checked to be its generator's output, so
`satisfy` relations are native SysML and the text still has one home. Whether this or metadata on
the parts (`@Satisfies { uid = "CAT-LIB-003"; }`) reads better and checks more simply is one of the
pilot's findings.

A draft of the families, which PR 4 fixes:

| Family | Components |
|---|---|
| Contracts and vocabulary | `stage`, `stage_traits`, `junction_traits`, `analyzer_traits`, `generator_traits`, `port`, `ratio`, `span`, `expected`, `check`, `compiler`, `namespace`, `fwd`, `sample_format`, `sample_traits`, `narrow`, `table_view`, `one_to_one`, `named`, `profile`, `version`, `catenae` |
| Composition | `chain`, `parallel`, `steady`, `planar_section`, `oversample`, `emit`, `inject`, `tap` |
| Simple stages | `map`, `gain`, `delay`, `interleave`, `convert`, `mix`, `dither`, `sanitize`, `wire`, `pack`, `unpack` |
| Recursive filters | `biquad`, `biquad_design`, `ramped_biquad`, `svf`, `svf_design` |
| FIR and transforms | `fir`, `fir_design`, `fft`, `fft_fir`, `fft_fir_design`, `stft`, `window` |
| Dynamics and level | `compressor`, `limiter`, `expander`, `dynamics_design`, `agc`, `agc_design` |
| Analyzers | `peak_meter`, `rms_meter`, `ppm_meter`, `ppm_design`, `true_peak_meter`, `loudness_meter`, `loudness_design`, `autocorrelation`, `cross_correlation` |
| Generators | `tone`, `noise`, `pink_noise`, `impulse_train` |
| Rate conversion | `resample`, `nyquist_tables`, `rational_chain`, `iir_halfband`, `iir_thirdband`, `iir_cascade`, `iir_phase`, `iir_tables`, `guard_band`, `bridge`, `bridge_chain`, `bridge_tables` |
| Threads and clocks | `handoff`, `mailbox`, `feeding`, `fed_by`, `async`, `async_bank`, `async_servo` |
| The C ABI | `capi/` as one component, its manifest the parts it instantiates |

### 5.3 A sketch

Not yet run through a parser; the pilot's first task is to make it parse.

```sysml
package CatenaeContracts {
    private import ScalarValues::*;

    enum def SampleFormat { float32; float64; q15; q31; q4_27; }

    port def AudioPort {
        attribute format : SampleFormat;
        attribute channels : Natural;
    }

    part def Stage {
        port input : AudioPort;
        port output : ~AudioPort;
    }
}

package RecursiveFilters {
    private import CatenaeContracts::*;
    private import CatenaeLibraryRequirements::*;

    metadata def Owns { attribute paths : String[1..*]; }
    metadata def Specified { attribute document : String; }

    part def Svf :> Stage {
        @Owns { paths = ("include/catenae/svf.h", "include/catenae/detail/svf_kernel.h"); }
        @Specified { document = "requirements/svf.sdoc"; }
    }
    satisfy requirement LIB_ONE_TO_ONE_STAGES by Svf;
}

package Lifecycle {
    state def StateLifecycle {
        entry; then notReset;
        state notReset;     // all-zero storage
        state ready;
        state flushing;
        transition first notReset accept Reset then ready;
        transition first ready accept Flush then flushing;
        transition first flushing accept Reset then ready;
    }
}
```

### 5.4 The check that keeps it true

A model nobody checks drifts from the code, so `scripts/check_model.py` (with its self-tests in
`scripts/tests/`, as the other checks have) fails on:

1. **The tool.** The pinned tool reports an error or a warning on any file of `models/`.
2. **Coverage.** A file under `include/catenae/`, `src/` or `capi/` that no part owns, or that two
   own; a path the model names that does not exist. Generated files (`*_tables.h`,
   `src/async_bank_*.cpp`) are owned like any other.
3. **Dependencies.** An `#include` of a catenae file from a file of one part to a file of another,
   where the model declares no dependency between them or their packages. Includes are read from
   the sources, as `check_detail.py` reads them; `stage.h`, which a stage's header includes and which
   brings the contract layer, is a dependency on the contracts family and no other.
4. **Requirements.** A component part that names no document; a document in `requirements/` that no
   part names (other than `library.sdoc` and `measure.sdoc`, the battery's instruments'); a `CAT-LIB` requirement no part satisfies; a cited
   identifier no document declares; `requirements.sysml` that is not its generator's output.
5. **Variants.** The variation points' variants are not the build's: the values of
   `CATENAE_CHECKS`, of each `CATENAE_FFT_<FORMAT>`, and `CATENAE_FLUSH_TO_ZERO`, read from the
   CMake sources.
6. **The umbrella.** The parts marked public are not the 90 headers `catenae/catenae.h` includes
   (`check_umbrella.py` keeps that list whole already; this ties it to the model).

It runs in `style.yml`, which runs on every push and pull request; during the pilot it gates only
the slice and reports the rest.

### 5.5 Choosing the tool

The pilot runs two candidates on the same slice: the OMG's reference implementation
(SysML-v2-Pilot-Implementation, Java) and one open-source Python implementation, chosen at the
pilot's start by criterion 5. A commercial tool (Syside) is a candidate only if its terms allow
running it in CI without a paid licence. The maintainer pins one against these, each measured and
recorded:

1. **Conformance.** It accepts the slice with no error and no warning, and reports each of ten
   seeded defects (an undefined type, a redefinition of a missing feature, a transition to a
   missing state, a port conjugation that does not match, a duplicate name, an import of a
   missing package, a `satisfy` of a missing requirement, a metadata attribute of the wrong type,
   a cyclic specialization, a syntax error), each on its own line.
2. **CI.** It runs on `ubuntu-24.04` without a licence server or network beyond its pinned
   download (version and digest), and validates the slice in under two minutes.
3. **Readable.** `check_model.py` can read parts, metadata, dependencies and `satisfy` relations
   from it, through an API or an export, without parsing SysML itself.
4. **Views.** It, or a reader of its output with graphviz, draws the views of section 5.6 as SVG
   without a display.
5. **Continuity.** An OSI licence, or terms that allow CI use; a release in the last six months.
   catenae has no licence (D33), so only the tool's use in CI is at stake, not distribution.
6. **Writable by an agent.** An agent writes the second family's file with the tool's messages as
   its only feedback; the number of rounds to a clean file is recorded.

If no candidate meets 1 to 3, the model stops and the fallback of section 12 is taken.

### 5.6 Views

Generated from the model, never drawn by hand, and published under `/architecture/`: the families
and the dependencies allowed between them; the contract layer; a state's lifecycle; a junction's
two threads; the variation points. A family's view is generated on demand for its notebook's first
section. This changes section 11.1's rule that a figure of structure is drawn by hand as SVG, for
these views alone.


## 6. The design notebooks

### 6.1 Form

`design/<name>.md` is the source: a MyST Markdown notebook (jupytext's `md:myst` format), prose,
equations and code cells, which reads and diffs as `svf.md` does today. `design/<name>.ipynb`
beside it is the executed notebook, committed, written by `scripts/notebooks.py execute
design/<name>` (which converts the Markdown with jupytext and executes the result). CI checks that
the `.ipynb`'s sources are jupytext's reading of the Markdown, then re-executes it and compares its
text outputs and figure digests with the committed ones, as it does the guide's 18 notebooks.

A design notebook has no word budget (rule 4 of section 11.2 is for the README, the cards and the
guide). It has the rule that keeps the guide's notebooks honest instead: a number is printed by a
cell from the code or the model, never typed.

### 6.2 The depth rule

A component, or a group of components that share one design (a stage and its designer; a family
that shares a kernel), gets a notebook when at least one of these holds:

- **(a)** its designer computes a design by a method chosen among alternatives, not by a closed
  form a cited standard gives;
- **(b)** it has a fixed-point arithmetic of its own: more than one rounding point, guard bits, or
  saturation inside a recursion;
- **(c)** its correctness rests on internal structure that no observable requirement states, so
  the sweep of section 7 moves something out of its requirements;
- **(d)** it runs on two threads or two clocks;
- **(e)** it is carried from another library and the literature it cites does not fully state its
  method.

Otherwise its card, its requirements and its code are its design, and its part in the model says
so: `@Design { notebook = "none"; }` beside the criterion it was judged against. The verdict for
each of the 91 is recorded in the model in PR 4. A draft:

| Notebook | Components | Criteria |
|---|---|---|
| `svf` (the pilot) | `svf`, `svf_design`; `detail/svf_kernel.h`, `src/svf_design.cpp` | a, b |
| `agc` | `agc`, `agc_design`; restored from `e35c621` | a, b |
| `dynamics` | `compressor`, `limiter`, `expander`, `dynamics_design`; `detail/dynamics_kernel.h`, `detail/log_domain.h` | a, b, c |
| `biquad` | `biquad`, `biquad_design`, `ramped_biquad`; `detail/biquad_kernel.h`, `detail/iir_fixed.h`, `detail/recursive_tail.h` | a, b |
| `rational` | `fir`, `fir_design`, `resample`, `rational_chain`, `nyquist_tables`; `detail/fir_kernel.h`, the table generator | a, b, e |
| `iir_rate` | `iir_halfband`, `iir_thirdband`, `iir_cascade`, `iir_phase`, `iir_tables`, `guard_band`; `detail/iir_allpass.h`, the designers in `tools/tablegen/` | a, b, e |
| `bridge` | `bridge`, `bridge_chain`, `bridge_tables` | a, e |
| `async` | `async`, `async_bank`, `async_servo`; `detail/async_resampler.h` | a, d, e |
| `fft` | `fft`; `src/fft*.cpp`, the integer engine and the back ends | b, e |
| `fft_fir` | `fft_fir`, `fft_fir_design` | a, b |
| `stft` | `stft`, `window` | a, b |
| `loudness` | `loudness_meter`, `loudness_design`, `true_peak_meter`, `ppm_meter`, `ppm_design` | a, b |
| `threads` | `handoff`, `mailbox`, `feeding`, `fed_by` | d |
| `pink_noise` | `pink_noise`; `src/pink_noise_design.cpp` | a |

Fourteen. `gain` and `mix` are near (b) in fixed point (a Q4.27 level and a ramp) and are judged
in PR 4.

### 6.3 What a design notebook holds

1. **Where it sits.** Read from the sources when it runs, never copied: the family's view from the
   model, with the components it covers; each component's requirements (identifier and title)
   from `requirements/*.sdoc`, each with the tests that cite it from their markers; each card's
   table from its header.
2. **The units.** Each unit with its identifier as a MyST target, its interface, its valid ranges
   and their units (frames, nepers, dB, Q formats), what it keeps, and where it is (file and
   function).
3. **The design and why.** The method and its derivation, the literature it is written from, and
   each alternative set aside, with a labelled prototype where one was measured.
4. **The code against the design.** The C++ unit, through the bridge, and the design's model where
   there is one, on the same inputs, on the same axes, with an assertion and its tolerance for each
   comparison. A model is labelled as a model; the C++ is always shown.
5. **How it behaves in time.** Latency, tails, a ramp, a design set between calls, the component's
   part of a state's lifecycle.
6. **Its limits.** Each Limit requirement with a figure that shows it.
7. **What is open.**

**The model's place.** A design model (svf's numpy, agc's C++ programs) is a second implementation.
Before the C++ exists it is the prototype. After, it stays only where it is an independent
reference, as `tools/reference/`'s scipy is, or where a change is being designed that the C++ does
not have yet; elsewhere the notebook plots the C++ alone beside the design's equations.

### 6.4 Unit identifiers and the trace

A unit's identifier is `CAT-<AREA>-U<nn>` (`CAT-SVF-U03`), declared once as a MyST target before
its heading in the Markdown. It has two digits and a `U` so the requirement pattern
(`CAT-...-nnn`) never matches it. A test that verifies a unit cites it with
`// @design(CAT-SVF-U03)`, beside any `@relation` it carries; StrictDoc does not read it. A
notebook's assertion cell cites the units it checks with the same marker in a comment.

The trace (`check_requirements.py`, or a `check_design.py` beside it) fails on: a unit identifier
declared twice; one that no test and no assertion cell cites; an `@design` marker that no notebook
declares. Its rule that every test cites a requirement becomes: every test cites a requirement or a
unit.

### 6.5 The bridge

`design/bridge/*.cpp` are compiled into `catenae_design`, a shared library built only with
`-DCATENAE_BUILD_DESIGN=ON`: never installed, not in `capi/exports.txt`, no ABI promised, free to
include `catenae/detail/`. It is compiled with the battery's flags, contraction off, so its bits
are the battery's, at the boundary level. It is held to the style checks, the guards, the naming and
`clang-tidy`, and is exempt from `check_detail.py` as the tests are. Its Python side,
`design/catenae_design_py.py`, loads it by ctypes and shares its loader with
`notebooks/catenae_py.py`.

### 6.6 CI and its time

The notebooks job (`ci.yml`) took 11 min 29 s on main's run 47853011776. Fourteen notebooks in it
would pass its 30-minute limit, so the design notebooks run in a job of their own beside it, with
`catenae_design` built and `notebooks/requirements.txt` gaining jupytext. Each design notebook's
default path must execute within three minutes on that runner. A sweep longer than that (svf's
model takes about a quarter of an hour in full, `svf.md` section 13) writes its results to a
committed data file under `design/data/`, which the notebook reads; `scripts/notebooks.py execute
--full` writes it again, and a push to `main` checks that it is still the full run's output, as
C++20 and 23 are checked there.

`design/` is not under `docs/`, so a change to it runs `ci.yml`.

### 6.7 On the site

`scripts/build_site.sh` renders each committed `.ipynb` with nbconvert (pinned in
`tools/strictdoc/requirements.txt`'s environment or one of its own) under `/design/`, without
executing, and the model's views under `/architecture/`; `check_links.py` covers both. A card whose
component has a notebook gains one line under its requirements line, "Its design is
`design/<name>.md`.", linked to the rendered page.


## 7. What a requirement states

**The rule.** A requirement's THEN states only what can be checked at the component's interface:
its inputs and outputs (to the bit where its contract fixes bits), its design and what it reports
(latency, tail, residue, a status), its compile-time properties and its measured cost. A formula
stays when every quantity it names is one of those or is defined in the requirement from them. A
quantity that exists only inside the component (a state word, the grid of an intermediate value, a
window's algorithm, the layout of a table, the order of operations where the bits do not show it)
is a unit's design: it moves to the notebook, and the tests that pinned it cite the unit.

**What it moves, and what it does not.** catenae's contracts fix output bits (`PLAN.md` D24, D36),
so a formula that defines the output from the input and the design is observable and stays.
CAT-LIMITER-001, which defines each frame's gain through a reduction rounded to 2^-12 neper, a
maximum over L + 1 frames and a mean, names only quantities it defines from the input and the
design: it stays. What moves is the method behind such a promise (that the maximum is kept by
Lemire's streaming algorithm, how a sum is carried in limbs), which today is in RATIONALE fields,
cards or nowhere. So the sweep may move far fewer requirements than it rewords, and the notebooks
gain the method more than they take statements. The first step of the sweep is the list, by
family, with each verdict, before anything moves.

**The six detail documents.** `biquad_kernel`, `fir_kernel`, `iir_fixed`, `log_domain`,
`async_resampler` and `shift` (21 requirements) specify units, not components. Under choice 4 they
become unit design elements of their notebooks (open question O1).


## 8. What changes in the rules

Proposed text for the maintainer, applied in PR 1 once he accepts it:

| Where | Change |
|---|---|
| D32 | Four kinds of document become six: the README, the guide, the reference, the record, **the architecture model** (`models/`, SysML v2) and **the design notebooks** (`design/`), each of the last two kept and changed with the code it describes. The requirements are at two levels, the library's (`library.sdoc`) and each component's. |
| D46 | The site carries the model's views (`/architecture/`) and the rendered design notebooks (`/design/`). |
| D60, new | The levels and their homes (section 3); what a requirement states (section 7); the depth rule (6.2); unit identifiers and `@design` (6.4); the test-only bridge (6.5); the tool pinned after the pilot (5.5). |
| 11.1 | Two rows: the architecture (what are the parts, how may they depend and interact, which requirement does each serve; for the maintainer, a reviewer, an assessor; SysML v2, its views generated) and a design notebook (how does this component work inside, why this way, and does the code do what the design says; same readers; MyST, executed against the C++). The figures rule excepts the model's views. |
| 11.2 | Rule 2: the card's Design line. Rule 1: the model holds identifiers and structure, never a requirement's text or a number. |
| 11.4 | A component that meets the depth rule ships its notebook, and its part in the model, in the same change as its code, written by the code's author (D53 covers the guide alone). |
| `CLAUDE.md` | The rule that `docs/designs/` is deleted when a stage's last pull request lands goes; `models/`, `design/`, `check_model.py` and the commands join the map. |
| Glossary | Rows for *component*, *unit*, *design notebook*, *part* (the model's) and *library requirement*. |
| `docs/contracts/conventions.md` | Parent relations, unit identifiers, `@design`. |
| Workflows | `style.yml` runs `check_model.py`; `ci.yml` gains the design notebooks' job; `docs.yml` builds the two new sections. |


## 9. The milestone, pull request by pull request

Called CM here; its name is the maintainer's. Each pull request ends with its checks green on every
leg it touches.

| PR | Contents | Done when |
|---|---|---|
| 1. The levels | Section 8's text in `PLAN.md` and `CLAUDE.md`; the glossary rows; `conventions.md`; `requirements/library.sdoc` (about 30, plus the "Out" list as text); `check_requirements.py` reading Parent relations, reporting what is missing | The site shows `library.sdoc`; the trace reports 650 requirements without a parent and fails on none |
| 2. The model's pilot | `models/` with the contract layer, the recursive filters' family (so it meets the svf notebook), the lifecycle, a junction's threads (`handoff` as the instance) and the variation points; both candidate tools in one CI job with the ten seeded defects; `check_model.py` gating the slice and reporting the rest; the slice's views on the site; the findings (`M1`, `M2`, ...) in `docs/sketches/models-and-design/findings.md` | Each criterion of 5.5 measured for both tools |
| 3. The notebooks' pilot | `design/`: jupytext pinned, `scripts/notebooks.py` over `design/` with the pairing check, `catenae_design` and its Python side, unit identifiers and `@design` in the trace, the design notebooks' CI job, `/design/` on the site; `design/svf.md` from `docs/design/svf.md` and `model.py`, its long sweeps as data, svf's tests citing its units where the sweep says; a defect seeded into the svf kernel on a scratch branch, which the notebook must catch, its run recorded | svf's notebook passes CI in its budget and fails on the seeded defect |
| Review | The maintainer judges both pilots against their criteria: the tool pinned or the model stopped; the notebook's form kept or changed. Recorded as a decision. | |
| 4. The whole model | Every file owned; the dependencies declared and gated; every document named; the allocation complete; the depth verdict on every part; all views | `check_model.py` gates everything |
| 5. Parent links and the list | Every component requirement's Parent, family by family, reviewed by the maintainer; the trace fails on a missing one; section 7's list of verdicts by family | The trace gates Parents; the list is accepted |
| 6 to 18. The notebooks | One a pull request, in the order of 6.2's table after svf: `agc` from `e35c621`, then `dynamics`, `biquad`, `iir_rate`, `rational`, `bridge`, `async`, `fft`, `fft_fir`, `stft`, `loudness`, `threads`, `pink_noise`. Each moves what section 7's list moves for its components, re-points their tests and adds the card's Design line | Each notebook passes CI in its budget |

CS's next pull requests (its harness and pages; the cutoff at signal rate) change `design/svf.md`
with their code, as section 8's 11.4 row requires.


## 10. What it costs

These are estimates, not measurements, so they are given as sizes and not as time.

| Work | Size |
|---|---|
| `library.sdoc` | About 30 requirements, each with its reason |
| Parent links | 650 relations, about one to three per requirement |
| The model | The pilot slice a few hundred lines; the whole model under a thousand, a guess the pilot corrects |
| `check_model.py` and its self-tests | Of the size of `check_requirements.py` |
| svf's notebook | `svf.md`'s 1,906 lines and `model.py`'s 1,307, less sections 14 to 16 (the pull requests, the decisions, what would stop the work), which are `PLAN.md`'s |
| agc's notebook | `agc.md`'s 1,361 lines at `e35c621` and its C++ models, which the notebook calls through the bridge or retires for the C++ |
| Twelve more notebooks | Written from the code, the cards, the requirements, the audits and `NOTICE.md`'s sources; each several hundred lines |
| CI | One more job, under 14 × 3 minutes of execution on a pull request; one more on main for the full sweeps |
| Each later change | A component's notebook and its part change with its code |


## 11. What it does to an assessment

A guess from the repository alone, as the first one was, if the plan is carried out:

| Practice | Before | After | Why |
|---|---|---|---|
| SWE.2 BP1 | L | F | One work product for the static architecture, checked against the files and includes |
| SWE.2 BP2 | L | F | The lifecycle and the threads in one place, with views |
| SWE.2 BP4 | P | L to F | Library requirements, allocated to parts, every component requirement with a parent |
| SWE.3 BP1 | L | F | The unit defined; depth set by a written rule |
| SWE.3 BP2 | P to L | L | Dynamic behaviour in each notebook, for the components that have one |
| SWE.3 BP4 | P | L | Levels defined; units with identifiers that tests cite; design kept and checked against the code |

The process findings of section 1 stand, and with them capability level 2.


## 12. What would stop it

| Risk | Then |
|---|---|
| No SysML v2 tool meets criteria 1 to 3 | The model stops after PR 2. The fallback is a component map in a plain data file (TOML), `check_model.py` over it, and a Markdown architecture page with generated views; SWE.2 reaches about the same place without SysML. |
| A notebook cannot meet its three minutes even with its sweeps as data | Its slow cells move to a generator under `tools/reference/` with `--check`, as the third-band rows did. |
| The pairing makes changes harder to review, not easier | The pilot's review drops the `.ipynb` from the commit and builds it in CI only. |
| Outputs that differ between hosts | The guide's notebooks already print digests of figures, not images; a design notebook that prints a float prints it at a stated precision. |
| The upkeep for one maintainer | The depth rule is the lever: fewer notebooks, each kept. A notebook the maintainer would not keep is not written. |
| The sweep finds the requirements already mostly observable | Then it rewords and moves little, and the notebooks are the place the methods are written down for the first time; that is the finding to record, not a failure. |


## 13. What is open

| # | Question | The plan's assumption until he answers |
|---|---|---|
| O1 | The six detail documents (21 requirements): unit design elements in notebooks, or unit specifications kept in StrictDoc? | Notebooks, by choice 4 |
| O2 | Unit identifiers as MyST targets with `@design`, or a StrictDoc document of unit design per notebook? | MyST targets |
| O3 | The milestone's name and the decision's number | CM and D60 |
| O4 | Whether `docs/sketches/svf/model.py` stays once the notebook carries it (`svf.md`'s O8 left it to him) | It moves into the notebook; `model_as_audited.py` and `audit_checks.py` stay as the audit's record |
| O5 | Whether a notebook prints requirement titles (re-executed when a title changes) or identifiers alone | Titles |
| O6 | The "Out" list as text, or as requirements of a new kind | Text |
| O7 | Where the plan's audit and its response go | `docs/audits/2026-12-07-models-and-design-plan.md` and its response |


## 14. The numbers

Each from the tree at `77d0171` unless it says otherwise, run from the repository's root.

| Number | Command |
|---|---|
| 91 public headers | `ls include/catenae/*.h \| wc -l` |
| 90 of them in the umbrella | `grep -c '#include "catenae/' include/catenae/catenae.h` |
| 23 detail headers | `ls include/catenae/detail/*.h \| wc -l` |
| 23 sources and 6 headers in `src/` | `find src -name '*.cpp' \| wc -l`; `find src -name '*.h' \| wc -l` |
| 94 requirement documents | `ls requirements/*.sdoc \| wc -l` |
| 650 requirements, 110 of them Limits | `grep -h '^UID:' requirements/*.sdoc \| wc -l`; `grep -h '^KIND: Limit' requirements/*.sdoc \| wc -l` |
| 0 Parent relations | `grep -h 'TYPE: Parent' requirements/*.sdoc \| wc -l` |
| 1,128 `@relation` markers | `grep -rh '@relation(' tests \| wc -l` |
| 21 requirements in the six detail documents | `for d in biquad_kernel fir_kernel iir_fixed log_domain async_resampler shift; do grep -c '^UID:' requirements/$d.sdoc; done` |
| 60 requirements of `svf` and `svf_design` | `grep -c '^UID:' requirements/svf.sdoc requirements/svf_design.sdoc` |
| `svf.md` 1,906 lines, `model.py` 1,307 | `wc -l docs/design/svf.md docs/sketches/svf/model.py` |
| `agc.md` 1,361 lines at `e35c621` | `git show e35c621:docs/designs/agc.md \| wc -l` |
| The notebooks job, 11 min 29 s | `gh api repos/tap/catenae/actions/runs/47853011776/jobs --jq '.jobs[] \| select(.name \| test("Notebooks")) \| [.started_at, .completed_at]'` |
| 18 guide notebooks | `ls notebooks/*.ipynb \| wc -l` |
| `PLAN.md` 1,746 lines | `wc -l < PLAN.md` |
