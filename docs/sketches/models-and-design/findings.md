<!-- Copyright 2026 Timothy Place -->

# Findings of the model's pilot (M1 to M22), and of the interfaces prototype (I1 to I22)

This is what CA's second pull request measured on 2026-12-10, on the branch
`claude/catenae-ca-model-pilot`, cut from `architecture` at `0056ff8`. It is throwaway evidence,
like the plan. The model, `check_model.py` and the views are the pilot's work product. This page
records what the pilot found while making them, for the maintainer's review of the two pilots
(plan section 9), which pins the tool. Every number names the command that prints it. The
commands are listed once, under "The commands".

The maintainer decided the same day (under "Decided"): OpenSysML 0.13.0 is pinned, and PlantUML
draws the views (M20). So the OMG pilot left the job and `check_model.py`. What this page
measured of the pilot ran at commit `2307dbe`, where `check_model.py` ran both tools and
compared their facts. The commands marked "at `2307dbe`" run there.

## The result

- **Both candidates meet criteria 1 to 4**, so the fallback of section 12 is not taken.
  - **Each accepts the slice** with no error and no warning ([model]).
  - **The snippets.** Between them, the tool or check 8 reports all nine snippets ([snippets]).
  - **The CI job.** Both run in the job with pinned downloads, well under two minutes ([validate]).
  - **The reader.** The reader gets identical facts from either export ([model]).
  - **The views.** The views are drawn without a display ([views]).
- **They differ in four ways the maintainer weighs:**
  - **Conformance.** OpenSysML reports all nine snippets itself, as errors. The pilot reports
    two as warnings and misses the cycle.
  - **Speed.** Validating, OpenSysML takes 0.08 s and the pilot 8 s; exporting, 1.7 s and 43 s.
  - **Native views.** OpenSysML draws a state machine as DOT. The pilot draws one through
    PlantUML, and its sequence of `handoff`'s threads comes out empty.
  - **Continuity.**
    - The pilot is the OMG's reference implementation, released since 2021.
    - OpenSysML's first tag is of 2026-08-05.
- **Criterion 6 did not separate them.** Each agent wrote the FIR filters' file clean in its
  first round (M18). The pilot's agent then seeded two wrong names. The pilot pointed at both,
  each with one or two follow-on errors.
- **The lead's reading, for the maintainer.** The pin is the maintainer's (plan 5.5). The lead
  would pin OpenSysML:
  - it meets criterion 1 alone, so check 8 holds no tool's miss;
  - it validates a hundred times faster and exports twenty-five times faster;
  - its export is a fourteenth of the pilot's size.

  The risks are its age and its pace (M17, criterion 5), and that its API export is marked
  experimental (M6). The pilot could stay in the job as a second reader for 43 s a run. The plan
  does not provide for that, so it would be the maintainer's choice.
- **Four questions** went to the maintainer: the tool, check 3 within a package (M14), check 10
  on the contract cards (M15), and a family outside the library (M18). Two more came with them,
  how the reader reads the export and what draws the views (M20). All six are under "Decided".

## The criteria

| Criterion | OMG pilot, `jupyter-sysml-kernel` 0.64.0 | OpenSysML 0.13.0 |
|---|---|---|
| 1. Conformance | **The slice:** clean. **The snippets:** six of nine as errors; 4 and 7 as warnings, which check 1 fails all the same; 8 missed, and check 8 finds the cycle in its export ([snippets]) | **The slice:** clean. **The snippets:** all nine as errors with `-strict` ([snippets]); without `-strict`, 4 is a warning and the exit is 0 (M1) |
| 2. CI | **Pin:** conda-forge's `.conda`, sha256 `fd77326f…9c6e03`. **Needs:** Java 21, which the runner has as `JAVA_HOME_21_X64` (M19). **Times:** validating 7.8 to 8.2 s, with the export 42.9 s ([validate], [model]) | **Pin:** the release's `sysml-linux-amd64.tar.gz`, sha256 `d62166d9…d161740`, as its `sha256sums.txt` states. **Needs:** nothing else. **Times:** validating 0.07 to 0.08 s, the export 1.7 s ([validate], [model]) |
| 3. Readable | One `%show --style=JSON` per package: 95,977,844 bytes, 3042 elements ([model]) | `-convert api-json`: 6,786,301 bytes, 3001 elements (M6) ([model]) |
| 4. Views | **Its own:** `%viz` to PlantUML, then its bundled PlantUML to SVG headless. **What draws:** the stage's lifecycle draws; `handoff`'s threads come out empty; the REPL takes no view option (M8) ([viz]) | **Its own:** a state machine as DOT; a sequence only as text, mermaid, PlantUML or d2 (M9) ([render]) |
| 4. Views, the site's | Drawn from `check_model.py`'s reader, whichever tool exports: the same five views and links (M10). With graphviz at `2307dbe`, with PlantUML since (M20) ([views]) | The same |
| 5. Continuity | **Licence:** EPL-2.0, an OSI licence. **Latest:** 0.64.0, packaged on 2026-12-09. **History:** 66 files on conda-forge, from 2021.02b of 2021-06-26; a minor version every one to two months, 0.58.0 of 2026-04-08 to 0.64.0 ([history]). **Backing:** the OMG's reference implementation (plan 5.5); its package names `github.com/Systems-Modeling/SysML-v2-Pilot-Implementation` | **Licence:** Apache-2.0. **Latest:** 0.13.0, tagged on 2026-11-25. **History:** 36 tags from v0.0.1 of 2026-08-05, 27 of them in its first seven weeks, then a minor version every two or three weeks from v0.9.0 of 2026-09-25 ([history]). **Backing:** its README calls it the runtime of OpenSysML, the open-source SysML v2 suite of the OpenMBEE community. It first appeared after May 2026 (note 40) |
| 6. Writable by an agent | Clean in round 1 (M18) | Clean in round 1 (M18) |

## The commands

Run them from the repository's root. `S` is any scratch directory. The host had 4 cores, Python
3.12, OpenJDK 21.0.13 and graphviz 2.43.0. The first command fetches the tools, pinned, and sets
two variables that each later command reads. At `2307dbe` it fetched OpenSysML and the pilot and
set `CATENAE_OPENSYSML` and `CATENAE_SYSML_PILOT`. Since, it fetches OpenSysML and PlantUML and
sets `CATENAE_OPENSYSML` and `CATENAE_PLANTUML`. Times are this host's. CI's are the job
`model`'s, in its step summary and its artifact `model-record`.

| | Command | Time here |
|---|---|---|
| [tools] | `eval "$(scripts/fetch_sysml_tools.sh S \| tail -2 \| sed 's/^/export /')"` | at `2307dbe`, 5.4 s cold and 1.7 s warm; since, 1.7 s cold and 0.7 s warm |
| [model] | `python3 scripts/check_model.py --record S/record.json` | at `2307dbe`, 47 s with both tools; since, 2.0 s |
| [snippets] | `python3 scripts/check_model.py --snippets` | at `2307dbe`, 5.7 s with both tools; since, 0.5 s |
| [views] | at `2307dbe`, `CATENAE_SYSML_PILOT= python3 scripts/check_model.py --views S/views`; since, `python3 scripts/check_model.py --views S/views`. Then `grep -o 'xlink:href="[^"]*"' S/views/<view>.svg \| sort -u \| wc -l` for each view's links | at `2307dbe`, 2.1 s; since, 2.9 s |
| [render] | see below | under 1 s each |
| [validate] | see below, at `2307dbe` | 8 s |
| [viz] | see below, at `2307dbe` | 9.7 s |
| [history] | `curl -sS https://proxy.golang.org/github.com/%21open-%21m%21b%21e%21e/%21open%21s%21y%21s%21m%21l/@v/list`, and `/@v/<tag>.info` for a tag's date; `curl -sS https://api.anaconda.org/package/conda-forge/jupyter-sysml-kernel`, its `files` with their `upload_time` | 1 s |
| [pypi] | `curl -sS https://pypi.org/pypi/<name>/json`, its `info` and its `releases` with their `upload_time` | 1 s |
| [maven] | `stat -c %s "$CATENAE_PLANTUML"` for the jar's size; `curl -sS https://repo1.maven.org/maven2/net/sourceforge/plantuml/plantuml-mit/1.2026.10/`, the jar's row, for its date; the jar's URL with `.sha1` for the SHA-1 Maven Central publishes | 1 s |
| [version] | `"$CATENAE_OPENSYSML" -version` | under 0.1 s |

[validate] times each tool's validation alone, with no export:

```sh
python3 - <<'EOF'
import os, pathlib, sys
sys.path.insert(0, "scripts")
import check_model as c
root = pathlib.Path(".").resolve()
files = c.model_files(root)
jar, library = os.environ["CATENAE_SYSML_PILOT"].split(os.pathsep)
for run in (c.run_pilot(jar, library, root, files, export=False),
            c.run_opensysml(os.environ["CATENAE_OPENSYSML"], root, files, export=False)):
    print(run.tool, f"{run.validate_seconds:.2f} s", len(run.diagnostics), "diagnostics")
EOF
```

[render] draws OpenSysML's own views:

```sh
F="models/*.sysml models/families/*.sysml"
"$CATENAE_OPENSYSML" -strict -render "#state:CatenaeLifecycle::StageLifecycle" -render-form dot $F
"$CATENAE_OPENSYSML" -strict -render "#state:CatenaeLifecycle::ChainLifecycle" -render-form dot $F
"$CATENAE_OPENSYSML" -strict -render "#sequence:CatenaeThreads::HandoffThreads" -render-form dot $F       # exit 2
"$CATENAE_OPENSYSML" -strict -render "#sequence:CatenaeThreads::HandoffThreads" -render-form plantuml $F
```

[viz] draws the pilot's own views, through `check_model.py`'s wrapper and the PlantUML in its jar:

```sh
python3 - <<'EOF'
import os, pathlib, sys
sys.path.insert(0, "scripts")
import check_model as c
root = pathlib.Path(".").resolve()
jar, library = os.environ["CATENAE_SYSML_PILOT"].split(os.pathsep)
text = "\n".join((root / f).read_text() for f in c.model_files(root))
outs, _ = c.pilot(jar, library, [text], ["%viz CatenaeLifecycle::StageLifecycle",
                                         "%viz CatenaeThreads::HandoffThreads"])
for i, o in enumerate(outs[2:4]):
    pathlib.Path(f"S/viz{i}.puml").write_text(o[o.index("@startuml"):o.rindex("@enduml") + 7] + "\n")
EOF
for i in 0 1; do
    java -Djava.awt.headless=true -cp "${CATENAE_SYSML_PILOT%%:*}" net.sourceforge.plantuml.Run \
        -tsvg -pipe < S/viz$i.puml > S/viz$i.svg
done
```

## The tools

**M1. OpenSysML needs `-strict`.**
- **Without it, a duplicate name is a warning, and the exit is 0.**
  `"$CATENAE_OPENSYSML" -validate models/tests/4_duplicate_name.sysml; echo $?` prints
  `warning[name-conflict]` twice, then 0. With `-strict` it prints errors and exits 2.
- **Where `-strict` stops mattering.** An unresolved name and a wrong type are errors either way:
  snippets 1 and 7 exit 2 with the flag or without it.
- **What `check_model.py` does.** It always runs OpenSysML with `-strict`.

**M2. The pilot's interpreter exits 0 on an error, and locates it by the cell's line** (A2,
confirmed).

```sh
printf '%%\npackage P { part x : Nope; }\n%%\n%%exit\n' | java -cp "${CATENAE_SYSML_PILOT%%:*}" \
    org.omg.sysml.interactive.SysMLInteractive "${CATENAE_SYSML_PILOT#*:}"; echo $?
```

This prints `ERROR:Couldn't resolve reference to Type 'Nope'. (1.sysml line : 1 column : 22)`
and exits 0 (at `2307dbe`).

The wrapper in `check_model.py` at `2307dbe` handles both:
- `pilot()` writes the model's files as one cell.
- `pilot_issues()` maps the cell's line back to each file and its line.
- `check_model.py` fails on what the wrapper finds, not on the pilot's exit status.

The battery tested the mapping (`Model.test_the_pilot_s_issues_are_located_in_their_files`). The
wrapper and its test left with the pilot.

**M3. The pilot misses a cyclic specialization (snippet 8).** Two `part def`s that specialize each
other pass with no diagnostic. Check 8 finds the cycle in the pilot's export: `missed; check 8:
a cycle of specializations: CyclicSpecialization::Stage :> CyclicSpecialization::Svf :>
CyclicSpecialization::Stage` ([snippets]). OpenSysML reports the cycle on both parts. The audit's
A2 also found a conjugation that does not match. The plan dropped that one (5.5), and the pilot
did not test it.

**M4. The pilot reports a duplicate name and a metadata attribute of the wrong type only as
warnings** (snippets 4 and 7):
- the duplicate: `warning: Duplicate of other owned member name`;
- the wrong type: `warning: Bound features should have conforming types`.

Check 1 fails on a warning, so both count for criterion 1. OpenSysML reports both as errors.

**M5. The pilot's export is the job's cost.**
- **The pilot's export.** A `%show --style=JSON` for each of the model's nine packages prints
  95,977,844 bytes. With the validation, that is 42.9 s ([model]); validating alone takes 7.8
  to 8.2 s on the 806 lines ([validate]).
- **OpenSysML's.** It validates in 0.07 to 0.08 s and exports in 1.7 s.
- **What the job takes here.** The job's two runs, both tools and then the snippets, took 47 s
  and 5.7 s on this host at `2307dbe`. With OpenSysML alone they take 2.0 s and 0.5 s. CI's time
  is in the job's record.

**M6. OpenSysML marks its API export as experimental.** Its `-help` says "RDF and the API element
form are experimental" under `-convert`.
- **What the export lacks.** A `SatisfyRequirementUsage` has no derived `satisfiedRequirement`
  or `satisfyingFeature` there ([model]'s export: 58 satisfy elements, neither property).
- **How the reader copes.** It reads a satisfy's requirement from its reference subsetting and
  its subject from its `SubjectMembership`'s value, which both exports carry. So the two tools'
  facts are identical. At `2307dbe`, `check_model.py` failed when they differed.
- **What OpenSysML adds.** Its export also carries `sysx:` properties, the source line among
  them, which the reader does not use.

**M7. Four words the metadata wanted are keywords.**
- **The four.** `requirement`, `port`, `standard` and `constraint` cannot name an attribute
  unquoted. OpenSysML: `error[reserved-keyword-name]: "requirement" is a reserved keyword, not a
  name the ID terminal admits; write 'requirement' to use it as a name`. The four were tried in
  turn as the one attribute of a `metadata def`.
- **The workaround.** The metadata uses `requirements`, `documents` and `header` instead. Each is
  accepted.

**M8. The pilot's own views are limited.**
- **What works.** `%viz <name>` works: the stage's lifecycle comes out as 16,076 bytes of SVG,
  with the three states, the six transitions and their documentation ([viz]).
- **What comes out empty.** `handoff`'s threads come out as a PlantUML preamble with no
  participant and no message: 849 bytes of SVG.
- **What the REPL refuses.** It takes no view option. `%viz --view=State <name>` fails with
  "Couldn't resolve reference to Element '--view=State …'".
- **Where the dialect comes from.** The PlantUML is in the pilot's own dialect (`skin sysmlbw`),
  which only the PlantUML bundled in its jar draws.

**M9. OpenSysML draws a state machine as DOT, but a sequence only as text, mermaid, PlantUML or
d2** ([render]):
- **The state machines.** The stage's draws as 1202 bytes of DOT, with its initial state and
  its three accepted items. The chain's draws whole, as 1532 bytes: the stage's states marked
  `^` as inherited, `flushing`, and all seven accepted items. Before the review split the
  lifecycle, the one machine drew as 1474 bytes with six.
- **The sequence.** `-render-form dot` exits 2. Its PlantUML has the three parts and the four
  messages, but drawing it would need a PlantUML, which OpenSysML does not carry (M20).

**M10. The site's views come from the reader, not from either tool.**
- **What draws them.** `check_model.py --views` draws five views from the facts it reads: the
  families, the contracts, the lifecycles, the threads and the variation points. It links parts,
  transitions and messages to the pages of the requirements they name. At `2307dbe` graphviz
  drew them; PlantUML draws them since (M20).
- **The links.** 29, 6, 3, 4 and 0 distinct targets, the same from either drawing ([views]); the
  variation points name no requirement.
- **Why it matters.** The views are the same whichever tool is pinned.
  `scripts/check_links.py` now reads SVG, so a broken link in a view fails the Docs job.
  The Docs job uploads them on every run as the artifact `architecture-views`, so a pull
  request's views can be seen before the site is published from main.
- **Where each tool's own views stand.** They are a fallback, recorded under criterion 4.

## The model

**M11. The allocation is the lead's proposal.** The maintainer reviews all of it:
- which part owns which file;
- the families;
- the dependencies allowed between families;
- each part's `satisfy` set.

The 58 `satisfy` lines are read from the headers and `library.sdoc`, like the depth verdicts
were. The review of pull request 84 found three that went against the model's own pattern, and
they are corrected: CAT-LIB-018 and 019 are `stage_traits.h`'s (its 512-byte limit and its
plain-storage test), not `stage.h`'s, which holds includes alone; `handoff` checks the buffers
`push` and `pull` take (CAT-LIB-021); and a chain and `named` are stages that cannot fail
(CAT-LIB-014). Two things remain for the maintainer's review of the allocation:
- **`stageHeader`.** It still satisfies CAT-LIB-013, 017 and 020 by what it includes. By the
  umbrella's pattern it would satisfy none.
- **A shared document's Parents.** `StageHeader` and `StageTraits` both name
  `requirements/stage.sdoc`, and check 7 holds a Parent there to each part that names it. So
  only a requirement both satisfy can be a Parent in that document. Whether a shared document
  binds both parts, or only the part whose header a requirement is about, is the fifth pull
  request's question.

**M12. `generator_traits` satisfies no library requirement**, and says why:

```
@SatisfiesNone { reason = "requirements/library.sdoc does not yet bring generators into the library's scope."; }
```

- **Why.** `requirements/library.sdoc` says generators' "contract is proposed, and they join
  this list when it is accepted", so there is no library requirement for them to satisfy.
- **What changed under it.** D55 was accepted on 2026-12-09 with D61, by the merge of `main`
  this branch took at `290aebf`. The reason first written here said the contract was proposed,
  and went stale there (review of pull request 84). The maintainer chose on 2026-12-10 that
  `library.sdoc`'s sentence changes in the fourth pull request, the whole model's, and this
  part's satisfy set with it; until then the reason stands as written above.
- **The umbrella** says the same of itself: what it includes satisfies, and it adds nothing.

**M13. Check 9 finds `set_design` in `chain.h` only as a call.**
- **Where `set_design` lives.** It is each stage's own member, not the chain contract's. The
  lifecycle's `SetDesign` names `chain.h`, where `apply_design` calls
  `stage<I>(c).set_design(design)` (lines 1627 and 1635).
- **What the check accepts.** It looks for the name followed by `(`, so the call satisfies it.
- **What renaming would do.** A rename of `set_design` across the library would still fail the
  check, because the call would change too.
- **What it does not prove.** That the stage contract declares the operation. That is
  `stage_traits.h`'s business. The whole model may name `stage_traits.h`'s detection instead.

**M14. Check 3 reads "between them or their packages" as "within a package, allowed".**
- **What passes.** An include from one part of a package to another part of the same package
  needs no declared dependency.
- **What happens otherwise.** Under the other reading, each pair of parts in one package where
  one includes the other would need a dependency of its own.
- **Decided.** The reading as implemented: free within a family.

**M15. Check 10 would fail seven contract headers.** Their cards have no `Limits` row:
- `chain.h` (`Stages`);
- `expected.h` (`E`, `T`);
- `named.h` (`Name`, `Stage`);
- `port.h` (`Ch`, `L`);
- `ratio.h` (`Down`, `Up`);
- `span.h` (`Extent`, `T`);
- `table_view.h` (`N`, `T`).

During the pilot the check reports and does not gate. **Decided:** the seven cards gain the row
in the whole model's pull request, stating only what the code already enforces, and the check
gates from then on.

**M16. Check 2's rule for generated files is not exercised.**
- **The rule.** A generated file is named by its generator's output list.
- **Why it is not tested.** No generated file is in the slice. The rule comes with the whole
  model, whose tables (`nyquist_tables.h`, `iir_tables.h`, `bridge_tables.h`,
  `log_domain_tables.h` and the async banks) are each a generator's output.

**M17. Two builds of OpenSysML 0.13.0 differ, and agree on the slice.**
- **The two builds.**
  - The one first fetched printed the same commit as the release asset and an earlier build
    time, and had another digest. It is no longer served, so neither number can be printed
    again, and this record keeps neither.
  - The release asset prints commit `df402e904b2d` and build time 2026-11-26_01:10:05
    ([version]).
- **Where they agree.** They give the same diagnostics, snippets and facts.
- **The pin.** It is the release asset, by the digest the release states, so a build that moved
  under the same tag would fail the fetch.
- **The pace.** OpenSysML tagged 36 versions in four months. Each bump of the pin is a new run
  of this record's [model] and [snippets].

**M21. No check reads a state, a side or what a pin says** (review of pull request 84).
- **What check 9 holds.** That each transition's and each message's item names a member
  function found in its header, and that each requirement it names is one a test cites.
- **What it does not.** Which state a transition leaves or enters, which thread sends a
  message, or that the requirement it names is about that transition. With every message sent
  from the other thread, every transition retargeted to `notReset`, or every one pinned by
  `CAT-HANDOFF-016`, checks 2 to 10 still give no failure. The plan claims no more than that,
  and the lifecycles and threads rest on review.
- **What review found.** The lifecycle had a `flushing` state for every stage where `flush` is
  the chain's member, and no way out of `flushing` by `process`, which in `chain.h` ends a flush;
  the handoff's report is read by any thread, not either side. Both are corrected. The first by
  the maintainer's choice of 2026-12-10: `StageLifecycle` keeps `notReset` and `ready`, and
  `ChainLifecycle :> StageLifecycle`, which `Contracts::Chain` exhibits in place of the stage's,
  adds `flushing`, entered and resumed by `Flush` and left by `Process` or `Reset`.
  CAT-CHAIN-006 says that input or a reset clears a flush's progress, and its test now resets
  with that progress above zero, where before it reset only after a `process` had cleared it.
  The lifecycles view draws a machine that specializes another whole, after the one it
  specializes.
- **The seeded defects.** `test_each_check_fails_on_its_defect` asserts at least one failing
  clause of each of checks 2 to 6 and 9, not every clause; the review tried the others by hand,
  and each failed on its defect. The tests M22 adds seed check 1's new clauses and the reader's
  two defects. Nothing seeds check 7, whose loop runs on nothing until a document has a
  Parent, or check 10, which reports.

**M22. The reader passed twice without reading the model, and no longer can** (review of pull
request 84).
- **The packages.** The reader walked the packages a regular expression found in the files'
  text, so an indented, quoted or library package went unread, and with `CatenaeLifecycle` or
  `CatenaeThreads` unread every check still passed. It walks the export's own packages now, those
  each file's root namespace owns, and check 1 fails an export that does not hold one for each
  model file (`Model.test_the_reader_walks_the_export_s_own_packages`,
  `ModelWithOpenSysML.test_the_reader_holds_what_the_text_does_not_say`).
- **An empty export.** An export of `[]` ran no check and passed. Check 1 fails it, and an
  export that is not a list (`Model.test_an_export_that_holds_no_model_fails_check_1`).
- **Two more from the same review.** Check 4 finds a satisfy's usage in its own family, not by
  its bare name across all of them. Check 3 resolves an include as the build does (the file's
  own directory first, `capi/`'s `examples/`, `catenae/config.h` as the `config.h.in` it is
  written from) and reports one that resolves to no file. All 816 quoted includes under the four
  roots resolve.
- **Check 5's reach.** It holds every option to which a build gives a set of values (a CMake
  cache variable's `STRINGS`, the FFT formats' lists, a waf or amalgamate option's `choices`);
  a boolean, or a CMake string with no `STRINGS`, it does not read.

## The agents

**M18. Criterion 6: each agent wrote the FIR filters' file clean in its first round.**
- **The setup.**
  - **The scratch copy.** Each agent got a scratch copy of `models/` without `models/tests/`,
    with `include/`, `src/` and `requirements/` linked in.
  - **The task.** It was to write `models/families/fir_filters.sysml` for `fir`, `fir_design`
    and `detail/fir_kernel.h`.
  - **The one feedback.** Its tool's messages, through a script:
    - OpenSysML: `sysml -strict -warnings-as-errors -validate` over the model's files;
    - the pilot: `run_pilot(..., export=False)`, printing each issue by file and line.
  - **The rule.** It was to edit no other file and to stop at 15 rounds.
- **The rounds.** Both were clean in round 1.
  - **Where they followed.** Both followed `recursive_filters.sysml`'s shape. Each defined an
    `enum def FirPhase`, as that file defines `BiquadOverflow`.
  - **Where they differ.** Only the OpenSysML agent also gives `fir` and `fir_design`
    `CAT-LIB-018` (a design by value up to 512 bytes, otherwise a view).
- **What a clean first round does not show.** It says little about the messages. So the pilot's
  agent seeded two wrong names afterwards: `FirPhas` for `FirPhase`, and a satisfy of
  `'CAT-LIB-099'`.
  - **Where the pilot pointed.** At each, with file, line and column: "Couldn't resolve
    reference to Type 'FirPhas'" and "… Feature ''CAT-LIB-099''".
  - **The follow-on errors.** At the same places: "An attribute must be typed by attribute
    definitions", "Must reference a constraint", "Must reference a requirement".
  - **How the agent judged them.** As misleading on their own, and gone once the first message
    on the line was fixed.
- **What `check_model.py` finds in the two files.** Both are run in the whole tree, with the
  agent's file added under `models/families/`. Both find the same, reported and not failing:
  - `src/fir_design.cpp` includes `src/bessel_i0.h`, which no part owns. The STFT's window
    shares it, and both agents left it for that family.
  - The FFT FIR's four files are owned by no part.
- **What no check saw.** Neither family is a part of `Catenae::Library`. The agents were told
  to edit no other file. At `2307dbe` no check noticed a family left outside the library: the
  reader finds a family by its part usages alone, and the views would draw it beside the
  library.
- **Decided, and done.** Check 2 now fails a part that owns a file and is not reached from
  `Catenae::Library` through the families' part usages. Run over each agent's tree,
  `python3 scripts/check_model.py --root <the tree>` fails three parts of the agent's file:
  `FirFilters::Fir`, `FirFilters::FirDesign` and `FirFilters::FirKernel`, each "owns files and
  is not reached from Catenae::Library". The battery seeds the defect
  (`ModelWithOpenSysML.test_each_check_fails_on_its_defect`).

## The setup

**M19. The pilot's package says `openjdk >=17`, and its classes need Java 21.**
- **The evidence.** `unzip -p <jar> org/omg/sysml/interactive/SysMLInteractive.class | head -c
  8 | od -An -tu1` ends in 65, class version 65, Java 21.
- **What the job did** at `2307dbe`. It put `$JAVA_HOME_21_X64/bin` first on the path.
  ubuntu-24.04's runner carries Java 21 but defaults to another.
- **What the fetch did.** `fetch_sysml_tools.sh` took the kernel from the `.conda` with `unzip`
  and `tar --zstd`. It needed no conda.
- **Since.** The job `model` runs no Java. PlantUML's classes are Java 11's (its `Run.class`
  ends in 55, by the same command), so the Docs job and the scripts' battery draw the views on
  the runner's default Java.

**M20. PlantUML draws the views, with its own layout.**
- **The comparison.** The maintainer was shown the five views drawn both ways from the same facts
  and labels: graphviz, as at `2307dbe`, and PlantUML 1.2026.10. The differences:
  - **The threads.** PlantUML draws a sequence: a lifeline for each thread and the junction, and
    the calls in their order. Graphviz draws a graph, which has no order.
  - **The rest.** Graphviz is more compact. PlantUML uses UML's shapes: a component, a class
    with its stereotype, an enumeration.
  - **The links.** The same targets from either ([views]).
  - **The time.** Drawing the five takes 1.0 to 1.3 s in one PlantUML run,
    `time java -Djava.awt.headless=true -jar "$CATENAE_PLANTUML" -tsvg S/views/*.puml`, and 0.10
    to 0.12 s with `dot -Tsvg` over `2307dbe`'s five `.dot` files, three runs each.
- **Decided.** PlantUML, with its own port of dot (`!pragma layout smetana`). So each view is a
  function of the pinned jar alone, and graphviz leaves the Docs job (Doxygen runs with
  `HAVE_DOT = NO`). The battery draws the views with `GRAPHVIZ_DOT` naming no file
  (`ModelWithOpenSysML.test_the_views_are_drawn_by_plantuml_alone`).
- **The pin.**
  - **The jar.** `plantuml-mit` 1.2026.10, the MIT-licensed build, from Maven Central (published
    2026-11-11), 18,292,748 bytes ([maven]).
  - **The digest.** sha256 `b0387a5d…b80662`. Its SHA-1 is `8ea705e7…cdbd7839`, the one Maven
    Central publishes beside it ([maven]).
  - **Java.** It needs Java 11 or later (M19).
- **The reader writes PlantUML.** `check_model.py` writes each view as PlantUML from its facts,
  so the drawings keep the C++ calls and the requirements' links, which OpenSysML's own
  PlantUML does not carry (M9). Two choices are the reader's: the initial state is filled, as in
  UML, where the plain theme leaves it open; and the lifelines stand in the order the model's
  messages first name them, so the junction stands between its two threads.
- **A Python library.** None draws these offline by itself ([pypi]):
  - `graphviz` 0.21 and `pydot` 4.0.1 drive `dot`.
  - `plantuml` 0.3.0 (of 2019) and `mermaid-py` 0.9.0 send each diagram to a web service.
  - `seqdiag` 3.0.0 was last released on 2021-12-06.
- **Maven Central's limit.** It answered this host's burst of fetches with 429, and the fetch's
  five tries at `2307dbe` (`--retry 4`, 1 to 8 s apart) failed twice. Six tries over 75 s
  (`--retry 5 --retry-delay 15`) then failed a runner at `7448bb3` (Style run 48457610086, job
  `model`), and the step's pipe hid the failure. So the `model` job fetches OpenSysML alone
  (`--opensysml-only`: it draws no view), the `checks` and Docs jobs keep the two tools in the
  cache under the fetch's text, each step runs with `pipefail`, and the fetch tries nine times
  (`--retry 8`), each wait twice the last from 1 s, 255 s in all, or what `Retry-After` asks, up to
  five minutes. A pull request's run restores the cache only from its own ref, its base branch or
  the default branch, so its first run fetches cold until a run on its base branch has saved it.
  The fetch's messages go to stderr, so a digest that moved is named in the step's log and not
  appended to the job's environment (review of pull request 84).

## Decided

The maintainer's choices of 2026-12-10:

1. **The tool:** OpenSysML 0.13.0, pinned (plan 5.5). The OMG pilot left the job and
   `check_model.py`. Its record above stands at `2307dbe`.
2. **Check 3 within a package** (M14): free within a family, as implemented.
3. **Check 10 on the contract cards** (M15): the seven cards gain their `Limits` rows in the
   whole model's pull request, stating only what the code already enforces. The check reports
   until then.
4. **A family outside the library** (M18): check 2 fails it, from this pull request.
5. **The reader.** In the whole model's pull request it moves to OpenSysML's Python client
   (`opensysml` 0.13.0 on PyPI), once that pull request has checked that the client's API gives
   all the reader reads. Until then it reads the command line's `api-json` export.
6. **The views:** PlantUML, with its own layout (M20).

## Not done

- **The conjugation defect.** The plan dropped it (5.5).
- **The pilot as a second reader in the job.** It is not in the plan, and the maintainer pinned
  OpenSysML alone. Its cost would have been M5's 43 s.
- **The whole model.** Checks 2 to 10 over the whole tree, the generated files' lists (M16) and
  the Parents are CA's fourth and fifth pull requests.
- **The control contract.** `main`'s pull request 83 (D61) reached this branch by the merge at
  `a46ffd4`, after the slice was written: `unit.h`, which `port.h` includes, and
  `requirements/control.sdoc` and `unit.sdoc`. The slice holds none of them, so the check reports
  five more, 277 in all (`python3 scripts/check_model.py`); where they belong in the model is the
  whole model's question.

## The notebooks' pilot (N1 to N3)

CA's third pull request seeded two changes on scratch branches cut from its own, each run by the
command `design.yml` runs (`scripts/notebooks.py check design/<name>`, in
`notebooks/requirements.txt`'s environment, the bridge built first) and by the battery of the
components it touches. The plan expected the change of method to pass every check and the
defect in `svf`'s kernel to fail its notebook (plan sections 6.1 and 9).

- **N1. A change of method that keeps its outputs passes every check.** On
  `claude/catenae-ca-seed-method` at `48f37e6`, `fed_by`'s `detail::reachable_pull` searches `D`
  from 0 to 2P where the notebook derives that 0 to P is every case (`design/threads.md` 3.5,
  "The largest pull"). Every largest pull is the same number, so nothing the notebook or the
  battery prints moves: `python3 scripts/notebooks.py check design/threads` prints
  `ok design/threads.ipynb (13 s)`, and `build/tests/catenae_tests
  --gtest_filter='fed_by.*:feeding.*:handoff.*:mailbox.*'` (Release, GCC 13) prints `29 tests
  from 4 test suites ran` and `PASSED 29 tests`. What the seed contradicts is a sentence of the
  notebook's prose, which no check reads: a reader of the code beside section 3.5 sees the loop
  run twice as far as the derivation says it needs. As D63 states, the notebook is audited before
  it lands; a change of method after that is caught by review, or not at all.
- **N2. A notebook that built its bridge on first use failed its own check.** The first run of
  N1, on a fresh worktree, failed: `scripts/notebooks.py check` built the bridge on first import,
  and the build's lines landed in the output of the cell that loads it, which the check compares
  (`--- design/threads cell 1 (committed)` against 34 lines of `Building CXX object`). CI builds
  the bridge in a step of its own first, so it would not have seen it. The shared loader
  (`notebooks/catenae_py.py`, `shared_target`) builds quietly since `6f4fedb`; a failure still
  prints on stderr.
- **N3. A defect in `svf`'s kernel fails its notebook at its first comparison.** On
  `claude/catenae-ca-seed-defect` at `b5e4ea1`, the floating frame of `detail/svf_kernel.h` takes
  `a2` where it takes `g` (`v2 = ic2 + a2 v1`), a slip of one name between two neighbouring words.
  `python3 scripts/notebooks.py check design/svf`, with the bridge built first, prints `FAILED
  design/svf.ipynb` in 2.6 s, at the cell that runs the kernel against its transfer function: `the
  kernel against its transfer function, largest difference: 32.71105638229851 is past the page's
  bound 1e-10`. The battery finds it too: `build/tests/catenae_tests_svf` (Release, GCC 13) prints
  `113 tests from 10 test suites ran` and `19 FAILED TESTS`, among them
  `svf_formats/0.AFrameIsTheKernelOfItsCard`. The fixed-point kernel is another function and is
  not touched.

**What moving `svf`'s document moved, kept by the maintainer on 2026-12-10.** Printing each number
from the code moved four of the document's, which its cells now print and assert:
the exact tail over the transition's at most 1.382 times in `double` (the document said 2.714) and
1.060 in `float` (1.055); the practical tails 750,478 and 471,195 frames (750,621 and 471,197).
Three tables are no longer reproduced and stay as the record they were (`design/svf.md`
10.9): 10.9's `float` column, every Hexagon row, and q15's columns on the 64-bit kernel, q15
running on the 32-bit one since P1. The maintainer kept these numbers and the move's six choices:
the numpy model kept at `docs/sketches/control/svf_model.py`, which the control sketch imports;
kind Constraint on CAT-SVF-002, 007, 021, 026, 028 and 029 and CAT-SVF-DESIGN-026, 027, 029 and
030, the requirements that fix bits through a method; six units for the stage and six for the
designer; the q15 corners asserted against CAT-SVF-030's table with a bit of slack on the miss and
two on the rest, since the notebook's noise is not the battery's generator (its run rests the bell
at 3 last bits where the card says 2); the `float` ratchet records read within 3 instructions of
the baselines; and the two outputs that numpy's dispatched loops moved (the kernel's difference
from its transfer function, printed to one digit, and the cascades' figure, its gains rounded to a
nanodecibel), so that `scripts/notebooks.py check design/svf` passes with dispatch on, without
AVX-512 and on the baseline alone (commit `01f79a2`).

## The interfaces prototype (I1 to I22)

On 2026-12-11 the maintainer asked whether an architecture should not define the interfaces: what
each component offers, how components call one another and what they pass. The model as piloted
states a part's files, ports and template parameters and which parts may include which, and not
its operations or its calls. A draft over the slice states them, and three checks were prototyped
over it, on the branch `claude/catenae-ca-interfaces`, cut from `architecture` at `9896f9f`:
`docs/sketches/models-and-design/interfaces/` holds the draft (`models/`, laid over the
repository's), the generator of the compile check (`generate.py`, over `conforms.cpp`'s
instances), the part-level count (`part_edges.py`), the views (`views.py`, into `views/`) and the
other direction (`surface.py`). `measure.sh` printed every number below, at `5318ba3`, where
`measured.txt` holds that output; the revision's run replaced it (I11 to I22):

    eval "$(scripts/fetch_sysml_tools.sh DIR | tail -2 | sed 's/^/export /')"
    docs/sketches/models-and-design/interfaces/measure.sh

The plan's section 5.7 proposes the change; this is what the prototype found, I1 to I10 at first,
I11 to I22 after the audit and I23 to I30 after the second. The checks found two errors in the draft
(I1, I2) and none in the code.

- **I1. A junction's latency takes its state, and a stage's does not.** The first draft gave
  `Junction` the stage's `LatencyOf`, and the generated check refused it on both compilers:
  `ThreadsAndClocks::Handoff: latency() const does not compile`. `handoff::latency(const state&)`
  returns `junction_latency`, which moves with the fill. The draft has two operations,
  `LatencyOf` and `JunctionLatencyOf`, and two items; the seed `junction-latency-without-state`
  keeps the first draft's form caught.
- **I2. `feeding` and `fed_by` call a chain's `process`, not a stage's `run`.** The first draft
  said `perform chain.run`, and the call check failed it: `feeding.h` never names `run`, and
  `fed_by.h` names it only in a comment. The draft gives the contract layer's chain the operation
  `process`, and the two functions' `ref part chain` is typed by `Contracts::Chain`.
- **I3. The state-variable filter's kernel is a part of its own.** In `models/`, `Svf` owns
  `svf.h` and `detail/svf_kernel.h`. `svf_design.h` includes the kernel and `svf.h` includes
  `svf_design.h`, so at the level of parts `Svf` and `SvfDesign` include each other, which no file
  does. The draft makes the kernel `SvfKernel`, which includes `detail/iir_fixed.h`.
- **I4. `ramped_biquad.h` reaches both kernels through `biquad.h` alone.** Its `run` calls
  `biquad_cascade_block` and `biquad_fixed_block`, whose headers it does not include. The draft
  declares the three dependencies, and the count reports each as declared and reached through
  another include.
- **I5. `Compiler` and `Namespace` include each other as parts.** `compiler.h` includes
  `namespace.h`, and `namespace.h` includes `config.h`, which `Compiler` owns as
  `tools/config/config.h.in`'s output. No file includes itself; the cycle is the grouping's.
- **I6. Two more in the whole library, by `families.py`'s grouping** (a header and the source of
  its stem one part). `src/dynamics_design.cpp` holds both designers and includes `agc_design.h`,
  which includes `dynamics_design.h`. `src/fft_plan.h` includes `fft.h`, and `src/fft.cpp`
  includes `src/fft_plan.h`; with `fft.h` and every `src/fft*` one part, that one goes.
- **I7. A member template is not checked by its call.** `mailbox::take` is `template <class
  Apply> bool take(Apply&&)`, and an unevaluated call accepts any argument: the seed
  `take-value-in`, which makes its value an input, compiles on both compilers. It is a recorded
  miss.
- **I8. A spec is each designer's own type.** The contract layer has one item, `Spec`, and the
  check has no spelling for it, so a `make` is checked by its name alone
  (`RecursiveFilters::Biquad::make`).
- **I9. The contract layer's includes are plumbing.** Within the slice they are 77 part-level
  edges among its 22 parts, against 11 among the 7 parts of its two families; in the whole
  library, 96 among the layer's 30 parts and 106 among the other families' 100.
- **I10. The other direction.** Of the three classes' documented public members (Doxygen 1.9.8's
  XML, with `docs/Doxyfile`'s settings), the model names every function. It does not name three
  static members of `handoff`: `clocking`, `target_frames` and `high_water_frames`. Members a
  class inherits or does not document (`biquad`'s `tail_frames`, from `one_to_one`) are not in its
  XML, so this direction sees the documented surface only.

What it costs, from the same run. OpenSysML validates the draft with `-strict` and no error in
0.11 s, best of five without its record cache, as it does `models/`; its export grows from
7,625,953 to 9,951,375 bytes and from 1.73 s to 2.22 s. The generated check is 68
`static_assert`s over 3 parts; over `conforms.cpp`'s six instances, `-fsyntax-only`, best of five,
it costs GCC 13.3.0 0.36 s against 0.31 s for the same instances without it, and Clang 18.1.3 0.43
s against 0.40 s, and it makes no code. Seven seeded mismatches of the draft, each compiled by both:
twelve compiles fail with a first error that names the operation or the template parameter, and
two (I7) compile as recorded. Two seeds of the calls and the includes are each caught.

### The revision by the audit's choices (I11 to I22)

The same day the prototype was audited (`docs/audits/2026-12-11-interfaces-amendment.md`), and the
maintainer accepted the audit's eleven choices, A to K, as recommended. The draft, the generator
and the checks were revised by them (`docs/audits/2026-12-11-interfaces-amendment-response.md`),
and `measure.sh` now runs every reviewer's seed (`seeds.sh`). `measured.txt` holds the revised
run's output; the costs in the paragraph above are the first draft's, which it no longer prints,
and the plan's section 5.7 quotes the revised ones.
Two corrections to the findings above:

- **I10's reason.** `biquad`'s `tail_frames` is not hidden by inheritance: `biquad` declares and
  documents it. `docs/Doxyfile`'s `EXCLUDE_SYMBOLS` names sixteen of the stage contract's members,
  so Doxygen leaves them out of every class's XML. Check 13 now reads a run whose
  `EXCLUDE_SYMBOLS` keeps only the `detail` patterns.
- **I3 and I5 to I6, by choice C.** M14 stands, so a cycle between parts is reported and not
  failed, and `SvfKernel` is gone.

What the revision found:

- **I11. The traits already hold most of what check 11 asserted.** By choice B, check 11 now
  instantiates the contract's trait and asserts only what no trait does: the template parameters,
  the bindings, the facets and a part's own operations. Check 14 (`contract_layer.py`) holds the
  contract layer to the seven pages and the four traits: 83 rows, 61 named by an `@Row` and the
  rest deferred or exempt with a reason, and 54 members the traits require, each named.
- **I12. The exact type of a member holds what its call did not.** Converting `&P::run` to the
  pointer type the model spells compares the parameters' types and references, `const`, static
  and the result at once, and picks one member of an overload set by that type. Where the member
  is the part's own or a facet's, it catches what compiled under the call form: `mailbox`'s
  `post` and `biquad`'s `set_design` taking their argument by value, `design` declared
  mutating, a `make` that is not static or returns a count, `biquad_design`'s `latency` retyped.
  Where the member is one a trait requires, check 11 does not assert it (I22).
- **I13. Five calls the draft left out.** The new rule of check 12, a `detail::` call to another
  part's function needs a perform, found `ramped_biquad`'s `run` calling `biquad_cascade_frame`,
  `biquad_fixed_frame`, `shift_toward_zero` and `twos_complement`, and `svf_design`'s
  `from_table` calling `svf_finite`. And `biquad_design`'s and `svf_design`'s `from_table` return
  the design itself, which the draft had as a count: the exact type refused it on both compilers.
- **I14. A digit in `models/`.** Check 14's rule against numbers in doc text finds `models/lifecycle.sysml`
  line 11, "pull request 4 of CA". PR I rewords it.
- **I15. Check 14 was blind to calc defs.** Its rule that `@Nothrow` matches the page compared an
  element's type against `CalcDefinition`; OpenSysML exports `CalculationDefinition`, so it held
  the action defs alone. The seed `rev-design-noexcept` found it; fixed.
- **I16. Every file owned.** `families.py` gives `unit.h` to the contracts and `src/fft_mixed.cpp`
  and `src/fft_mixed.h` to the FFT: 145 files, none twice, none unowned. `part_edges.py` maps the
  include `catenae/config.h` to `Compiler`, which owns its template. In the whole library 133 parts
  and 211 edges within a family; three cycles reported (`compiler` and `namespace`; `agc_design`
  and `dynamics_design`; `fft`, `src/fft_mixed.h` and `src/fft_plan.h`).
- **I17. What the name search cannot fail.** Of the slice's 40 performs into another part, 16
  name an operation the caller's own code or model also names, so check 12 passes them whatever
  the code does (`part_edges.py` prints the count). Of the `detail::` functions its parts call, 13
  are another part's, each performed, 26 the part's own, 27 the contract layer's, exempt, and 2
  outside the slice (`biquad_row`, `svf_real_t`).
- **I18. What the model does not name.** Over the nine classes of the slice Doxygen documents,
  37 public members are not named by the model, 23 of them `chain`'s (its `stage` and
  `stage_state`, its static members and the like, which the chain page lists as the chain's own),
  and 5 classes have a base the XML does not hold (a `detail` base).
- **I19. A stage controlled by a template argument** (choice G). An abstract part for the class
  template and a refinement for each binding, `Plain` or `Controlled`, each a specialization of its
  own with the argument in place; `named` holds its stage's check by `@Holds`. The enumeration's
  literal is written by its position (`static_cast<catenae_sketch::toggle>(1)`), since the model's
  literal names are not the C++'s and the generator does not guess a spelling; a reordered
  enumeration in C++ is then not seen.
- **I20. The header costs a battery unit up to a tenth of a second.** Over forward declarations
  it includes `catenae/fwd.h` alone: on `tests/test_biquad.cpp`, `-fsyntax-only` best of five, GCC
  0.88 s as it is and 0.91 s with the header and three of its parts asserted, Clang 1.00 s and
  1.09 s; the two runs before measured 0.00 to 0.04 s for the same.
- **I21. GCC 13 lets a cast add `noexcept`.** The header first detected a member by a
  `static_cast` of `&P::name` to the pointer type the model spells. GCC 13.3.0 accepts a
  `static_cast` from a pointer to a member function without `noexcept` to one with it, which the
  standard does not allow and Clang 18 refuses; so a `@Nothrow` member that was not `noexcept`
  passed on GCC alone. The seed `rev-design-not-noexcept` (`biquad_design`'s `tail_frames` without
  its `noexcept`) found it. The header now converts implicitly, through `exactly<T>(T)`, declared
  and never defined, and both compilers refuse the seed.
- **I22. What the traits hold past their call.** By choice B, check 11 does not restate a member
  a trait requires, and the traits hold such a member by a call. 12 of the 68 seeds change one and
  pass. Eight change the model, which nothing then compares with the code but check 14's names:
  a state passed `inout` to `outputs_for` or to the junction's `latency`, or typed as a
  workspace; `frames_needed`'s count dropped; `push` taking its sink `out`; `pull` taking its
  source `in` or without its result; `serves` taking a flag for its quantum. Four change
  `handoff.h` in a way the trait's call still meets: `serves` taking an `unsigned short` and a
  `bool`, `push` with a defaulted third argument, `restart` on a `const` state, `latency` taking
  its state by value. Asserting those members' exact types too
  (`generate.py --trait-members`, 199 `static_assert`s) fails 30 members of 7 conforming parts:
  `one_to_one`'s `outputs_for` and `frames_needed` are static member templates over any state, and
  a frame-by-frame stage without latency declares `latency`, its tails and its residue `static`.
  Both forms are ones the pages allow. Open question O24 asks the maintainer which way to go.

### The second audit (I23 to I30)

The same day a short second audit read the revision through three lenses: whether each of the
eleven choices was carried out, whether each number and claim holds, and whether the prototype
refuses what it says it refuses (`docs/audits/2026-12-11-interfaces-amendment-second.md`, which
records what was done for each finding). `measured.txt` holds the run after its fixes, with 111
seeds, each run as recorded.

Corrections to the findings above:

- **I1's seed.** `orig-junction-latency-without-state` keeps the first draft's form of the
  junction's `latency`. Since audit choice B it is a recorded miss, not a catch: the trait holds
  `latency` by its call, which that form meets (I22).
- **I7.** `take-value-in` is no longer a miss. `take` is checked by its call, and since audit
  choice D a read-only call where the model writes must not compile, so `orig-take-value-in` is
  caught on both compilers.
- **I8.** Since audit choice D a `make` is checked by its exact type, `&P::make` of the type
  `expected<P, status> (*)(const Spec&)`, the spec named by the part's redefinition (I12).
- **I9.** Its counts were the first grouping's, and the families' was miscounted: in the slice,
  77 part-level edges among 22 of the contract layer's parts and 10 among 6 of the families'; in
  the whole library, 100 among the contract layer's 31 parts and 111 among the other families'
  102 (`measure.sh`, section 5).
- **I13's last sentence.** That the exact type refused the draft's `from_table` returning a count
  was seen once, when it was found, and no seed keeps it.
- **I20's last clause.** "The two runs before measured 0.00 to 0.04 s" has no recorded output and is
  withdrawn. The run recorded with the second audit (`measured.txt` at `e259081`) measured GCC 0.85
  s and 0.86 s, Clang 1.06 s and 1.10 s, and the second audit's reviewer saw Clang take 1.10 s
  without the header and 1.01 s with it: the difference is within the noise between runs.

What it found:

- **I23. The exact type accepts a member template.** Converting `&P::run` to the pointer type
  the model spells deduces a member template's arguments from that type, so a catch-all
  `template <class... A> run(A...)`, or a `make` that is a template over its spec, compiles as
  any signature the model writes (`agc::make` is such a member). The header now asserts first
  that `decltype(&P::name)` is well formed, which refuses a template and an overload set and
  accepts an inherited member; the seeds `S2-B-run-catch-all` and `S2-make-template` are caught
  on both compilers, and so is a new overload of `biquad_design::table`, which the model must then
  write `@CallForm` (`N-code-overload-added`).
- **I24. A calculation's performs were unread.** Check 12 read performs only under an action
  usage, and the generator counted a calculation usage as an operation. With `svf`'s `run` written
  `calc :>> run` and a perform of a name its code does not hold, check 12 printed fewer performs
  and passed. It reads both now (`S2-calc-run-performs-unnamed`).
- **I25. An unqualified call into another part's `detail` namespace was unseen.** Check 12
  searched `detail::f(` alone. It now searches each name another part defines in its `detail`
  namespace, unqualified, in a caller's `detail` namespace and in a file with a `using` of
  `detail`; a name the caller also defines is not searched. `R-shift-unqualified-unperformed`,
  missed before, is caught.
- **I26. Three things dropped without a word.** A port or attribute bound to a literal, an action
  with no definition, and a drafted part, `IirFixed`, left out of the parts the generator ran
  over. The generator refuses the first two (`R-port-channels-literal`,
  `R-handoff-target-literal`, `R-numbers-untyped`), unless an action is `@Unchecked` with its
  reason, as the kernels' function templates are, and lists a part with no class template.
- **I27. Check 9 read less than it said.** A message held by a part, not an interaction, was
  skipped, and `@Pinned` was read for its presence. A message outside an interaction is refused
  now (rule 8, `S2-message-in-a-part`), and each requirement it names must be one a document of
  `requirements/` holds (`R-pinned-nonexistent`). That the requirement pins this call, and that
  the order is the right one, are not read (`R-message-wrong-op-consistent`, `R-run-before-set`,
  recorded misses; O32).
- **I28. `@Nothrow` on a component's own operation was held one way.** A model that left it off a
  `noexcept` member passed. Check 11 now refuses `noexcept` where the model does not say
  `@Nothrow`, for the part's own operations alone, since a contract page that does not say
  `noexcept` leaves it to the component (`R-table-nothrow-dropped`).
- **I29. Three more calls the draft left out.** I25's search found `svf_design`'s `make` calling
  `svf_half_damping`, and `svf`'s `run` calling `low_word` and `twos_complement`, which
  `IirFixed` defines. The draft performs them now; check 12 holds a perform to the part, not the
  operation, so `make`'s is the closest operation's.
- **I30. The harness held less than it said.** A code seed was compiled and nothing else, so no
  code seed reached checks 12 or 14, and `check_model.py` never ran, so check 3 was never seeded;
  a base that failed a check went unnoticed; and the copies of `models/` and `include/` followed a
  link into the tree they were taken from, so a reviewer's linked tree was written through for
  about a quarter of an hour (restored, and `git status` clean). A code seed now changes a copied
  tree and runs every check and `check_model.py` (`R-code-cross-family-include`, caught by check
  3); the run fails if the draft fails its own checks; copies resolve links; and a change that is
  no defect is a seed recorded clean, 7 of them. The chain page's rows, exempt as a block, are
  named by `@Row`s of the chain's part, each `@Unchecked` with its reason, so three rows are
  exempt where thirteen were.

### The maintainer's answers (O24 to O32)

The maintainer accepted the second audit's nine recommendations the same day (the plan's section
13). Three of them changed the prototype, and `measured.txt` holds the run that followed:

- **O25.** Check 9 no longer refuses a junction's two sides called from one thread
  (`O25-both-sides-one-thread`, clean). Each side is still called from one thread
  (`rev-one-side-two-threads`, `R-third-thread-pulls`).
- **O26.** The order is partial. Each thread's messages must be ordered (`O26-consumer-unordered`),
  and a succession between two threads must run from a call of a junction or a mailbox to a call of
  the same one, or be implied by the others (`O26-order-without-a-value`; `N-redundant-succession`
  stays clean); `push` before `pull` stays legal (`O26-push-then-pull`, clean).
  `R-reset-while-running` orders its `reset` among the producer's calls, as the rule now asks, and
  stays a recorded miss. `HandoffThreads` no longer states that order, which the code does not
  promise. The sequence views name, under each message, the other threads' messages it follows.
- **O27.** The generator lists `span`, `expected`, `ratio_t`, `port` and `table_view` as value
  types, checked for their template parameters alone: a part with no operation, no contract's
  trait, nothing it holds and no member of its own. `handoff` and `named` have no operation of
  their own either, and are not listed: the junction's and the stage's traits hold them.

The run has 115 seeds: 86 caught as recorded, 13 of them by check 9; 9 changes that are no defect,
passing every check; 20 recorded misses; none missed. Its battery unit measured GCC 0.90 s and
1.03 s, Clang 1.12 s and 1.19 s, the widest difference yet; the plan's section 5.7 states the
cost as what these runs can see.

The other six are PR I's work or keep what the revision built, and the plan says which.

### Main merged at `4435b95` (I31 to I36)

Main was merged into the branch on 2026-12-11, bringing D61's controlled `svf`, D64's names and
ten new files. The prototype was run again over the merged headers; `measured.txt` holds that run.

- **I31. D64's names.** The draft and its seeds name what main renamed: `from_spec` for `make`
  (`FromSpec`, `RampedFromSpec`, the message `from_spec` of `RedesignAcrossThreads`), `with_chunk`
  for `with_block`, `overlay` for `inject`, a chunk or a buffer for a block. A seed keeps its name,
  since the records cite it (`B-make-unchecked` now seeds `from_spec`).
- **I32. The compile check found `svf`'s fourth template parameter.** Before the draft was
  changed, `conforms.cpp` failed on both compilers: `svf.h` declares `svf<S, Ch, Sections, Control>`
  and the generated header had declared three (GCC: "redeclared with 4 template parameters";
  Clang: "too many template parameters in template redeclaration"). The draft now writes `svf` as
  the prototype wrote `toggled` for choice G: an abstract `Svf` with `Control : SvfControl`, a
  refinement `SvfPlain` (`svf_control::none`, `Plain`, its design `svf_design`) and a refinement
  `SvfFrequency` (`svf_control::frequency`, `Controlled`, its design `svf_controlled_design`, its
  `from_spec` of a spec and a range). `SvfControlledDesign` is drafted, and `conforms.cpp` holds a
  controlled `svf` in `float` and in q31 and the controlled design. The kernel's five new
  functions (`svf_divisor`, `svf_newton`, `svf_reciprocal`, `svf_ramp_step`, `svf_a2`) are named.
  What choice G prototyped on a sketch now has the library's own case.
- **I33. Check 12 reads a header as one code.** A refinement owns no file: its specialization is
  in its general's header. `part_edges.py` now counts what a refinement declares and performs as
  its general's, so `svf.h`'s two specializations are one code to it. A call one specialization
  makes is then held by a perform in the other: dropping the controlled form's perform of
  `twos_complement`, which it calls, passes (`M-perform-dropped-from-one-refinement`, a recorded
  miss). Telling them apart needs each specialization's text, which a file-level reader does not
  have. And `surface.py` (check 13) reads the refinements' features for their general's class, but
  not the partial specialization, a compound of its own in Doxygen's index.
- **I34. One source defines two parts' functions.** `src/svf_design.cpp`, `SvfDesign`'s, defines
  four functions that `svf_controlled_design.h` declares (`svf_controlled_numbers`,
  `svf_controlled_fixed`, `svf_shelf_factor`, `svf_control_words_of`). Check 12 found the calls
  their bodies make into the controlled design's header, unperformed. The draft gives the four to
  `SvfDesign`, the part whose source they are in, and has `SvfControlledDesign.from_spec` perform
  them; the three parts form a cycle, reported and not failed. The same search showed that
  `svf_finite_number` is `svf_design.h`'s, not the kernel's: the draft had `SvfDesign` perform
  `Svf`'s, a name its own code also holds, which the name search cannot see (the limit check 12
  states). A ref part named as a calculation's parameter (`inner`, both the controlled design's
  design at rest and `from_table`'s first argument) resolved to the parameter, and OpenSysML refused
  the perform through it; the ref part is `atRest`.
- **I35. The generator contract's controlled form.** The contract layer check (14) failed on
  `generate_held`, a row of `generator.md` and a member `generator_traits.h` requires, which no
  `@Row` named. The draft gives the generators facets as the stages have: `PlainGenerator`
  (`generate`) and `ControlledGenerator` (`controls`, `generate` with each control's view,
  `generate_held`).
- **I36. Ten files no family owned.** `families.py` found them; they are placed for the maintainer
  to confirm: `with` and `made` (public since D64's merge) with the contracts, `overlay` with
  composition, `svf_controlled_design` with the recursive filters, `offset`,
  `octaves_to_frequency` and `detail/control_tables.h` with the simple stages, `oscillator`,
  `phasor` and `detail/oscillator_kernel.h` with the generators. Main brought two edges between
  families with them, both into the simple stages: the recursive filters (`svf.h` includes
  `sanitize.h`, `svf_controlled_design.h` `detail/log_domain.h`) and the generators
  (`detail/oscillator_kernel.h` includes `sanitize.h`). There is still no cycle between families.
  Check 12's reader took a variable named `made`, initialised in `svf_design.cpp`'s `detail`
  code, for a definition, and with `made` now public and called unqualified, a seed's tree that
  brought a `using` of `detail` into `ramped_biquad.h` reported it as a call into `SvfDesign`'s
  `detail` namespace; a name the contract layer defines is the layer's there too, as it already was
  for qualified calls.

The run has 116 seeds: 86 caught as recorded, 9 by check 12; 9 changes that are no defect, passing
every check; 21 recorded misses, `M-perform-dropped-from-one-refinement` the new one; none missed.
The generated header is 1,449 lines, 236 `static_assert`s over 19 parts, and `conforms.cpp`'s 27
instances cost GCC 0.47 s against 0.34 s and Clang 0.61 s against 0.42 s; with the trait-held
members asserted too it fails 32 members of 8 parts, the two `svf` refinements the new ones. The
contract layer has 85 page rows, 73 named by an `@Row`, and no failure. Plan 5.7 and its table of
measured numbers carry the run's other numbers, each with its section of `measure.sh`.
