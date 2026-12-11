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
OpenSysML validates and four checks prototyped over it. It was audited the same day
(`docs/audits/2026-12-11-interfaces-amendment.md`) and revised by the eleven choices the maintainer
accepted from it (`docs/audits/2026-12-11-interfaces-amendment-response.md`). The sections it
changes say "(5.7)" where they do; its open questions are O10 to O32 (section 13), each answered,
lapsed or with a recommendation, O24 to O32 answered as the second audit recommended. None of the
amendment is decided.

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
  what, and, by 5.7, what each component offers and which of another's operations each of its own
  calls. A script holds it to the code, so a change that crosses a layer, or changes an interface
  the model states, is caught.
- **The design notebooks** keep the method behind a numeric contract: why a designer searches as
  it does, and why a fixed-point state has the width it has. Each is written down once, checked
  against the C++ it describes, and not deleted when the stage lands.


## 2. What was chosen

**The maintainer's choices of 2026-12-07,** by interview. Each was the recommended option. A row
marked "revised" was changed by the choices of 2026-12-08 that follow.

| # | Question | Chosen |
|---|---|---|
| 1 | Is a detailed design kept? | Yes: design notebooks are a kept kind of document, changed with the code they describe. The rule that deletes a design when its stage's last pull request lands goes. |
| 2 | What are a component and a unit? | A component is one public header. Its units are the parts inside it with a design of their own: the designer's `from_spec()`, the kernel, the run loop and state. The model describes components; the notebooks describe units. A component below the depth rule is one unit (choice F). |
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
| A unit | Below the depth rule, the component itself. Above it, a part with a design of its own: a designer's `from_spec()` and the source that computes it, a kernel, the run loop and the state it keeps, a table and the generator that writes it | Below the rule, the component's card and requirements. Above it, its design element in the component's notebook, with an identifier `CAT-<AREA>-U<nn>` (section 6.4) | The same | Tests that cite the unit's identifier with `@design`, which run on every leg, and the notebook's assertions of the C++ against the design |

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
  |    |  \--operations, template parameters--> interfaces.h (generated), compiled with the battery
  |    |  \--performs--> another part's operation, its name found in the caller's files (5.7)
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
| A `part def` for each component, its ports typed by the contract layer's `port def`s, its template parameters as attributes marked `#TemplateParameter`, without values, each of a kind with one C++ type, in their order, and each port or attribute that carries one bound to it (5.7) | A number: a latency, a Q format, a count, a tolerance (the cards and the tests) |
| Each member of each contract page's table, named as in C++ with a one-line title and an `@Row` naming the page, which stays its home; each operation a `calc def` (with a `return`) or an `action def` of the contract layer, its parameters with a direction, typed by the contract's items (a state, a workspace, frames on a port, a design, a count), and metadata for what C++ adds (`@Static`, `@Nothrow` where the page says `noexcept`, `@Mutating`). Each component's own operations the same way, where another part calls one or its card names one (5.7) | What an operation does: its requirements say that, and its battery shows it. A member's prose or a number: the contract page's |
| The calls between components: a `ref part` for each component that another's operation calls, and in that operation a `perform` of the operation it calls; and each call of a component's own function that another part calls too (5.7) | Any other call between the functions of one component: its notebook's, if it has one |
| Which files each component owns (section 3) | A requirement's text (StrictDoc): the model holds identifiers only |
| The families as packages, and the `dependency` relations allowed between parts and packages | An equation or an algorithm (the notebooks) |
| The lifecycles, as `state def`s: a stage's (not yet reset, ready, flushing, and a design set between calls), and a junction's and a mailbox's, which rest at zero and keep no such word (D49) | A chain a caller writes: C++'s types already prove every joint |
| The two threads of a junction and of a mailbox, as occurrences with their messages, each message sent by a thread to an operation of its receiver, in the order successions give (5.7) | The build's mechanics; only its variation points |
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
- over the 152 files, the umbrella aside, it finds no file owned twice or by none, and no cycle
  between families;
- the contracts are the lowest layer. Composition, simple stages and FIR and transforms rest on
  them alone. Recursive filters, dynamics and generators rest on simple stages too, analyzers on
  recursive filters, rate conversion on both, and threads and clocks on FIR and transforms (the
  table's last column; section 14). The ten files main brought at `4435b95` are placed
  provisionally, for the maintainer to confirm (findings, I36).

| Family | Components, and the detail headers and sources they own | Depends on |
|---|---|---|
| Contracts | `namespace`, `compiler` (and `tools/config/config.h.in`), `version`, `check`, `fwd`, `span`, `expected`, `ratio`, `port`, `sample_format`, `sample_traits`, `narrow`, `table_view`, `named`, `one_to_one`, `stage`, `stage_traits`, `junction_traits`, `analyzer_traits`, `generator_traits`, `chain`, `with`, `made`; `detail/shift.h`, `bits.h`, `residue.h`, `views.h`, `arrival.h`, `detect.h`; `src/version.cpp`, `src/handler/trap.cpp` | — |
| Composition | `parallel`, `steady`, `planar_section`, `emit`, `overlay`, `tap` | Contracts |
| Simple stages | `map`, `gain`, `delay`, `interleave`, `convert`, `mix`, `dither`, `sanitize`, `wire`, `pack`, `unpack`, `offset`, `octaves_to_frequency`; `detail/log_domain.h`, `log_domain_tables.h`, `control_tables.h`; `src/wire.cpp` | Contracts |
| Recursive filters | `biquad`, `biquad_design`, `ramped_biquad`, `svf`, `svf_design`, `svf_controlled_design`; `detail/biquad_kernel.h`, `iir_fixed.h`, `recursive_tail.h`, `svf_kernel.h`; `src/biquad_design.cpp`, `svf_design.cpp` | Contracts, Simple |
| Dynamics and level | `compressor`, `limiter`, `expander`, `dynamics_design`, `agc`, `agc_design`; `detail/dynamics_kernel.h`; `src/dynamics_design.cpp` | Contracts, Simple |
| FIR and transforms | `fir`, `fir_design`, `fft`, `fft_fir`, `fft_fir_design`, `stft`, `window`; `detail/fir_kernel.h`, `fft_fir_kernel.h`; `src/fft*.cpp`, `src/fft*.h`, `fir_design.cpp`, `window.cpp`, `bessel_i0.h` | Contracts |
| Analyzers | `peak_meter`, `rms_meter`, `ppm_meter`, `ppm_design`, `true_peak_meter`, `loudness_meter`, `loudness_design`, `autocorrelation`, `cross_correlation`; `detail/meter.h`; `src/meter.cpp`, `loudness_design.cpp`, `ppm_design.cpp` | Contracts, Recursive |
| Generators | `tone`, `noise`, `pink_noise`, `impulse_train`, `oscillator`, `phasor`; `detail/xorshift.h`, `oscillator_kernel.h`; `src/pink_noise_design.cpp` | Contracts, Simple |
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
   through others. The umbrella part is exempt, as the top. *Amended (5.7):* within a family an
   include stays free (M14). The check reports the edges between a family's parts and the cycles
   among them and fails neither; a dependency the model declares between two parts (a `ref part`
   or a `dependency`) must be reached, directly or through another include, or it fails. Between
   families the packages' rule stands.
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
   - Each message of a thread names a member function of its component and a requirement. *Amended
     (5.7):* a message is held to eight rules, numbered as the check prints them. (1) It is sent by
     a thread. (2) Its target is an operation of its receiver, and the definition it is `of` is that
     operation's. (3) A static operation is sent to a type-level lifeline, and only a static one is.
     (4) A part a thread holds is called by that thread alone, so a call between threads goes
     through a junction or a mailbox. (5) Each side of a junction or a mailbox is called from one
     thread; whether its two sides are one thread is the interaction's (O25). (6) Successions order
     each thread's messages, and two threads' only where a value passes through a junction or a
     mailbox (O26). (7) It names the requirements that pin it, each one of its receiver's part's
     documents (O32). (8) A message held by anything but an interaction is refused. A transition's
     accepted item is an operation of the contract layer, as a message's is. A junction's or a
     mailbox's `reset` has the side `neither`, so a message to it between two calls of a side that
     runs is refused (O32).

   This is what makes the views more than drawings: a renamed operation or an unpinned transition
   fails (finding 9).
10. **Ranges.** A part below the depth rule whose card's `Limits` row does not name each template
    parameter of its class template other than the sample type, with a range, or say "none".
11. **Interfaces** (5.7). A part's class does not take the template parameters the model lists,
    in their order and of their kinds; a port's format or channels or an attribute bound to a
    parameter is not that parameter; or the class does not offer, as one function of its name, an
    operation that is the part's own or a facet's by the exact type the model spells (the
    parameters, the result, `const` and static), `noexcept` where `@Nothrow` says so and, for the
    part's own operation, not where it does not. A member that is overloaded or a template, or
    whose form the format decides, is held by its call instead (`@CallForm`, listed with its
    reason), and for it a call that is read-only where the model writes must not compile. The
    contract's trait is instantiated. A member of the contract's own definition that the trait
    requires is left to the trait's call (O24's answer); a facet's members are asserted, though
    `stage_traits` requires `run`, `run_held` and `reset` too. A binding to a literal is refused,
    and so is an action with no definition unless it is `@Unchecked` with its reason; a function
    template, and a part with no class template, is listed as unchecked. The check is C++ that
    `check_model.py` generates from the model and the battery compiles, so it runs on every leg and
    compiler, at every instance the battery runs.
12. **Calls** (5.7). A `perform` that resolves to no operation of its callee. A perform of another
    part's operation whose name the caller's files (comments aside) do not contain, or whose
    callee's files they do not reach by includes; a perform of the part's own function whose name
    its code does not contain. A call in a part's files to a function another part of the model
    defines in its `detail` namespace, which no operation of the part performs: written
    `detail::f(`, or `f(` unqualified from inside a `detail` namespace or after a `using` of
    `detail`; calls into the contract layer are exempt. An operation is an action or a calculation
    alike. A call into a contract is held to its name alone, since its callee is a template
    parameter. The name search has a limit, which the check prints (5.7).
13. **The other direction, reported** (5.7). A public member that a part's class documents and
    that no operation or attribute of the part, its contract or its facets names, from the XML of
    a Doxygen run whose `EXCLUDE_SYMBOLS` keeps only `docs/Doxyfile`'s `detail` patterns, with the
    count of classes whose base the XML does not hold. It runs in `docs.yml`, which runs Doxygen
    for the site already, and `check_model.py` reads that XML when it is given one (O30's
    answer). It gates nothing until the maintainer chooses (O22).
14. **The contract layer** (5.7), five rules, numbered as the check prints them. (1) A member a
    contract page's table names that no `@Row` of the model names, unless it repeats another
    page's row or is exempt with a reason. (2) An `@Row` naming a page that does not exist or a
    member its table does not name. (3) An operation `@Nothrow` where its row does not say
    `noexcept`, or not where it does. (4) A member a trait's `static_assert` messages require that
    no member of the contract or a facet names. (5) A number in the model's prose: its doc and
    comment blocks and its metadata's reasons (O31's answer: a name with a number in it is
    written on the page the model points to).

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
- the interactions: each sequence in the order its successions give, each message the operation
  of its receiver it calls, with what it passes and the requirements that pin it; an interaction
  its successions do not order is refused, not drawn.

A family's view is generated on demand for a notebook's first section. This changes section
11.1's rule that a figure of structure is drawn by hand as SVG, for these views alone.
`check_links.py` reads links inside an SVG as well as an HTML page (finding 23).

### 5.7 Interfaces and calls (the amendment of 2026-12-11, revised the same day)

The model as piloted states each part's files, ports and template parameters, and which parts
may include which. It does not state what a part offers, what it calls or what passes between
them: an operation appears only as a name in check 9, and a call between components only as an
include. Yet that is what an architecture is read for, by a reviewer and by an assessor (SWE.2
BP1 asks for the interfaces). This section proposes that the model states them, and that checks
hold them to the code as checks 2 and 3 hold the files and the includes.

It was audited the day it was written (`docs/audits/2026-12-11-interfaces-amendment.md`, 43
findings, 17 of them major), and the maintainer accepted that record's eleven choices as
recommended. They are called *audit choice A* to *K* here, apart from the plan's own choices of
2026-12-08 (section 2), which share the letters. This is the section revised by them;
`docs/audits/2026-12-11-interfaces-amendment-response.md` says what was done for each finding.
A short second audit followed the same day (`docs/audits/2026-12-11-interfaces-amendment-second.md`,
45 findings, 16 of them major, with what was done for each); its fixes are in, and the nine
questions it raised the maintainer answered the same day as it recommended (section 13, O24 to
O32): the prototype carries O25 to O27, PR I the rest. The evidence is a draft over
the slice and the checks prototyped over it, in `docs/sketches/models-and-design/interfaces/`.
`measure.sh` prints every number this section quotes but three, its output kept in
`measured.txt`: the audits' counts are their records', and the count of files and of instances
are section 14's commands. The findings I1 to I30 are recorded in `findings.md`. It is
throwaway, like the plan; nothing in `models/` or `scripts/` changes until the maintainer has read
it again.

**What the model would state.**
1. **The contract layer names each member, and the page stays its home** (audit choice B). Each
   member a contract page's table lists is a feature of the contract's `part def` (or of one of its
   facets), named as the C++ member is, with a one-line title and an `@Row` naming the page and the
   member its first column gives. No prose is copied from the page and no number appears: PLAN.md
   11.2's rules 1 and 2 stand, and the check refuses a digit in the model's doc text. An operation
   is a `calc def` when it returns something, its result a `return` parameter, and an `action def`
   when it returns nothing; each other parameter has a direction (`in`, `out`, `inout`) and an item
   of the layer (a state, a workspace, frames, a design, a spec, a count). Metadata says what C++
   adds: `@Static` (a static member), `@Nothrow` (where the page says `noexcept`, and only there; on
   a component's own operation, which no page lists, where its header does, O29), `@Mutating` (not
   `const`), `@ConstReference` (a result by `const&`). A contract's optional members are facets a
   component specializes: `Plain` or `Controlled`, `RestsAtZero` or `Resets`, `ExactLatency`,
   `Grouped`, `Designed`, `MadeByDesigner`, `Independent`.
2. **Template parameters**, marked `#TemplateParameter` in their order, each typed one to one (audit
   choice E): a format is `typename`, `Size` is `std::size_t`, `Word32` is `std::uint32_t`, `Int` is
   `int`, `Flag` is `bool`, `Type` is `typename`, a multiplicity `[0..*]` a pack, and an enumeration
   the part's own. A port's format and channels and a contract attribute are bound to the parameter
   that carries them (`attribute :>> capacity_frames = Capacity;`), which is what tells two
   parameters of one kind apart (audit choice D).
3. **A component's own operations**, where another part calls one or its card names one
   (`biquad_design`'s `from_table`, a kernel's functions), and a redefinition of a contract's
   operation where the component narrows it (`action :>> from_spec { in :>> spec : BiquadSpec; }`). An
   operation's parameters are its definition's, each replaced by a redefinition of the same name,
   in order; the generator refuses a parameter a redefinition adds without `:>>` (audit choice G).
   An action with no definition is refused, unless it is `@Unchecked` with its reason, as a
   kernel's function templates are.
4. **Calls.** An operation that calls another component's says so: a `ref part` names the
   component, and the operation `perform`s the callee's (`perform kernel.biquad_cascade_block;`).
   A part's own function that another part also calls is an action of the part, and the caller
   that calls it from its own operation performs it by name (`perform svf_ramp_row;`). A call
   into a contract (`fed_by` pulls from any junction) names the contract, not a component.
5. **Interactions** (audit choice F). A message's target is the receiver's operation (`to
   box.post`), and the definition it is `of` is that operation's. Its order is stated by successions
   (`first from_spec then post;`). Each lifeline is a thread, a part held by a thread is inside it, a
   junction or a mailbox is beside the threads, and a static call is sent to a type-level lifeline.
   The order is partial (O26): each thread's messages in one sequence, and two threads' only where a
   value passes, a succession from a call of a junction or a mailbox to a call of the same one (or
   one the other successions imply), so `HandoffThreads` leaves the producer's `push` and the
   consumer's `pull` unordered, as the code does. The views draw each message with the other
   threads' messages it follows.

**The sketch.** The draft is laid over `models/`, and OpenSysML validates it with `-strict` and no
error. Of the contract layer, a few operations and the stage (`interfaces/models/contracts.sysml`,
where the junction's, the mailbox's, the analyzer's and the generator's are written the same way,
and the metadata in its `CatenaeMetadata`):

```sysml
calc def Run {
    doc /* The work. */
    @Row { page = "docs/contracts/stage.md"; member = "run"; }
    @Nothrow;
    inout st : State;
    inout ws : Workspace;
    in input : Frames;
    out output : Frames;
    return written : Size;
}
action def SetDesign {
    doc /* A new design. */
    @Row { page = "docs/contracts/stage.md"; member = "set_design"; }
    @Mutating;
    in design : Design;
}
calc def FromSpec {
    doc /* The stage of a designer's design. */
    @Row { page = "docs/contracts/stage.md"; member = "from_spec"; }
    @Static;
    in spec : Spec;
    return made : Made;
}
calc def Push {
    doc /* The producer's side. */
    @Row { page = "docs/contracts/junction.md"; member = "push"; }
    @Nothrow;
    inout st : State;
    in sink : Frames;
    return kept : Size;
}

abstract part def Stage {
    doc /* A stage: it specializes Plain or Controlled, unless it forwards the one it holds. */
    @Traits { cpp = "catenae::stage_traits"; }
    port input : ~AudioPort { @Row { page = "docs/contracts/stage.md"; member = "input_port"; } }
    port output : AudioPort { @Row { page = "docs/contracts/stage.md"; member = "output_port"; } }
    item 'state' : State { @Row { page = "docs/contracts/stage.md"; member = "state"; } }
    attribute input_group : Size { @Row { page = "docs/contracts/stage.md"; member = "input_group"; } }
    // ... each member of stage.md's table, ten more
    action outputs_for : OutputsFor;
    action latency : LatencyOf;
    action tail_frames : Tail;
    action flush_residue : Residue;
    exhibit state lifecycle : CatenaeLifecycle::StageLifecycle;
}
abstract part def Plain { action run : Run; }
abstract part def Controlled {
    item controls : ControlList { @Row { page = "docs/contracts/control.md"; member = "controls"; } }
    action run : RunControlled;
    action run_held : RunHeld;
}
abstract part def Designed {
    item design_type : Design { @Row { page = "docs/contracts/stage.md"; member = "design_type"; } }
    action design : DesignOf;
    action set_design : SetDesign;
}
abstract part def MadeByDesigner { action from_spec : FromSpec; }
```

`biquad` as drafted (`interfaces/models/families/recursive_filters.sysml`, which drafts its
designer, the two kernels, `ramped_biquad`, `svf` in its two forms and their two designers the
same way):

```sysml
part def Biquad :> Stage, Plain, RestsAtZero, Designed, MadeByDesigner {
    doc /* biquad<S, Ch, Sections, Overflow>: a cascade of second-order sections. */
    @Owns { paths = "include/catenae/biquad.h"; }
    @Public { header = "include/catenae/biquad.h"; }
    @Specified { documents = "requirements/biquad.sdoc"; }
    #TemplateParameter attribute S : Format;
    #TemplateParameter attribute Ch : Size;
    #TemplateParameter attribute Sections : Size;
    #TemplateParameter attribute Overflow : BiquadOverflow;
    port :>> input { attribute :>> format = S; attribute :>> channels = Ch; }
    port :>> output { attribute :>> format = S; attribute :>> channels = Ch; }

    ref part designer : BiquadDesign { doc /* The design it runs, held by value. */ }
    ref part kernel : BiquadKernel;
    ref part fixedKernel : IirFixed;
    action :>> run {
        perform designer.table;
        perform designer.gain_shift;
        perform kernel.biquad_cascade_block;
        perform fixedKernel.biquad_fixed_block;
    }
    action :>> from_spec {
        in :>> spec : BiquadSpec;
        perform designer.from_spec;
    }
    action :>> latency { perform designer.latency; }
    action :>> tail_frames { perform designer.tail_frames; }
    action :>> practical_tail_frames { perform designer.practical_tail_frames; }
    action :>> flush_residue { perform designer.flush_residue; }
}
```

`handoff` (`interfaces/models/families/threads_and_clocks.sysml`). Its operations are the
junction's, `serves` and `clocking` among them, so it binds what its parameters carry and states
nothing of its own but its fill:

```sysml
part def Handoff :> Junction {
    doc /* handoff<S, Ch, Capacity, Target, Push>: a ring of frames between two threads of
         * one clock, paying out from a fill of Target frames. */
    @Owns { paths = "include/catenae/handoff.h"; }
    @Public { header = "include/catenae/handoff.h"; }
    @Specified { documents = "requirements/handoff.sdoc"; }
    @Detailed { notebook = "design/threads.md"; }
    #TemplateParameter attribute S : Format;
    #TemplateParameter attribute Ch : Size;
    #TemplateParameter attribute Capacity : Size;
    #TemplateParameter attribute Target : Size;
    #TemplateParameter attribute Push : Size;
    port :>> sink { attribute :>> format = S; attribute :>> channels = Ch; }
    port :>> source { attribute :>> format = S; attribute :>> channels = Ch; }
    attribute :>> capacity_frames = Capacity;
    attribute :>> largest_push = Push;
    attribute target_frames : Size = Target { doc /* The fill it pays out from. */ }
}
```

And an interaction (`interfaces/models/threads.sysml`, beside `HandoffThreads`, whose messages
are the junction's four):

```sysml
occurrence def RedesignAcrossThreads {
    doc /* A design made on a control thread reaches a running stage on the audio thread. */
    part control : Thread;
    part audio : Thread { part stage : RecursiveFilters::Biquad; }
    part biquadType : RecursiveFilters::Biquad { @TypeLevel; }
    part box : ThreadsAndClocks::Mailbox;

    message from_spec of FromSpec from control to biquadType.from_spec { @Pinned { requirements = "CAT-STAGE-017"; } }
    message post of Post from control to box.post { @Pinned { requirements = "CAT-MAILBOX-001"; } }
    message take of Take from audio to box.take {
        @Pinned { requirements = ("CAT-MAILBOX-001", "CAT-MAILBOX-002"); }
    }
    message set of SetDesign from audio to audio.stage.set_design { @Pinned { requirements = "CAT-STAGE-014"; } }
    message run of Run from audio to audio.stage.run { @Pinned { requirements = "CAT-BIQUAD-001"; } }
    first from_spec then post;
    first post then take;
    first take then set;
    first set then run;
}
```

**Operations that depend on a template argument** (audit choice G). D61 makes a stage controlled by
a template argument: `svf<S, Ch, Sections, svf_control::frequency>` takes a control and has no `run`
of four arguments, and `svf_control::none`, the default, has only that `run`. The prototype
(`interfaces/models/prototype.sysml`, over `toggled.h`, a sketch of D61's form beside the generator)
writes the class template as an abstract part and each binding as a refinement, one specializing
`Plain` and one `Controlled`:

```sysml
abstract part def Toggled :> Stage, RestsAtZero {
    doc /* toggled<S, Ch, Control>: a copy without a control, a level applied with one. */
    @Spelled { cpp = "catenae_sketch::toggled"; }
    #TemplateParameter attribute S : Format;
    #TemplateParameter attribute Ch : Size;
    #TemplateParameter attribute Control : Toggle;
}
part def ToggledPlain :> Toggled, Plain { attribute :>> Control = Toggle::none; }
part def ToggledLevel :> Toggled, Controlled { attribute :>> Control = Toggle::level; }
```

The generator reads the effective template parameters (the definition's, then each refinement's
binding in order) and writes a specialization for each refinement with the bound argument in
place, so `toggled<S, Ch, toggle::none>` is held to `Plain` and `toggled<S, Ch, toggle::level>` to
`Controlled`; the battery's controlled fixture (`Swept`) and `named` over a controlled stage
(`@Holds { parameter = "Stage"; }`, the held stage's check run in turn) compile the same way.
That a controlled stage has no `run` of four arguments stays with the traits (`stage_traits`
refuses one), which the check does not restate. O21 is answered by this form. Since main's merge
at `4435b95`, which brought D61's `svf_control`, the draft writes `svf` itself this way:
`SvfPlain` and `SvfFrequency` refine an abstract `Svf`, and the compile check holds both forms
(findings, I32).

**What a reader sees.** `views.py` draws these from the export, in `check_model.py`'s style, into
`interfaces/views/`: the interfaces of the contracts and of `biquad`, its designer, `handoff` and
`mailbox`, each operation in C++'s order with its template parameters above (`interfaces.svg`);
which part's operation calls which, and the dependencies declared between parts, labelled "uses"
(`calls.svg`); and the two interactions, in the order their successions give
(`handoff_threads.svg`, `redesign_across_threads.svg`). `views.py` refuses an interaction its
successions do not order.

![The contracts' operations, and biquad, its designer, handoff and mailbox with theirs](interfaces/views/interfaces.svg)

![Which part's operation calls which, and the dependencies declared between parts](interfaces/views/calls.svg)

![A design made on a control thread reaching a running biquad on the audio thread](interfaces/views/redesign_across_threads.svg)

**How it is held to the code.** Four checks (section 5.4, checks 11 to 14), and checks 3 and 9
change.
- **Check 14 holds the contract layer to its pages and its traits** (audit choice B;
  `contract_layer.py`). Each member a contract page's table names is named by an `@Row` of the
  model, the chain page's included, or repeats another page's row (nine do: the analyzer's and
  the generator's rows that are the stage's, the stage's two that are the control page's), or is
  one of three rows exempt with a reason (`mailbox`'s constructor and the generator page's two
  stages); each `@Row` names a page that exists and a member its table names; an operation is
  `@Nothrow` exactly where its row says `noexcept`; each member a trait requires, read from the
  trait's `static_assert` messages, is a member of the contract or a facet with an `@Row`; and no
  prose of the model holds a number, in a doc or comment block or a metadata reason. The last is
  a pattern, so it refuses `x86-64` and a year too, which by O31's answer are written on the page
  the model points to; and the fourth reads only the messages worded "declares" or "writes", so a
  trait's message reworded narrows what it requires, a count the check prints.
- **Check 11 compiles the interfaces** (choices D, E and K). `check_model.py` writes a C++17 header
  from the model, `tests/support/catenae_model/interfaces.h`, committed and checked as its
  generator's output, formatted, guarded, laid out and tidy-clean, and the battery compiles it. For
  each part with a public class template it is a partial specialization of
  `catenae_model::conforms`, over forward declarations, including `catenae/fwd.h` alone, whose
  parameters are the part's template parameters in order. It asserts the contract's trait
  instantiated; each port's format and channels and each attribute bound to a parameter, which binds
  the parameter to its name (a binding to a literal is refused); and each operation that is the
  part's own or a facet's, by the exact pointer to member its parameters spell, which holds each
  parameter's type and reference, `const`, the result and static at once, with `noexcept` asserted
  where `@Nothrow` says so and, for the part's own operation, refused where it does not. A member
  the contract's own definition holds and its trait requires (`outputs_for`, the junction's `push`)
  is left to the trait's call (audit choice B, O24's answer); a facet's are asserted, so `run`,
  `run_held` and `reset` are held twice, by `stage_traits`' call and by their exact type. Before its
  type, the header asserts that `&P::name` names one function (`decltype(&P::name)` is well formed):
  a member template or a catch-all `template <class... A> run(A...)` would otherwise deduce to any
  pointer type the model spells, which the second audit found (V1). The pointer is converted
  implicitly, by `exactly<T>(T)`, a function the header declares and never defines: GCC 13 lets a
  `static_cast` add `noexcept` to a pointer whose function has none, which Clang refuses, so a cast
  would hold `@Nothrow` on one compiler alone (I21). Of `biquad`'s `run`, as generated:

  ```cpp
  template <typename P>
  using run_member =
      decltype(exactly<std::size_t (P::*)(typename P::state&, typename P::workspace&,
                                          typename P::input_port::input_view,
                                          typename P::output_port::output_view) const>(&P::run));
  static_assert(
      is_detected<run_member, catenae::biquad<S, Ch, Sections, Overflow>>,
      "RecursiveFilters::Biquad: run is not std::size_t run(state&, workspace&, input_port::input_view, output_port::output_view) const");
  ```

  `from_spec` is detected the same way, as `&P::from_spec` of the type `expected<P, status> (*)(const
  biquad_spec&)`, the spec named by the redefinition. An operation whose member is overloaded or a
  template is checked by its call instead, each listed with its reason (`@CallForm`: `mailbox`'s
  `take`, the chain's `process`), and so is one whose form the format decides (`biquad_design`'s
  `gain_shift`, static in floating point and a member in fixed point, by O27's answer); for these a
  call that is read-only where the model writes (a `@Mutating` operation on a `const` part, an
  `inout` or `out` argument passed `const`) must not compile. A function template or an alias
  template has no class to specialize over (`feeding`, `fed_by`, a kernel's functions) and is listed
  as unchecked with its reason. A class that is not a stage, a junction or a mailbox (`span`,
  `expected`, `ratio_t`, `port`, `table_view`) has its template parameters checked and nothing else,
  and the generator lists each as such (O27's answer). An item is spelled by a table: a state, a
  workspace, a design are the part's `state`, `workspace`, `design_type`; frames are the view of the
  port the parameter names; `Made` is `expected<P, status>`; `Size` is `std::size_t`. The battery's
  generic harness (`driver<Stage>`) would assert `catenae_model::conforms<Stage>::value` for each
  stage it drives, and the junction and mailbox batteries for theirs, so every leg and every
  compiler checks every instance the battery runs. The primary template stays undefined, so a type
  the model has no part for does not compile unless it opts out: each fixture and each test's own
  stage derives its specialization from `catenae_model::unmodeled` beside its definition (audit
  choice E).
- **Check 12 holds the calls** (audit choice H; `part_edges.py`). Each `perform` resolves to an
  operation of the callee, or the check fails. A perform of another part's operation needs the
  name in the caller's files (comments aside) and the callee's files reached from the caller's,
  directly or through another include; a perform of the part's own function needs its name in the
  part's code. And each call in a part's files to a function another part of the model defines
  in its `detail` namespace needs a perform of it, whether it is written `detail::f(` or `f(`
  from inside a `detail` namespace or after a `using` of `detail`; calls into the contract layer
  are exempt. An operation is an action or a calculation usage alike: the second audit found a
  calculation's performs unread (V11). The name search has a limit, counted below.
- **Check 3 within a family** (audit choice C). M14 stands: free within a family. The part-level
  count reports the edges within a family and the cycles between parts and fails neither; check 12
  still requires a callee's files to be reached, and a declared dependency that reaches none of its
  files fails.
- **Check 9 by operation** (audit choice F; `messages.py`). A message is sent by a thread; its
  target is an operation of the receiver and its definition that operation's; a static operation is
  sent to a type-level lifeline, and only a static one; a part a thread holds is called by that
  thread alone, so a call between threads goes through a junction or a mailbox; each side of a
  junction or mailbox is called from one thread, and both sides from one thread pass, as two clocks
  on one thread do in the battery (O25's answer, where the first prototype refused them); the
  successions order each thread's messages, and two threads' only through a junction or a mailbox
  (O26's answer, where the first required one order through all); each names the requirements that
  pin it, each one `requirements/` holds (O32's answer narrows that to its receiver's in PR I); and
  a message held anywhere but an interaction is refused, where it was skipped (V15).
- **Check 13, the other direction, reported** (audit choice I; `surface.py`). A public member a
  part's class documents and the model does not name, from the XML of a Doxygen run whose
  `EXCLUDE_SYMBOLS` keeps only `docs/Doxyfile`'s `detail` patterns, so the contract's members are
  seen. It finds a class's compound through Doxygen's `index.xml`, follows its public bases, counts
  typedefs and the header's namespace members, and names a member the model does not. A base in
  `detail` is not in the XML, and a class with one is counted. By O30's answer it runs in
  `docs.yml`, over the XML the site's Doxygen run makes.

**What the prototype found** (`findings.md`, I1 to I30).
- Before the audit the checks found two errors in the draft (I1, I2); run over every drafted part
  they found two more, `ramped_biquad` and `svf` drafted at rest at zero while each writes
  `reset`. After it, check 12's new rule found five calls the draft left out: `ramped_biquad`'s
  run calls `biquad_cascade_frame`, `biquad_fixed_frame`, `shift_toward_zero` and
  `twos_complement`, and `svf_design`'s `from_table` calls `svf_finite` (I13). Check 14 found one
  line of `models/lifecycle.sysml` whose doc text holds a number, which PR I corrects (I14), and
  its own rule on `noexcept` blind to every `calc def` (I15); the seeds found GCC's leave to add
  `noexcept` by a cast (I21) and a template parameter's literal value the generator did not
  refuse. None was in the code.
- The second audit found six ways the checks passed what they were meant to refuse, and one hole
  in the exact type (I23 to I28): a member template or a catch-all deduced to any pointer type; a
  calculation's performs, a message outside an interaction, a binding to a literal and an action
  with no definition each dropped without a word; an unqualified call into another part's `detail`
  namespace unseen; and `@Pinned` read for its presence alone. Each is fixed, and each has seeds.
  The unqualified search found three more calls the draft left out, `svf_design`'s `from_spec` calling
  `svf_half_damping` and `svf`'s `run` calling `low_word` and `twos_complement` (I29), and
  `IirFixed`, drafted, was not among the parts the check ran over.
- `families.py` now owns every file (`unit.h` with the contracts, `src/fft_mixed.*` with the FFT,
  152 files since main's merge, none twice), and `part_edges.py` maps `config.h` to `Compiler`
  (I16). With M14 kept, the cycles between parts are reported, not failed: in the slice `Compiler`
  and `Namespace`, and `Svf`, `SvfControlledDesign` and `SvfDesign` (I34); in the whole library
  `svf_controlled_design` and `svf_design`, `agc_design` and `dynamics_design`, and `fft`,
  `src/fft_mixed.h` and `src/fft_plan.h`. O18 to O20 lapse.
- **What it costs.** The numbers are the run after main's merge (I31 to I36), which drafted the
  controlled `svf` and its design. OpenSysML validates the draft in 0.20 s, against 0.12 s for
  `models/`; its export grows from 7,768,196 to 19,025,414 bytes and from 1.77 s to 3.86 s. The
  generated header is 1,449 lines, 236 `static_assert`s over 19 parts, 14 of which assert members
  and 5 their template parameters alone; over `conforms.cpp`'s 27 instances it costs GCC 13.3.0
  0.47 s against 0.34 s without it, and Clang 18.1.3 0.61 s against 0.42 s (`-fsyntax-only`, best
  of five), with no code. On a battery translation unit (`tests/test_biquad.cpp`), the header with
  three instances of two of its parts asserted takes GCC from 1.01 s to 1.06 s and Clang from 1.29 s
  to 1.27 s; it includes
  `catenae/fwd.h` alone (audit choice K). The run recorded at `e259081` measured 0.85 s and 0.86 s,
  and 1.06 s and 1.10 s, and the second audit's reviewer saw Clang faster with the header than
  without it: the noise between runs is about a tenth of a second, so these runs see a battery unit
  pay between nothing and some 0.13 s, and no more. The checks' own time, best of five, is 0.54 s
  for the generator, 0.22 s for check 14, 0.21 s for check 9's messages and 1.09 s for check 12. It
  is clean under both strict warning sets, `check_layout.py`, clang-format and clang-tidy. The
  contract layer grew from 145 lines to 641, once; the slice's families from 113 to 570 lines (the
  recursive filters, ten parts, two of them kernels) and from 80 to 144 (the threads, four parts),
  with 71 for the prototype.
- **What it catches.** 116 seeds, each run through every check (`seeds.sh`): the audit's four
  reviewers' seeds, carried onto the revised draft; the first draft's but one
  (`ramped-biquad-undeclared`, an include within a family left undeclared, which audit choice C made
  free); the revision's for its new checks; and the second audit's, the prototype reviewer's 29
  defects and 9 of its 10 changes that are no defect, and four of its own; four for the answers
  to O25 and O26; and one for main's merge (I33). A code seed changes a copy of the tree and runs `check_model.py` too. 86 are
  caught, each by the check `seeds.sh` names for it: 36 by the compile check on both compilers, 9 by
  OpenSysML, 7 by the generator's refusals, 11 by check 14, 13 by check 9, 9 by check 12 and 1 by
  check 3. 9 are changes that are no defect (actions reordered, a part or a lifeline renamed, a
  succession repeated, a junction's two sides on one thread, a `push` ordered before a `pull`,
  `[[nodiscard]]` added, an include spelled with brackets or moved), and every check passes them. 21
  are recorded misses, each with its reason; `measure.sh` fails if a seed is not caught as recorded,
  a recorded miss is caught, a change that is no defect fails, or the draft fails its own checks.
  Two of the misses are not defects (a perform by its qualified name, a composite part declaring
  what it holds). 13 change a member a trait requires (`outputs_for`, `frames_needed`, the
  junction's `latency`, `push`, `pull`, `restart` and `serves`) in a way its call still meets: a
  state passed `inout` or typed as a workspace or by value, a parameter dropped, `in` and `out`
  swapped, a result dropped, a defaulted argument, a `const` state, a `bool` for a count. And 6 are
  limits of their own, below. Two seeds caught are not defects either, and say what the checks cost:
  a doc text naming `x86-64` fails the rule against numbers (O31's answer keeps it), and a new
  overload of `table` fails the compile check until the model writes the member `@CallForm`.

**What it cannot see.**
- What an operation does. A signature is checked, not a behaviour: that stays the requirements
  and the batteries, and the notebooks for a unit's method.
- What the traits hold, past their call. Check 11 does not restate a member of the contract's
  own definition that a trait requires (audit choice B): the trait holds it by a call, and check
  14 holds its name. So a model or a header that changes such a member's parameters in a way the
  call still meets passes: 13 of the seeds are such (I22). Asserting those members' exact types
  too is not a choice the check can make alone: run over the same 27 conforming instances
  (`generate.py --trait-members`, 380 `static_assert`s), it fails 32 members of 8 parts, each a
  form the contract pages allow and the traits accept: `one_to_one`'s `outputs_for` and
  `frames_needed`, which are static member templates over any state, and the `latency`, tails and
  residue that a frame-by-frame stage without latency declares `static`. The model would then have
  to say which form each part takes, or the contracts allow one form; O24's answer keeps the line,
  and a page's signature its trait does not hold is tightened in the trait, as a contract change of
  its own.
- An operation checked by its call, 3 in the slice (`biquad_design`'s `gain_shift`, `mailbox`'s
  `take`, the chain's `process`): a default argument or an implicit conversion passes. The
  interfaces view marks each «by its call».
- A template parameter's name, and its kind past C++'s: nothing binds `biquad_design`'s
  `Sections`, so renamed `Ch` it passes, and a format and a type are both `typename`. A
  parameter's default is the header's and is not modelled, and an enumeration's literal is bound
  by its position, so a reordered C++ enumeration is not seen (I19); by O28's answer PR I models
  both, `@Default` on the parameter and `@Spelled` on the literals.
- Whether a call is made from the operation that performs it. Check 12 finds the callee's name in
  the caller's files and the callee's files among their includes: of the 69 performs into
  another part, 26 name an operation the caller's own code or model also names (a stage
  delegating `latency` to its design), so the search cannot fail for them. A part's code is its
  files, so the specializations of one header are one code: a perform dropped from one is held by
  the other's (I33). A call into another
  part's `detail` namespace is found by a search of the text, not of a compiled call, and an
  unqualified one only where its caller is in a `detail` namespace or after a `using`; a name the
  caller defines too is not searched.
- Of the messages: that a requirement named by `@Pinned` pins this call and not another (O32's
  answer, in PR I, holds it to the receiver's documents, which a requirement of the same component
  that pins another call still passes); that the order the successions give is the right one; that
  a value passes where a succession orders two threads' calls of one junction or mailbox; and,
  until PR I gives `reset` the side `neither` (O32's answer), a junction's `reset` between two
  calls of a running side.
- Members the model does not name that the XML does not hold: a member of a base in `detail`
  (5 classes of the slice have one), and instances the battery does not run.
- The function parts, `feeding` and `fed_by`, and the kernels' function templates, which check 11
  lists and does not check.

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

- **(a)** Its designer searches or iterates. The designer is a `from_spec()` (`make()` before
  D64), a function in `src/` that computes a design, or a generator in `tools/tablegen/` that
  writes its tables. An iterative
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
| D63 and the CA row (5.7) | *Amended 2026-12-11, if the maintainer accepts 5.7.* D63's model holds, beside the structure it lists, each contract's members by name with the contract page as their home, each part's operations (what each takes, gives and changes) and the calls between parts, and checks 11 to 14 hold them to the code and the pages. The CA row gains the pull request I (section 9) and PR 4 its interfaces. 11.1's row for the architecture asks too what each part offers and what passes between them. | I |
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
| I. Interfaces on the slice (5.7, amended 2026-12-11) | The contract layer's members, each with its `@Row`, and the slice's parts with their template parameters, operations, calls and interactions, from `docs/sketches/models-and-design/interfaces/`'s draft, which carries the answers to O25 to O27, and with those to O28 and O32: `@Default` on a template parameter's default and `@Spelled` on an enumeration's literals, a message's requirements its receiver's part's documents, and `reset` on the side `neither`; `models/lifecycle.sysml`'s doc text without its number (I14). The draft run once through the OMG pilot and its warnings recorded, since a perform takes its callee's name, which may collide (the first audit's A8); whether OpenSysML's Python client gives the side table `-library-references` gives checked before the generator rests on it (C15); a saturating `biquad` asserted at an instance the battery runs, driven or by a test of its own (B1, D5). `check_model.py --write-interfaces` and `tests/support/catenae_model/interfaces.h`, asserted by the generic harness and the junction and mailbox batteries, each fixture opting out by `unmodeled` (check 11); checks 12, 13 and 14; check 3's report of the parts' edges and cycles within the slice's families; check 9 by operation, its order partial; check 13 in `docs.yml` (O30). The 116 seeds of `seeds.sh` as snippets beside the nine, each failing as recorded, passing where it is no defect, or listed as a recorded miss. The four views. An issue of its own. | Check 11 gates the slice on every leg, as the battery compiles; checks 12 and 14 and check 9 by operation gate it in `style.yml`; check 13 reports; each seed fails as recorded. |
| 4. The whole model | Every file owned, from `families.py`'s draft. The dependencies declared and gated, with no cycle between packages. *Amended (5.7):* every part's template parameters, operations and calls, check 3's report of each family's edges and cycles between parts, and each family's interfaces and calls drawn. `agc`'s `make`, a member template beside a catch-all that the one-function assertion refuses, written `@CallForm` with its reason. A call check over a battery instance for `feeding` and `fed_by`, prototyped, or the two stay listed as unchecked (audit choice E). Every document named. The allocation complete, with each part's default parents. The depth verdicts moved from `design/README.md` into the parts. The junctions' and mailboxes' lifecycles. All views. | `check_model.py` gates everything. |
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
| I (5.7) | The contract layer's members (641 lines drafted, from 145) and the two families' parts (521 lines more); the generator of the compile check and checks 12, 13 and 14 in `check_model.py`, 1,706 lines prototyped (`generate.py`, `contract_layer.py`, `messages.py`, `part_edges.py`, `surface.py`, `views.py`), with their self-tests; the harness's assertion and the fixtures' opt-outs; 116 seeds as snippets; four views | 2 to 3 session-days; 2 to 3 hours, most of them O24 to O32 |
| PR 4 | The rest of the model, under a thousand lines (a guess the pilot corrects); the dependencies between packages declared. *Amended (5.7):* every part's template parameters, operations and calls: 91 parts outside the contract layer and the slice (`families.py`'s 133, less the contract layer's 31 and the 11 the draft states), at the draft's 16 lines a part (the threads' family) to 39 (the recursive filters'), 1,460 to 3,550 lines more; 211 edges within the families reported, none declared one by one | 3 to 6 session-days; 4 to 7 hours |
| PR 5 | A generator, defaults for the parts of the 91 public headers, about 100 overrides | 1 session-day; 3 to 6 hours |
| PR 6 | agc's 1,361 lines brought to the code as built | 1 to 2 session-days; 1 to 2 hours |
| The milestone, CP to PR 6 | | About 13 to 22 session-days; 18 to 33 hours (9 to 15 and 14 to 26 before 5.7) |
| Each later backfill | A notebook written from the code, the card, the requirements, the audits and `NOTICE.md`'s sources, and its audit | 1 to 3 session-days and 1 to 3 hours each, when its component changes or by C9 |
| Each later change | A component's notebook and its part change with its code; by 5.7, a change to an operation changes its part, and check 11 fails until it does | Part of that change. On Linux amd64 (the measure of 5.7, its section 14 rows), where OpenSysML is pinned and so where the header is written again, the interfaces add to `check_model.py`'s run the validation's growth, 0.10 s, the export's, 1.50 s, and the checks' own time, 1.47 s, and to each battery unit that includes the header up to some 0.13 s. Check 13's Doxygen run, in `docs.yml` (O30), and the views are not counted |


## 11. What it does to an assessment

A guess from the repository alone, as the first one was, after CA. It is A1's estimate of the plan
as first written, corrected for the choices:

| Practice | Before | After CA | Why, and what F would take |
|---|---|---|---|
| SWE.2 BP1 | L | L | One checked work product for the static architecture. F would need each part's interface stated in the model as the card states it. *Amended (5.7, audit choice J):* 5.7 states each part's template parameters, operations and calls and holds them to the code, which is most of what F needs, and states what it cannot see. F would take as well: the C ABI's interface, by reference to its manifest (`capi/`, `capi/exports.txt`), which is the library's outward interface; `check_failed` as an interface the integrator provides, which the model names as required; and the contract layer complete and held to its pages, as check 14 does on the slice. |
| SWE.2 BP2 | L | L | The lifecycles and threads in one place, tied to the operations and requirements by check 9, and with 5.7 each message sent by a thread to an operation of its receiver, in order. F would need `steady`, the servo and the ramps, which are in notebooks only where those have been written. |
| SWE.2 BP3 | P | P | *Amended (5.7, audit choice J):* the alternatives weighed and why one was chosen are in `PLAN.md` section 1 and `docs/audits/`, not tied to the parts they shaped. L would take a rationale row in the model: each part naming the decisions (`D-nn`) and audits its form rests on, which check 4 could hold to section 1. |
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
| The compile check refuses a form the contract allows (5.7) | The prototype refused one, the junction's latency, and the model was wrong (I1). An overloaded or template member is held by its call and listed (`@CallForm`), and a function template is listed as unchecked; a form the check spells wrongly is fixed in the generator's table, never by a cast in the library. The trait-held members are not asserted by their exact type for this reason: doing so refuses 32 members of 8 conforming parts (O24). A compiler that reads a conversion differently is a finding: GCC 13 let a cast add `noexcept` (I21), so the header converts implicitly. |
| Interfaces make the model costly to keep (5.7) | A change to an operation changes its part in the same pull request, and check 11 fails until it does: that is the point, and the cost. The draft's measure of it is 16 to 46 lines a part, and the contract layer 641 lines once. If PR I finds the upkeep out of proportion, the contract layer's members stay and the components' own (O12) go. |
| Grouping by parts creates cycles that files do not (5.7) | Four appear, two in the slice and two in the whole library (I3, I5, I6). By audit choice C, M14 stands: within a family an include is free, and check 3 reports the cycles and fails none, so no part is made or joined for the model's sake. |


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

**Open: the amendment's questions (5.7), 2026-12-11.** Each had the lead's recommendation. The
eleven choices the maintainer accepted from the amendment's audit the same day answered O10, O13,
O14, O15, O17, O21 and O23 and let O18 to O20 lapse, as their rows say; the revision raised O24,
and the second audit reframed it and raised O25 to O32, which the maintainer answered the same day
as recommended. O11, O12, O16 and O22 wait on the maintainer's reading of the revised section.

| # | Question | Recommended | Why, and the other way |
|---|---|---|---|
| O10 | How the interfaces land | *Answered by audit choice A,* as recommended: a pull request of its own on the slice, I, after the review of the pilots and before PR 4, with an issue of its own | PR 4 then carries a form already checked on two families. Folded into PR 4, the form and the whole library are reviewed at once, and a change of form costs every family |
| O11 | An operation's name in the model | The C++ member's name, exactly (`set_design`, `practical_tail_frames`) | Check 11 spells the call from it and check 12 searches for it. A SysML-style name (`setDesign`) would need a table of names beside the model, one more thing to drift |
| O12 | Whose operations are stated | Every contract's, and a component's own where another part calls it or its card names it (`biquad_design`'s `from_table`, the kernels' functions), and a part's own function that another part calls too, performed by name where the part calls it (audit choice H) | A kernel's function that another part calls must be stated for check 12 to hold the call. Stating every public function of every class instead is check 13's question, O22 |
| O13 | How a part says which of a contract's optional members it has | *Answered by audit choices B and G,* as recommended: facets: `Plain` or `Controlled`, `RestsAtZero` or `Resets`, `ExactLatency`, `Grouped`, `Designed`, `MadeByDesigner`, `Independent`, each a `part def` the part specializes | D49's "exactly one" is then a choice between two facets, which check 11 compiles either way. Optional actions with a multiplicity would leave the check to guess |
| O14 | At which instances the check compiles | *Answered by audit choice E,* as recommended: the battery's: the generic harness's `driver<Stage>` asserts `conforms<Stage>`, and the junction and mailbox batteries theirs; the primary template undefined, and a fixture or a test's own stage opting out by `catenae_model::unmodeled` (choice E) | Every format and channel count the battery runs, on every leg, at no cost in code. A list of instances in the model (`@Instance`) would state numbers, which the model does not own (5.1) |
| O15 | A designer's spec | *Answered by audit choice D:* `from_spec` (`make` before D64) is detected as `&P::from_spec` of its exact type, the spec named by the part's redefinition of its parameter (`in :>> spec : BiquadSpec;`), an item of its family | The seeds that make `from_spec` non-static, return a count or leave it out are caught on both compilers (5.7) |
| O16 | The junction's port names | `sink` and `source`, as `handoff` names its ports (`sink_port`, `source_port`); `models/` has `input` and `output` | Check 11 finds a parameter's port by its name. The other way is a table from the model's names to the C++'s |
| O17 | The contract layer's includes | *Answered by audit choice C:* free within the layer, as within any family (M14); its edges and cycles reported | They are the plumbing every header rests on (`span`, `expected`, `check`), and declaring them says nothing a reader needs (I9). The packages' rule still holds the layer below every family |
| O18 | The slice's two cycles between parts *(lapsed by audit choice C: cycles reported, not failed)* | `SvfKernel` a part of its own (I3), and `tools/config/config.h.in` a part of its own, `Config`, which `Compiler` and `Namespace` both include (I5) | Each moves no file. The other way for I5 is `config.h.in` as `Namespace`'s, which leaves `Compiler` the only part with a build-generated file |
| O19 | A dependency declared and reached only through another include (I4) *(lapsed by audit choice C: check 12 requires a callee's files reached, directly or not)* | Accepted, and the views draw it | `ramped_biquad` calls both kernels through `biquad.h`, which is the design: it is `biquad` at rest. Requiring a direct include would add two includes to the code for the model's sake |
| O20 | The whole library's two cycles between parts (I6) *(lapsed by audit choice C)* | `dynamics_design` and `agc_design` one part with `src/dynamics_design.cpp`; `fft.h` and every `src/fft*` one part | The designers share a source file on purpose (D59's first pull request), and the transforms' sources are one engine. The other way for the designers is to split the source file, a change to the code for the model's sake |
| O21 | A stage's controls (D61) | *Answered by audit choice G:* a facet `Controlled` whose `run` is `RunControlled`, with one `in` parameter per control port after `output`, beside `run_held`; a class template a value controls is an abstract part with a refinement per binding, each `Plain` or `Controlled` | Prototyped on `toggled.h`, a sketch of D61's form, on the battery's controlled fixture and on `named` over a controlled stage (5.7). That a controlled stage has no `run` of four arguments stays with `stage_traits`. The sketch stands for `svf_control`, which D61's later pull request brings; the maintainer confirms that it does (the second audit's V43). It did: `svf` is drafted in this form since main's merge at `4435b95` (findings, I32) |
| O22 | The other direction, check 13 | Reported in PR I; in PR 4, a gate where a documented public member must be named by an operation or attribute, or listed by its part with a reason; the gating stays the maintainer's (audit choice I) | Over the slice's nine classes, 25 documented public members are not named, 11 of them the chain's, and 5 classes have a base the XML does not hold (I18; 37 and 23 before the chain page's members were named). Gating at once in PR I would gate a form not yet settled |
| O23 | How a `const` operation is told from one that is not | *Answered by audit choice D:* `@Mutating` on the few that change their object (a stage's `set_design`, a mailbox's three), metadata beside `@Static` and `@Nothrow`; any other is `const` | Most of the library's operations are `const` on a configuration (D34). The seeds that drop `@Mutating` from `SetDesign` or add it to `DesignOf` fail as they should |
| O24 | Whether a member a trait requires is held past its call (I22; the second audit's V2) | *Answered as recommended, 2026-12-11:* Keep the line where it is, and state it as it is: a facet's members (`run`, `run_held`, `reset`, `design`, `set_design`, `make`) have the one form the pages fix and are asserted by their exact type, though `stage_traits` requires the first three too; a member of the contract's own definition may take either form the pages allow and is left to the trait's call, with check 14 holding its name. Where a page gives one exact signature its trait does not hold (`restart` on a state that is not `const`, `push` without a defaulted argument), tightening the trait is a contract change, raised on its own | 13 of the 116 seeds change such a member in a way its call still meets. Asserting their exact types too fails 32 members of 8 conforming parts (`generate.py --trait-members`): forms the pages allow, `one_to_one`'s static member templates and a stage's static `latency`. The other way is metadata on every such part saying which form it takes (`@Static` on a stage's `latency`), a line or more per stage for what the traits mostly hold already |
| O25 | Whether both sides of a junction may be called from one thread (V4) | *Answered as recommended, 2026-12-11:* Yes: drop the second half of check 9's rule 5. A call between threads goes through a junction or a mailbox (rule 4), and each side is called from one thread; whether the two are one thread is the interaction's | D19 joins two threads or two clocks, and the battery runs the asynchronous converter's two clocks on one thread (`tests/test_async_sim.h`). Rule 5 as first prototyped refused that interaction, which audit choice F did not ask for; the prototype now passes it (seed `O25-both-sides-one-thread`). The other way keeps the rule and models the simulated clocks as two threads, which they are not |
| O26 | How an interaction orders messages that run concurrently (V27) | *Answered as recommended, 2026-12-11:* A partial order: each thread's messages in one sequence, and an order between threads only where a value passes (a `post` before the `take` that receives it); check 9 refuses a thread's messages left unordered, and the views draw the threads side by side | Rule 6 as first prototyped required one sequence through all, so `HandoffThreads` stated `first push then pull`, which the code does not promise; the prototype now holds the partial order and draws it (seeds `O26-*`). A total order is simpler to check and to draw, and states an order the threads do not have |
| O27 | What a part is checked for when its form is not one function (V22, V24) | *Answered as recommended, 2026-12-11:* As prototyped, each listed: a member whose `static` the format decides (`biquad_design`'s `gain_shift`) is `@CallForm` with that reason, and the classes that are not stages, junctions or mailboxes (`span`, `expected`, `ratio_t`, `port`, `table_view`) are checked for their template parameters alone, which the generator lists, prototyped since | Audit choice D names overloads and templates for the call form; a member static in one format and not in another is neither, and two exact types, one a format, would need the model to name the formats. The value types offer nothing a contract names |
| O28 | A template parameter's default, and an enumeration's literals (V18; I19) | *Answered as recommended, 2026-12-11:* Both modelled in PR I: a default by `@Default { value = ...; }` on the parameter, since a value on it is a refinement's binding and refused; an enumeration's literals spelled by `@Spelled` on the enumeration, so the generator writes `toggle::level` and not its position | A default is part of what a caller writes (`biquad<float, 2>`), and a reordered C++ enumeration moves which specialization holds which facet; each is a stated limit today |
| O29 | The metadata the revision added, and `@Nothrow` on a component's own operation (V17) | *Answered as recommended, 2026-12-11:* Kept, each defined in `CatenaeMetadata` with the check that reads it: `@Spelled` (a C++ name the model's does not give), `@Holds` (the parameter whose stage a wrapper holds), `@TypeLevel` (a lifeline for static calls), `@Unchecked` and `@CallForm` (each with its reason), `@ConstReference` (a result by `const&`), `@Side` (a junction's or a mailbox's side); and `@Nothrow` on a component's own operation where its header says `noexcept`, held both ways by check 11 | Each answers a finding of an audit. A component's own operation has no page row, so its header is its only statement of `noexcept`, and the check holds the model to it. The other way is a row for each on its card, which would make the card the home, as the pages are for the contracts |
| O30 | Where check 13's Doxygen run belongs | *Answered as recommended, 2026-12-11:* `docs.yml`, which runs Doxygen for the site already, reporting until O22 is decided; `check_model.py` reads its XML when it is given one | Its cost was not measured, and the Docs job builds the same XML. In `style.yml` it would add a Doxygen run to every change of the model |
| O31 | The rule against numbers in the model's prose (V20) | *Answered as recommended, 2026-12-11:* Kept as a pattern over doc and comment blocks and metadata reasons, with its cost stated: a target's or a standard's name with a number in it (`x86-64`, a standard's year) is written on the page the model points to, not in the model | The rule keeps the pages the home of numbers (11.2's rule 2). A pattern that knew such names would need a list of them, one more thing to drift |
| O32 | What check 9 reads of a message's requirement and of `reset` (V16, V19) | *Answered as recommended, 2026-12-11:* In PR I: a message's `@Pinned` requirements must be its receiver's part's documents, and a junction's or a mailbox's `reset` gets the side `neither`, so check 9 refuses it between two calls of a running side | Rule 7 checks that a requirement exists, so another component's requirement passes; a requirement of the same component that pins another call would still pass. The other way states both as limits, as 5.7 does now |


## 14. The numbers

Each is from the tree at `77d0171`, run from the repository's root, unless it says otherwise.

| Number | Command |
|---|---|
| 91 public headers | `ls include/catenae/*.h \| wc -l` |
| 90 of them in the umbrella | `grep -c '#include "catenae/' include/catenae/catenae.h` |
| 23 detail headers | `ls include/catenae/detail/*.h \| wc -l` |
| 23 sources and 6 headers in `src/` | `find src -name '*.cpp' \| wc -l`; `find src -name '*.h' \| wc -l` |
| 152 files in the families, the umbrella aside, none owned twice or by none, no cycle between families, and their layers (145 before main's merge at `4435b95`, I36; 142 at `77d0171`, with three unowned, I16) | `python3 docs/sketches/models-and-design/families.py` |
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
and its output on 2026-12-11, after the revision and the second audit's fixes, is `measured.txt` beside it, with `GTEST_INCLUDE`
naming GoogleTest's include directory; a timing moves by a few hundredths of a second between
runs, and a battery unit's by up to a tenth.

| Number | Command |
|---|---|
| The draft validates with `-strict` and no error; validation 0.12 s for `models/` and 0.20 s with the draft; the export 7,768,196 bytes in 1.77 s, 19,025,414 bytes in 3.86 s with the draft | `measure.sh`, section 1 |
| The contract layer 145 lines in `models/`, 641 in the draft; `recursive_filters.sysml` 113 and 570; `threads_and_clocks.sysml` 80 and 144; `threads.sysml` 55 and 82; `prototype.sysml` 71 | `measure.sh`, section 1 |
| 7 parts in `recursive_filters.sysml` in `models/` and 10 in the draft, and 4 in `threads_and_clocks.sysml` in both, each family's own definition aside; 16 to 46 lines more a part | `grep -c 'part def' F`, less one, for F each of `models/families/<family>.sysml` and `docs/sketches/models-and-design/interfaces/models/families/<family>.sysml`; the line counts above |
| The generated check: 1,449 lines, 236 `static_assert`s over 19 parts, 60 entries listed over 18 parts; over `conforms.cpp`'s 27 instances GCC 0.47 s against 0.34 s, Clang 0.61 s against 0.42 s; clean under both strict warning sets, `check_layout.py`, clang-format and clang-tidy | `measure.sh`, section 2; `grep -c 'conforms<' docs/sketches/models-and-design/interfaces/conforms.cpp` |
| 14 of the 19 parts assert members, and 5 (`span`, `expected`, `ratio_t`, `port`, `table_view`) none | over the header `generate.py` writes in `measure.sh`'s section 2, `awk '/^    \/\/\/ [A-Za-z]+::[A-Za-z]+ :>/{if(n!="")print n, c; n=$2; c=0} /static_assert\(/{c++} END{print n, c}'` |
| On `tests/test_biquad.cpp`, GCC 1.01 s and 1.06 s with the header, Clang 1.29 s and 1.27 s | `measure.sh`, section 2, with `GTEST_INCLUDE` set |
| With the trait-held members asserted too, 380 `static_assert`s, failing 32 members of 8 conforming parts | `measure.sh`, section 2 (`generate.py --trait-members`) |
| The contract layer: 85 page rows, 73 named by an `@Row`, 9 repeating another page's row, 3 exempt; 55 members the traits require; no failure; the messages: none | `measure.sh`, section 3 |
| The checks' own time: the generator 0.54 s, check 14 0.22 s, check 9's messages 0.21 s, check 12 1.09 s | `measure.sh`, section 3 |
| 116 seeds, 86 caught as recorded (36 by the compile check on both compilers, 9 by OpenSysML, 7 by the generator, 11 by check 14, 13 by check 9, 9 by check 12, 1 by check 3), 9 changes that are no defect passing every check, 21 recorded misses, 0 missed | `measure.sh`, section 4, over `seeds.sh` |
| 37 parts own files in the slice; 81 edges within the contract layer, among 24 of its parts, and 14 in the families, among 7 of their parts; 13 declared, 3 of them reached through another include; cycles `Compiler` and `Namespace`, `Svf`, `SvfControlledDesign` and `SvfDesign`; 84 performs, 69 into another part, 26 of which name what the caller also names; 11 unqualified calls into another part's `detail` namespace, each performed; `detail::` calls 18 another part's, 30 its own, 3 outside the slice, 23 the contract layer's | `measure.sh`, section 5 |
| In the whole library, 140 parts and 225 edges within a family; cycles `compiler` and `namespace`, `svf_controlled_design` and `svf_design`, `agc_design` and `dynamics_design`, `fft` with `src/fft_mixed.h` and `src/fft_plan.h` | `measure.sh`, section 5 (`part_edges.py` over `families.py`'s grouping) |
| The four views | `measure.sh`, section 6, into `interfaces/views/` |
| Of the nine classes' documented public members, 25 the model does not name, 11 of them the chain's; 5 classes with a base the XML does not hold | `measure.sh`, section 7, with Doxygen 1.9.8 |
