<!-- Copyright 2026 Timothy Place -->

# Response to the audit of the amendment on interfaces and calls

2026-12-11. The audit (`2026-12-11-interfaces-amendment.md`) found 43 things in the amendment of
the plan's section 5.7, its prototype and its findings I1 to I10, seventeen of them major, and left
eleven choices, A to K, to the maintainer. The maintainer accepted all eleven as recommended the
same day. This is what was done for each finding, on the branch `claude/catenae-ca-interfaces`:
the draft (`docs/sketches/models-and-design/interfaces/models/`), the generator and the checks
beside it, `families.py`, the plan's section 5.7 and the rows that cite it, and `findings.md`,
whose I11 to I22 record what the revision found. The revision raised one question, O24, which is
the maintainer's. Nothing in `models/`, `scripts/` or the library
changed.

Every number below is printed by `docs/sketches/models-and-design/interfaces/measure.sh`, its
output kept in `measured.txt` beside it, run as the plan's section 14 says.

## The choices

| Choice | What was done |
|---|---|
| A | 5.7 is revised by B to K. The revised check runs over every drafted part (17 with a specialization, 4 listed), and `measure.sh` runs every seed the four reviewers made, carried onto the revised draft, beside the amendment's own and the revision's (`seeds.sh`, 68 in all), each through every check: 54 are caught as recorded and 14 are recorded misses, two of them not defects. The short second audit follows this response. |
| B | The contract layer names each member of the seven contract pages' tables (`stage`, `junction`, `mailbox`, `analyzer`, `generator`, `control`, and `chain` for the members a chain's part uses), each with a one-line title and an `@Row { page; member; }`, and its prose and numbers are gone. A new check, 14 (`contract_layer.py`), holds it to the pages and the traits: every row named, every `@Row` real, `@Nothrow` exactly where the row says `noexcept`, every member a trait's `static_assert` messages require named, and no digit in the model's doc text. Check 11 asserts only what the traits do not. So a member a trait requires is held by the trait's call and by its name, and 12 seeds that change one in a way the call still meets pass (I22); asserting those too fails 30 members of 7 conforming parts, so O24 asks which way to go. |
| C | M14 stands. `part_edges.py` reports edges within a family and cycles between parts and fails neither; it fails a declared dependency that reaches none of its files. The cycles are reported (`Compiler` and `Namespace`, `Svf` and `SvfDesign` in the slice; `agc_design` and `dynamics_design`, and `fft` with `src/fft_mixed.h` and `src/fft_plan.h`, in the whole library), and O18 to O20 lapse. `SvfKernel` is gone: the kernel is `Svf`'s again, its functions actions of `Svf`. |
| D | Each operation that is neither overloaded nor a template is asserted by the exact pointer to member (or to function, for `@Static`) its parameters spell, by an implicit conversion (`exactly<T>(T)`, declared and never defined), with a second assertion of the `noexcept` type where `@Nothrow` says so. A `static_cast` was tried first: GCC 13 lets it add `noexcept`, so `@Nothrow` held on Clang alone (I21). `@CallForm` lists each other one with its reason, and for those the read-only call must not compile. Each attribute or port bound to a template parameter is asserted equal to it. `make` is `&P::make` of the type `expected<P, status> (*)(const Spec&)`, the spec named by the part's redefinition. `@Static`, `@Nothrow` and `@Mutating` are metadata of the contract layer. |
| E | `#TemplateParameter` marks each; the kinds are `Format` and `Type` (`typename`), `Size` (`std::size_t`), `Word32` (`std::uint32_t`), `Int` (`int`), `Flag` (`bool`), a multiplicity a pack, an enumeration the part's own; any other refuses. The primary stays undefined, and `catenae_model::unmodeled` is the opt-out a fixture or a test's own stage writes beside its definition. `feeding` and `fed_by` are `@Unchecked` with the reason; the five `Contracts` classes that are not stages (`span`, `expected`, `ratio_t`, `port`, `table_view`) are checked for their template parameters alone. A template parameter with a value, literal or reference, is refused: a refinement binds one by redefining it (`A-s16-attribute-value-in-part`). |
| F | Each message's target is the receiver's operation (`to box.post`), so OpenSysML refuses an operation the receiver has not; `messages.py` (check 9) cross-checks `of <def>`, requires the sender to be a thread, a static operation to go to a `@TypeLevel` lifeline and only such, a part a thread holds to be called by that thread alone, each side of a junction or mailbox from one thread and the two sides from two, every message ordered by `first a then b;`, and `@Pinned`. `views.py` refuses an unordered interaction and draws the order the successions give. |
| G | Prototyped (`interfaces/models/prototype.sysml` and `toggled.h`): a class template controlled by a value, as D61 writes `svf`, is an abstract part with a refinement per binding, `Plain` or `Controlled`, each its own specialization with the argument in place; the battery's controlled fixture (`Swept`), and `named` over `svf` and over that fixture (`@Holds`), compile. The generator reads effective parameters (the def's, then each redefinition in order) and refuses a parameter a redefinition adds without `:>>`. That a controlled stage has no `run` of four arguments stays with `stage_traits`. O21 is answered by the form. |
| H | `part_edges.py` refuses a perform it cannot resolve, reads both a perform of another part's operation and one of the part's own, and requires a perform for each `detail::f(` call in a part's files to a function another part of the slice defines, calls into the contract layer exempt. It prints its limit: of 40 performs into another part, 16 name what the caller's own code or model also names, so the search cannot fail for them. |
| I | `surface.py` reads a Doxygen run whose `EXCLUDE_SYMBOLS` keeps only `detail` patterns, finds each class through `index.xml`, follows public bases, counts typedefs, static members and the header's namespace members, and counts the classes whose base is not in the XML. O22's gating stays the maintainer's. |
| J | Section 11 keeps L for SWE.2 BP1 and says what F would take: the C ABI by reference to its manifest (`capi/`, `exports.txt`), `check_failed` as an interface the integrator provides, the contract layer complete and held to its pages (now prototyped as check 14), and a BP3 row for the rationale. |
| K | The header is specializations over forward declarations and includes `catenae/fwd.h` alone. It is formatted by clang-format 18, guarded (`CATENAE_MODEL_INTERFACES_H`), clean under `check_layout.py` and clang-tidy, and has no `Part` alias. On `tests/test_biquad.cpp` it costs up to a tenth of a second (GCC 0.88 s to 0.91 s, Clang 1.00 s to 1.09 s in the recorded run; 0.00 to 0.04 s in the two before). Section 10 states the per-change cost on Linux amd64: the export's growth, 1.58 s, and the checks' own time, 1.12 s, on each run of `check_model.py`. |

## The major findings

| Finding | What was done |
|---|---|
| A1, B4 | Choice D. The exact type holds the reference, `const`, the result and static, so a seed that changes a member that is the part's own or a facet's is caught: `A-s02`, `A-s05`, `D-post-by-value`, `rev-set-design-by-value`, `B-design-of-mutating`, the three on `make`. Choice B leaves a member a trait requires to the trait, which holds it by a call: `A-s01`, `A-s03`, `A-s04`, `A-s05b` and B's and D's code seeds on `handoff`'s `push`, `restart`, `serves` and `latency` (a defaulted argument, a `const` state, a by-value state, narrower types) pass, recorded as misses. That is the one place where choices B and D pull apart; I22 measures it and O24 asks. `agc::make`'s catch-all is outside the slice; PR 4 meets it, where `&P::make` of the exact type refuses a template. |
| B2 | Choice D: `capacity_frames == Capacity`, `largest_push == Push`, `target_frames == Target`, and each port's format and channels. The seeds `B-handoff-capacity-target-swapped` and `B-biquad-ch-sections-swapped` are caught. |
| D2, B5 | `&P::make` detected with its exact type; `D-handoff-made-by-designer` is refused by the generator (`Spec` has no spelling, since `Handoff` names no spec) and `D-biquad-has-no-make` by both compilers. |
| A5 | Choice G: effective parameters, an added one refused. `A-s15-param-in-redefinition` is refused by the generator. The specification's reading of a specialized action def's parameters is avoided: the controlled `run` is `RunControlled`, its own def, not a specialization of `Run`. |
| A6, B3, D4 | Choice E. `iir_halfband`'s `Divisor` would be `Word32`; the seed `rev-kind-uint32` is caught on both compilers. Function templates are listed. |
| B1, D5 | The primary stays undefined; `unmodeled` is the opt-out. A saturating `biquad` is among `conforms.cpp`'s instances. Whether the battery drives one through `driver<Stage>` is PR I's to settle: a test of its own, or a driven instance. |
| D4 | Choice E: `@Unchecked { reason = "a function template: it has no class to specialize over"; }`, listed in the check's output and in 5.7's limits. |
| D3 | Choice H: the limit is counted and printed (16 of 40), and stated in 5.7. |
| A2 | Choice F, check 9 prototyped (`messages.py`). `A-s11-message-wrong-def` and `A-s12-message-wrong-receiver` are caught. |
| A3 | Choice F: successions, and `views.py` refuses an unordered sequence. `A-s20-set-before-take` and `rev-messages-unordered` are caught. |
| A4, C10 | Choice F: `make` goes to `biquadType`, a `@TypeLevel` lifeline; the stage is inside the audio thread. `rev-static-to-instance` and `rev-crossing-without-junction` are caught. |
| D1, B8 | Choice I; I10's reason is corrected. Over the nine classes of the slice that Doxygen documents, 37 public members are not named by the model, 23 of them the chain's, and 5 classes have a base outside the XML (I18). |
| B6, C2, D9 | Choice B; check 14. The layer now names `rate_ratio`, `max_shortfall`, `max_lead`, `exact_latency`, `max_outputs_for`, `outputs_from_rest`, `flush_residue`, `run_held`, `serves`, `clocking`, `tolerance_ppm` and the analyzer's and generator's operations. Of the page's 83 rows, 61 are named by an `@Row` and the rest deferred to the row they repeat or exempt with a reason; the traits require 54 members, each named. |
| C1 | The doc text is one line naming the member, and check 14 refuses a digit in it. It found one in `models/lifecycle.sysml` (I14), which PR I corrects. |
| C3 | Choice C. |
| C4, B10 | Choice G. `named<cutoff, svf<float, 2>>` is among `conforms.cpp`'s instances. |
| C5 | Choice J. |

## The minor findings and the notes

| Finding | What was done |
|---|---|
| A7, D10, B7 | `RampedBiquad` and `Svf` specialize `Resets`; the check runs over every drafted class. |
| A8 | Not reproduced here: the OMG pilot is not pinned (the maintainer pinned OpenSysML on 2026-12-10). PR I runs the draft through the pilot once and records what it says, since a name a perform takes from its callee may still collide. |
| A9 | Operations with a result are `calc def`s with `return`. |
| A10 | `part_edges.py` reads both forms as one call and fails one it cannot resolve; `A-s09-perform-by-qualified-name` is the same call, recorded as not a defect. |
| A11 | The lifecycle's item defs are PR I's to rename, as it moves check 9 to operations; the draft does not touch `lifecycle.sysml`. `A-s17-transition-accepts-action-def` is caught by OpenSysML, by name: `lifecycle.sysml` does not import the contract layer's `Run`. |
| A12 | A `ref part` or a composite `part` both count; `A-s18-designer-composite` is the same declaration, recorded as not a defect. |
| A13 | Only `#TemplateParameter` attributes are template parameters; `rev-template-parameter-unmarked` is caught. |
| A14, D6 | 5.7's limits list overloads, default arguments through a call, function parts and what a message passes; static is metadata now. |
| D7 | `families.py` owns every file (145, none twice, none unowned), `part_edges.py` maps `config.h`; the slice's two families have 11 parts besides their own definitions, and the counts are restated. |
| D8, C7 | Choice H: the draft now performs `biquad`'s `table` and `gain_shift`, `svf`'s kernel functions, and, found by the new rule, `ramped_biquad`'s four frame functions and `svf_design`'s `svf_finite` (I13). Calls into the contract layer are exempt and counted. |
| D11, C12, A16, B12 | 5.7 no longer says every first error names the part: a template parameter's kind or count is refused at the forward declaration, naming the class and the parameter but not the model's part. The seeds now include B's and A's weak-direction ones; "The seeds" below gives each result. `part_edges.py` reports cycles, as M14 says. |
| B9, C6 | Choice K. |
| B11 | Choice K. |
| C8 | Choice C: no `SvfKernel`. |
| C9 | Choice D: `@Nothrow` where the page says `noexcept`. Check 14 found its own rule blind to `calc def`s (I15), and the seeds found GCC's leave to add `noexcept` by a cast (I21); both fixed. |
| C11 | Section 10 states it. |
| C16 | Section 13's questions are revised: O15, O17, O21 and O23 answered and O18 to O20 lapsed by the choices, the open ones restated, and O24 added. |
| D's N1 | Timings in 5.7 are restated from the revised run, and called best of five. |
| C14, D's N2 to N6 | The counts and wording are restated (two cycles in the slice, four views, four checks, check 12 in `style.yml`); section 1, section 3's diagram and section 12's rows are amended. |
| D's N8 | Unchanged; recorded. |
| A15 | The calls view labels a dependency "uses"; the contracts are declared `abstract`. |
| C13 | Choice J: a BP3 row. 42010's clauses were not read further. |
| C15 | Not checked yet; PR I checks it before building on `-library-references`. |
| B's note | `is_detected` is `inline constexpr` now. MSVC is still not run; PR I's header compiles on the Windows leg with the battery. |

## The seeds

Each seed is a change to the draft model or to a copy of the headers (`seeds.sh`), run through
OpenSysML, the generator, the compile check on GCC and Clang, and checks 9, 12 and 14
(`measure.sh`, section 4). A seed whose name starts with A, B or D is a reviewer's, `orig-` the
amendment's own, and `rev-` the revision's. `measure.sh` fails if a seed is not caught as recorded
or a recorded miss is caught; on the recorded run, 0 were.

| Seed | Changes | Caught by |
|---|---|---|
| `orig-run-without-workspace` | the model | the compile check, both compilers |
| `A-s05-run-input-inout` | the model | the compile check, both compilers |
| `orig-format-after-channels` | the model | the compile check, both compilers |
| `B-biquad-ch-sections-swapped` | the model | the compile check, both compilers |
| `B-D-biquad-without-overflow` | the model | the compile check, both compilers |
| `B-handoff-capacity-target-swapped` | the model | the compile check, both compilers |
| `orig-handoff-without-push` | the model | OpenSysML |
| `rev-template-parameter-unmarked` | the model | the compile check, both compilers |
| `rev-kind-uint32` | the model | the compile check, both compilers |
| `orig-set-design-const` | the model | the compile check, both compilers |
| `B-design-of-mutating` | the model | the compile check, both compilers |
| `B-make-unchecked` | the model | the compile check, both compilers |
| `rev-make-not-static` | the model | the compile check, both compilers |
| `D-handoff-made-by-designer` | the model | the generator's refusal |
| `D-resets` | the model | the compile check, both compilers |
| `orig-take-value-in` | the model | the compile check, both compilers |
| `rev-design-noexcept` | the model | check 14 |
| `rev-design-latency-retyped` | the model | the compile check, both compilers |
| `rev-port-format-wrong` | the model | the compile check, both compilers |
| `rev-controlled-plain` | the model | the compile check, both compilers |
| `rev-toggled-literal` | the model | the compile check, both compilers |
| `rev-holds-wrong` | the model | the compile check, both compilers |
| `A-s06-redefine-misspelled` | the model | OpenSysML |
| `A-s07-redefine-without-redefines` | the model | OpenSysML |
| `A-s07b-redefine-retyped` | the model | the generator's refusal |
| `A-s15-param-in-redefinition` | the model | the generator's refusal |
| `A-s19-param-direction-redefined` | the model | OpenSysML |
| `A-s14-specialized-run` | the model | OpenSysML |
| `A-s01-outputs-for-st-inout` | the model | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `D-outputs-for-st-workspace` | the model | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `D-frames-needed-k-dropped` | the model | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `A-s02-set-design-design-inout` | the model | the compile check, both compilers |
| `A-s03-B-junction-latency-st-inout` | the model | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `A-s04-B-push-sink-out` | the model | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `A-s05b-pull-source-in` | the model | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `orig-pull-without-real` | the model | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `B-serves-quantum-boolean` | the model | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `rev-row-misnamed` | the model | check 14 |
| `rev-row-dropped` | the model | check 14 |
| `rev-nothrow-dropped` | the model | check 14 |
| `rev-number-in-doc` | the model | check 14 |
| `A-s11-message-wrong-def` | the model | check 9 |
| `A-s12-message-wrong-receiver` | the model | check 9 |
| `A-s20-set-before-take` | the model | check 9 |
| `rev-messages-unordered` | the model | check 9 |
| `rev-crossing-without-junction` | the model | check 9 |
| `rev-static-to-instance` | the model | check 9 |
| `rev-one-side-two-threads` | the model | check 9 |
| `A-s13-message-tail-ambiguous` | the model | OpenSysML |
| `orig-svf-performs-what-it-does-not-call` | the model | check 12 |
| `A-s08-perform-missing-action` | the model | OpenSysML |
| `A-s09-perform-by-qualified-name` | the model | recorded miss: not a defect; a perform by its qualified name is the same call (finding A10, fixed) |
| `A-s10-perform-wrong-ref-part` | the model | OpenSysML |
| `rev-detail-call-unperformed` | the model | check 12 |
| `rev-own-perform-unnamed` | the model | check 12 |
| `A-s18-designer-composite` | the model | recorded miss: not a defect; a composite part declares what it holds as a ref part does (finding A12) |
| `rev-declared-not-reached` | the model | check 12 |
| `A-s16-attribute-value-in-part` | the model | the generator's refusal |
| `A-s17-transition-accepts-action-def` | the model | OpenSysML |
| `D-biquad-has-no-make` | the headers | the compile check, both compilers |
| `D-serves-ushort-and-bool` | the headers | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `D-push-extra-defaulted` | the headers | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `D-restart-const-state` | the headers | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `D-latency-state-by-value` | the headers | recorded miss: a member a trait requires, held by its call (I22, O24) |
| `D-post-by-value` | the headers | the compile check, both compilers |
| `B-biquad-ch-is-uint32` | the headers | the compile check, both compilers |
| `rev-design-not-noexcept` | the headers | the compile check, both compilers |
| `rev-set-design-by-value` | the headers | the compile check, both compilers |


## Corrected by the second audit

The second audit (`2026-12-11-interfaces-amendment-second.md`) found these statements above
wrong or short. They stand as they were written, and this is what holds:

| Statement | What holds |
|---|---|
| A: "every drafted part (17 with a specialization, 4 listed)" | `IirFixed`, drafted, was not among the parts the generator ran over; it is now, listed as a part with no class template. The 4 counted parts listed, against section 14's 7 entries; the run now lists 27 entries over 9 parts |
| A: "`measure.sh` runs every seed the four reviewers made" | B's catch-all `run` was not among them, nor the first draft's `junction-latency-without-state`; both are now (`S2-B-run-catch-all`, `orig-junction-latency-without-state`). The first draft's `ramped-biquad-undeclared` is dropped: it seeded an include left undeclared within a family, which audit choice C made free. The run now has 111 seeds |
| B: "`chain` for the members a chain's part uses" | The chain page's rows were exempt as a block. Each is now named by an `@Row` on the chain's part, `@Unchecked` with its reason where it is no member check 11 can assert, and three rows are exempt |
| B: "Of the page's 83 rows, 61 are named by an `@Row` and the rest deferred or exempt" | 61 counted the model's distinct `@Row`s, some of which also repeat another page's row. Check 14 now classifies each row once: 71 named, 9 repeating another page's row, 3 exempt |
| B, I11: "Check 11 asserts only what the traits do not" | A facet's members are asserted by their exact type, though `stage_traits` requires `run`, `run_held` and `reset` too; a member of the contract's own definition is left to the trait. Section 5.7 states this line, and O24 is reframed on it |
| K: "0.00 to 0.04 s in the two before" | Not recorded, and withdrawn. The difference on a battery unit is within the noise between runs |
| K: the per-change cost, "the export's growth, 1.58 s, and the checks' own time, 1.12 s" | The validation's growth, 0.07 s, was left out, and check 13's Doxygen run and the views are not measured (O30). The checks now take 1.37 s |
| A1, B4: "`agc::make`'s catch-all ... PR 4 meets it, where `&P::make` of the exact type refuses a template" | It did not: the conversion deduces a member template's arguments from the target type, so a template `make` or a catch-all `run` passed (I23). The header now asserts that `&P::name` names one function first, and PR 4 writes `agc`'s `make` `@CallForm` with its reason |
| A1, B4: "B's and D's code seeds on `handoff`'s ..." | The four are D's. B's `serves` seed changes the model |
| A14, D6: "5.7's limits list ... what a message passes" | They did not. They do now: what check 9 does not read of a message's requirement and order, and `reset` with no side. The interfaces view marks an operation checked by its call «by its call» |
| A8, C15, B1, D5, E: "PR I does each" | PR I's row in the plan's section 9 did not carry them. It does now, and PR 4's row carries `agc`'s `make` and the call check for `feeding` and `fed_by` |
| C11: Linux amd64 | Section 10 now says that the header is written again only where OpenSysML is pinned, Linux amd64 |
