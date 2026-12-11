<!-- Copyright 2026 Timothy Place -->

# An architecture model and design notebooks: the plan

2026-12-07, at `77d0171` (main after PR #58), revised 2026-12-08 after its audit
(`docs/audits/2026-12-07-models-and-design-plan.md`, 47 findings) by the maintainer's choices A to
K of that day. The response (`docs/audits/2026-12-07-models-and-design-plan-response.md`) says
what was done about each finding. This is a proposal: nothing here is decided until the
maintainer accepts it into `PLAN.md`, and where the two differ `PLAN.md` is right. It records his
choices (section 2), says what would be built on them and in what order, and records his answers
to its open questions (section 13). Each claim of the repository is quoted with the command that
reproduces it (section 14).

**Amended 2026-12-11.** The maintainer asked whether an architecture should not define the
interfaces: what each component offers, how components call one another, and what they pass.
The model as piloted does not. Section 5.7 proposes that it does, from a draft on the slice that
OpenSysML validates and three checks prototyped over it. The sections it changes say "(5.7)"
where they do; its open questions are O10 to O23 (section 13), each with a recommendation. None of
the amendment is decided.

In one line: **SysML v2 for the architecture, executed notebooks for the detailed design of the
units that need one**, each checked against the code, and requirements in StrictDoc at two levels,
the library's verified as the components' are.

Contents:
1. What it answers.
2. What was chosen.
3. The levels.
4. The library's requirements.
5. The architecture model.
6. The design notebooks.
7. Constraints.
8. What changes in the rules.
9. The work, change by change.
10. What it costs.
11. What it does to an assessment.
12. What would stop it.
13. What was open, and the answers.
14. The numbers.


## 1. What it answers

A question of 2026-12-07 asked how an Automotive SPICE 4.0 assessment would read this repository,
and then how it would rate SWE.2 (software architectural design) and SWE.3 (software detailed
design and unit construction). The ratings are N, P, L and F (not, partly, largely and fully
achieved). The answer, from the repository alone and per base practice, was a guess of L for most
practices, with these findings:

| Practice | Finding | Guess |
|---|---|---|
| SWE.2 BP1, static aspects | No architecture overview. The parts are described across `PLAN.md` (1,746 lines that mix decisions, milestones and measurements), seven contract pages and 91 cards. Nothing lists the headers and sources by layer, or says what may depend on what. | L |
| SWE.2 BP2, dynamic aspects | A state's lifecycle and the threads are described in D49, D9, D19, D44 and the contract pages, but not in one place, and there is no state or sequence view. | L |
| SWE.2 BP4, traceability to requirements | There are no software requirements above the components. The charter (section 2) has no identifiers, and the 94 requirement documents have 0 Parent relations, so the requirements come from the architecture instead of being allocated to it. | P |
| SWE.3 BP1, static design | "Software unit" is not defined, and the depth is uneven: two stages had design documents, and the rest have a card and their requirements. | L |
| SWE.3 BP2, dynamic design | Apart from those two documents, how a stage, its kernel and its designer work together is visible mostly in the code. | P to L |
| SWE.3 BP4, consistency and traceability | Requirements and detailed design are one artifact and the levels are not defined. A working design under `docs/designs/` is deleted when its stage's last pull request lands: `agc.md` (1,361 lines, audited three times) went with PR #58 and stands only in history at `e35c621`. `docs/design/svf.md` is not under that rule. | P |

**What it does not do.** It does not raise a capability level on its own (finding 16). SWE.2 is at
level 1 before and after it, and SWE.3 reaches level 1 at most. Level 2 needs every base practice
at F, and also the process attributes of level 2:
- recorded approvals and independent review (SUP.1, PA 2.2);
- baselines whose test evidence outlives GitHub's 90 days (SUP.8, SWE.4 to SWE.6);
- problem and change records (SUP.9, SUP.10);
- estimates (MAN.3).

The cheap part of that is the change CP of section 9, done first and apart from this milestone
(choice K). The rest stays out of scope, as `PLAN.md` section 8 defers a safety plan and an
assessment.

So each part has to pay for itself in what it does for the library:
- **The library's requirements** state what catenae as a whole promises, each with how it is
  verified. Today the whole is promised only in prose, and "no heap" has no test.
- **The model** is the one place that says which component owns which file and what may include
  what. A script holds it to the code, so a change that crosses a layer is caught.
- **The design notebooks** keep the method behind a numeric contract: why a designer searches as
  it does, and why a fixed-point state has the width it has. Each is written down once, checked
  against the C++ it describes, and not deleted when the stage lands.


## 2. What was chosen

**The maintainer's choices of 2026-12-07,** by interview. Each was the recommended option. A row
marked "revised" was changed by the choices of 2026-12-08 that follow.

| # | Question | Chosen |
|---|---|---|
| 1 | Is a detailed design kept? | Yes: design notebooks are a kept kind of document, changed with the code they describe. The rule that deletes a design when its stage's last pull request lands goes. |
| 2 | What are a component and a unit? | A component is one public header. Its units are the parts inside it with a design of their own: the designer's `make()`, the kernel, the run loop and state. The model describes components; the notebooks describe units. A component below the depth rule is one unit (choice F). |
| 3 | Which components get a notebook? | Those that meet written criteria (section 6.2). *Revised by F and G:* the criteria are tightened, and the backfills are written when their component next changes, or at C9. |
| 4 | What does a requirement state? | *Revised by C:* requirements are not moved. A THEN that fixes bits through a method is labelled a constraint (section 7), in each notebook's pull request. |
| 5 | How does a notebook reach a unit? | Through a test-only shared library that may call `catenae::detail`. It is built by the design workflow and is never installed or exported. The public C ABI and `capi/exports.txt` do not change. |
| 6 | What does the SysML v2 model own? | Structure and behaviour: parts and ports per header, grouped by family; the dependencies allowed between them; the junction's two threads; a state's lifecycle; the build's variants; which library requirement each part serves. No equations and no numbers. |
| 7 | Which SysML v2 tool? | Chosen in the pilot. *Revised by E:* the candidates and the first criterion are as section 5.5 now states them. |
| 8 | Requirements above the headers? | `requirements/library.sdoc`. *Revised by A, B and D:* each has its verification, a decision names the library requirements it led to, and the Parent links are generated from the model. |
| 9 | The first notebook | `svf`. *Revised by H:* with `threads` beside it. |
| 10 | The notebook's file | MyST Markdown as the source, paired by jupytext with the executed `.ipynb`. Both are committed; CI checks the pair and re-executes. |
| 11 | Where | `design/` at the root, beside `models/`. `docs/design/svf.md` moves into it. |
| 12 | When | The pilots first, ahead of what remains of CS (its harness and pages, a signal-rate cutoff) and of CG (the generators' ratchet rows, C ABI section and notebook). *Revised by G and K:* the change CP comes before them, and the backfills follow their components. |
| 13 | Published? | Yes: the site gains a Design section and the model's views. |

**The maintainer's choices of 2026-12-08,** on the audit. Each was the audit's recommendation.

| Choice | Findings | Chosen | Where |
|---|---|---|---|
| A | 1, 2 | The levels are mapped to the assessment model's work products: `CAT-LIB` is SWE.1, and a component's requirements are its behaviour in the architecture, verified by its battery (SWE.5). Each `CAT-LIB` names how it is verified, the trace resolves it (SWE.6), and a scan of the link stage gives "no heap" a test. | 3, 4.1, 4.3 |
| B | 4 | Decisions name the library requirements they led to, as rule 3 reads. A requirement gives its reason in words. The generators' scope waits on D55's acceptance. | 4.1, 8 |
| C | 3, 12 | Label, don't move: a constraint is a kind of requirement, applied in each notebook's pull request. The six detail documents stay in StrictDoc. | 7 |
| D | 5 | One source for the allocation: each part names its default parents by kind, with overrides; a generator writes the Parent relations; a check holds each Parent to its part's `satisfy` set. | 4.2, 5.4 |
| E | 6 to 9 | SysML is kept, with these changes: families drawn from the include graph, with no cycle between them; native `satisfy` with `reqId`; a check ties the lifecycle and the threads to the code and the requirements; criterion 1 as exact snippets; the second candidate chosen by criterion 1, OpenSysML admitted. | 5 |
| F | 14 | The depth rule is tightened and (c) is dropped. A component below it is one unit whose card states its ranges and units, which a check reads. The table is redone with evidence in PR 1. | 6.2 |
| G | 17 to 19 | svf, agc and every new design now. The rest when their component next changes in design, or at C9, each audited. | 8, 9 |
| H | 19, 37 | The pilot is svf and `threads`, with a change of method seeded that keeps the outputs. | 9 |
| I | 11 | A unit is anchored by a raw `<a id>`, rendered by nbconvert. | 6.4 |
| J | 21 | The design notebooks and the model have a workflow of their own. | 6.6 |
| K | 16 | The level-2 items come first, as a small change apart from this milestone. | 9 |


## 3. The levels

ASPICE asks that each level be defined, that each have its work product, and that the levels
trace to one another in both directions. catenae's, after this plan:

| Level | What it is | Its specification | Its design | Its verification |
|---|---|---|---|---|
| The library | catenae as built: the headers, the compiled core (`src/`), the C ABI (`capi/`) | `requirements/library.sdoc`, `CAT-LIB-nnn` (section 4) | The architecture model, `models/` (section 5) | Each requirement's own verification (section 4.1), resolved by the trace |
| A component | One public header in `include/catenae/` (91 today) with the detail headers and compiled sources it owns, or a contract page's concept (stage, chain, junction, mailbox, analyzer, generator, the C ABI) | Its document in `requirements/`, as today, each requirement with a generated Parent in `library.sdoc` | Its part in `models/`; its card | Its battery: tests that cite its requirements with `@relation` |
| A unit | Below the depth rule, the component itself. Above it, a part with a design of its own: a designer's `make()` and the source that computes it, a kernel, the run loop and the state it keeps, a table and the generator that writes it | Below the rule, the component's card and requirements. Above it, its design element in the component's notebook, with an identifier `CAT-<AREA>-U<nn>` (section 6.4) | The same | Tests that cite the unit's identifier with `@design`, which run on every leg, and the notebook's assertions of the C++ against the design |

**The assessment model's work products.** These are the PAM 4.0 information items, and the reading
the audit found fits (finding 2). ASPICE 4.0 has no component requirements: a component's
behaviour is part of the architecture (item 04-04, "individual functional and non-functional
behavior of the software component"), verified at SWE.5.

| What | Information item | Process |
|---|---|---|
| `library.sdoc` | 17-00 Requirement | SWE.1 |
| Each `CAT-LIB` verification as the trace resolves it | 08-60 Verification measure; 15-52 Verification results | SWE.6 |
| `models/` | 04-04 Software architecture | SWE.2 |
| A component's requirements and card | 04-04, the component's behaviour | SWE.2 |
| A component's battery (`@relation`) | 08-60; 15-52 | SWE.5 |
| A design notebook; a card below the depth rule | 04-05 Software detailed design | SWE.3 |
| The code | 11-05 Software unit | SWE.3 |
| Tests citing units (`@design`), notebook assertions | 08-60; 15-52 | SWE.4 |
| A requirement of kind Constraint | 17-00, a design constraint | the level it is written at |
| The scripts' reports (the trace, `check_model.py`, the pairing) | 13-51 Consistency evidence | SWE.1 to SWE.6, BP traceability |

**Ownership.** Each file of `include/catenae/` and `src/` but the umbrella, 142 of them, belongs
to exactly one family and one component (section 5.2; `families.py` checks it). The umbrella,
`catenae.h`, stands above them all.
- **A shared detail header** (`detail/shift.h`, `detail/with.h`, `detail/made.h`, `detail/bits.h`)
  belongs to the component that defines its contract, and is a dependency of the others. Where no
  component does, it belongs to the contract layer.
- **The generated `catenae/config.h`** comes from `tools/config/config.h.in`, which belongs to
  `compiler`.
- **`capi/`** is one component. The 15 headers of `examples/` it compiles are outside the library,
  and its part names them as such.
- **`tools/tablegen/` and `tools/reference/`** are not library code. A generator's method is the
  design of the table it writes, and is described where that table's component is.

**The trace.** Every arrow is checked by a script (sections 4.3, 5.4 and 6.4):

```
CAT-LIB-nnn  <--Parent (generated)--  CAT-<AREA>-nnn  <--@relation--  a test
  |    ^                                  ^      \--@reqref--  the header's card
  |    | satisfy                          | names its document
  |  models/ part  --owns-->  header, detail headers, sources
  |    ^
  |    | "where it sits"
  |  design/<name>.md  --declares-->  CAT-<AREA>-Unn  <--@design--  a test, a notebook assertion
  |
  +--VERIFIED_BY--> its children's tests | a test's @relation | a CI job | an inspection record
D-nn (PLAN.md section 1) --names--> CAT-LIB-nnn
```


## 4. The library's requirements

### 4.1 What `library.sdoc` holds

A new StrictDoc document under the existing grammar (`requirements/catenae.sgra`), with
identifiers `CAT-LIB-nnn`. Each is a WHEN and a THEN with its reason in words, as every other
requirement is. It is written from what `PLAN.md` already decides, and decides nothing new.

**The grammar gains two things:**
- **A third KIND, `Constraint`,** beside `Promise` and `Limit` (section 7).
- **A field `VERIFIED_BY`,** which the trace requires of a `CAT-LIB` requirement and refuses on any
  other. It takes one value per line:
  - `test`: one or more tests cite it with `@relation`, as any requirement is cited.
  - `children`: every requirement whose Parent it is, is cited by a test.
  - `job <workflow>/<job id>`: a CI job that runs on every pull request. The trace checks that the
    workflow defines the job.
  - `inspection <path>`: a record in the repository that says what was inspected, by whom and when.
    The trace checks that the file exists and names the requirement.

**Where decisions are named (choice B).** No RATIONALE names a decision. Rule 3 of section 11.2
reads "a decision of section 1 names the requirements it led to, not the other way round", so PR 1
adds to each decision row of `PLAN.md` the `CAT-LIB` identifiers it led to.

**A draft of its titles,** to be written in full in PR 1:

| Group | Requirements (draft) | Kind | Verified by |
|---|---|---|---|
| Scope | 1:1 stages (filters, gain, delay, mixing, nonlinearities, dynamics without a side chain); stages that change rate by a compile-time L/M; format, layout and wire conversion; transform-domain regions; the chain and its combinators; analyzers; junctions, the asynchronous converter among them; mailboxes; conversion within a rate family and between 44.1 and 48 kHz; the measurement harness. Generators and test signals join when D55 is accepted (it is *Proposed*). | Promise | `children` |
| Memory and failure | No heap, ever. It builds and runs with `-fno-exceptions -fno-rtti`. What can fail returns a `status` or an `expected`, outside the audio path. Processing neither allocates, waits nor fails. | Promise | "No heap" by `test`, through a scan of the link stage: no object of the compiled core, and no translation unit of a probe image, references `malloc`, `calloc`, `realloc`, `free`, `aligned_alloc` or an `operator new` or `delete`. The scan reads undefined symbols, so a C library's own start-up does not count. It is a `link_gate` case beside `HasNoSoftwareDouble`. The build flags by `job`, the legs of section 8; the rest by `children`. |
| Shape | Channel counts, formats, ratios and layouts are compile-time. A chain is a type, and its joints are proven when it is formed. A stage publishes how its output arrives. | Promise | `test` (the compile-fail battery) and `children` |
| State | A configuration is a small trivially copyable constant. State and workspace are plain aggregates, in `.bss` when static. All-zero storage means not yet reset. | Promise | `test` and `children` |
| Checks | Checks where a caller's buffers enter, always on; the library's own promises at a level the build chooses. | Promise | `test` (the link tests at both levels) |
| Threads | Two threads meet only through a junction or a mailbox, one thread on each side. | Promise | `children`; the sanitizer leg by `job` |
| Numbers | Each format's numeric contract is stated as numbers and pinned. `double` is the golden model, `float` the default, fixed point a tag over integers. | Promise | `children` |
| Build | Strict C++17, the same files clean at 17, 20 and 23. | Promise | `job` |
| Build | Templates whose numbers matter are headers and the rest one static library. FFT back ends are chosen per sample type at build time. The C ABI is a manifest. | Constraint (finding 36) | `inspection` of the model, whose check 2 holds the files to it |
| Targets | The library builds and its battery passes on each target of section 8. | Promise | `job`, one line per leg |
| Cost | Each stage's instructions, size and stack on each target are measured, and a change that moves one past its tolerance or ceiling fails until its record is changed with a reason. | Promise | `job` (the ratchet and the ceilings) |

About 30 requirements. The charter's "Out" list is not a set of requirements: it states what the
library is not, not a failure mode. It becomes a `[TEXT]` node of the same document.

### 4.2 Parent links, generated (choice D)

Every component requirement gets a Parent among the `CAT-LIB` requirements, and none is written
by hand. Each component's part in the model names its default parents by kind, as metadata: the
`CAT-LIB` identifiers a Promise, a Limit and a Constraint of its document descend from. An
override names one requirement and its parents. For example, `gain`'s Promises descend from the
1:1 scope requirement, and its ramp requirement also from "processing does not fail".

A generator, `scripts/write_parents.py`, reads the model and writes each requirement's `Parent`
relations into `requirements/*.sdoc`. `--check` fails when a document is not its output, as the
tables' checks do. A5 estimated about 100 overrides; PR 5 measures it, and the maintainer reviews
each family's defaults and overrides before they are committed.

`measure.sdoc`'s three requirements are the battery's instruments
(`tests/support/catenae_test/analysis.h`), not the library's. They take no Parent, and the trace
says so by name.

StrictDoc fails a dangling Parent (A3 found this with 0.33.0), so Parents arrive whole, in one pull
request, with the generator.

### 4.3 What the trace checks

`scripts/check_requirements.py` gains these checks:
- Every Parent resolves to a `CAT-LIB` identifier, and every component requirement other than
  `measure.sdoc`'s has one.
- Every `CAT-LIB` requirement has a `VERIFIED_BY` that resolves, and no other requirement has one.
- Every `CAT-LIB` requirement whose verification is `children` has at least one child.
- Every `CAT-LIB` requirement is satisfied by at least one part of the model (read from check 4 of
  section 5.4).

From PR 1, `test`, `job` and `inspection` fail when they do not resolve. A `children` verification
cannot resolve before PR 5 brings the Parents. Until then the trace reports each such requirement
with its count of children, and fails on it from PR 5. This is the only requirement the plan
exempts, and the exemption ends at a stated pull request.


## 5. The architecture model

### 5.1 What it owns and what it does not

| It owns | It does not own |
|---|---|
| A `part def` for each component, its ports typed by the contract layer's `port def`s, its template parameters as attributes without values, typed and in their order (5.7) | A number: a latency, a Q format, a count, a tolerance (the cards and the tests) |
| Each contract's operations, as `action def`s of the contract layer: what each takes, gives and changes, as parameters with a direction, typed by the contract's items (a state, a workspace, frames on a port, a design, a count), and whether it changes what it is called on. Each component's own operations the same way (5.7) | What an operation does: its requirements say that, and its battery shows it |
| The calls between components: a `ref part` for each component that another's operation calls, and in that operation a `perform` of the operation it calls (5.7) | A call between the functions of one component: its notebook's, if it has one |
| Which files each component owns (section 3) | A requirement's text (StrictDoc): the model holds identifiers only |
| The families as packages, and the `dependency` relations allowed between parts and packages | An equation or an algorithm (the notebooks) |
| The lifecycles, as `state def`s: a stage's (not yet reset, ready, flushing, and a design set between calls), and a junction's and a mailbox's, which rest at zero and keep no such word (D49) | A chain a caller writes: C++'s types already prove every joint |
| The two threads of a junction and of a mailbox, as occurrences with their messages, each message the operation it calls (5.7) | The build's mechanics; only its variation points |
| The variation points: the check level, the FFT back end per format, flush-to-zero, the C++ standard | The dynamics inside one component (`steady`'s priming, the servo's modes, a ramp's law): a unit's design, in its notebook |
| Which `CAT-LIB` requirements each part satisfies, and its default parents by kind | |

### 5.2 Files and families

```
models/
  catenae.sysml          the root: the library as a part holding a usage of each family; the umbrella; the variation points
  contracts.sysml        the port defs, sample formats, stage, chain, junction, analyzer, generator, mailbox and their operations (5.7); the metadata defs
  lifecycle.sysml        a stage's lifecycle; a junction's and a mailbox's
  threads.sysml          a junction's and a mailbox's two threads
  families/<family>.sysml  one per family: a part def and a part usage per component, its files and its requirements
  requirements.sysml     generated from library.sdoc: one requirement usage per CAT-LIB, its id as the reqId, its title
```

**The families.** They are drawn from the include graph, not from the components' purposes
(finding 6). They form layers with no cycle between them:
- `docs/sketches/models-and-design/families.py` reads every quoted include of the public headers,
  the detail headers and `src/` (local includes such as `"bessel_i0.h"` among them);
- over the 142 files, the umbrella aside, it finds no file owned twice or by none, and no cycle
  between families;
- the contracts are the lowest layer. Composition, simple stages, recursive filters, FIR and
  transforms and generators rest on them alone. Dynamics rests on simple stages, analyzers on
  recursive filters, rate conversion on both, and threads and clocks on FIR and transforms (the
  table's last column; section 14).

| Family | Components, and the detail headers and sources they own | Depends on |
|---|---|---|
| Contracts | `namespace`, `compiler` (and `tools/config/config.h.in`), `version`, `check`, `fwd`, `span`, `expected`, `ratio`, `port`, `sample_format`, `sample_traits`, `narrow`, `table_view`, `named`, `one_to_one`, `stage`, `stage_traits`, `junction_traits`, `analyzer_traits`, `generator_traits`, `chain`; `detail/shift.h`, `bits.h`, `with.h`, `made.h`, `residue.h`, `views.h`, `arrival.h`, `detect.h`; `src/version.cpp`, `src/handler/trap.cpp` | — |
| Composition | `parallel`, `steady`, `planar_section`, `emit`, `inject`, `tap` | Contracts |
| Simple stages | `map`, `gain`, `delay`, `interleave`, `convert`, `mix`, `dither`, `sanitize`, `wire`, `pack`, `unpack`; `detail/log_domain.h`, `log_domain_tables.h`; `src/wire.cpp` | Contracts |
| Recursive filters | `biquad`, `biquad_design`, `ramped_biquad`, `svf`, `svf_design`; `detail/biquad_kernel.h`, `iir_fixed.h`, `recursive_tail.h`, `svf_kernel.h`; `src/biquad_design.cpp`, `svf_design.cpp` | Contracts |
| Dynamics and level | `compressor`, `limiter`, `expander`, `dynamics_design`, `agc`, `agc_design`; `detail/dynamics_kernel.h`; `src/dynamics_design.cpp` | Contracts, Simple |
| FIR and transforms | `fir`, `fir_design`, `fft`, `fft_fir`, `fft_fir_design`, `stft`, `window`; `detail/fir_kernel.h`, `fft_fir_kernel.h`; `src/fft*.cpp`, `src/fft*.h`, `fir_design.cpp`, `window.cpp`, `bessel_i0.h` | Contracts |
| Analyzers | `peak_meter`, `rms_meter`, `ppm_meter`, `ppm_design`, `true_peak_meter`, `loudness_meter`, `loudness_design`, `autocorrelation`, `cross_correlation`; `detail/meter.h`; `src/meter.cpp`, `loudness_design.cpp`, `ppm_design.cpp` | Contracts, Recursive |
| Generators | `tone`, `noise`, `pink_noise`, `impulse_train`; `detail/xorshift.h`; `src/pink_noise_design.cpp` | Contracts |
| Rate conversion | `resample`, `oversample`, `profile`, `nyquist_tables`, `rational_chain`, `iir_halfband`, `iir_thirdband`, `iir_cascade`, `iir_phase`, `iir_tables`, `guard_band`, `bridge`, `bridge_chain`, `bridge_tables`; `detail/rational_pins.h`, `bridge_pins.h`, `iir_allpass.h` | Contracts, Simple, Recursive |
| Threads and clocks | `handoff`, `mailbox`, `feeding`, `fed_by`, `async`, `async_bank`, `async_servo`; `detail/async_resampler.h`; `src/async_bank_*.cpp`, `async_servo.cpp` | Contracts, FIR (`bessel_i0.h`) |
| The C ABI | `capi/` as one component, its manifest the parts it instantiates | every family |
| The umbrella | `catenae.h`, above every family | every family |

**Compared with the draft the audit read:**
- `chain` and `stage` are in the contracts. `stage.h` includes `chain.h`: a stage's header includes
  the chain.
- `oversample` and `profile` are in rate conversion. `oversample.h` includes `resample.h`, and
  `profile.h` includes `detail/rational_pins.h`.
- The integer log domain is in the simple stages, where `gain` applies its Q4.27 level. Dynamics
  builds on it, and `agc` uses `convert` and `sanitize`.
- The umbrella is a part above every family.

A generated file is owned by its generator's output list, not by a glob: `src/async_bank_*.cpp`
would also take in the hand-written `async_bank_design.cpp` (note 45).

### 5.3 A sketch

The form below is A2's, from the audit. It validates with no error on the OMG pilot 0.63.1 and on
OpenSysML 0.13.0, by A2's runs, and the OpenMBEE reader reads its allocation as `satisfied ...
reqId/shortName: CAT-LIB-001 by RecursiveFilters::svf`. Its points:
- the requirement usage carries the identifier as its `reqId`, `<'CAT-LIB-001'>`, in the generated
  package;
- `satisfy` refers to that usage by its identifier and names a part *usage* (`svf`), not a
  definition;
- the metadata definitions are the contract layer's;
- a note is `doc /* ... */`, which the model keeps, not `//`, which it drops;
- the port has a directed feature, so its conjugate means something.

```sysml
package CatenaeLibraryRequirements {
    requirement <'CAT-LIB-001'> oneToOneStages;
}
package CatenaeContracts {
    private import ScalarValues::*;
    enum def SampleFormat { float32; float64; q15; q31; q4_27; }
    item def Frames;
    port def AudioPort {
        out item frames : Frames;
        attribute format : SampleFormat;
        attribute channels : Natural;
    }
    part def Stage {
        port input : ~AudioPort;
        port output : AudioPort;
    }
    metadata def Owns { attribute paths : String[1..*]; }
    metadata def Specified { attribute document : String; }
}
package RecursiveFilters {
    private import CatenaeContracts::*;
    private import CatenaeLibraryRequirements::*;
    part def Svf :> Stage {
        @Owns { paths = ("include/catenae/svf.h", "include/catenae/detail/svf_kernel.h"); }
        @Specified { document = "requirements/svf.sdoc"; }
    }
    part svf : Svf;
    satisfy 'CAT-LIB-001' by svf;
}
package Lifecycle {
    item def Reset;
    item def Flush;
    state def StateLifecycle {
        entry; then notReset;
        state notReset { doc /* all-zero storage */ }
        state ready;
        state flushing;
        transition first notReset accept Reset then ready;
        transition first ready accept Flush then flushing;
        transition first flushing accept Reset then ready;
    }
}
```

The metadata for default parents (section 4.2) and for what a transition pins (check 9) is not in
the sketch. Its form is the pilot's first task, validated on both tools before anything is built
on it. The form of the operations and the calls is 5.7's, validated on OpenSysML.

### 5.4 The checks that keep it true

A model nobody checks drifts from the code, so `scripts/check_model.py`, with its self-tests in
`scripts/tests/`, fails on any of these:

1. **The tool.** The pinned tool reports an error or a warning on any file of `models/`, by exit
   status and with a file and a line. If the tool gives neither, a wrapper does: the OMG pilot's
   interpreter exits 0 on an error and locates it by cell (A2), so pinning the pilot means a
   wrapper.
2. **Coverage.** A file under `include/catenae/`, `src/`, `tools/config/` or `capi/` that no part
   owns, or that two own. A path the model names that does not exist. A generated file is named
   by its generator's output list.
3. **Dependencies.** An include of any form (`"catenae/..."`, or a local one as `src/` writes
   them) from a file of one part to a file of another, where the model declares no dependency
   between them or their packages. A dependency between packages in both directions, directly or
   through others. The umbrella part is exempt, as the top. *Amended (5.7):* within a family the
   rule is the parts'. An include from one part's file to another part's needs a `ref part` or a
   `dependency` between the two, and a declared one must be reached, directly or through another
   include; a cycle between parts fails. Between families the packages' rule stands, and the
   contract layer is held for cycles alone (O17).
4. **Requirements.**
   - A component part names its document, a shared document, or none with a reason. Today
     `catenae`, `stage_traits`, `junction_traits`, `analyzer_traits`, `generator_traits`,
     `agc_design`, `iir_phase` and `nyquist_tables` have no document of their own stem (finding
     27).
   - A document in `requirements/` that no part names, other than `library.sdoc` and
     `measure.sdoc`.
   - A `CAT-LIB` requirement no part satisfies, or a part that satisfies none.
   - A `satisfy` that declares a requirement instead of naming one, or names one outside the
     generated package.
   - A `requirements.sysml` that is not its generator's output.
5. **Variants.** The variation points' variants are not the build's. The values of
   `CATENAE_CHECKS`, of each `CATENAE_FFT_<FORMAT>`, of `CATENAE_FLUSH_TO_ZERO` and of the C++
   standard are read from all three places that define them: `CMakeLists.txt`, `wscript`
   (`FFT_CHOICES`) and `scripts/amalgamate.py`.
6. **The umbrella.** The parts marked public are not the 90 headers `catenae/catenae.h` includes.
7. **Parents.** A Parent the generator wrote that is not among its part's `satisfy` set, which an
   override could name.
8. **The seeded defects.** The tool's misses that criterion 1 records (section 5.5), checked here
   instead. A cyclic specialization is one, if the pilot is pinned.
9. **The lifecycles and the threads.**
   - Each transition's accepted item names an operation of the contract it models: `reset`,
     `flush`, `set_design` for a stage, `restart` for a junction. The check finds the member
     function in the contract's header.
   - Each transition names the requirement that pins it, and a test cites that requirement.
   - Each message of a thread names a member function of its component and a requirement.
     *Amended (5.7):* a message carries the operation it calls, an `action def`, and the part that
     receives it has an operation of that definition, which check 11 compiles.

   This is what makes the views more than drawings: a renamed operation or an unpinned transition
   fails (finding 9).
10. **Ranges.** A part below the depth rule whose card's `Limits` row does not name each template
    parameter of its class template other than the sample type, with a range, or say "none".
11. **Interfaces** (5.7). A part's class does not offer an operation the model gives it, with the
    parameters, the result and the `noexcept` the model states, or does not take the template
    parameters the model lists, in their order and of their kinds. A contract's attribute is not a
    static member of the type stated. The check is C++ that `check_model.py` generates from the
    model and the battery compiles, so it runs on every leg and compiler, at every instance the
    battery runs.
12. **Calls** (5.7). An operation that `perform`s another part's whose name its part's code (its
    comments aside) does not contain, or whose callee's files its part's files do not reach by
    includes. A call into a contract is held to its name alone, since its callee is a template
    parameter.
13. **The other direction, reported** (5.7). A public member that a part's class documents and
    that no operation or attribute of the part, its contract or its facets names. It reads the
    XML of a Doxygen run with `docs/Doxyfile`'s settings and its XML on. It gates nothing until
    the maintainer chooses (O22).

It runs in `style.yml`, which runs on pushes to `main` and on pull requests, and in the design
workflow (section 6.6). During the pilot it gates only the slice and reports the rest.

### 5.5 Choosing the tool

The pilot runs two candidates on the same slice:
- the OMG's reference implementation (SysML-v2-Pilot-Implementation, Java);
- the headless validator that best meets criterion 1, of any language. A2's measurements
  (the audit's note 39) put OpenSysML (Go, Apache-2.0) there. The pilot measures it again.

A commercial tool (Syside) is a candidate only if its terms allow running it in CI without a paid
licence, and A2 found that they do not. The maintainer pins one against these criteria, each
measured and recorded:

1. **Conformance.** It accepts the slice with no error and no warning. Nine seeded defects are
   written as exact snippets in `models/tests/`, each with the diagnostic expected:
   1. an undefined type;
   2. a redefinition of a missing feature;
   3. a transition to a missing state;
   4. a duplicate name;
   5. an import of a missing package;
   6. a `satisfy` of a missing requirement;
   7. a metadata attribute of the wrong type;
   8. a cyclic specialization;
   9. a syntax error.

   It must report each, or `check_model.py` must (check 8), and the record says which. A port
   conjugation that does not match is dropped: A2 did not establish that the specification makes
   it an error. A duplicate name reported as a warning counts, since check 1 fails on warnings.
2. **CI.** It runs on `ubuntu-24.04` without a licence server or network beyond its pinned
   download (version and digest), and validates the slice in under two minutes. A2's runs: the
   pilot 7.2 s and 11.6 s, OpenSysML 0.15 s and 0.21 s, on 40 and 989 lines.
3. **Readable.** `check_model.py` can read parts, metadata, dependencies and `satisfy` relations
   from it, through an API or an export, without parsing SysML itself.
4. **Views.** It, or a reader of its output with graphviz, draws the views of section 5.6 as SVG
   without a display.
5. **Continuity.** An OSI licence, or terms that allow CI use; a release in the last six months;
   and the project's history and backing, stated (note 40: three candidates first appeared after
   May 2026). catenae has no licence (D33), so only the tool's use in CI is at stake, not
   distribution.
6. **Writable by an agent.** An agent writes the second family's file with the tool's messages as
   its only feedback, and the number of rounds to a clean file is recorded.

If no candidate meets criteria 1 to 3, the model stops and the fallback of section 12 is taken.

### 5.6 Views

The views are generated from the model, never drawn by hand, and published under `/architecture/`:
- the families and the dependencies allowed between them;
- the contract layer;
- the lifecycles;
- a junction's two threads;
- the variation points;
- *amended (5.7):* the interfaces, a family at a time: each part with its template parameters and
  its operations, each operation with what it takes, gives and changes, and the contract it meets;
- the calls, a family at a time: which part's operation calls which other part's, and the
  includes declared between parts;
- the interactions: each sequence, each message the operation it calls with what it passes and
  the requirements that pin it.

A family's view is generated on demand for a notebook's first section. This changes section
11.1's rule that a figure of structure is drawn by hand as SVG, for these views alone.
`check_links.py` reads links inside an SVG as well as an HTML page (finding 23).

### 5.7 Interfaces and calls (the amendment of 2026-12-11)

The model as piloted states each part's files, ports and template parameters, and which parts
may include which. It does not state what a part offers, what it calls or what passes between
them: an operation appears only as a name in check 9, and a call between components only as an
include. Yet that is what an architecture is read for, by a reviewer and by an assessor (SWE.2
BP1 asks for the interfaces). This section proposes that the model states them, and that checks
hold them to the code as checks 2 and 3 hold the files and the includes.

The evidence is a draft over the slice and three checks prototyped over it, in
`docs/sketches/models-and-design/interfaces/`. `measure.sh` prints every number this section
quotes, its output kept in `measured.txt`, and the findings I1 to I10 are recorded in
`findings.md`. It is throwaway, like the plan; nothing in `models/` or `scripts/` changes until
the maintainer has read it.

**What the model would state.**
1. **Operations.** Each contract's operations are `action def`s of the contract layer, each
   parameter with a direction (`in`, `out`, `inout`) and an item: a state, a workspace, frames on
   a named port, a design, a spec, a report, a latency, a count. A contract's `part def` has an
   operation of each, and a component has them by specializing it. A component's own operations
   are stated the same way (`handoff`'s `serves`, `biquad_design`'s `from_table`), and a
   component that does more than its contract redefines the operation (`action :>> run`). An
   operation that changes what it is called on is marked `@Mutating` (a stage's `set_design`,
   each of a mailbox's); the others are `const` in C++.
2. **Template parameters**, as attributes in their order, each typed: a format, a count, or an
   enumeration of the part's own. Their order and kinds are what C++ checks.
3. **Calls.** An operation that calls another component's says so: a `ref part` names the
   component, and the operation `perform`s the callee's. A call into a contract (`fed_by` pulls
   from any junction) names the contract, not a component.
4. **Interactions.** A message of a thread carries the operation it calls, so a sequence says
   what passes: `push(inout st : State, in sink : Frames, out kept : Natural)` from the producer
   to the ring.

**The sketch.** The draft is laid over `models/`, and OpenSysML validates it with `-strict` and
no error. Of the contract layer, the operations below; the stage's others (`outputs_for`,
`frames_needed`, `latency`, the two tails), the junction's and the mailbox's are written the same
way (`interfaces/models/contracts.sysml`):

```sysml
package CatenaeContracts {
    item def State;   item def Workspace;   item def Frames;   item def Design;
    item def StageLatency;   item def JunctionLatency;   item def Report;   item def Value;

    action def Run {
        doc /* The work, trusted: consumes all of input, returns the frames written to output. No
             * allocation, no failure, no boundary check. */
        inout st : State;
        inout ws : Workspace;
        in input : Frames;
        out output : Frames;
        out written : Natural;
    }
    action def SetDesign {
        doc /* A new design, between calls and never during one; it cannot fail. */
        @CatenaeMetadata::Mutating;
        in design : Design;
    }
    action def Push {
        doc /* Exactly one thread, the producer: the frames accepted. */
        inout st : State;
        in sink : Frames;
        out kept : Natural;
    }
    action def Pull {
        doc /* Exactly one other thread, the consumer: always fills its output, silence where it
             * could not supply; returns the real frames. */
        inout st : State;
        out source : Frames;
        out real : Natural;
    }
    action def JunctionLatencyOf {
        doc /* A junction's latency in source frames, which breathes with its fill. */
        in st : State;
        out latency : JunctionLatency;
    }

    part def Stage {
        port input : ~AudioPort;
        port output : AudioPort;
        attribute input_group : Natural;
        attribute output_quantum : Natural;
        attribute is_in_place : Boolean;
        attribute has_exact_latency : Boolean;
        action run : Run;
        action outputs_for : OutputsFor;
        action frames_needed : FramesNeeded;
        action latency : LatencyOf;
        action tail_frames : Tail;
        action practical_tail_frames : Tail;
        exhibit state lifecycle : CatenaeLifecycle::StageLifecycle;
    }
    part def Designed {
        action design : DesignOf;
        action set_design : SetDesign;
    }
    part def Junction {
        port sink : ~AudioPort;
        port source : AudioPort;
        attribute capacity_frames : Natural;
        attribute largest_push : Natural;
        action push : Push;
        action pull : Pull;
        action restart : Restart;
        action report : ReportOf;
        action latency : JunctionLatencyOf;
        action reset : Reset;
    }
}
```

`biquad` in full, as drafted (`interfaces/models/families/recursive_filters.sysml`, which drafts
its designer, the two kernels, `ramped_biquad`, `svf`, its kernel and its designer the same way):

```sysml
part def Biquad :> CatenaeContracts::Stage, CatenaeContracts::RestsAtZero,
                   CatenaeContracts::Designed, CatenaeContracts::MadeByDesigner {
    doc /* biquad<S, Ch, Sections, Overflow>: a cascade of second-order sections. */
    @Owns { paths = "include/catenae/biquad.h"; }
    @Public { header = "include/catenae/biquad.h"; }
    @Specified { documents = "requirements/biquad.sdoc"; }
    attribute S : Format;
    attribute Ch : Natural;
    attribute Sections : Natural;
    attribute Overflow : BiquadOverflow;

    ref part designer : BiquadDesign {
        doc /* make() asks it for a design; the latency, tails and residue are the design's. */
    }
    ref part kernel : BiquadKernel {
        doc /* The floating-point sections. */
    }
    ref part fixedKernel : IirFixed {
        doc /* The fixed-point sections. */
    }
    action :>> run {
        perform kernel.biquad_cascade_block;
        perform fixedKernel.biquad_fixed_block;
    }
    action :>> make {
        perform designer.make;
    }
    action :>> latency {
        perform designer.latency;
    }
    action :>> tail_frames {
        perform designer.tail_frames;
    }
    action :>> practical_tail_frames {
        perform designer.practical_tail_frames;
    }
}
```

`handoff` in full (`interfaces/models/families/threads_and_clocks.sysml`). Its operations are the
junction's, so it states only its parameters and the one operation of its own:

```sysml
action def Serves {
    doc /* static constexpr: whether pulls of up to largest_pull frames never run it dry, when
         * quantum divides every push and every pull. */
    in largest_pull : Natural;
    in quantum : Natural;
    out serves : Boolean;
}
part def Handoff :> CatenaeContracts::Junction {
    doc /* handoff<S, Ch, Capacity, Target, Push>: a ring of frames between two threads of
         * one clock, paying out from a fill of Target frames. */
    @Owns { paths = "include/catenae/handoff.h"; }
    @Public { header = "include/catenae/handoff.h"; }
    @Specified { documents = "requirements/handoff.sdoc"; }
    @Detailed { notebook = "design/threads.md"; }
    attribute S : Format;
    attribute Ch : Natural;
    attribute Capacity : Natural;
    attribute Target : Natural;
    attribute Push : Natural;
    action serves : Serves;
}
```

And an interaction whose messages carry operations (`interfaces/models/threads.sysml`, beside
`HandoffThreads`, whose messages are the junction's four):

```sysml
occurrence def RedesignAcrossThreads {
    doc /* A design made on a control thread reaches a running stage on the audio thread. */
    part control : Thread;
    part audio : Thread;
    part stage : RecursiveFilters::Biquad;
    part designer : RecursiveFilters::BiquadDesign;
    part box : ThreadsAndClocks::Mailbox;

    message make of Make from control to stage { @Pinned { requirements = "CAT-STAGE-017"; } }
    message design of Make from stage to designer { @Pinned { requirements = "CAT-BIQUAD-DESIGN-001"; } }
    message post of Post from control to box { @Pinned { requirements = "CAT-MAILBOX-001"; } }
    message take of Take from audio to box { @Pinned { requirements = ("CAT-MAILBOX-001", "CAT-MAILBOX-002"); } }
    message set of SetDesign from audio to stage { @Pinned { requirements = "CAT-STAGE-014"; } }
    message run of Run from audio to stage { @Pinned { requirements = "CAT-BIQUAD-001"; } }
}
```

**What a reader sees.** `views.py` draws these from the export, in `check_model.py`'s style, into
`interfaces/views/`: the interfaces of the contracts and of `biquad`, its designer, `handoff` and
`mailbox` (`interfaces.svg`); the calls between the slice's parts and the includes declared
between them (`calls.svg`); and the two interactions (`handoff_threads.svg`,
`redesign_across_threads.svg`).

![The contracts' operations, and biquad, its designer, handoff and mailbox with theirs](interfaces/views/interfaces.svg)

![Which part's operation calls which, and the includes declared between parts](interfaces/views/calls.svg)

![A design made on a control thread reaching a running biquad on the audio thread](interfaces/views/redesign_across_threads.svg)

**How it is held to the code.** Three checks (section 5.4, checks 11 to 13), and checks 3 and 9
change.
- **Check 11 compiles the interfaces.** `check_model.py` writes a C++17 header from the model,
  and the battery compiles it. For each part with a public header it is a partial specialization
  of `catenae_model::conforms` over the part's class template, whose template parameters are the
  part's attributes, in order (a format is `typename`, a count `std::size_t`, an enumeration the
  part's own `catenae::` enumeration). A contract's attribute is a static member of the type
  stated. Each operation is three `static_assert`s: the call its parameters spell compiles, it
  returns the one result that is not frames (or `void`), and it is `noexcept`. Of `biquad`'s
  `run`, as generated:

  ```cpp
  // run : CatenaeContracts::Run, from RecursiveFilters::Biquad
  template <typename P> using run_call = decltype(std::declval<const P&>().run(
      std::declval<typename P::state&>(), std::declval<typename P::workspace&>(),
      std::declval<typename P::input_port::input_view>(),
      std::declval<typename P::output_port::output_view>()));
  static_assert(is_detected<run_call, Part>, "RecursiveFilters::Biquad: run(state&, workspace&, "
                "input_port::input_view, output_port::output_view) const does not compile (CatenaeContracts::Run)");
  static_assert(returns<run_call, Part, std::size_t>, "RecursiveFilters::Biquad: run does not return std::size_t (CatenaeContracts::Run)");
  static_assert(nothrow<run_nothrow, Part>, "RecursiveFilters::Biquad: run is not noexcept (CatenaeContracts::Run)");
  ```

  An item is spelled by a table: a state, a workspace, a design and a report are the part's
  `state`, `workspace`, `design_type` and `report_type`; frames are the view of the port the
  parameter names (`input` is `input_port::input_view`, `source` is `source_port::output_view`);
  a stage's and a junction's latency are `stage_latency` and `junction_latency`; `Made` is
  `expected<P, status>`; a count is `std::size_t`. An `inout` is a reference, an `in` item a
  `const` reference; a `@Mutating` operation is called on `P&`, any other on `const P&`. A
  mailbox's value is its first template parameter: `const T&` in, a callable taking it out. A
  spec has no spelling, each designer having its own type, so `make` is checked by its name alone
  (I8). In the library the header would be `tests/support/catenae_model/interfaces.h`, committed
  and checked as its generator's output, as `models/requirements.sysml` is. The battery's
  generic harness (`driver<Stage>` in `tests/support/catenae_test/harness.h`) would assert
  `catenae_model::conforms<Stage>::value` for each stage it drives, and the junction and mailbox
  batteries for theirs, so every leg and every compiler checks every instance the battery runs,
  and no code is made (O14). A type the model has no part for, a fixture, would meet a primary
  template that states nothing. The prototype instantiates six instances itself (`conforms.cpp`).
- **Check 12 holds the calls.** Each `perform` names an operation of the callee; the name must
  appear in the caller's files (comments aside), and the callee's files must be reached from the
  caller's, directly or through another include. A call into a contract is held to its name
  alone: whichever part meets the contract arrives as a template parameter.
- **Check 3 at the level of parts.** Within a family, an include from one part's file to
  another part's needs a `ref part` or a `dependency` between the two, and a declared one must
  be reached. That a call implies an include is then checked from both ends.
- **Check 9 by operation.** A message carries an `action def` instead of an item, and the
  receiving part has an operation of it, which check 11 compiles.
- **Check 13, the other direction, reported.** A public member a part's class documents and
  the model does not name. Checks 11 and 12 hold what the model says; they do not see what it
  leaves out. This one reads the XML of a Doxygen run with `docs/Doxyfile`'s settings, so it sees
  the documented surface only (I10).

**What the prototype found** (`findings.md`, I1 to I10).
- The checks found two errors in the draft and none in the code. The draft gave the junction the
  stage's `latency`, and the generated check refused it on both compilers: a junction's latency
  takes its state (I1). The draft had `feeding` and `fed_by` perform a stage's `run`, and the call
  check failed both: they call the chain's `process` (I2).
- Stating calls at the level of parts makes the grouping of files matter. Three cycles appear
  between parts that no file forms: `Svf` and `SvfDesign` while the kernel is `Svf`'s (I3),
  `Compiler` and `Namespace` while `config.h.in` is `Compiler`'s (I5), and in the whole library
  `agc_design` and `dynamics_design`, whose designers share `src/dynamics_design.cpp`, and `fft`
  and `src/fft_plan.h` (I6). Each goes by moving a file to a part of its own or joining two parts
  (O18, O20).
- `ramped_biquad` calls both kernels and includes neither: it reaches them through `biquad.h`
  (I4). The rule accepts a declared dependency that is reached through another include (O19 asks
  whether to).
- **What it costs.** OpenSysML validates the draft in 0.11 s, as it does `models/`; the export
  grows from 7.6 MB to 10.0 MB and from 1.73 s to 2.22 s. The generated check is 68
  `static_assert`s over 3 parts, and over six instances it costs GCC 13.3.0 0.36 s against 0.31 s
  without it, and Clang 18.1.3 0.43 s against 0.40 s (`-fsyntax-only`, best of five), with no code.
  The slice's families grew by 12 to 18 lines a part: `threads_and_clocks.sysml` from 80 to 129
  lines over its 4 parts, with 3 operations of their own, and `recursive_filters.sysml` from 113
  to 257 over its 8, one of them new (`SvfKernel`, I3), with 7. The contract layer grew from 145
  to 331 lines, once.
- **What it catches.** Seven seeded mismatches between the draft and the code, each compiled by
  both compilers: a `run` without its workspace, a format after the channel count, `handoff`
  without its fifth parameter, a `pull` without its result, the junction's latency without its
  state, `set_design` not `@Mutating`, and a mailbox's value turned into an input. Twelve of the
  fourteen compiles fail, each with a first error that names the part and the operation or the
  template parameter. Both compiles of the last pass, as recorded (I7). Two seeds of the other
  checks, `ramped_biquad`'s dependency on `biquad` removed and `svf`'s `run` performing a function
  it does not call, are each caught.

**What it cannot see.**
- What an operation does. A signature is checked, not a behaviour: that stays the requirements
  and the batteries, and the notebooks for a unit's method.
- A member template's parameters. `mailbox::take` is `template <class Apply> bool take(Apply&&)`,
  and an unevaluated call accepts any argument (I7).
- A designer's spec (I8), above.
- Whether a call is made from the operation that `perform`s it. Check 12 finds the callee's name
  in the caller's files and the callee's files among their includes; a name used by another
  function of the same file passes.
- Instances the battery does not run, and members a class neither documents nor is given by
  the model (check 13's limit, I10).
- A stage's controls. A controlled stage's `run` takes each control after `out`, beside
  `run_held` (D61), and no part of the slice has a control; O21 proposes their form.

**What it changes in the work.** A pull request of its own on the slice, after the review of the
pilots and before PR 4, and PR 4 carries the interfaces to every part (section 9, O10). PR 4's
estimate grows (section 10).


## 6. The design notebooks

### 6.1 Form

**The files.** `design/<name>.md` is the source: a MyST Markdown notebook (jupytext's `md:myst`
format) of prose, equations and code cells, which reads and diffs as `svf.md` does today.
`design/<name>.ipynb` beside it is the executed notebook, committed.
`scripts/notebooks.py execute design/<name>` writes it: it reads the Markdown with jupytext,
carries over the committed notebook's cell ids, and executes. jupytext is pinned in the
notebooks' environment and used from there locally too, since its version is written into the
Markdown's header (A3 saw 1.16.4 and 1.19.8 differ).

**The checks (finding 10).**
- **The pair** is compared by `jupytext.compare.compare_notebooks(..., fmt="md:myst",
  compare_ids=False)`. A3 found that it passes a notebook another jupytext version wrote, and the
  lead found that it fails both tamperings A3 found passing a whole-notebook comparison. A tag
  `skip-execution` or `raises-exception` is refused.
- **Execution** is of the Markdown's reading, so what runs is what is reviewed. A count of code
  cells that differs from the committed notebook's fails.
- **Outputs** are compared as the guide's notebooks' are: text outputs and figure digests. The
  cells of section 6.3 item 1 are tagged `where-it-sits`. They execute, so a broken reference
  fails, and their outputs are compared too, failing with a message to execute the notebook
  again, so the site never shows what the tree no longer says. This plan first left them
  uncompared, so that a changed title would not force a re-execution (finding 12); the threads
  notebook's audit found the site left stale by it (its B1), and the maintainer chose on
  2026-12-10 to compare them.

**What no check reads.** Prose is not compared, and a change of method that keeps the outputs passes
every check (finding 12). The pilot seeds one and records what catches it (section 9), and the
milestone's decision says so. A design notebook has no word budget: rule 4 of section 11.2 is for
the README, the cards and the guide. It keeps the guide's notebooks' rule instead: a number is
printed by a cell from the code or the model, never typed.

### 6.2 The depth rule

A component, or a group of components that share one design (a stage and its designer, or a family
that shares a kernel), gets a notebook when at least one of these holds (choice F):

- **(a)** Its designer searches or iterates. The designer is a `make()`, a function in `src/` that
  computes a design, or a generator in `tools/tablegen/` that writes its tables. An iterative
  method counts: a search, a bisection, a reweighted least squares, a count run until a value falls
  to a stated level. Evaluating closed forms once does not, nor does calling a numeric function that
  loops inside (a Bessel I0 series, a Taylor sine, an FFT).
- **(b)** In fixed point, it rounds inside a recursion (a value rounded and fed back into a state
  the next frame reads), or it keeps a state across calls that is wider than the sample, with a
  stated bound on its growth.
- **(d)** It runs on two threads or two clocks.
- **(e)** It is carried from another library (`NOTICE.md`), and the literature cited does not
  fully state its method.

The old (c), that the requirements' sweep moves something out, is dropped: section 7 no longer
moves anything. The letters are kept so the audit's references still read.

**Below the rule, a component is one unit** (item 11-05 allows "a software element at the lowest
level … which is decided not to be further subdivided"). Its card, its requirements and its code
are its design. Its card's table states each template parameter's and each design member's range
and unit, or "none" (the `Limits` row, as `delay.h`'s states "`Frames` from 1 to 2^32 - 1").
Check 10 of section 5.4 reads that row against the template parameters the header declares.

The verdict for each of the 91 headers is recorded with its evidence (a line of the card or the
code for each criterion met) in PR 1, in `design/README.md`, and moves into the model's parts in
PR 4. The table below is what PR 1 records: an agent's reading under these words, with its
evidence (section 14).

Where the words read two ways, the maintainer settled each kind of case on 2026-12-08 (section
13, O9):
- **A greedy correction loop** that hands out unit steps until a residual is zero is not (a).
- **A search that a generator runs** is (a) even where it designs at carried pins, as `rational`'s
  does. A search that ran only in another library is covered by (e).
- **Headroom without feedback** is not (b).
- **A method carried only through a helper** a component uses is not (e). The helper's owner
  explains it.
- **One side of a two-thread contract** is (d) for a stage (`feeding`, `fed_by`, `async_servo`),
  not for traits or macros.
- **Components that share a kernel** keep their own notebooks. The kernel's units are declared in
  the first notebook written that covers a component using it, and later notebooks cite them. Its
  owner in the model does not change.

"When" is choice G.

| Notebook | Components; what they own | Met | When |
|---|---|---|---|
| `svf` | `svf`, `svf_design`; `detail/svf_kernel.h`, `src/svf_design.cpp` | a (the tail counted to a level; the fixed-point headroom counted), b | Pilot, PR 3 |
| `threads` | `handoff`, `mailbox`, `feeding`, `fed_by` | d; e (`handoff`, SampleRateTap's ring, no literature cited) | Pilot, PR 3 |
| `agc` | `agc`, `agc_design`; it declares the units of `detail/dynamics_kernel.h`, which it shares | b (a mean's floor carried inside its recursion) | PR 6 |
| `dynamics` | `compressor`, `limiter`, `expander`, `dynamics_design`; `src/dynamics_design.cpp`; it cites the kernel's units | b | Later |
| `biquad` | `biquad`, `biquad_design`, `ramped_biquad`; `detail/biquad_kernel.h`, `iir_fixed.h`, `recursive_tail.h`, `src/biquad_design.cpp` | a (the latency scans and their golden-section refinement), b, e (DspTap's fixed-point sections and tail) | Later |
| `loudness` | `loudness_meter`, `loudness_design`; `src/loudness_design.cpp` | a (through `biquad_design`), b | Later |
| `ppm` | `ppm_meter`, `ppm_design`; `src/ppm_design.cpp` | a (the attack found by an Illinois search), b | Later |
| `windowed_sums` | `rms_meter`, `autocorrelation`, `cross_correlation`; `detail/meter.h`, `src/meter.cpp` | b (each rounded square added into a hop's running sum, with s = floor(log2 Window) bits of headroom) | Later |
| `rational` | `resample`, `rational_chain`, `nyquist_tables`, `profile`; `detail/rational_pins.h`; the Nyquist generator | a (the generator's taps-per-phase search), e | Later |
| `fir` | `fir`, `fir_design`, `sample_traits`; `detail/fir_kernel.h`, `src/fir_design.cpp` | e | Later |
| `bridge` | `bridge`, `bridge_chain`, `bridge_tables`; `detail/bridge_pins.h` | e (its search ran in SampleRateTap) | Later |
| `iir_rate` | `iir_halfband`, `iir_thirdband`, `iir_cascade`, `iir_phase`, `iir_tables`, `guard_band`; `detail/iir_allpass.h`; the designers in `tools/tablegen/` | a (Lawson's reweighted least squares), b, e | Later |
| `async` | `async`, `async_bank`, `async_servo`; `detail/async_resampler.h`; `src/async_bank_*.cpp`, `async_servo.cpp` | d, e | Later |
| `fft` | `fft`; `src/fft*.cpp`, `src/fft*.h` | e | Later |
| `pink_noise` | `pink_noise`; `src/pink_noise_design.cpp` | a | Later |

These are fifteen notebooks over 43 headers. Two judgements are left, each changing no notebook:
whether `async_bank`'s fixed two-pass fit is (a), and the letters of `iir_cascade` and `iir_phase`
inside their group. Each is settled when its notebook is written.

The other 48 headers are one unit each:
- the umbrella;
- the contract layer but `sample_traits`;
- composition;
- the simple stages (`gain` and `mix` recompute their level from the goal each frame, so their
  rounding is not inside a recursion);
- `oversample`, `peak_meter`, `true_peak_meter`, `fft_fir`, `fft_fir_design`, `stft`, `window`,
  `tone`, `noise` and `impulse_train`.

**Compared with the draft the audit read:**
- `agc` and the dynamics family lose (a): their designer has no loop.
- `ppm` leaves the loudness group: it shares only `detail/meter.h`'s readings.
- The windowed sums are new.
- `rational` loses (b). `fir`, with `sample_traits`, is a group of its own.
- `fft_fir`, `stft` and `window` meet nothing, and the loudness group loses `true_peak_meter`.
- `biquad` gains (e), and `threads` gains (e) for `handoff`.

### 6.3 What a design notebook holds

1. **Where it sits.** Read from the sources when it runs, never copied, and tagged
   `where-it-sits`:
   - the family's view from the model, with the components it covers;
   - each component's requirements (identifier and title) from `requirements/*.sdoc`, each with
     the tests that cite it from their markers;
   - each card's table from its header.
2. **The units.** Each unit with its anchor and identifier (section 6.4), its interface, its valid
   ranges and their units (frames, nepers, dB, Q formats), what it keeps, and where it is (file and
   function, read by the trace).
3. **The design and why.** The method and its derivation, the literature it is written from, and
   each alternative set aside, with a labelled prototype where one was measured. A backfill whose
   alternatives were never recorded says so, and invents none (finding 19).
4. **The code against the design.** The C++ unit through the bridge, and the design's model where
   there is one, on the same inputs and the same axes, with an assertion and its tolerance for each
   comparison. A model is labelled as a model; the C++ is always shown.
5. **How it behaves in time.** Latency, tails, a ramp, a design set between calls, the component's
   part of its lifecycle.
6. **Its limits.** Each Limit requirement with a figure that shows it.
7. **Its constraints.** Each requirement of kind Constraint with the method it fixes (section 7).
8. **What is open.**

**The model's place.** A design model (svf's numpy, agc's C++ programs) is a second
implementation:
- Before the C++ exists, it is the prototype.
- After, it stays only where it is an independent reference, as `tools/reference/`'s scipy is, or
  where a change is being designed that the C++ does not have yet. Elsewhere the notebook plots the
  C++ alone beside the design's equations.
- A float figure comes from the C++, whose bits are the battery's. A numpy model runs in `double`:
  its float32 results moved with the host's vector unit in A3's runs (finding 13). Each data file
  records numpy's version and its dispatch.

### 6.4 Unit identifiers and the trace

**The identifier.** A unit's identifier is `CAT-<AREA>-U<nn>` (`CAT-SVF-U03`), declared once as
`<a id="CAT-SVF-U03"></a>` on the line before its heading (choice I). nbconvert passes the anchor
through (A3), so a link to `#CAT-SVF-U03` resolves on the site, and GitHub shows nothing. It has
two digits and a `U` so the requirement pattern (`CAT-...-nnn`) never matches it.

**Citing a unit.** A test that verifies a unit cites it with `// @design(CAT-SVF-U03)` above the
test, as `@relation` is placed, beside any `@relation` it carries. StrictDoc does not read it. A
notebook's assertion cell, tagged `assert`, cites the units it checks with the same marker in a
comment. A component below the depth rule has no unit identifiers: its tests cite its
requirements.

**What the trace fails on** (`check_requirements.py`, or a `check_design.py` beside it):
- a unit declared twice;
- a unit that no battery test cites. A notebook's assertion is verification on the Linux host
  alone, so it adds to a test on every leg and never replaces one;
- an `@design` marker that is not above a test, or names no declared unit;
- a notebook that cites a unit outside an `assert` cell;
- a unit's location (file and function) that does not exist.

Its rule that every test cites a requirement becomes: every test cites a requirement or a unit.
The site's results include the tests that cite only units (finding 26).

### 6.5 The bridge

`design/bridge/*.cpp` are compiled into `catenae_design`, a shared library built only with
`-DCATENAE_BUILD_DESIGN=ON`. It is never installed, it is not in `capi/exports.txt`, it promises no
ABI, and it may include `catenae/detail/`. It is compiled with the battery's flags, contraction
off, so its bits are the battery's, at the boundary level. Its Python side,
`design/catenae_design_py.py`, loads it by ctypes and shares its loader with
`notebooks/catenae_py.py`.

**The checks it is held to.** The plan names each change (finding 22):
- `scripts/tidy.sh` configures with `-DCATENAE_BUILD_DESIGN=ON`;
- `design` joins `CODE_DIRS` in `scripts/checks_common.py`, which `check_layout.py`'s list
  extends, and `check_naming.py`'s directories;
- it is exempt from `check_detail.py`, as the tests are.

A3's prototype built clean under GCC 13 `-Werror` and Clang 18 `-Weverything`, was clean under
`clang-tidy`, and loaded beside `libcatenae_c.so`. Section 11.1 and D46 say notebooks reach the
library through its C ABI. They gain the exception: a design notebook reaches its units through
this bridge, and the guide's notebooks stay on the C ABI (finding 35).

### 6.6 CI and its time (choice J)

**The workflow.** A workflow of its own, `design.yml`, builds `catenae_design`, runs
`check_model.py` and executes the design notebooks. It runs on changes to:
- `design/**`, `models/**`, `include/**`, `src/**` and `requirements/**`;
- `CMakeLists.txt` and `cmake/**`;
- `scripts/notebooks.py` and `notebooks/requirements.txt`.

`ci.yml` and `bench.yml` add `design/**` and `models/**` to the paths they ignore, so a change to a
notebook's prose alone runs neither (finding 21).

**Time.** Each notebook is a job of a matrix with its own timeout, so the 30-minute limit
applies to each notebook and not to their sum. The wall time of each notebook's default path is measured by
`scripts/notebooks.py` and fails above three minutes (finding 20). For scale, at `77d0171`:
- the guide's 18 notebooks executed in 1 min 34 s;
- the third-band rows' generator took 6 min 26 s of the same 9 min 01 s job (run 47903786908).

svf's fast sections took about 146 s on A3's host, so its `latency` and `fixed` sections take the
data path.

**Long sweeps.** A sweep longer than the budget writes its results to a committed data file under
`design/data/`, which the notebook reads. `scripts/notebooks.py execute --full` writes it again.
svf's model takes about a quarter of an hour in full (`svf.md` section 13). The design workflow
runs a notebook's full sweep on a pull request that changes a file the model says its components
own, so a stale data file is found before the merge, not on `main` after it (finding 25).

### 6.7 On the site

`scripts/build_site.sh` renders each committed `.ipynb` under `/design/`, and the model's views
under `/architecture/`, with nbconvert from the notebooks' environment, without executing. Its
details (finding 23):
- `TagRemovePreprocessor` is configured for `remove-input`;
- the build fails on nbconvert's warnings, as it does on StrictDoc's;
- `check_links.py` covers both sections.

A card whose component has a notebook gains one line under its requirements line, "Its detailed
design is `design/<name>.md`.", linked to the rendered page. The word "detailed" keeps it apart
from a stage's design, its configuration.


## 7. Constraints (choice C)

**Requirements are not moved.** A THEN that fixes bits through a method is ASPICE's design
constraint, a requirement that "implies a design decision" (item 17-00). Examples:
- the grid of an intermediate value;
- a carry;
- the Q format of a state;
- an order of operations the bits show.

Such a requirement is labelled `KIND: Constraint` and keeps its text, its tests and its document.
Its generated Parent is the library's requirement on numbers. The component's notebook explains the
method it fixes and cites its identifier (section 6.3 item 7).

**When.** Labelling happens in each notebook's pull request, for the components that notebook
covers, and not in one sweep. A component with no notebook keeps its requirements as they are: its
card and requirements are its design.

**What is left out.** The earlier rule cited D24 and D36 for a claim they do not make, and it
decided CAT-LIMITER-001 both ways (finding 3). It is dropped. Nothing leaves the requirements, so
nothing moves into a notebook where no check reads it.

**Kinds.** A requirement has one kind. A Limit stays a Limit even when its quantity is internal:
CAT-BIQUAD-014 is a Limit unobservable at the output, and rule 2 of section 11.2 makes each limit
on a card a requirement of kind Limit. In this library the caller owns the state type (D34), so a
state word is on the interface; whether a requirement on one is a Constraint is the notebook's
author's call, reviewed with it.

**How many.** A1 counted 32 THENs that name an internal Q format. A4's sample of every tenth
requirement put the share that names internal structure at 22 to 28 %. Those are the scale of what
the labelling reaches, across the components that get notebooks.

**The six detail documents.** `biquad_kernel`, `fir_kernel`, `iir_fixed`, `log_domain`,
`async_resampler` and `shift` (21 requirements) stay in StrictDoc. Their requirements are labelled
when their notebook's pull request comes. `shift`'s, CAT-SHIFT-001, belongs to the contract layer,
which has no notebook, and stays as it is (finding 38).


## 8. What changes in the rules

Proposed text for the maintainer, applied once he accepts it:

| Where | Change | In |
|---|---|---|
| D32 | Four kinds of document become six: the README, the guide, the reference, the record, **the architecture model** (`models/`, SysML v2) and **the design notebooks** (`design/`). Each of the last two is kept and changed with the code it describes. Requirements are at two levels, the library's (`library.sdoc`, each with its verification) and each component's (Parents generated), and of three kinds: Promise, Limit and Constraint. | PR 1 |
| D46 | The site carries the model's views (`/architecture/`) and the rendered design notebooks (`/design/`). A design notebook reaches its units through the test-only bridge; the guide's notebooks stay on the C ABI. | PR 1 |
| A new decision (the next free number when it lands) | The levels and their homes, with the assessment model's items (section 3); constraints (section 7); the depth rule (6.2); unit anchors and `@design` (6.4); the bridge (6.5); the tool pinned after the pilot (5.5); generated Parents (4.2); the design workflow (6.6); what no check reads (6.1). It names the `CAT-LIB` requirements it led to. | PR 1, the tool in the review |
| Section 1's rows | Each decision names the `CAT-LIB` identifiers it led to (rule 3). | PR 1 |
| Section 8 | The change CP (section 9) and what it records. | CP |
| Section 10 | A row for this milestone, its pull requests and the maintainer's choices (note 44). | PR 1 |
| 11.1 | Two rows. The architecture: what the parts are, how they may depend and interact, which requirement each serves; for the maintainer, a reviewer, an assessor; SysML v2, its views generated. A design notebook: how a component works inside, why this way, and whether the code does what the design says; same readers; MyST, executed against the C++. The figures rule excepts the model's views. | PR 1 |
| 11.2 | Rule 2: the card's "Its detailed design is …" line, and the `Limits` row of a component below the depth rule. Rule 1: the model holds identifiers and structure, never a requirement's text or a number. | PR 1 |
| 11.4 | A new component that meets the depth rule ships its notebook, and its part in the model, in the same change as its code. An existing component that meets it gets its notebook in the change that next changes its design, or by C9. Each notebook is audited before it lands, as svf's and agc's designs were. The notebook is written by the code's author (D53 covers the guide alone). | PR 1 |
| `CLAUDE.md` | The rule that `docs/designs/` is deleted when a stage's last pull request lands goes. `models/`, `design/`, `check_model.py`, `write_parents.py` and the commands join the map. | PR 1 |
| Glossary | Rows for *component*, *software unit*, *design notebook* (told apart from a stage's *design*, as *profile*'s two senses are), *part* (the model's), *library requirement* and *constraint*. The pages write "software unit" wherever "unit" alone could be read as a unit of processing or of measure (finding 33). | PR 1 |
| `docs/contracts/conventions.md` | Generated Parents, `VERIFIED_BY`, the kind Constraint, unit anchors, `@design`. | PR 1 |
| Workflows | `style.yml` runs `check_model.py` and `write_parents.py --check`. `design.yml` is new. `ci.yml` and `bench.yml` ignore `design/**` and `models/**`. `docs.yml` builds the two new sections. | PR 2, 3, 5 |
| D63 and the CA row (5.7) | *Amended 2026-12-11, if the maintainer accepts 5.7.* D63's model holds, beside the structure it lists, each part's operations (what each takes, gives and changes) and the calls between parts, and check 11 compiles them against the code. The CA row gains the pull request I (section 9) and PR 4 its interfaces. 11.1's row for the architecture asks too what each part offers and what passes between them. | I |
| The references to `docs/design/svf.md` | Changed to `design/svf.md` in the pull request that moves it: `PLAN.md`, `CLAUDE.md`, `NOTICE.md`, `trial/README.md`, `bench/README.md` and the sketch scripts. The audits are records and keep their paths (finding 34). svf's section 11, which restates 58 of its 60 requirements, gives way to the generated cells, and its typed numbers of sections 10.9 to 10.11 to printed ones (finding 32). | PR 3 |


## 9. The work, change by change

**CP, before the milestone (choice K).** A small change apart from CA, for the record an
assessment's level depends on:
- **Gate jobs.** `ci.yml`, `style.yml` and `docs.yml` each gain a last job, `gate`, that needs
  every other job of its workflow and fails unless each succeeded or was skipped on purpose. GitHub
  leaves a check pending when its workflow is skipped by a path filter, so a required check cannot
  come from a workflow with `paths-ignore`. `ci.yml`'s prose-only skip therefore moves from
  `paths-ignore` into a first job, `changes`, which reads the files the push or the pull request
  changes against the same list. On a change to prose alone every other job is skipped, as today,
  and the gate passes. The list and its effect are the maintainer's choice of 2026-12-05,
  unchanged. `bench.yml` is not required and keeps its `paths-ignore`.
- **Protect `main`.** A pull request is required, the three gates must pass, and force-pushes and
  deletion are refused. The lead was to apply it through the REST API, showing the maintainer the
  exact request and with his word at the time (his choice of 2026-12-08). GitHub does not let a
  pull request's author approve it, and the pull requests here are opened under his account, so an
  approval count cannot be required without a second reviewer. The record of review stays the
  merge and the audits. *Deferred:* the gates landed (pull request 63) and the maintainer gave his
  word to the request, with `enforce_admins` on and `strict` off, but the session's GitHub proxy
  refused the write (HTTP 403), and the maintainer chose the same day to leave `main` unprotected
  for the time being. `PLAN.md` section 8 and `CLAUDE.md` say so (pull request 65); the request
  stands, for him to apply when he chooses.
- **Tag a baseline with its reports.** A dated tag, `baseline-YYYY-MM-DD`, on a commit of `main`
  whose gates passed, and a release that carries its CI runs' test results (JUnit), the bench record
  and the site's build, so the evidence outlives the 90 days GitHub keeps an artifact. The version
  stays 0.0.0 until the maintainer chooses to release. *Waits:* CI kept no JUnit, and the change
  that keeps it (pull request 74) lands on `architecture` with the rest of this work (the
  maintainer's choice of 2026-12-09), so the first baseline is tagged on `main` once that branch has
  reached it.
- **File the open findings as issues.** Each audit finding not yet done gets an issue that links to
  its record. The audit stays the finding's home, and the issue its status.

It is done when the gates are green on `main`, a baseline is released, and this audit's open
findings are filed; the protection waits on the maintainer and the baseline on `architecture`
(above). Each step outside the repository's files is outward-facing and is taken with the
maintainer's word at the time.

**The milestone CA.** Its name is the maintainer's. Each pull request ends with its checks green on
every leg it touches.

**Where it lands** (the maintainer's choice of 2026-12-09). This plan, every pull request of CA and
CP's JUnit change (pull request 74) land on the branch `architecture`, cut from `main` at `d5951c3`,
and stay there until every stakeholder is satisfied with the work; one pull request then takes the
branch to `main`. The branch is kept up to date by merging `main` into it, at the latest before each
pull request into it is opened. The workflows run on a pull request into any branch, so each of CA's
pull requests is checked as one into `main` would be. A push to `architecture` runs none of them, so
each merge of `main` is checked by a run on demand. The site is deployed from `main` alone, so until
then the model's views and the notebooks are reviewed in the Docs job's built site. GitHub closes an
issue from a pull request into its default branch only, so issues 68 to 73 are closed by hand as
their pull requests land. PR 3 moves `docs/design/svf.md` to `design/svf.md` on the branch while CS
can still change it on `main`; a merge of `main` carries such a change to the moved file by hand
where git does not follow the move, and CS's pull requests before the branch lands change
`docs/design/svf.md` (below).

| PR | Contents | Done when |
|---|---|---|
| 1. The levels | Section 8's text for PR 1. The grammar's kind Constraint and `VERIFIED_BY`. `requirements/library.sdoc` (about 30, the "Out" list as text). The decision rows naming them. The trace resolving each verification (section 4.3). The allocator scan in `link_gate`. The depth verdicts with their evidence (`design/README.md`). | The trace gates every `CAT-LIB` except `children` ones, which it reports. The scan passes on every probe image. The site shows `library.sdoc`. |
| 2. The model's pilot | `models/` with the contract layer, the recursive filters' family (so it meets the svf notebook), the lifecycles with check 9, `handoff`'s threads and the variation points. Both candidate tools in one CI job, over the nine snippets. `check_model.py` gating the slice and reporting the rest. The slice's views on the site. The findings (`M1`, `M2`, …) in `docs/sketches/models-and-design/findings.md`. | Each criterion of 5.5 is measured for both tools. |
| 3. The notebooks' pilot | `design/`. The pairing and execution checks of 6.1. `catenae_design` and its Python side, with the checks of 6.5. Unit anchors and `@design` in the trace. `design.yml`, and `/design/` on the site. `design/svf.md` from `docs/design/svf.md`, with `model.py`'s code moved into its cells and run in `double`, its long sweeps as data and its float figures from the C++, with the references of section 8. `design/threads.md`, a backfill written from the code, audited, its audit and response under `docs/audits/`. Each notebook's constraints labelled. Two seeded changes on a scratch branch, each run recorded: a defect in the svf kernel, which the notebook must catch, and a change of method in a unit that keeps its outputs, whose result (expected: nothing catches it) the milestone's decision states. | Both notebooks pass the design workflow in their budget. svf's fails on the seeded defect. The second seed's result is recorded. |
| Review | The maintainer judges both pilots against their criteria: the tool pinned or the model stopped, and the notebooks' form kept or changed. Recorded as a decision. | |
| I. Interfaces on the slice (5.7, amended 2026-12-11) | The contract layer's operations, and the slice's parts with theirs, their calls and their interactions, from `docs/sketches/models-and-design/interfaces/`'s draft with the answers to O10 to O23. `check_model.py --write-interfaces` and `tests/support/catenae_model/interfaces.h`, asserted by the generic harness and the junction and mailbox batteries (check 11); checks 12 and 13; check 3 at the level of parts within the slice's families, and check 9 by operation. The seeded mismatches as snippets beside the nine. The three views. An issue of its own. | Checks 11 and 12 gate the slice on every leg, check 13 reports, and each seeded mismatch fails as recorded. |
| 4. The whole model | Every file owned, from `families.py`'s draft. The dependencies declared and gated, with no cycle between packages. *Amended (5.7):* every part's operations, calls and template parameters, the cycles between parts resolved (I3, I5, I6), check 3 at the level of parts in every family, and each family's interfaces and calls drawn. Every document named. The allocation complete, with each part's default parents. The depth verdicts moved from `design/README.md` into the parts. The junctions' and mailboxes' lifecycles. All views. | `check_model.py` gates everything. |
| 5. Parents | `write_parents.py` and its check. The overrides, family by family, reviewed by the maintainer. The trace fails on a missing Parent and on an unresolved `children`. | The trace gates Parents and every `CAT-LIB`. |
| 6. agc | `design/agc.md` from `e35c621`'s `docs/designs/agc.md` (audited three times), brought to the code as built by PR #58, its C++ models replaced by the bridge where the C++ now exists. It declares the units of `detail/dynamics_kernel.h`, which the dynamics family's notebook will cite. Its constraints labelled. | It passes the design workflow in its budget. |

**After CA (choice G),** once `architecture` has reached `main`. A new design ships its notebook in
its own change (section 8, 11.4): CS's next pull requests change `design/svf.md`. Each of the rest
of section 6.2's table is written when its component next changes in design, or by C9, and each is
audited before it lands.


## 10. What it costs

Sizes, and an estimate of time. The estimate is the lead's and is not measured. It is drawn from
A5's anchors in the log:
- CS's design, its audit and its first pull request took about 44 hours of one session;
- the move to StrictDoc took about 36 hours over three pull requests and a review;
- the library's whole history is 58 pull requests in 14 days.

A5 put the plan as first written at 11 to 26 session-days and 21 to 54 hours of the maintainer's
review. Choice G moves most of that past this milestone.

| Work | Size | Estimate |
|---|---|---|
| CP | A setting, a tag and release, one issue per open finding | Under a session-day; an hour of the maintainer's |
| PR 1 | About 30 requirements, the grammar, the trace's resolution, the scan, 91 verdicts with evidence | 1 to 2 session-days; 2 to 4 hours |
| PR 2 | A slice of a few hundred lines, two tools, nine snippets, `check_model.py` over the slice | 1 to 2 session-days; 1 to 2 hours |
| PR 3 | The machinery; svf's 1,906 and 1,307 lines converted; `threads` written from the code and audited | 3 to 5 session-days; 3 to 6 hours |
| Review | Two pilots judged | 1 to 2 hours |
| I (5.7) | The contract layer's operations (186 lines drafted); the generator of the compile check and checks 12 and 13 in `check_model.py` with their self-tests; the harness's assertion; the seeded mismatches; three views | 1 to 2 session-days; 1 to 2 hours, most of them O10 to O23 |
| PR 4 | The rest of the model, under a thousand lines (a guess the pilot corrects); 745 include edges to declare. *Amended (5.7):* every part's operations and calls, about a thousand lines more at the slice's 12 to 18 a part (a guess); 106 edges between the parts of a family, the contract layer's 96 held for cycles alone; three cycles between parts to resolve (I3, I5, I6) | 2 to 4 session-days; 3 to 5 hours |
| PR 5 | A generator, defaults for 91 parts, about 100 overrides | 1 session-day; 3 to 6 hours |
| PR 6 | agc's 1,361 lines brought to the code as built | 1 to 2 session-days; 1 to 2 hours |
| The milestone, CP to PR 6 | | About 11 to 19 session-days; 16 to 30 hours (9 to 15 and 14 to 26 before 5.7) |
| Each later backfill | A notebook written from the code, the card, the requirements, the audits and `NOTICE.md`'s sources, and its audit | 1 to 3 session-days and 1 to 3 hours each, when its component changes or by C9 |
| Each later change | A component's notebook and its part change with its code | Part of that change |


## 11. What it does to an assessment

A guess from the repository alone, as the first one was, after CA. It is A1's estimate of the plan
as first written, corrected for the choices:

| Practice | Before | After CA | Why, and what F would take |
|---|---|---|---|
| SWE.2 BP1 | L | L, or F with 5.7 | One checked work product for the static architecture. F would need each part's interface stated in the model as the card states it. *Amended:* 5.7 states each part's operations, parameters and calls and compiles them against the code, which is what F needed; what it cannot see (5.7) is stated, not hidden. |
| SWE.2 BP2 | L | L | The lifecycles and threads in one place, tied to the operations and requirements by check 9, and with 5.7 each message the operation it calls. F would need `steady`, the servo and the ramps, which are in notebooks only where those have been written. |
| SWE.2 BP4 | P | L | Library requirements allocated to parts, generated Parents checked against `satisfy`, each `CAT-LIB` verified. |
| SWE.2 BP5 | P | P | Agreement needs approvals that CP cannot require (section 9). |
| SWE.3 BP1 | L | L | The unit defined, the depth set by a rule with evidence, and below it the card's ranges and units checked. F after the backfills, by C9. |
| SWE.3 BP2 | P to L | L | Dynamic behaviour in svf, `threads` and agc. Later, in each backfill. |
| SWE.3 BP4 | P | L | Levels defined; units with identifiers that tests cite and locations that are checked; constraints linked to their notebooks; the design kept. |

The capability levels do not move, as section 1 says.


## 12. What would stop it

| Risk | Then |
|---|---|
| No SysML v2 tool meets criteria 1 to 3 | The model stops after PR 2. The fallback is a component map in a plain data file (TOML), `check_model.py` over it (checks 2 to 7 read only what such a map holds), and a Markdown architecture page with generated views. Check 9 and the lifecycles' views are lost with SysML. |
| The pinned tool has no exit status or file locations | A wrapper, budgeted in PR 2 (check 1). |
| A notebook cannot meet its three minutes even with its sweeps as data | Its slow cells move to a generator under `tools/reference/` with `--check`, as the third-band rows did. |
| The pairing makes changes harder to review, not easier | The pilot's review drops the `.ipynb` from the commit and builds it in CI only. |
| Outputs that differ between hosts | Float figures come from the C++. A numpy model runs in `double` and records its dispatch. |
| Upkeep before the freeze | Choice G: notebooks for svf, `threads`, agc and new designs only, until a component changes or C9. Of the 212 commits since 2026-12-01, 71 touched the files of the first draft's fourteen groups (A5). |
| A backfill invents its alternatives | Its audit, and the rule that it says where none were recorded. |
| The labelling finds few constraints | Then the notebooks are where the methods are written down for the first time; that is the finding to record, not a failure. |
| The compile check refuses a form the contract allows (5.7) | The prototype refused one, the junction's latency, and the model was wrong (I1). A form the check cannot spell, a member template (I7) or a designer's spec (I8), is checked by its name and listed in the check's output; a form it spells wrongly is fixed in the generator's table, never by a cast in the library. |
| Interfaces make the model costly to keep (5.7) | A change to an operation changes its part in the same pull request, and check 11 fails until it does: that is the point, and the cost. The prototype's measure of it is 12 to 18 lines a part. If PR I finds the upkeep out of proportion, the contract layer's operations stay and the components' own (O12) go. |
| Grouping by parts creates cycles that files do not (5.7) | Three appear (I3, I5, I6), each resolved by a part of its own or by joining two, which moves no file. |


## 13. What was open, and the answers

The maintainer answered every open question on 2026-12-08, by interview, each as the plan
assumed or recommended.

| # | Question | Answer |
|---|---|---|
| O1 | The six detail documents: notebooks or StrictDoc? | StrictDoc, as constraints (choice C) |
| O2 | Units as MyST targets, or a StrictDoc document per notebook? | Anchors in the notebook (choice I) |
| O3 | The milestone's name and the decision's number | CA, and the next free number when it lands. The answer of 2026-12-08 was CM, which the FFT lengths' milestone (D60, pull request 62) had taken; the maintainer chose CA the same day |
| O4 | `docs/sketches/svf/model.py` once the notebook carries it | Its code moves into the notebook's cells, run in `double`; `model_as_audited.py` and `audit_checks.py` stay in `docs/sketches/svf/` as the audit's record |
| O5 | Requirement titles or identifiers alone in a notebook | Titles, in cells whose outputs are compared (not compared until the maintainer's choice of 2026-12-10, section 6) |
| O6 | The "Out" list | A `[TEXT]` node of `library.sdoc` |
| O7 | Where the plan's audit and response go | `docs/audits/` |
| O8 | The checks `main` requires, and the baseline's name | A gate job in each of `ci.yml`, `style.yml` and `docs.yml`, the prose-only skip moved into a job; dated tags, `baseline-YYYY-MM-DD`; the protection applied by the lead through the REST API with his word at the time (section 9) |
| O9 | The depth rule's judgements | As section 6.2 states them: neither a greedy loop, nor headroom without feedback, nor a helper's method counts; a generator's search does; one side counts for a stage; a shared kernel is declared once |

**Open: the amendment's questions (5.7), 2026-12-11.** Each has the lead's recommendation; none
is answered.

| # | Question | Recommended | Why, and the other way |
|---|---|---|---|
| O10 | How the interfaces land | A pull request of its own on the slice, I, after the review of the pilots and before PR 4, with an issue of its own | PR 4 then carries a form already checked on two families. Folded into PR 4, the form and the whole library are reviewed at once, and a change of form costs every family |
| O11 | An operation's name in the model | The C++ member's name, exactly (`set_design`, `practical_tail_frames`) | Check 11 spells the call from it and check 12 searches for it. A SysML-style name (`setDesign`) would need a table of names beside the model, one more thing to drift |
| O12 | Whose operations are stated | Every contract's, and a component's own where another part calls it or its card names it (`handoff`'s `serves`, the kernels' functions) | A kernel's function that another part calls must be stated for check 12 to hold the call. Stating every public function of every class instead is check 13's question, O22 |
| O13 | How a part says which of a contract's optional members it has | Facets: `RestsAtZero` or `Resets`, `Designed`, `MadeByDesigner`, each a `part def` the part specializes | D49's "exactly one" is then a choice between two facets, which check 11 compiles either way. Optional actions with a multiplicity would leave the check to guess |
| O14 | At which instances the check compiles | The battery's: the generic harness's `driver<Stage>` asserts `conforms<Stage>`, and the junction and mailbox batteries theirs | Every format and channel count the battery runs, on every leg, at no cost in code. A list of instances in the model (`@Instance`) would state numbers, which the model does not own (5.1) |
| O15 | A designer's spec | Checked by `make`'s name alone (I8) | Each designer has its own spec type; an item per spec in each family would let check 11 spell `make` at the cost of a type per designer in the model. It can be added later without changing the form |
| O16 | The junction's port names | `sink` and `source`, as `handoff` names its ports (`sink_port`, `source_port`); `models/` has `input` and `output` | Check 11 finds a parameter's port by its name. The other way is a table from the model's names to the C++'s |
| O17 | The contract layer's includes | Held for cycles alone: its 96 edges between parts are not declared one by one | They are the plumbing every header rests on (`span`, `expected`, `check`), and declaring them says nothing a reader needs (I9). The packages' rule still holds the layer below every family |
| O18 | The slice's two cycles between parts | `SvfKernel` a part of its own (I3), and `tools/config/config.h.in` a part of its own, `Config`, which `Compiler` and `Namespace` both include (I5) | Each moves no file. The other way for I5 is `config.h.in` as `Namespace`'s, which leaves `Compiler` the only part with a build-generated file |
| O19 | A dependency declared and reached only through another include (I4) | Accepted, and the views draw it | `ramped_biquad` calls both kernels through `biquad.h`, which is the design: it is `biquad` at rest. Requiring a direct include would add two includes to the code for the model's sake |
| O20 | The whole library's two cycles between parts (I6) | `dynamics_design` and `agc_design` one part with `src/dynamics_design.cpp`; `fft.h` and every `src/fft*` one part | The designers share a source file on purpose (D59's first pull request), and the transforms' sources are one engine. The other way for the designers is to split the source file, a change to the code for the model's sake |
| O21 | A stage's controls (D61) | A facet `Controlled` whose `run` takes one `in` parameter per control port, after `output`, in the order of `controls`, beside `run_held`, which is `Run` | The slice has no stage with a control, so the form is not prototyped; `svf`'s cutoff at signal rate (CS's fourth) is the first to need it, and PR I would draft it on a fixture |
| O22 | The other direction, check 13 | Reported in PR I; in PR 4, a gate where a documented public member must be named by an operation or attribute, or listed by its part with a reason | The prototype finds three static members of `handoff` unnamed (I10). Gating at once in PR I would gate a form not yet settled |
| O23 | How a `const` operation is told from one that is not | `@Mutating` on the few that change their object (a stage's `set_design`, a mailbox's three); any other is `const` | Most of the library's operations are `const` on a configuration (D34). The seed that drops `@Mutating` from `SetDesign` fails as it should |


## 14. The numbers

Each is from the tree at `77d0171`, run from the repository's root, unless it says otherwise.

| Number | Command |
|---|---|
| 91 public headers | `ls include/catenae/*.h \| wc -l` |
| 90 of them in the umbrella | `grep -c '#include "catenae/' include/catenae/catenae.h` |
| 23 detail headers | `ls include/catenae/detail/*.h \| wc -l` |
| 23 sources and 6 headers in `src/` | `find src -name '*.cpp' \| wc -l`; `find src -name '*.h' \| wc -l` |
| 142 files in the families, none owned twice or by none, no cycle between families, and their layers | `python3 docs/sketches/models-and-design/families.py` |
| 94 requirement documents | `ls requirements/*.sdoc \| wc -l` |
| 650 requirements, 110 of them Limits | `grep -h '^UID:' requirements/*.sdoc \| wc -l`; `grep -h '^KIND: Limit' requirements/*.sdoc \| wc -l` |
| 0 Parent relations | `grep -h 'TYPE: Parent' requirements/*.sdoc \| wc -l` |
| 1,128 `@relation` markers | `grep -rh '@relation(' tests \| wc -l` |
| 21 requirements in the six detail documents | `for d in biquad_kernel fir_kernel iir_fixed log_domain async_resampler shift; do grep -c '^UID:' requirements/$d.sdoc; done` |
| 60 requirements of `svf` and `svf_design` | `grep -c '^UID:' requirements/svf.sdoc requirements/svf_design.sdoc` |
| `svf.md` 1,906 lines, `model.py` 1,307 | `wc -l docs/design/svf.md docs/sketches/svf/model.py` |
| `agc.md` 1,361 lines at `e35c621` | `git show e35c621:docs/designs/agc.md \| wc -l` |
| The notebooks job at `77d0171`: 9 min 01 s; its 18 notebooks executed in 1 min 34 s; the third-band rows 6 min 26 s | `gh api repos/tap/catenae/actions/runs/47903786908/jobs --jq '.jobs[] \| select(.name \| test("Notebooks")) \| .started_at, .completed_at, (.steps[] \| [.name, .started_at, .completed_at] \| @tsv)'` |
| 18 guide notebooks | `ls notebooks/*.ipynb \| wc -l` |
| `PLAN.md` 1,746 lines | `wc -l < PLAN.md` |
| The depth verdicts, per header with a line of evidence for each criterion | `docs/sketches/models-and-design/depth_verdicts.md`, an agent's reading of the code, four verdicts checked by the lead (its preface) |
| The audit's checks of the plan as first written | `python3 docs/sketches/models-and-design/audit_checks.py` |

*Amended 2026-12-11 (5.7).* From the branch `claude/catenae-ca-interfaces`, cut from `architecture`
at `9896f9f`, with OpenSysML and PlantUML fetched as `CLAUDE.md` says
(`eval "$(scripts/fetch_sysml_tools.sh DIR | tail -2 | sed 's/^/export /')"`), Doxygen 1.9.8, GCC
13.3.0 and Clang 18.1.3. `measure.sh` is `docs/sketches/models-and-design/interfaces/measure.sh`,
and its output on 2026-12-11 is `measured.txt` beside it; a timing moves by a few hundredths of a
second between runs.

| Number | Command |
|---|---|
| The draft validates with `-strict` and no error; validation 0.11 s for `models/` and for the draft; the export 7,625,953 bytes in 1.73 s, 9,951,375 bytes in 2.22 s with the draft | `measure.sh`, section 1 |
| The contract layer 145 lines in `models/`, 331 in the draft; `recursive_filters.sysml` 113 and 257; `threads_and_clocks.sysml` 80 and 129; `threads.sysml` 55 and 74 | `measure.sh`, section 1 |
| `recursive_filters.sysml` 7 parts in `models/` and 8 in the draft, with 7 operations of the family's own; `threads_and_clocks.sysml` 4 and 4, with 3 | `grep -c 'part def' F`, less one for the family's own definition, and `grep -c 'action def' F`, for F each of `models/families/<family>.sysml` and `docs/sketches/models-and-design/interfaces/models/families/<family>.sysml` |
| The generated check: 68 `static_assert`s over 3 parts, `make` by its name alone; GCC 0.36 s against 0.31 s, Clang 0.43 s against 0.40 s over six instances | `measure.sh`, section 2 |
| Seven seeded mismatches, fourteen compiles, twelve failing on the first error recorded and two compiling as recorded; two seeds of checks 3 and 12 caught | `measure.sh`, section 3 |
| 77 part-level edges in the slice's contract layer (22 parts), 11 in its families (7 parts), 14 declared, 3 reached through another include; 19 calls held; one cycle, `Compiler` and `Namespace` | `measure.sh`, section 4 |
| In the whole library, 130 parts and 202 edges within a family, 96 of them the contract layer's; two cycles, `agc_design` and `dynamics_design`, `fft` and `src/fft_plan.h` | `measure.sh`, section 4 (`part_edges.py` over `families.py`'s grouping) |
| The four views | `measure.sh`, section 5, into `interfaces/views/` |
| Of the three classes' documented public members, 3 the model does not name, all `handoff`'s | `measure.sh`, section 6 |
