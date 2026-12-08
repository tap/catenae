# The response to the audit of the plan for an architecture model and design notebooks

The audit is `2026-12-07-models-and-design-plan.md`: 47 findings on
`docs/sketches/models-and-design/plan.md` at `f4115b8`. This file records what was done about it.
It is a record: it is not kept up to date with the plan, and where the two differ the plan is
right, and `PLAN.md` over both. Nothing of the plan is built.

"Plan" below is the plan at the commit that adds this file. Its new evidence is in two files beside it:
- `families.py`, the families checked against the include graph;
- `depth_verdicts.md`, an agent's reading of the cards and the code under the rule as revised, four
  of whose verdicts the lead checked. `audit_checks.py` stays as it was, the record of the
plan as audited.


## What was put to the maintainer, and what he decided

The audit left eleven choices, each with a recommendation. On 2026-12-08 the maintainer accepted
all eleven as recommended, by interview.

| | The question | Decided | From |
|---|---|---|---|
| A | How a library requirement is verified, and which work products the levels are | The levels mapped to the PAM's items, `CAT-LIB` as SWE.1. Each `CAT-LIB` carries `VERIFIED_BY` (`test`, `children`, `job`, `inspection`), which the trace resolves. A scan of the link stage tests "no heap". | findings 1, 2 |
| B | Which way a decision and a library requirement name each other | As rule 3 reads: a decision names the `CAT-LIB` identifiers it led to; a requirement's reason is in words; the generators' scope waits on D55 | finding 4 |
| C | What section 7 does | Label rather than move: a kind `Constraint`, applied in each notebook's pull request, the six detail documents kept in StrictDoc. This revises choice 4 of 2026-12-07. | findings 3, 12 |
| D | How the two allocations are kept | One source: each part's default parents by kind, with overrides; Parents generated and checked as the tables are; each Parent held to its part's `satisfy` set; a part that satisfies none fails | finding 5 |
| E | What the SysML part does about its families, `satisfy`, tool criterion and unchecked content | SysML kept, with these changes: families from the include graph, cycles refused; generated requirement usages with `reqId` and native `satisfy`; a check tying the lifecycles and threads to the operations and requirements; criterion 1 as exact snippets; the second candidate by criterion 1, OpenSysML admitted | findings 6 to 9 |
| F | The depth rule's wording | (a) searches or iterates; (b) rounding inside a recursion, or a state wider than the sample with a stated bound; (c) dropped; a component below the rule one unit, its card's ranges and units checked; the table redone in PR 1 | finding 14 |
| G | When the backfills are written | svf, agc and new designs now; the rest when their component next changes in design, or by C9, each audited | findings 17 to 19 |
| H | What the pilot covers | svf and `threads`, with a seeded change of method that keeps the outputs | findings 19, 37 |
| I | How a unit is anchored on the site | A raw `<a id>`, through nbconvert | finding 11 |
| J | Where CI runs the notebooks and the model | A workflow of its own; `ci.yml` and `bench.yml` ignore `design/**` and `models/**` | finding 21 |
| K | The level-2 items | First, as a small change apart from the milestone: `main` protected by a CI gate, a baseline tagged with its reports, open findings as issues | finding 16 |


## The plan's open questions, answered

The revised plan left O3 to O6, O8 and O9 open, each with an assumption. The maintainer answered
them on 2026-12-08, by interview, each as assumed or recommended; the plan's section 13 has the
table. Of the depth rule's judgements (O9):
- neither a greedy correction loop, nor headroom without feedback, nor a method carried only
  through a helper counts;
- a generator's own search does;
- one side of a two-thread contract counts for a stage;
- a shared kernel is declared once, in the first notebook written that uses it.

That leaves fifteen notebooks over 43 headers. `true_peak_meter`, `fft_fir`, `stft` and `window`
are one unit each. For the level-2 change (O8):
- `ci.yml`, `style.yml` and `docs.yml` each gain a gate job, which `main` requires;
- `ci.yml`'s prose-only skip moves from its path filter into a job, since GitHub leaves a check
  from a workflow skipped by its path filter pending;
- baselines are dated tags;
- the protection is applied by the lead through the REST API, with his word at the time.

The milestone's name (O3) was answered CM. The FFT lengths' milestone (D60, pull request 62) had
already taken that name, so the maintainer chose CA the same day. The audit's two mentions of CM
are the record and keep it; the plan says CA.

One question was worded with a slip that did not bear on the answer. O6 gave the charter's "Out"
list as "no plugin host, no graph scheduler, and so on". The list's own words are "a run-time
graph: no dynamic routing, no plug-in host, no patch format" among five others.


## What was done without a decision, and why none was needed

Each of these corrects what the plan said of the repository or of a tool, or follows a fix the
audit named that changes none of the maintainer's choices.

- **The pairing check** is `jupytext.compare` with `compare_ids=False`. It executes the Markdown's
  reading, refuses the two tags that skip or excuse a cell, and fails on a changed count of code
  cells. Cell ids are carried over on re-execution, and jupytext is pinned for local use (findings
  10, 24).
- **Float figures** come from the C++. A numpy model runs in `double` and records its dispatch
  (finding 13).
- **Each notebook's time** is measured and failed above three minutes, each in a job of its own.
  svf's `latency` and `fixed` sections take the data path. A full sweep runs on a pull request
  that changes its components, so a data file is not found stale after a merge (findings 20, 25).
- **The bridge** is named in `tidy.sh`, the directory lists and `check_naming.py`. The 11.1 and
  D46 exception is written (findings 22, 35).
- **The site** renders in the notebooks' environment with `TagRemovePreprocessor`, fails on
  nbconvert's warnings, and checks links inside SVG (finding 23).
- **The trace's details** (finding 26):
  - Parents arrive whole, since StrictDoc fails a dangling one.
  - Every unit needs a battery test, since a notebook verifies on the host alone.
  - An `@design` marker must sit above a test and name a declared unit.
  - A notebook cites units from `assert` cells only.
  - The site's results include tests that cite only units.
- **A part names its document, a shared one, or none with a reason,** which covers the eight
  headers with no document of their own stem (finding 27).
- **Check 3 reads every include form,** local ones of `src/` among them. `capi/`'s examples are
  named as outside the library. `config.h.in` is owned (findings 27, 28).
- **The variants** are read from `CMakeLists.txt`, `wscript` and `amalgamate.py`, with the C++
  standard among them (finding 29).
- **The sketch** is A2's corrected form, validated on two tools by A2's runs (findings 7, 30).
- **A wrapper is budgeted** if the OMG pilot is pinned (finding 31).
- **`svf.md`'s restated requirements and typed numbers** give way to generated cells (finding
  32).
- **The glossary** gains *design notebook* and *software unit*, told apart from a stage's *design*
  and from a *unit* of processing or measure. The card's line reads "Its detailed design is …"
  (finding 33).
- **The references to `docs/design/svf.md`** are listed for the pull request that moves it. The
  premise of section 1 is corrected to `docs/designs/` alone (finding 34).
- **The draft `CAT-LIB` rows** that were design constraints are labelled Constraint, and those
  that stated verification are restated as objectives verified by a job (finding 36).
- **The pilot's purpose** is stated: it tests form, so a backfill joins it (finding 37, with H).
- **`shift`'s requirement** stays in StrictDoc with the contract layer (finding 38).
- **The CI time** is corrected to the run at `77d0171`, with its step times and the command
  (finding 20).
- **The cost table** gives an estimate per item, stated as the lead's estimate from A5's anchors
  and not measured (finding 17).
- **The ratings table** is A1's estimate, with what F would take (finding 15).
- **The notes**:
  - project history and backing join criterion 5 (note 40);
  - `style.yml`'s triggers are stated as they are (note 41);
  - `measure.sdoc` takes no Parent (note 42);
  - PR 1 adds the milestone's row to section 10 (note 44);
  - generated files are owned by their generators' output lists (note 45);
  - `tone`'s method is its card's, as a component below the rule (note 46).

**One exemption is written down rather than removed.** A `children` verification cannot resolve
until PR 5 brings the Parents, so from PR 1 to PR 4 the trace reports each such `CAT-LIB` with its
count and does not fail on it. The plan's section 4.3 says so, and that it ends at PR 5. It is the
only one; the audit's finding 1 was against a silent one.


## What the revision found that the audit did not have

- **The families can be drawn without a cycle by moving five things.**
  - `chain` into the contracts, as `stage.h` includes it.
  - `oversample` and `profile` into rate conversion.
  - The integer log domain into the simple stages, where `gain` applies its Q4.27 level and
    dynamics builds on it.
  - The umbrella above every family.

  `families.py` finds the 142 files owned once each, every include resolved, and no cycle (plan,
  section 14). Rate conversion does not depend on FIR and transforms. Threads and clocks do,
  through `src/async_bank_design.cpp`'s `bessel_i0.h`.
- **The depth table changes more under the tightened rule than the audit's examples showed.** An
  agent read the 91 headers against the rule as choice F words it
  (`docs/sketches/models-and-design/depth_verdicts.md`, each verdict with a line of evidence), and
  the lead checked four of its verdicts in the code. The changes:
  - `agc` and the dynamics family lose (a), since `src/dynamics_design.cpp` has no loop. They keep
    (b).
  - `ppm` leaves the loudness group: it shares only the readings of `detail/meter.h`. It meets (a)
    by an Illinois search of its own.
  - `rms_meter` and the two correlations meet (b) as finding 14 said, and are a group.
  - `rational` loses (b), since its FIR stages keep only samples. `fir` with `sample_traits` is a
    group apart.
  - `fft_fir` and `stft` keep only judgements.
  - `gain` and `mix` meet nothing: each frame's level is computed from the goal, so their rounding
    is not inside a recursion.

  That gives fifteen notebooks on firm criteria and three more on judgements. The wording still
  reads two ways in six kinds of case (greedy correction loops, a search at carried pins, headroom
  without feedback, a method carried through a helper, one side of a junction, a shared kernel).
  Those are put to the maintainer as the plan's O9, assumed not met until he answers, rather than
  decided here.
- **Branch protection cannot require an approval here.** GitHub does not let a pull request's
  author approve it, and the pull requests are opened under the maintainer's account. CP requires
  checks, not approvals, and section 11 keeps SWE.2 BP5 at P.


## Where each finding went

Numbers are the audit's; sections are the plan's.

| Finding | Where |
|---|---|
| 1, `CAT-LIB` unverifiable | Choice A: 4.1 `VERIFIED_BY` and the allocator scan; 4.3; PR 1's "done when" |
| 2, levels not mapped | Choice A: 3, the table of information items |
| 3, section 7 | Choice C: 7 rewritten; D24 and D36 no longer cited |
| 4, rule 3 | Choice B: 4.1; 8, section 1's rows; D55 noted in the Scope row |
| 5, two allocations | Choice D: 4.2; 5.4 checks 4 and 7; PR 5 |
| 6, families against the graph | Choice E: 5.2, redrawn and checked by `families.py`; 5.4 check 3 refuses cycles |
| 7, `satisfy` | Choice E: 5.3, A2's form; 5.4 check 4 |
| 8, criterion 1 | Choice E: 5.5, nine snippets, the second candidate by criterion 1; 5.4 check 8 |
| 9, unchecked content | Choice E: 5.4 check 9; 12, what the fallback loses |
| 10, pairing | 6.1 |
| 11, anchors | Choice I: 6.4 |
| 12, unchecked content of notebooks | Choice C removes the move; 6.1 says what no check reads; the seeded change of method in PR 3 |
| 13, host-dependent float | 6.3, the model's place |
| 14, the depth rule | Choice F: 6.2 rewritten, the table redone with evidence (`depth_verdicts.md`); the judgements left are O9 |
| 15, ratings | 11, A1's estimates; 6.2, a component below the rule as one unit; 6.4, a unit's location checked |
| 16, no level raised | Choice K: 1, what it does not do; 9, CP |
| 17, effort | 10, estimates per item |
| 18, upkeep before the freeze | Choice G: 8's 11.4 row; 9, after CM; 12 |
| 19, unaudited backfills | Choices G and H: 6.3 item 3; 8's 11.4 row; PR 3's audit of `threads` |
| 20, CI time | 6.6; 14 |
| 21, workflows | Choice J: 6.6 |
| 22, the bridge's checks | 6.5 |
| 23, the site | 6.7; 5.6 |
| 24, re-execution | 6.1 |
| 25, stale data | 6.6 |
| 26, the trace's details | 4.2, 6.4 |
| 27, headers without documents | 5.4 check 4 |
| 28, includes not seen | 3, ownership; 5.4 checks 2 and 3 |
| 29, variants | 5.4 check 5 |
| 30, the sketch | 5.3 |
| 31, the pilot as a CI tool | 5.4 check 1; 12 |
| 32, `svf.md`'s second homes | 8, the references row |
| 33, glossary | 8, the glossary row; 6.7 |
| 34, references to `svf.md` | 8, the references row; 1 |
| 35, the C ABI rule | 6.5; 8, the D46 row |
| 36, rows that are not requirements | 4.1 |
| 37, the pilots' cost and purpose | Choice H: 9, PR 3 |
| 38, `shift` | 7 |
| 39 to 47, notes | 5.5 (39, 40), 5.4 (41), 4.2 (42), 10 (43), 8 (44), 5.2 (45), 6.2 (46); 47 needed nothing |


## Not done

- **Re-running the SysML tools.** Executing the binaries A2 downloaded was refused in this
  session, so the corrected sketch and the tool table stand on A2's runs. PR 2 runs both tools in
  CI, which settles them.
- **A second audit of the plan.** The maintainer may ask for one. The plan's new evidence is one
  script, and its changes follow choices he made with the findings in front of him.
- **The estimates.** They are the lead's, from A5's anchors, and nothing measures them until the
  work is done.
