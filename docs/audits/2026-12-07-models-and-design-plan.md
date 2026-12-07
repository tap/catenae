# Audit of the plan for an architecture model and design notebooks

2026-12-07. The maintainer asked for an adversarial audit of the plan
`docs/sketches/models-and-design/plan.md` at `f4115b8`, written the same day from his choices by
interview. Five independent reviewers each read it through one lens:
- A1, an Automotive SPICE 4.0 assessor;
- A2, SysML v2 and its tools;
- A3, the notebooks' machinery and the trace scripts;
- A4, conformance with the library's rules and the plan's claims about the repository;
- A5, value, premises and cost.

Each was told that the plan's author wrote the brief and that his agreement with his own plan
proved nothing. Each had to verify a claim before reporting it, by:
- a command;
- a program of their own;
- a build in a clone;
- running the tool in question;
- a primary source fetched with its URL.

Their programs were in the session's scratch directory and do not survive it.

The lead, who wrote the plan, then checked each major finding again. Where a finding rests on the
repository, the check is `docs/sketches/models-and-design/audit_checks.py`; a line quoted below as
*lead:* is that script's output, and its section is named. The rest the lead checked as follows:
- **The tools' runs (A2).** Executing the binaries A2 downloaded was refused in this session, so the
  lead checked those claims against the reference implementation's grammar and validator source
  instead. The tables of what each tool reported are A2's runs, not repeated.
- **The notebooks' prototypes (A3).** The lead re-ran them in A3's environments.

No library code changes in the plan, so nothing here is a defect of the library. Every finding is
about the plan.

Sources for the assessment model:
- VDA QMC, *Automotive SPICE PAM 4.0* (2023-11-29), fetched by A1 from
  https://vda-qmc.de/wp-content/uploads/2023/12/Automotive-SPICE-PAM-v40.pdf;
- UL's Automotive SPICE pocket guide, which reproduces the base practices, fetched by A5 from
  https://www.ul.com/sites/default/files/2024-10/Automotive_Spice_Pocket_Guide.pdf.

## Result

47 findings after merging duplicates (the five reports held 64).

**What stands.** The plan's direction, its facts and most of its machinery:
- **Facts.** Every number of its section 14 reproduced, for all five reviewers.
- **Machinery that works.** A MyST notebook pairs and executes. StrictDoc accepts a Parent in
  another document. A shared library that calls `catenae::detail` builds clean under the battery's
  warnings and loads. Two SysML v2 validators run headless, from pinned downloads, well inside the
  plan's time budget.
- **Assessment.** The assessment model allows what the plan most depends on: unit design without
  unit requirements, a card as a simple component's design, and the ownership and include checks
  as consistency evidence.

**What does not stand.** Three things:
- **The trace above the components.** A library requirement cannot be verified as the plan stands,
  its links to its decisions run against rule 3, and its two allocations are never compared.
- **Section 7's rule.** It cites two decisions for a claim they do not make, and it decides its own
  example both ways.
- **The SysML part.** Its families are not layered, its sketch's `satisfy` allocates nothing, its
  first tool criterion fails every candidate, the OMG's reference among them, and what only SysML
  can express is what nothing checks.

Beside those, the notebooks' checks pass a tampered notebook and miss what choice 4 moves, the
depth rule's wording does not give its own table, the predicted ratings are high, and the cost is
given in sizes that leave out the largest items.

| Severity | Count | Meaning |
|---|---:|---|
| major | 19 | a claim that does not hold, a check that would not catch what it claims, a step that cannot be built as written, a wrong premise, or a hidden cost |
| minor | 19 | a real point with a small fix or a narrow reach |
| note | 9 | recorded so the record is whole |

None of the maintainer's thirteen choices is shown to be wrong. Three are shown to have
consequences the plan did not state: choice 4 (findings 3 and 12), choice 6 (finding 9) and
choice 3 (findings 14 and 18). Eleven choices are left to him, each with a recommendation: the last
section, A to K.


## Major

**1. A library requirement cannot be verified, and the first pull request cannot pass as
written.** (A1 F1, A3 F1, A4 F1.)
- **The plan.** PR 1 adds `requirements/library.sdoc` and is done when the trace "reports 650
  requirements without a parent and fails on none". Section 3 names the library's verification as
  "the battery …, the ratchet and the ceilings".
- **Evidence.**
  - `scripts/check_requirements.py` fails any requirement no test cites, and the ratchet and the
    ceilings are not tests it reads. *Lead (`trace`):* a one-requirement `library.sdoc` gives
    `CAT-LIB-001 is cited by no test`, `1 finding(s).`, exit 1.
  - D32 says each requirement is "cited by the tests that pin it".
  - Several draft groups (the C++ standards, the threads, the targets and cost) are verified by CI
    legs or by inspection, which the trace cannot see.
  - "No heap, ever" has no test at all: `heap.used` is recorded only for the guide's heap strawman,
    `strip_object` (A1).
- **What it would mean.** PR 1 fails `style.yml` with about 30 findings, or the trace gets a silent
  exemption and SWE.6 BP4 ("bidirectional traceability between verification measures and software
  requirements") has nothing to trace.
- **Fix.** Choice A.

**2. The levels are not mapped to the assessment model's work products, and the reading the plan
implies leaves qualification testing empty.** (A1 F2.)
- **The plan.** Section 3 defines three levels and never says which of the PAM's information items
  or processes each is.
- **Evidence.** ASPICE 4.0 has no component requirements. A component's behaviour is part of the
  architecture: item 04-04 includes "individual functional and non-functional behavior of the
  software component", and SWE.5 BP2 verifies components against that behaviour. So the reading
  that fits the plan is:
  - `CAT-LIB` is SWE.1;
  - the 650 are component behaviour in the architecture;
  - their `@relation` tests are SWE.5 component verification.

  Under that reading, SWE.6 (qualification testing against the software requirements) has no
  measures, which is finding 1. The other reading (the 650 as SWE.1, `CAT-LIB` as stakeholder
  requirements) brings back the plan's own section 1 finding that the requirements come from the
  architecture.
- **What it would mean.** An assessor maps the levels themselves and finds a process with no
  evidence.
- **Fix.** A table in section 3 mapping each level to its items (17-00, 04-04, 04-05, 11-05, 08-60)
  and to SWE.1 to SWE.6, adopting the first reading (choice A).

**3. Section 7 cites D24 and D36 for a claim they do not make, and its rule decides its own example
both ways.** (A4 F4, A1 F3, A5 F10.)
- **The plan.** Section 7 says "catenae's contracts fix output bits (`PLAN.md` D24, D36), so a
  formula that defines the output … stays", and that CAT-LIMITER-001 stays.
- **Evidence on the citation.** *Lead (`bits`):* D24 is the default profile and the naming of a
  stage; D36 says "a `float` FIR carries a floor and a tolerance, not a bit pin across targets". The
  fixed-point limiter promises only that it follows the double stage within bounds
  (CAT-LIMITER-005), yet its fixed-point test cites CAT-LIMITER-001, whose WHEN names no format.
- **Evidence that the rule contradicts itself.** It moves "the grid of an intermediate value" and
  "how a sum is carried". It keeps a formula whose quantities the requirement defines.
  CAT-LIMITER-001 rounds its reduction "up to a multiple of 2^-12 neper", which is a grid of an
  intermediate, and CAT-AGC-044 states a carry ("m + floor((a x (p - m) + r) / 2^32) and that sum's
  remainder"). Each is both kept and moved.
- **How many requirements it touches.**
  - A1 counted 32 THENs that name an internal Q format.
  - A5's heuristic found 36 with words of internal structure.
  - A4 sampled every tenth requirement (65): 5 move whole, 9 are reworded and about 4 the rule
    cannot decide (CAT-AGC-043, CAT-SVF-DESIGN-029 against CAT-SVF-029, CAT-IIR-THIRDBAND-009). That
    is 22 to 28 %, or 140 to 180 of 650.
- **The two hardest cases.**
  - CAT-BIQUAD-014 is a Limit unobservable at the output by its own words. Under the rule it leaves
    the requirements, against rule 2 of section 11.2 that each limit on a card is a requirement of
    kind Limit.
  - In this library the caller owns the state type (D34), so "a state word" is on the interface.
- **The assessment model's own category.** Item 17-00 calls a requirement that implies a design
  decision a *design constraint*.
- **Fix.** Choice C.

**4. A library requirement that names its decision reverses rule 3.** (A4 F2; A1 F9 and A4 F13 on
D55.)
- **The plan.** Section 4.1 says each `CAT-LIB` RATIONALE names the decision it comes from, because
  "rule 3 … bars decision numbers from a header, not from a requirement's reason".
- **Evidence.** The rule reads "why is the requirement's RATIONALE, and a decision of section 1 names
  the requirements it led to, not the other way round". *Lead (`rule3`):* no requirement document
  names a decision today, and `PLAN.md` names requirement identifiers 25 times.
- **A second problem.** The Scope row draws on D55, which `PLAN.md` marks *Proposed*, so "it decides
  nothing new" does not hold for it. The charter's "the measurement harness" is missing from the
  draft.
- **Fix.** Choice B.

**5. Two allocations, kept by hand, are never compared, and one direction is never checked.**
(A1 F4, A5 F7.)
- **The plan.** It allocates twice. The model's `satisfy` relations allocate `CAT-LIB` requirements
  to parts (section 5), and 650 hand-written Parent links allocate component requirements to
  `CAT-LIB` (section 4.2), written in PR 5 after PR 4 wrote the first.
- **Evidence of the gaps.**
  - Neither section 4.3 nor 5.4 checks that a requirement's Parent is among what its part
    satisfies.
  - A part that satisfies nothing fails nothing.
  - The PAM says "redundant traceability is not intended" (SWE.1 BP5, note 9) and "the existence of
    links does not necessarily mean that the information is consistent" (SWE.2 BP4, note 10).
- **Evidence of the cost.** Requirements grew from 468 to 650 in about two and a half days (A5,
  `git grep -h '^UID:' <commit> -- 'requirements/*.sdoc' | wc -l` at `3e19d85` and `77d0171`), each
  needing a Parent. The review is three to six hours for links section 4.2 itself calls "mostly
  mechanical".
- **Fix.** Choice D.

**6. The draft families contradict the include graph.** (A2 F3, A4 F3, A5 F13, A1 F8.)
- **The plan.** Section 5.4 says "`stage.h`, which a stage's header includes …, is a dependency on
  the contracts family and no other", and the allowed dependencies are drawn as a gateable set.
- **Evidence.** *Lead (`graph`):* over the public headers, ten pairs of families include each other.
  - **The umbrella.** `catenae.h`, placed in Contracts, includes every family. Without it, two pairs
    remain:
    - Composition and Contracts (`stage.h` includes `chain.h`, and `chain.h` includes `check.h` and
      `fwd.h`);
    - Composition and Rate (`oversample.h` includes `resample.h`, and `rational_chain.h` and
      `bridge_chain.h` include `chain.h`).
  - **With the detail headers owned by the families that define them,** A4 finds two more:
    Contracts and Rate (`profile.h` includes `detail/rational_pins.h`) and Dynamics and Simple
    (`gain.h` uses `detail/log_domain.h`, and `agc.h` uses `convert.h` and `sanitize.h`).
  - **Shared detail headers.** `detail/with.h`, `shift.h` and `made.h` are included by public
    headers of 7, 6 and 5 families.
  - **A file no part can own.** `compiler.h` and `namespace.h` include the generated
    `catenae/config.h`, whose source is `tools/config/config.h.in`.
- **What it would mean.** Check 3 passes only if the model declares the cycles, so the view of
  "dependencies allowed" is not layered, and the sentence about `stage.h` is false.
- **Fix.**
  - Draw the families from the include graph's condensation before PR 4: `chain`, `fwd` and their
    detail headers into the contract layer, `oversample` and `profile` into rate conversion, and the
    umbrella as a top-level part outside every family.
  - Own `config.h.in`.
  - Fail on a cycle between packages.

**7. The sketch's `satisfy` allocates nothing.** (A2 F2.)
- **The plan.** Section 5.3 writes `satisfy requirement LIB_ONE_TO_ONE_STAGES by Svf;`.
- **Evidence of the first error.** `by` must name a usage, and `Svf` is a definition. The pilot
  reports "Must be a valid feature", and OpenSysML reports "by target must be a usage, found
  partDef".
- **Evidence of the second error.** `satisfy requirement <name>` declares a new requirement; it does
  not refer to an existing one. *Lead:* the reference grammar's rule (`SysML.xtext` lines 2117 to
  2124) gives `'satisfy'` either an `OwnedReferenceSubsetting` or a `RequirementUsageKeyword
  UsageDeclaration?`. A2 found that `satisfy requirement LIB_NO_SUCH_REQUIREMENT by svf;` passes
  every tool silently.
- **What it would mean.** Copied as written, the form allocates nothing and is never caught.
- **Fix.** Choice E:
  - generate the requirement usages as `requirement <'CAT-LIB-nnn'> name;`, so the identifier is the
    language's own `reqId`;
  - write `satisfy 'CAT-LIB-nnn' by <usage>;`;
  - have `check_model.py` fail on a `satisfy` that declares a name or reaches outside the generated
    package.

  Native relations beat metadata here, since no tool checks a metadata string.

**8. Criterion 1 fails every candidate, the OMG's reference among them, so it stops the model by
construction.** (A2 F1, A2 F6.)
- **The plan.** Section 5.5's first criterion asks that a tool report each of ten seeded defects. If
  no tool meets criteria 1 to 3, the model stops.
- **Evidence.** A2 seeded all ten into a slice that is clean on the pilot 0.63.1 and on OpenSysML
  0.13.0. None of the three validators reported all ten:

  | Tool | Defects missed | Other problems |
  |---|---|---|
  | Pilot | 4 (a port conjugation mismatch) and 9 (a cyclic specialization) | a duplicate name is only a warning |
  | OpenSysML | 4 | a duplicate name is only a warning |
  | sysmlpy | 1, 3, 4 and 8 | reports false errors on the valid slice, gives no locations, and its `ci` command exits 0 on an erroneous sketch |

  *Lead:* the pilot's `KerMLValidator.xtend` has no match for `circular` or `cyclic`. A2 did not
  establish that the specification makes defect 4 an error at all.
- **A second problem.** Choosing the second candidate as "one open-source Python implementation" by
  criterion 5 separates nothing. It also leaves out the strongest validator A2 measured, OpenSysML,
  a Go binary with a Python client.
- **Fix.** Choice E: write each defect as an exact snippet with the diagnostic expected; drop or
  redefine defect 4; cover the pinned tool's misses in `check_model.py`; choose the second candidate
  by criterion 1 among any headless validator.

**9. What only SysML expresses is what nothing checks.** (A2 F9, A5 F2, A5 F8.)
- **The plan.** Section 12 says of the TOML fallback that "SWE.2 reaches about the same place
  without SysML". Section 11 rates SWE.2 BP2 at F on the lifecycle and threads views.
- **Evidence.** Section 5.4's checks 2 to 6 read paths, include edges, document names, identifiers,
  variant values and a public flag, all of which a plain map holds as well. Check 1 is the only one
  that is SysML's own, and it checks the model against itself. No check ties a part's ports, its
  attributes, the lifecycle's `state def` or the threads' occurrences to the C++ or to a test.
- **What SysML does add,** by A2's account:
  - name and type resolution within the model;
  - standard state and occurrence semantics that both validators render;
  - native `satisfy` with `reqId`;
  - the SysML v2 API's JSON for exchange with model-based tools.
- **What it costs.** A JDK and a 124 MB package, or a 64 MB binary; a second language for agents
  (the 40-line sketch had five semantic slips, finding 30); and tools that disagree about what is
  valid (finding 8).
- **What it would mean.** The maintainer chose SysML v2 for the architecture (choice 6) without the
  plan saying that its distinctive content goes unchecked.
- **Fix.** Choice E: a check that the lifecycle's states and transitions name D49's operations and
  cite the requirements that pin them, or a statement that those views are documentation only.

**10. The pairing check passes a notebook whose assertion did not run.** (A3 F3.)
- **The plan.** Section 6.1: "CI checks that the `.ipynb`'s sources are jupytext's reading of the
  Markdown, then re-executes it".
- **Evidence that it passes wrongly.** *Lead, re-running A3's `pair/check.py` in its environment:*
  with a defect seeded that only the assertion cell sees, three tamperings pass both the pairing and
  the re-execution: a `skip-execution` tag, the assertion cell turned to Markdown, and the
  assertion cell turned to raw. nbclient keeps a skipped cell's committed output, and
  `scripts/notebooks.py`'s comparison zips over code cells, so a missing one is not reported.
- **Evidence that it fails wrongly.** Read as the whole notebook, the check fails on every run:
  cell ids are random on each `jupytext.read`, nbclient writes execution timestamps, and the
  Markdown's metadata carries the jupytext version.
- **The tool that works.** *Lead:* `jupytext.compare.compare_notebooks(..., fmt="md:myst",
  compare_ids=False)` passes the untampered notebook and one written by another jupytext version,
  and fails both tamperings ("Metadata differ on code cell #3"; "expecting a code cell, but got a
  markdown cell").
- **Fix.**
  - Use that function.
  - Execute the Markdown's reading rather than the `.ipynb`.
  - Refuse the `skip-execution` and `raises-exception` tags.
  - Fail when the count of code cells differs.

**11. A unit's identifier is not an anchor on the site.** (A3 F2.)
- **The plan.** Section 6.4 declares a unit "as a MyST target", and section 6.7 renders the
  notebooks with nbconvert, their links checked.
- **Evidence.** nbconvert 7.17.2 renders `(CAT-SVF-U03)=` as the paragraph `(CAT-SVF-U03)=`.
  *Lead:* A3's rendered page has no `id="CAT-SVF-U03"`. A link to `#CAT-SVF-U03` fails
  `check_links.py`. GitHub's renderer shows the target as text too.
- **Fix.** Choice I: declare a unit with `<a id="CAT-SVF-U03"></a>`, which A3 found passes through
  nbconvert, and parse that in the trace; or pin a renderer that understands MyST (mystmd or Jupyter
  Book).

**12. What choice 4 moves into a notebook is what no check reads.** (A5 F6, A3 F8, A4 F10.)
- **The plan.** Section 7: "What moves is the method behind such a promise". Section 6.3 item 1
  prints the requirements, their tests and the card when the notebook runs.
- **Evidence that prose goes unchecked.** `scripts/notebooks.py` compares code cells' text outputs
  alone (lines 82 and 83). A change of method that keeps the outputs, which is what "not observable"
  means, passes the battery and the notebook alike.
- **What else no check catches:**
  - a unit's design text changing while its tests pass;
  - a unit's "file and function", which is typed;
  - a part's prose;
  - a depth verdict gone stale.
- **The "where it sits" cells.** If they display Markdown objects, `text_of()` sees only an object's
  repr and misses a changed title. If they print, every change to a title, a marker or a card row
  fails the notebook until someone re-executes it, which teaches an agent to re-execute by reflex.
- **What it would mean.** The content that choice 4 moves is checked less than it is in a
  requirement today.
- **Fix.**
  - Keep the "where it sits" cells out of the comparison.
  - Seed a change of method that keeps the outputs in the pilot, and record that nothing catches it.
  - Say in D60 which content is unchecked.
  - Choice C reduces the problem by labelling rather than moving.

**13. The svf model's float32 output depends on the host's CPU.** (A3 F4.)
- **The plan.** Section 12: "a design notebook that prints a float prints it at a stated
  precision". Section 6.6 checks a data file on main "as C++20 and 23 are checked there".
- **Evidence.** A3 changed only numpy's CPU dispatch (`NPY_DISABLE_CPU_FEATURES="X86_V4 AVX512_ICL
  AVX512_SPR"`). *Lead, re-reading A3's saved outputs:*
  - `model.py float` prints `1.8e-07` with AVX-512 and `1.4e-07` without;
  - `g_of` in float differs in 168 of 2,000 corners;
  - the `responses`, `words`, `ramp`, `latency` and `fixed` sections matched.

  The difference is in a statistic of last-bit errors, so no print precision removes it.
- **Unverified.** Whether GitHub's runner pool mixes such hosts. `scripts/icount.py` already pins
  glibc's dispatch for the same reason.
- **Fix.** Pin numpy's dispatch in the design job and in `execute`, or compute float designs through
  the bridge's C++, and record the dispatch in a data file.

**14. The depth rule's wording does not give its own table, and criterion (c) is circular and
judged before its evidence exists.** (A4 F6, A4 F5, A5 F9, A1 F7.)
- **Components the wording admits that the table leaves out.** *Lead (`depth`):*
  - `gain` truncates its ramp's step toward zero and rounds its product once (card lines 8 and 9),
    and `mix` does the same: under (b), two rounding points.
  - `rms_meter`, the correlations and `true_peak_meter` sum with stated headroom
    (`s = floor(log2 Window)`).
  - `sample_traits` carries the MAC chain from DspTap.
- **Criteria the table states that do not hold.**
  - `window`'s forms are closed forms from Harris and Kaiser, not (a).
  - `svf` and `biquad` meet (e) by `NOTICE.md`, and the table does not say so.
  - `ppm` shares no design with the loudness meter it is grouped with.
- **How decidable each criterion is,** by A4:

  | Criterion | Decidable? |
  |---|---|
  | (a) | in part |
  | (b) | no: "rounding point" is never counted, and "guard bits" is undefined |
  | (c) | not before the sweep |
  | (d) | yes |
  | (e) | by judgement |
- **Criterion (c).** It holds exactly when the sweep moves something, and the sweep moves only into
  notebooks, so (c), not the maintainer, sets the count. Its list is PR 5's, but the verdicts are
  PR 4's and svf's re-pointing is PR 3's. A component without a notebook has nowhere to receive what
  moves; A4's sample sends rewordings to `noise`, `iir_thirdband`, `stft`, `true_peak_meter` and
  `expander`, and `detail/shift.h`'s requirement has no home at all.
- **Fix.** Choice F.

**15. The predicted ratings are high.** (A1 F5, A5 F8.)
- **SWE.3 BP1.** It asks for each component's units, their interfaces, ranges and physical units.
  The fourteen notebooks cover 43 headers. 48 have none: the contracts, composition with `chain`'s
  1,083 lines, the simple stages, four analyzers and three generators. `gain`'s units are never
  named.
- **SWE.3 BP4.** It asks for traceability between the units built and the design, but a unit's file
  and function is prose that nothing reads.
- **SWE.2 BP2.** One `StateLifecycle` does not fit junctions and mailboxes, which rest at zero and
  carry no such word (D49). The ramp, `steady`'s priming and the servo's modes are not modelled, and
  no check reads the views (finding 9).
- **What the table leaves out.** BP3 and BP5. BP5 is agreement, which needs the approvals section 1
  puts out of scope.
- **A1's estimate after PR 18:**

  | Practice | Plan | A1's estimate |
  |---|---|---|
  | SWE.2 BP1 | F | L |
  | SWE.2 BP2 | F | L |
  | SWE.2 BP4 | L to F | L |
  | SWE.3 BP1 | F | L (P during the backfill) |
  | SWE.3 BP2 | L | P to L |
  | SWE.3 BP4 | L | P to L |
- **Fix.**
  - State that a component below the depth rule is one unit (item 11-05 allows "a software element
    at the lowest level … which is decided not to be further subdivided").
  - Check that its card states each input's range and unit.
  - Make a unit's location machine-read and checked.
  - Rate BP2 L unless the views are checked.

**16. The plan raises no capability level.** (A5 F1.)
- **Evidence.** A capability level is achieved when its attributes are L or F and every lower
  level's are F.
  - SWE.2 is at level 1 before the plan (its PA 1.1 about L) and after it.
  - SWE.3 goes from 0 to 1 at most.
  - `PLAN.md` section 8 defers "a safety plan, a safety manual, an assessment".
- *Lead:* this holds, with one qualification. Level 2 needs PA 1.1 at F, so the plan's gains are
  needed for level 2 but are not enough. The process attributes of level 2 (approvals, baselines,
  problem records) are cheap and out of scope.
- **What it would mean.** Each part has to pay for itself in engineering value, which the plan does
  not state.
- **Fix.** Choice K, and a line of engineering value for each part in section 1.

**17. The effort is given as sizes, and the rows left out are the largest.** (A5 F3.)
- **The plan.** Section 10: "These are estimates, not measurements, so they are given as sizes and
  not as time." The assessment the plan answers flagged MAN.3 for having no estimates.
- **Missing rows:**
  - the bridge (the existing C ABI and its Python side are 3,234 lines over 23 commits);
  - the two-tool pilot;
  - the site;
  - re-pointing tests;
  - an audit of each notebook;
  - the maintainer's review.
- **A5's anchors from the log:**
  - CS's design, audit and first pull request took about 44 hours of one session;
  - the move to StrictDoc took about 36 hours over three pull requests and one round of review;
  - the library's whole history is 58 pull requests and 601 commits in 14 days, and the plan's 18
    pull requests are 31 % of that count.
- **A5's estimate, stated as an estimate.** 11 to 26 session-days of agent work and 21 to 54 hours of
  the maintainer's review.
- **Fix.** That table in section 10.

**18. Fourteen notebooks and a bridge into `detail` before the freeze add a third set of artifacts
to every reshape.** (A5 F4.)
- **Evidence.**
  - Since 2026-12-01, 71 of 212 commits that are not merges touched the files of the fourteen
    groups.
  - 95 of 498 ever touched `include/catenae/detail` or `src`, the bridge's surface.
  - *Lead:* the three reshapes of 2026-12-03 touched 16, 27 and 16 files of `notebooks/` and `capi/`
    (`4e4cd80`, `d7f47c4`, `d98357f`).
  - C9, the freeze, has not happened.
- **A contradiction in the plan.** Section 12's lever, "a notebook the maintainer would not keep is
  not written", contradicts choice 3: there a component that meets the written criteria must get
  one.
- **Fix.** Choice G.

**19. The backfills are unaudited, and their alternatives cannot be recovered from the code.**
(A5 F5.)
- **Evidence.** Every design an agent has written here had major findings at its first audit:
  - svf: 53 findings, 18 major;
  - agc: 38 findings, then 39, then 28 for its fixed point.

  The plan schedules no audit for any notebook, yet section 6.3 asks each for "each alternative set
  aside", where only two components ever had a design document.
- **What it would mean.** Either twelve more audits, or twelve unaudited documents whose
  alternatives an agent reconstructs or invents, which an assessor reads as the design.
- **Fix.** Choices G and H: audit each backfill, and say so where no record of alternatives exists.


## Minor

20. **The CI time was misread** (A5 F12, A3 F5, A3 F10, A4 F16).
    - **The job.** The notebooks job's 11 min 29 s is mostly the third-band rows' generator (8 min
      18 s). Executing all 18 guide notebooks took 1 min 54 s. Run 47853011776 is of `f455a99`;
      the run at `77d0171` (47903786908) took 9 min 01 s.
    - **The budget.** Nothing enforces three minutes: `TIMEOUT = 600` is per cell.
    - **svf's fast sections.** They take about 146 s on A3's host (`fixed` 90 s, `latency` 39 s),
      81 % of the budget before any C++.
    - **The new job.** Fourteen notebooks at three minutes is 42 minutes, past the 30-minute limit
      the plan cites.
    - **Fix.** Measure each notebook's wall time and fail it over budget. Move `latency` and `fixed`
      to the data path. State the job's timeout or a matrix.
21. **A change to `design/` or `models/` alone runs all of `ci.yml` and `bench.yml`** (A3 F7, A5
    F12, A4 F17). 21 of the 29 commits to `docs/design` or `docs/designs` were prose only, and CI
    skips such commits today, by the maintainer's choice of 2026-12-05. Choice J.
22. **No check the plan names reads the bridge** (A3 F6, A4 F12).
    - **The checks.** `tidy.sh` configures with the bench alone. `CODE_DIRS` and `LAYOUT_DIRS` omit
      `design/`, and `check_naming.py` reads `include` and `src`.
    - **Feasibility holds.** A3's prototype of `catenae_design` built clean under GCC 13 `-Werror`
      and Clang 18 `-Weverything`, was clean under `clang-tidy`, exported three symbols, and loaded
      by ctypes beside `libcatenae_c.so`.
    - **Fix.** List the script changes in PR 3.
23. **The site** (A3 F9).
    - **The environments.** Neither pinned environment has nbconvert or jupytext. In StrictDoc's
      environment nbconvert warns `UserWarning: IPython3 lexer unavailable`, which
      `build_site.sh`'s grep for `\b(warning|error)\b` misses.
    - **The links.** `check_links.py` reads `*.html` only, so a broken link inside an SVG view goes
      unreported.
    - **nbconvert's defaults.** It ignores `remove-input` tags, and it loads MathJax 2.7.7 and
      require.js from cdnjs.
    - **Fix.** Render in the notebooks' environment and configure `TagRemovePreprocessor`.
24. **Re-executing from the Markdown rewrites the whole `.ipynb`** (A3 F12): new random cell ids
    and timestamps each time. Its header also changes with the local jupytext version (1.16.4
    against 1.19.8). Carry the ids over (jupytext's update mode) and pin jupytext for local use.
25. **A data file checked on main alone is found stale only after the merge, with main red** (A3
    F11). With finding 13, main can also go red with nothing changed.
26. **The trace's details** (A3 F13, A1 F6, A5 F15).
    - **Dangling Parents.** StrictDoc 0.33.0 already fails a dangling Parent (exit 1), so "reported
      and not failed" cannot hold for one.
    - **Results.** A test that cites only a unit falls out of `--gtest-filter`, so its results leave
      the site. 36 markers cite the six detail documents today, 34 of them nothing else.
    - **Gaps.** A stray `@design` marker fails nothing, and a notebook can cite its own units from
      any cell.
    - **Host only.** A unit verified by a notebook alone is verified on the Linux host only, where
      bits can differ by target (the M55 flushes subnormals in `gain`'s vectorised runs).
27. **Headers without a document or a link** (A4 F8, A1 F8, A2 F8).
    - *Lead (`documents`):* four public headers carry no `@reqref` (`catenae.h`, `iir_phase.h`,
      `nyquist_tables.h`, `stage.h`), and eight have no document of their own stem.
    - `catenae.h` is public but is not among the 90 headers it includes.
    - Checks 4 and 6 fail on these from their first run unless they are written in. Let a part name
      a shared document or none, with a reason.
28. **Includes the check would not see** (A4 F7). `src/async_bank_design.cpp` includes
    `"bessel_i0.h"`, outside the `catenae/` form, and `capi/` compiles 15 headers from `examples/`,
    which no part owns.
29. **The variants are defined three times** (A2 F7, A4 F17): in `CMakeLists.txt`, in `wscript`
    (`FFT_CHOICES`) and in `scripts/amalgamate.py`. The C++ standard is a variant the model leaves
    out. Check all three against the model.
30. **The sketch** (A2 F4, F10).
    - **Its errors.** It parses but validates with 17 errors on the pilot and 6 on OpenSysML:
      - `String` is not visible through another package's private import;
      - `Reset` and `Flush` are undefined;
      - `CatenaeLibraryRequirements` does not exist;
      - finding 7.
    - **Other slips.** `//` is a note the model drops (use `doc /* … */`). `AudioPort` has no
      directed feature, so `~` changes nothing. The metadata definitions belong in the contract
      package.
    - **A corrected sketch.** A2's `final.sysml` (below) is clean on the pilot and on OpenSysML, by
      A2's runs.
31. **The pilot as a CI tool** (A2 F5).
    - **Its gaps.** Its interactive interpreter exits 0 on errors and names locations by cell, not
      file. Its files must arrive in dependency order. Its JSON export took 46.7 s on 50 lines and
      failed on a library path with spaces.
    - **The other validator.** OpenSysML reports `file:line:col`, exits 2 on an error, and writes
      JSON, SARIF and JUnit.
    - **Fix.** Budget a wrapper if the pilot is pinned.
32. **`svf.md` holds facts in two homes** (A4 F9).
    - **Its requirements.** Its section 11 restates 58 of svf's 60 requirements, so it has already
      drifted.
    - **Its numbers.** Sections 10.9 to 10.11 quote numbers measured on a sketch now gone (`4bdf6f0`
      holds it), and section 6.1 forbids typed numbers in a notebook.
    - **Which notebook a component has.** This lives in three unchecked places.
    - **Fix.** Drop the restated sections for the generated ones, and check the card's line against
      the model.
33. **The glossary** (A4 F11).
    - **"design"** gains a second sense through "design notebook", `@design`, `catenae_design` and
      the card's "Its design is …", which would sit beside "Configured | a `gain_design<S>`".
    - **"unit"** collides with the stage's row ("a unit of processing") and with units of measure,
      which appear in 51 requirement lines and 57 header lines.
34. **Moving `svf.md` breaks references** (A4 F14) in `PLAN.md`, `CLAUDE.md`, `NOTICE.md`, two
    audits, `trial/README.md`, `bench/README.md` and three sketch scripts. And `CLAUDE.md` already
    keeps `docs/design/` apart from the deleted `docs/designs/`, so section 1's premise holds of the
    second alone.
35. **Section 11.1 and D46 say notebooks go through the C ABI** (A4 F15), which the bridge does not.
    Neither is in section 8's list of changes.
36. **Some draft `CAT-LIB` rows are not requirements** (A1 F9). "The C ABI is a manifest" and
    "templates … headers and the rest one static library" are design constraints. "The battery passes
    on each leg" and "measured and gated" state verification, not an objective: the gate is ±3 % of
    a recorded figure.
37. **The pilots delay CS and CG, and svf tests form, not upkeep** (A5 F11).
    - **What remains of CS.** Its third pull request is the harness and the pages, none of it design.
      Its fourth waits on a control input that `PLAN.md` section 13 leaves undesigned.
    - **The svf notebook.** It is a conversion of 3,213 existing lines.
    - **Fix.** Say that the pilot tests form, and add a backfill to it (choice H).
38. **`detail/shift.h` has no home** (A1 F7, A5 F14). Its requirement, CAT-SHIFT-001, and its 20
    includers belong to no notebook of section 6.2's table.


## Notes

39. **The tool landscape** as A2 found it in December 2026:

    | Tool | Licence | Latest release | Validates | Readable by a script | Headless views |
    |---|---|---|---|---|---|
    | OMG pilot, `jupyter-sysml-kernel` | EPL-2.0 | 0.63.1, 2026-10-28; about monthly | yes, through its interpreter | JSON export | PlantUML to SVG |
    | OpenSysML | Apache-2.0 | 0.13.0, 2026-11-25; every two or three weeks | yes | JSON and the API's JSON; a gRPC client for Python | DOT for graphviz |
    | sysmlpy | MIT | 0.106.1, 2026-11-15 | in part | — | — |
    | OpenMBEE's `sysml` SDK | — | 0.3.1, 2026-12-03 | no: a reader | — | — |

    Syside's CI use needs a paid Deployment License Key, which excludes it by the plan's own
    condition.
40. **Timings and the age criterion** (A2 F11).
    - **Validating** a 40-line and a 989-line model:

      | Tool | 40 lines | 989 lines |
      |---|---|---|
      | Pilot | 7.2 s | 11.6 s |
      | OpenSysML | 0.15 s | 0.21 s |
      | sysmlpy | 5.6 s | 5.2 s, with 91 false errors |

      So criterion 2's two minutes holds.
    - **The age criterion.** A release in the last six months is weak: three of the candidates
      first appeared after May 2026. Add the project's history and backing.
41. **Workflow triggers.** `style.yml` runs on pushes to main and on pull requests, not on every
    push (A4 F17).
42. **`measure.sdoc`.** Its three requirements are the battery's instruments', not the library's,
    so a Parent in `CAT-LIB` does not fit section 3's levels (A4 F17).
43. **The size of the graph.** 745 include edges over 168 files (A2). 428 are between components,
    121 of them within a family (A4). That is what the pilot's "under a thousand lines" has to hold.
44. **No row for the milestone.** PR 1 adds no CM row to section 10 of `PLAN.md` (A4 F17).
45. **A glob too wide.** `src/async_bank_*.cpp` also takes in the hand-written
    `async_bank_design.cpp` (A4 F17).
46. **What criterion (a) misses.** It names designers only, so a method chosen on the audio path,
    such as `tone`'s Taylor sine (7 terms in float, 13 in double), falls outside it (A4).
47. **The jupytext dependencies.** jupytext 1.19.8 adds five packages to the notebooks' environment
    without conflict (A3).


## What held

- **Every number of section 14** reproduced for all five reviewers: 91 public headers, 90 in the
  umbrella, 23 detail headers, 23 sources and 6 headers in `src/`, 94 documents, 650 requirements
  (110 Limits), 0 Parents, 1,128 markers, 21 and 60 requirements, the line counts, 18 notebooks,
  and 11 min 29 s, though of another run (finding 20).
- **The families table** places each of the 91 public headers exactly once (A4).
- **Unit identifiers.** `CAT-SVF-U03` and its variants never match the requirement pattern, and
  `@design` does not trip the rule against an identifier named but not marked (A1, A3, A4).
- **Parent links.** The grammar declares Parent, no document uses it, and StrictDoc 0.33.0 accepts
  a Parent into another document under the repository's configuration, run as `build_site.sh` runs
  it (A3).
- **MyST pairing.** A 155-line excerpt of `svf.md` with two code cells paired and executed in 2.0 s.
  The target survives the round trip, display math survives, and nbconvert does not execute (A3).
- **The bridge is buildable** (finding 22).
- **SysML syntax.** `enum def`, `private import`, `~`, `metadata def` with its usage, `entry; then`,
  `transition first … accept … then …`, and a `satisfy … by` a usage are valid (A2).
- **Validators.** The pilot and OpenSysML meet criteria 2 to 4 (A2).
- **What the assessment model allows:**
  - unit design with no unit requirements, so moving O1's documents is allowed;
  - a card as a simple component's design, as `delay.h`'s meets SWE.3 BP1's bullets;
  - the ownership and include checks and the notebooks' assertions of the C++, which go beyond the
    existence of links (A1).
- **Section 1's premise.** `docs/designs/` is gone at `77d0171`, and `agc.md` (1,361 lines, three
  audits) stands last at `e35c621` (A1, A4, A5).
- **D33 and D45.** The plan adds no licence, and the bridge leaves the C ABI's manifest unchanged
  (A4).
- **Section 9** is consistent with the CS and CG rows of `PLAN.md` (A4).
- **Section 11 is honest** that level 2 stays out of reach (A5).
- **Verdicts of no notebook that hold:** `dither`, `noise`, `convert`, `wire`, `pack`, `unpack`,
  `oversample`, `delay` and `sanitize` (A4).


## A corrected sketch

A2's `final.sysml`, clean on the pilot 0.63.1 and on OpenSysML 0.13.0 by A2's runs. The OpenMBEE
SDK reads its allocation as `satisfied CatenaeLibraryRequirements::oneToOneStages reqId/shortName:
CAT-LIB-001 by RecursiveFilters::svf`.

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


## The choices left to the maintainer

Each with the audit's recommendation. The fixes the findings name without a choice are not
repeated here: the pairing check, the numpy dispatch, the time budget, the bridge's checks, the
site's environment, the glossary and the references.

| Choice | Findings | The problem | Recommended |
|---|---|---|---|
| A | 1, 2 | A library requirement has no verification, and the levels are not mapped to the PAM | Map the levels: `CAT-LIB` is SWE.1. A component's requirements are its behaviour in the architecture, verified by its battery (SWE.5). Each `CAT-LIB` gets a verification field naming how it is verified (its children all cited; a named CTest such as a link-gate or compile-fail case; a named CI job and leg; or an inspection with its record), which the trace resolves (SWE.6). A link-stage scan for allocator symbols gives "no heap" a test. |
| B | 4 | Requirements naming decisions reverse rule 3 | As the rule reads: each decision row names the `CAT-LIB` identifiers it led to, and the requirements give their reasons in words. The generators' scope waits on D55. |
| C | 3, 12 | Section 7's rule is mis-founded and undecidable on its own example | Label rather than move. A kind `Constraint` (the PAM's "design constraint") for a THEN that fixes bits through a method, its Parent the library's requirement on numbers. The notebook explains and cites it. Applied in each notebook's pull request, not by a global sweep. O1's six detail documents stay in StrictDoc as constraints. This revises choice 4. |
| D | 5 | Two allocations by hand, never compared | One source: each part names its default parents by kind, with overrides per requirement. A generator writes the Parent relations, checked as the tables are. The check requires each Parent to be among its part's `satisfy` set, and fails a part that satisfies none. |
| E | 6 to 9 | The model's families, `satisfy`, tool criterion and checked content | Keep SysML (choice 6), with these changes. The families come from the include graph's condensation, and cycles between packages are refused. Requirement usages are generated with `reqId`, and `satisfy 'CAT-LIB-nnn' by <usage>` is native. A check ties the lifecycle's states and transitions to D49's operations and the requirements that pin them. Criterion 1 is rewritten as exact snippets with their expected diagnostics, and the pinned tool's misses are covered by `check_model.py`. The second candidate is chosen by criterion 1 among any headless validator. |
| F | 14 | The depth rule's wording | (a) is a designer that searches or iterates. (b) is roundings inside a recursion, or a state wider than the sample with a stated bound. Drop (c). (d) is as written. (e) is judged from `NOTICE.md`. A component below the rule is one unit whose card states each input's range and unit, which a check reads. The table is redone in PR 1. |
| G | 17 to 19 | Backfill cost and timing, before the freeze | Now: svf, agc and every new design. Each of the other twelve when its component next changes in design, or at C9, each audited as svf and agc were, saying so where no record of its alternatives exists. |
| H | 19, 37 | The pilot tests only a conversion | Pilot svf and one backfill (`threads` or `pink_noise`). Seed a change of method that keeps the outputs, and record what catches it. |
| I | 11 | Unit anchors on the site | A raw `<a id>` per unit, parsed by the trace, with nbconvert in the notebooks' environment, rather than a second renderer for MyST. |
| J | 21 | Prose in `design/` or `models/` runs all of CI | A workflow of its own for the design notebooks and the model, on `design/**`, `models/**`, `include/**`, `src/**` and `requirements/**`. `design/**` and `models/**` are added to the paths `ci.yml` and `bench.yml` ignore. |
| K | 16 | The plan raises no capability level | Do the level-2 items first, as a small change apart from CM: protect `main` with a CI gate, tag a baseline with its reports, file findings as issues. They are what an assessment's level depends on, and they cost little. |
