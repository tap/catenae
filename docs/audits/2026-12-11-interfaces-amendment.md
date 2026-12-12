<!-- Copyright 2026 Timothy Place -->

# Audit of the amendment on interfaces and calls

2026-12-11. The maintainer asked whether the architecture model should not define the APIs, how
the components call each other and what they pass. The answer was an amendment to the plan for
the model and the design notebooks (`docs/sketches/models-and-design/plan.md`, section 5.7 and the
rows marked with it), the findings I1 to I10 of its prototype (`findings.md`) and the prototype
itself (`docs/sketches/models-and-design/interfaces/`), all at `5318ba3`. The maintainer asked for
this audit before reading it. Four independent reviewers each read it through one lens:
- A, SysML v2 and OpenSysML, and the views;
- B, the C++ the check generates, the harness it would hang from, and the other direction;
- C, what the amendment is worth, and its agreement with the repository's rules and the rest of
  the plan;
- D, every factual claim against the repository and the recorded output.

Each was told that the amendment's author wrote the brief and that the author's agreement with it
proved nothing, and each had to verify a claim before reporting it, by a command, a program of its own,
or a primary source with its URL. Their programs and clones were under the session's scratch
directory and do not survive it. The lead, who wrote the amendment, then ran again what stands
behind each major finding: `docs/sketches/models-and-design/interfaces/audit_checks.sh`, over the
draft and the code at `5318ba3`, and a line quoted below as *lead:* is its output under the
finding's name. Every finding it checks holds.

Sources beyond the repository:
- OMG, *Systems Modeling Language (SysML) Version 2*, from the pilot implementation's release
  repository, `doc/2a-OMG_Systems_Modeling_Language.pdf` at `15e8a46`
  (https://github.com/Systems-Modeling/SysML-v2-Release/tree/master/doc), clause numbers as in
  2.0, read by A;
- VDA QMC, *Automotive SPICE PAM 4.0*
  (https://vda-qmc.de/wp-content/uploads/2023/12/Automotive-SPICE-PAM-v40.pdf), read by C and
  quoted below from its text;
- ISO/IEC/IEEE 42010:2022, its preview only, read by C for its definitions and clause headings.

No library code changes in the amendment, so no finding is a defect of the library. Every
finding is about the amendment, its draft or its prototype.

## Result

43 findings after merging duplicates (the four reports held 64).

**What stands.** The prototype reproduces: every line of `measured.txt` but the timings, three
times over for D and once each for the others, and the views byte for byte. OpenSysML accepts the
draft under `-strict`, its operations are in forms the specification gives (`action def`s with
directed parameters, `perform` of a feature chain as a call, `@Mutating` as metadata of the def),
and its export carries every fact the scripts read. The generated header compiles clean under the
repository's warning sets at C++17, 20 and 23 on GCC 13, Clang 18 and the M33's GCC. Every
signature the draft states for `biquad`, `handoff` and `mailbox` matches the headers. I1 to I6
are real. The amendment answers the maintainer's question in kind, and nothing in the pilot holds
a part's template parameters today.

**What does not stand.** Four things.
- **Check 11 is weaker than its words.** It asks only whether a call compiles, so a parameter the
  model says is written but the code reads passes, as does a parameter the code takes by value,
  one more defaulted argument, two template parameters of one kind swapped, and a static member
  drawn as an instance one. `make` is not checked at all. A parameter stated on a component's
  redefinition is ignored. Its kinds cannot spell an unsigned 32-bit count, an `int` or a pack,
  and it cannot spell a function template, so `feeding` and `fed_by` are outside it. And the
  primary template the plan proposes for fixtures turns each mismatch the prototype refuses into a
  silent pass.
- **Checks 12, 9 and 13 do not do what they say.** Five of the slice's 19 calls can never fail,
  since a stage delegating to its design names the callee in its own declaration. No check reads a
  message: one typed by the wrong action def, to a part without that operation, passes everything;
  the interactions state no order, so the views invent one; and the showcase view draws the control
  thread calling into the stage the audio thread runs. Check 13 cannot see the stage contract's
  members, because `docs/Doxyfile` excludes them by name, and I10's explanation of why is wrong.
- **The contract layer is a fourth copy with no home.** A contract's members are stated on its
  page, enforced by its traits, and would be stated again in the model. The draft already
  disagrees with the pages and the traits, nothing would notice, and by B's count 53 of the check's
  68 asserts restate the traits. Its `doc` text copies the pages and four comments carry numbers, against
  PLAN.md 11.2's rule 1. The contract form contradicts D61 for a stage with a control.
- **The plan reverses a choice and over-claims a rating.** Check 3 within a family was decided
  free on 2026-12-10 (M14); 5.7 makes it a rule between parts without naming M14, and the three
  cycles and O18 to O20 exist only because of that. Section 11's "F with 5.7" for SWE.2 BP1 leaves
  out the external interfaces BP1 names.

The cost claim, +0.02 to 0.05 s over three headers, is true of three headers and not of the
proposed form: one generated header including every modelled part would add up to 2.6 s to each
of the battery's 50 harness translation units under Clang, an avoidable cost. The draft has two
errors beyond I1 and I2, found as soon as the check was run beyond the three parts it was run on.

| Severity | Count | Meaning |
|---|---:|---|
| major | 17 | a claim that does not hold, a check that does not do what the amendment says, or a conflict with a settled decision or rule |
| minor | 18 | a real point with a small fix or a narrow reach |
| note | 8 | wording, or recorded so the record is whole |

Merged: A1 with B4; A4 with C10; A6 with B3 and part of D4; B1 with D5; D1 with B8; D2 with B5;
B6 with C2 and D9; C4 with B10; A7 with D10 and B7; D8 with C7; D11 with C12, A16's first part
and B12's last; B9 with C6; C9 with D's N7; C14 with D's N2 to N6. None of the maintainer's
earlier choices is shown wrong; one is reversed without the maintainer's word (C3). Eleven choices
are left to the maintainer, each with a recommendation: the last section, A to K.

## The major findings

### Check 11, the interfaces

**A1, B4. Check 11 holds a call's form one way only.** 5.4 check 11; 5.7, "An `inout` is a
reference, an `in` item a `const` reference; a `@Mutating` operation is called on `P&`". The check
asks whether a call compiles. A mutable lvalue binds to a `const` reference, to a value and to a
`span<const T>`, so a model that says a parameter is written where the code reads it passes; A
seeded five such (`OutputsFor`'s state, `SetDesign`'s design, the junction's latency's state,
`Push`'s sink, `Run`'s input) and only the sixth, `out` turned `in`, was caught. From the code's
side B seeded seven changes the contract does not allow, all passing on both compilers, among
them a parameter by value, one more defaulted argument, `restart` on a `const` state and `run` as
a catch-all template; and `agc::make` is such a catch-all in the library today
(`agc.h:446-452`), so an unevaluated call accepts `make(int)`. A const member is callable on `P&`,
so `@Mutating` does not refuse a const one either.
*lead (A1):* `SetDesign's design made inout validates and compiles on both (biquad::set_design
takes const design_type&)`. *lead (B4):* `biquad's set_design taking its design by value and an
extra defaulted int compiles on both`. B's `b_exact_signature.cpp` compares the exact
pointer-to-member type instead, which holds parameter types, `const`, `noexcept`, static and the
result at once, and compiles for `biquad`'s `run`, `set_design` and `latency` and `handoff`'s
static `serves`, `restart` and `latency`; A's `generate_dir.py` adds the negative assertion that
an `inout` or `out` argument passed read-only must not compile, and catches all five of its seeds.

**B2. Two template parameters of one kind can be swapped.** 5.4 check 11, "in their order and of
their kinds". The specialization never uses a parameter's name, so order is checked only between
parameters of different kinds. *lead (B2):* `Handoff's Capacity and Target swapped
(conforms<catenae::handoff<S, Ch, Target, Capacity, Push>>) compiles on both`. Where a parameter
surfaces as a member it can be bound: `capacity_frames == Capacity`, `target_frames == Target`,
`largest_push == Push` (`handoff.h:85-87`), `input_port` and `design_type` for `biquad`.

**D2, B5. "`make` is checked by its name alone" checks nothing.** 5.7, I8, O15, section 12's risk
row. For an operation one of whose parameters has no C++ spelling, `generate.py` writes a comment
and moves on (lines 184-188). Five operations of the slice are unchecked so (`Biquad::make`,
`BiquadDesign::make` and `from_table`, `Svf::make`, `SvfDesign::make`), and with them the
messages `make` and `design` of `RedesignAcrossThreads`. *lead (D2):* `Handoff given
MadeByDesigner (handoff.h has no make) compiles on both; the header holds: 2 lines naming make,
all comments`. B's `biquad-has-no-make`, `make` renamed in `biquad.h`, compiles too. A detection
of `&P::make` (that it exists, is static and `noexcept`, and returns `expected<P, status>`)
compiles for `biquad` on both (D's `name_check.cpp`, B's `b_make_by_name.cpp`).

**A5. A parameter stated on a component's redefinition is ignored, and the specification reads
O21's form otherwise.** 5.7 item 1; O21. `generate.py` reads only the action def's own
parameters. *lead (A5):* `a sixth parameter on Biquad's run redefinition validates and compiles
on both`. By the specification, 7.17.2, "each of the owned parameters of the specialized action
definition must redefine, in order, the parameter at the position of each of the general action
definitions"; the OMG pilot 0.64.0 reads `action def RunControlled :> Run { in control : Frames; }`
as `control` redefining `st`, where OpenSysML exports it as a sixth parameter, and neither tool
reports the change of direction. O21's facet, "one `in` parameter per control port, after
`output`", written as a specialization of `Run`, means to the specification that the control
replaces the state.

**A6, B3, and part of D4. The kinds do not cover the library, and the compilers disagree on one.**
5.7 item 2, "a format, a count, or an enumeration". The library has `std::uint32_t Divisor`
(`iir_halfband.h`, `iir_thirdband.h`), `int Bits` (`dither.h:52`), `bool` and packs (`chain`,
`planar_section`, `control_list`). `generate.py` spells `Natural` as `std::size_t`, `Integer` and
`Boolean` as `typename`, and `Stages[1..*]` as one `typename`, so a chain of two stages falls to
the primary. A class that is not a template (`ratio`) and function templates (`feeding`, `fed_by`)
produce C++ that does not compile. *lead (A6):* `a std::size_t specialization of a std::uint32_t
parameter does not match under g++ (clang++: it matches)`, with `iir_halfband.h:57: template
<typename Profile, std::uint32_t Divisor, iir_phase Phase>` and `dither.h:52: template <typename S,
std::size_t Ch, int Bits>`. So on GCC and the Arm legs the prototype's check of `iir_halfband`
fails falsely (B, over `iir_down2<float, 2>`, which the battery drives), and under the plan's
primary it is skipped. *lead (D4):* `the check generated for Feeding and FedBy
(conforms<catenae::feeding<>> conforms<catenae::fed_by<MaxRequest>>) compiles on neither`; the
draft also lists only `MaxRequest` of `fed_by`'s `<Junction, Chain, MaxRequest>`.

**B1, D5. The primary template the plan proposes lets a mismatch through.** 5.7, "a fixture … would
meet a primary template that states nothing"; O14. The prototype's primary is left undefined
(`generate.py`: "naming it does not compile"), which is what refuses a part whose specialization
misses. The plan's primary would pass it. *lead (D5):* `Biquad without Overflow, under a primary
template that states nothing, passes biquad<q31, 2, 1, saturates> on both`. B found that the
battery drives no saturating biquad through `driver<Stage>` (`test_biquad.cpp`,
`test_biquad_fixed.cpp` and both ramped tests each print "no saturating biquad driven" under a
probe primary), so even the undefined primary catches a dropped `Overflow` only through
`conforms.cpp`'s hand-picked instance.

**D4. A function part has no form in check 11.** 5.7, "For each part with a public header it is a
partial specialization … over the part's class template"; section 9, PR I. `feeding` and `fed_by`
are function templates (`feeding.h:71`, `fed_by.h:202`), public parts of the slice, and 5.7 states
no limit for them. Their `Feed` and `FedFrom` take two states, the junction's and the chain's,
which the item table spells alike. *lead:* as under A6 above.

### Checks 12, 9 and 13

**D3. A delegation to a callee of the caller's own name always passes check 12.** 5.7 check 12;
section 14, "19 calls held". The caller's own member, which check 11 requires, puts the callee's
name in the caller's file, so `Biquad`'s `make`, `latency`, `tail_frames` and
`practical_tail_frames` and `Svf`'s `make` can never fail: 5 of 19, and the common form of a stage
delegating to its design. 5.7's stated limit, "a name used by another function of the same file
passes", does not cover it. *lead (D3):* with `biquad.h`'s latency and tails returning constants,
`ok: RecursiveFilters::Biquad.latency performs RecursiveFilters::BiquadDesign.latency: named in
its code, directly`, and the same for both tails.

**A2. No check reads a message, and the form cannot name the operation.** 5.4 check 9 amended;
5.6; 5.7, "Check 9 by operation". No part of the prototype implements the amended check 9, and
`views.py` falls back to the def's name. *lead (A2):* `a message take of Push to the mailbox
(which has no push) validates, compiles, and the count passes`. `Biquad` has two operations of
`Tail`; a message `of Tail` is drawn as `tail_frames` by first match. By 7.16.2 a message's payload
is what is transferred: `of Make` says a `Make` performance is transferred, not that the
receiver's `make` is called. A form the specification gives, the target event the receiver's
operation (`message set of SetDesign from audio.sendsSet to stage.set_design`), validates on
OpenSysML, fails with `unresolved member: set_design` sent to the mailbox, names which of two
operations, and is in the export.

**A3. The interactions state no order, and the sequence views invent one.** 5.6; `threads.sysml`.
Every message runs between whole lifetimes, and no succession is declared, so nothing orders them;
`views.py` draws them in the order of the export, which a reader of a sequence diagram takes for
time. A's seed moving `take` after `set` validates, passes and redraws the view in the new order.
*lead (A3):* `RedesignAcrossThreads has 0 successions among its six messages`. The specification
orders by events and successions (7.25.2, 7.17.4). OpenSysML 0.13.0 exports `then message`
wrongly, every succession sourced at the last part; `first make then post;` and `then event
occurrence` on a lifeline export correctly.

**A4, C10. The showcase view puts two threads on one stage, and nothing states static.**
`RedesignAcrossThreads`: `message make of Make from control to stage` and `message run of Run from
audio to stage` share the lifeline `stage : Biquad`, so the model says the control thread calls
into the stage the audio thread runs, which D19 and D44 forbid. It is harmless in C++ only because
`make` is static, which the model cannot say and the check cannot test. *lead (A4):* `the form
std::declval<const P&>().make(...) compiles for a static make and for a member one, on both`, with
`biquad.h:108: static expected<biquad, status> make(...)` and `threads.sysml:55` and `:70` as
quoted. `from_table` and `serves` are static too and drawn as instance operations. The model also
does not say which thread a part belongs to, so check 9 cannot hold the rule.

**D1, B8. Check 13 cannot see the stage contract's members, and I10's reason is wrong.** 5.4
check 13; 5.7; I10; O22. `docs/Doxyfile`'s `EXCLUDE_SYMBOLS` lists sixteen of the contract's
member names (PLAN.md 11.2 rule 2: documented once, on the contract's page), so the XML check 13
reads holds none of them in any class. `biquad` declares and documents its own `tail_frames`,
`practical_tail_frames` and `flush_residue` (`biquad.h:148-161`); `one_to_one` has no
`tail_frames`. *lead (D1):* as configured, `RecursiveFilters::Biquad (catenae::biquad): 5
documented public members, 0 the model does not name`; with only the `detail` patterns, `11
documented public members, 1 the model does not name: function flush_residue`, and `handoff`'s
`rate_ratio` joins its three. B adds that `surface.py` skips typedefs and the header's namespace
members (the `butterworth` alias), shows 0 members for `named` (a `detail` base), and fails on a
class with an underscore in its name, whose XML Doxygen writes with a doubled one.

### The contract layer and the repository's rules

**B6, C2, D9. The model's contract layer is a fourth copy, with no home named, and it already
diverges.** 5.7 item 1; checks 11 and 13; I10; O12. After 5.7 a contract's members are stated in
PLAN.md 3.2, on the contract's page (`stage.md`:10, "documented here, once, and nowhere else"), in
the traits that enforce them, and in the model. 5.7 names no home and nothing holds the model to
either. The draft's `Stage` lacks `rate_ratio`, `max_shortfall`, `max_lead`, `exact_latency`,
`max_outputs_for`, `outputs_from_rest`, `flush_residue` and `run_held`; its `Junction` lacks
`serves`, `clocking`, `rate_ratio` and `tolerance_ppm`; `Analyzer` and `Generator` have no
operations. `serves` is the junction contract's (`junction.md`; `junction_traits.h:150-152`
requires it of every junction), not `handoff`'s "one operation of its own", and so is `clocking`,
which I10 reports as `handoff`'s. B counts 53 of the 68 generated asserts as members
`stage_traits` or `junction_traits` already assert, mostly more strictly, and `driver<Stage>`
already instantiates `stage_traits<Stage>`. *lead (B6):* `biquad without flush_residue: the
generated check compiles on both, and stage_traits refuses it on both`, with `stage_traits: a
stage declares float flush_residue() const`. The lead did not recount the 53.

**C1. The draft puts a contract page's text and numbers in the model.** 5.7's sketch; 5.1's
second row. PLAN.md 11.2 rule 1: "The architecture model holds identifiers and structure, never a
requirement's text or a number"; rule 2: the contract's members "documented once, on the stage
contract's page"; choice 6, "No equations and no numbers"; D63 as proposed. Each `action def`'s
`doc` restates its page (`Run`'s is `stage.md`:34 word for word), and four comments carry numbers
("Q2.30 rows", "a gain shift of 0 to 3", "each field one atomic 32-bit word", "32- and 64-bit
states"), the second a requirement's THEN (`biquad_design.sdoc`:135). *lead (C1):* `4 lines of the
draft carry a Q format, a width or a range, and 0 of models/`. `check_model.py` has no check that
would refuse them. The pilot's `models/` carries `doc` text describing structure, which the rule
allows.

**C3. 5.7 reverses the maintainer's choice on check 3 within a family without naming it.** 5.4
check 3 amended; 5.7, "Check 3 at the level of parts"; PR I and PR 4. `findings.md`'s Decided,
2026-12-10: "Check 3 within a package (M14): free within a family, as implemented". 5.7 makes an
include between two parts of a family need a declared relation and fails a cycle between parts,
and no open question asks to reverse M14. The cycles I3, I5 and I6, O18 to O20 and PR 4's "three
cycles to resolve" all follow from the reversal. *lead (C3):* `findings.md records M14 decided free
within a family; the plan names M14 0 times`.

**C4, B10. The contract's one `run` contradicts D61, and a fixed facet cannot state an operation
that depends on a template argument.** 5.7's sketch (`Stage { action run : Run; }`), the draft's
`Chain { action process : Process; }`, O13, O21. CAT-STAGE-020: a stage with controls declares
`run` with each control after `out`, beside `run_held`, "and no `run` of four arguments"; chain.md
says the same of `process`. *lead (C4):* `the contract's run : Run does not compile on the
battery's controlled fixture and does on one without, on both`. D61 makes the first controlled
stage `svf<S, Ch, Sections, svf_control::frequency>`, `svf_control::none` the default: one class
template, controlled or not by a value, which one partial specialization covers, so a part that
specializes O21's `Controlled` fails at `none` and one that does not fails at `frequency`. And
`named`, in the slice, takes its held stage's controls: for `named<cutoff, swept<2>>`, which
`test_control.cpp:189` builds and `stage_traits` accepts, the generated check refuses on both
compilers (B). `chain`, `steady`, `parallel` and `planar_section` are the same.

**C5. Section 11's "F with 5.7" for SWE.2 BP1 is not supported.** The PAM, SWE.2.BP1: "Specify
and document the static aspects of the software architecture with respect to the functional and
non-functional software requirements, including external interfaces and a defined set of software
components with their interfaces and relationships." Its work product 04-04 lists "Programming
language call; APIs; Specifications of SW libraries; … Callback functions, 'hooks'" and "a
justifying rationale for the chosen architecture". 5.7 never mentions the C ABI (`capi/`,
`exports.txt`) or `check_failed`, which the integrator defines (`check.h`:70-75), a hook. *lead
(C5):* `5.7 mentions external interfaces, the C ABI or the handler 0 times`. The contract layer is
incomplete (B6), and the row says the calls are compiled where check 12 searches for a name. 04-04
admits class definitions, so "F would need each part's interface stated in the model" is the
plan's reading, not the PAM's.

## The minor findings

| Finding | Where | What |
|---|---|---|
| A7, D10, B7 | 5.7, "two errors in the draft"; I1, I2 | Run over the slice's other drafted classes, check 11 refuses `RampedBiquad` and `Svf`, each drafted `:> RestsAtZero` while it writes `reset` (`ramped_biquad.h:211`, `svf.h:128`). *lead (D10):* `RecursiveFilters::RampedBiquad: no static member rests_at_zero`, and the same for `Svf`. Four errors in the draft, two found only when the check ran beyond three parts; it was never run over every drafted class. |
| A8 | 5.3, 5.7; criterion 1 | The OMG pilot 0.64.0 warns on the draft, `Duplicate of inherited member name 'latency' from LatencyOf`: by the specification a perform takes its callee's name, which collides with `LatencyOf`'s result parameter. OpenSysML misses it. 5.7's form was validated on one candidate where 5.3 validated on both. |
| A9 | 5.7 | "The one out parameter that is not frames is what the member returns" is a convention in a comment; `calc def … return` (7.19.2) states a result, and OpenSysML exports it as `ReturnParameterMembership`. |
| A10 | check 12; calls view | A perform not written as a two-element chain (`perform BiquadKernel::biquad_cascade_block;`) validates on OpenSysML and is silently dropped by `part_edges.py` and the view. |
| A11 | 5.4 checks 3 and 9 | Today's `check_model.py` fails the draft 16 times: 10 of check 9 (expected) and 6 of check 3, which reads part-level dependencies as package self-loops. The lifecycle keeps item defs `Reset`, `SetDesign`, `Process`, `Flush` beside the contract's action defs of the same names. |
| A12 | 5.7, check 3 at parts | Only a `ref part` counts as declared, where `biquad` holds its design by value (a composite `part` in SysML) and a kernel has no instance. |
| A13 | `generate.py` | Every owned attribute is taken for a template parameter, so `attribute :>> rests_at_zero = true;` becomes a fifth one. |
| A14, D6 | 5.7, "What it cannot see" | Not listed: overloads (`chain::process` has 14; a call passes if one matches), default arguments (`from_table`'s `gain_shift`), static, function parts, what a call passes (the specification can state it, 7.17.6, and OpenSysML exports it), what value flows between messages, and every `one_to_one` stage's `outputs_for` and `frames_needed`, member templates whose state parameter is not checked (D's seed `outputs-for-st-workspace` passes). The interfaces view draws by-name operations as checked signatures. |
| D7 | I9; sections 10 and 14 | `families.py` leaves `unit.h`, `src/fft_mixed.cpp` and `src/fft_mixed.h` unowned and exits 1, `part_edges.py` drops them silently and drops `config.h`; with every file assigned, 133 parts and 211 edges, three cycles (`fft`, `src/fft_mixed.h` and `src/fft_plan.h` one). The slice's families have 12 parts, not 7: all 11 edges are among `RecursiveFilters`' 8, and the "7" counts parts with an outgoing edge where the "22" counts every part. PR 4's 106 includes the 13 the slice covers. |
| D8, C7 | O12; check 12; section 11 | The draft leaves out calls O12's rule states: `svf.h`'s six other kernel functions, `ramped_biquad.h`'s two block kernels, `biquad.h`'s `m_design.table()`, `gain_shift()` and `flush_residue()`, and calls into the contract layer (`detail::made`, `check_audit`, `flush_to_zero_as_stated`), which O17 exempts for includes only. No check notices; "19 calls held" and the calls view are a subset. |
| D11, C12, A16, B12 | 5.7, "What it catches"; `findings.md` | Not every first error names the part and the operation or parameter: Clang's for format-after-channels ("template argument for template type parameter must be a type") and GCC's for handoff-without-push ("wrong number of template arguments (4, should be 5)") name neither. |
| B9, C6 | 5.7, "What it costs"; O14 | The measure is of three headers. One generated header includes every modelled part's; `harness.h`, included by 50 battery translation units, includes five today. On `test_biquad.cpp` with the warning sets, `-fsyntax-only`: GCC 1.21 s as is, 1.66 s with `catenae/catenae.h`; Clang 1.40 s and 4.04 s (`window.h` and `fft.h` about 2.5 s). Specializations over forward declarations compile on both and avoid it. |
| B11 | 5.7, "committed and checked as its generator's output" | At `tests/support/catenae_model/interfaces.h` the generated header fails clang-format (332 warnings), `check_layout.py` (the banner), `check_guards.py` and clang-tidy (the alias `Part`). |
| B12 | `measured.txt` section 3 | The seeds come from the check's strong directions: the kind swap is caught because the neighbours differ in kind, the missing `Push` because it has no default. Of B's own eight model seeds seven pass, and of its seven code seeds all pass. |
| C8 | I3, O18 | `SvfKernel` makes a part of what `design/svf.md` declares as units CAT-SVF-U01 to U05, the same five operations, stated twice. If `SvfDesign` owns the kernel there is no cycle and no new part; and with M14 kept (C3) the question lapses. |
| C9 | 5.4 check 11 | `noexcept` is asserted on every operation, though `junction.md` and `stage_traits` do not require it of `report`, `latency`, the tails, `outputs_for` or `frames_needed`, and D12 asks it of processing. A junction meeting its contract would fail. |
| C11 | section 10 | The upkeep is not stated: the header is generated from OpenSysML's export, pinned for linux-amd64 alone, and compiled on every leg, so a change to a stated operation fails the battery everywhere until the model is edited and the header regenerated on Linux. 33 of the 414 commits since 2026-12-01 changed a `noexcept` signature line in a public header (C's `git log -G`). |
| C16 | section 13 | Questions missing before PR I: reversing M14 (C3), the home of a contract's members and prose in an action def (C1, B6), operations that depend on a template argument (C4), the header's form and its primary (B1, B9), calls into the contract layer (D8), the external interfaces (C5), `noexcept` (C9). O18 to O20 exist only by C3, and O21's recommendation has no evidence (C4). |

## The notes

| Finding | What |
|---|---|
| D's N1 | Timings stable within noise: interleaved over 20 rounds, the check's own cost is 0.020 to 0.030 s median on both compilers, not the 0.05 "0.36 against 0.31" suggests; export sizes identical every run. |
| C14, D's N2 to N6 | Consistency: "three cycles" names four (I3, I5, I6's two); "three views" against four SVGs; `findings.md` says two checks were prototyped, the plan three; PR I's "Checks 11 and 12 gate the slice on every leg", where check 12 runs in `style.yml`; "about a thousand lines more" is 950 to 1,600 at the slice's rate; section 1, section 3's trace diagram and section 12's fallback row are not amended. |
| D's N8 | `part_edges.py` and `check_model.py` read quoted includes only; no file today includes otherwise, so nothing is lost now. |
| A15 | The calls view labels a dependency "includes" where the draft calls it "a type, a constant" and three are reached only through `biquad.h`; the contracts are drawn abstract and not declared so, which OpenSysML accepts. |
| A16 | `part_edges.py` prints a cycle between parts and exits 0, where 5.4 says it fails. |
| C13 | SWE.2.BP3 asks for a rationale and 04-04 for "a justifying rationale"; the earlier audit's finding 15 (BP3 and BP5) has no row yet. 42010:2022's viewpoint frames concerns (3.8); its clauses 6.9.1 and 6.10 were read as headings only. |
| C15 | PR I builds the generator on the command line's export (`-library-references`) before PR 4 moves the reader to OpenSysML's Python client (decided 2026-12-10); whether the client gives the side table was not checked. |
| B's note | MSVC was not run. The generated detector passes member alias templates as template template arguments and uses non-inline `constexpr` variable templates, where `detail/detect.h`, which MSVC compiles today, does neither. |

## What held

Of the prototype: `measure.sh` reproduces `measured.txt` but its timings, and the views byte for
byte; 16 seeded runs with 0 missed, each caught for the reason it gives; the export sizes, the
line counts (145 to 331, 113 to 257, 80 to 129, 55 to 74), 12.25 and 18 lines a part, the 186
lines of the contract layer and the 68 asserts over three parts. Of the draft: it validates under
`-strict`; directed features are parameters (7.17.2); `perform` in an action is a referential call
(7.17.6) and may name a feature chain; `@Mutating` in the def's body annotates the def; OpenSysML
catches a misspelled redefinition, a missing `:>>`, a retyped one, a perform of a missing action
and one on the wrong part; template parameters as attributes keep their order in the export; and
every signature stated for `biquad`, `handoff` and `mailbox` (template parameters, directions,
results, `const` or `@Mutating`, `noexcept`) matches `biquad.h:71-161`, `handoff.h:65-203` and
`mailbox.h:45-89`. Of the check: it compiles clean under `tools/warnings/` with `-Werror
-fno-exceptions -fno-rtti` at C++17, 20 and 23 on GCC 13.3, Clang 18.1.3 and arm-none-eabi-g++
13.2; `noexcept()` tells the two apart under `-fno-exceptions`; a hook in `driver<Stage>` fires on
the four biquad instances `test_biquad.cpp` drives, within noise per instance; a type and value
swap and a missing parameter without a default are refused whatever the primary. Of the findings:
I1 (`handoff::latency(const state&)`), I2 (`feeding` and `fed_by` call `process`, not `run`), I3
to I6's includes, I7 (and `agc::make` a second case), and I10's count for the three classes as
Doxygen is configured. Of the plan: section 10's arithmetic adds up; O14's "no code" holds; O16's
premise (the pilot's junction ports are `input` and `output`) holds. And 5.7 answers the question
it was written for: what each part offers, what calls what and what passes, in a form the PAM
accepts (BP2 note 3, "semi-formal notation (e.g, SysML, UML)"), and the format-after-channels seed
shows the model's template parameters held for the first time.

## The choices left to the maintainer

Each with the audit's recommendation. The fixes the findings name without a choice (the draft's
four errors, the stale grouping, I10's reason, the plan's wording and counts, the generator's
formatting, the views' labels) are not repeated here.

| Choice | Findings | The problem | Recommended |
|---|---|---|---|
| A | all | Whether 5.7 goes on, and how | Revise 5.7 by the choices below, run the revised check over every drafted part and every seed the reviewers made, and bring it back with a short second audit before PR I. The idea holds and the fixes are mostly small; seventeen major findings are too many to fix in passing. |
| B | B6, C2, D9, C1 | The home of a contract's members | The contract page stays the home (rule 2 stands). The model names each member as an identifier with a one-line title and a reference to its row, no prose copied and no number, and `check_model.py` refuses digits in `models/`' doc text. One check holds the model's contract layer to the traits' required members once, and check 11 asserts only what the traits do not: a part's own operations, its template parameters, its facets. The alternative, the model as the home and the pages generated from it, reverses rule 2. |
| C | C3, C8, O18 to O20 | Check 3 within a family | Keep M14 as decided on 2026-12-10: free within a family, cycles between parts reported and not failed, check 12 still requiring a callee's files to be reached. O18 to O20 lapse. The alternative is 5.7's reversal, at 106 declared edges and three restructurings. |
| D | A1, B4, B2, D2, B5, A4, C9, A14 | How check 11 compares | The exact pointer-to-member type for a member that is neither overloaded nor a template; the call form only for overloads and templates, each listed in the check's output as such; for `@Mutating`, `inout` and `out`, the read-only call must not compile; a template parameter bound to the member that carries it where one does; `make` by a detection of `&P::make`; `@Static` metadata. For `noexcept`: metadata on each operation the contract pages say is `noexcept`, rather than a change to the pages making every operation so. |
| E | B1, D5, A6, B3, D4, A13 | Template parameters, the primary, function parts | Kinds typed one to one (`std::size_t`, `std::uint32_t`, `int`, `bool`, a pack), template parameters marked as such; the primary left undefined, with an explicit opt-out beside each fixture and test-local stage; function templates (`feeding`, `fed_by`) and alias templates listed as unchecked, with the reason, until a call check over a battery instance is prototyped. |
| F | A2, A3, A4, C10 | The messages | A message's target event is the receiver's operation, so name resolution does most of check 9 and `of <def>` cross-checks it; order by explicit successions (`first a then b;`, never `then message` with this tool), and `views.py` refuses to draw an unordered sequence; each lifeline names its thread, and check 9 refuses a crossing that goes through no junction or mailbox; `make` sent to a type-level lifeline. |
| G | C4, B10, A5, O21 | An operation that depends on a template argument | Before PR I, prototype it on the controlled fixture, on D61's form (`svf_control::none` and `frequency` in one template) and on `named`; leave D61's rule that no four-argument `run` exists to the traits; the generator reads a part's effective parameters (the def's, then the redefinitions in order) and refuses an added one that is not an explicit `:>>`. O21 waits on it. |
| H | D3, D8, C7, A10 | What check 12 can hold | Keep the name search and state its limits with their counts (a delegation of the caller's own name, 5 of 19, cannot fail); refuse a perform it cannot resolve; require a perform for each `detail::` call into another part that a search of the part's files finds; state calls into the contract layer as exempt, as O17 does for includes. A check from Clang's AST would hold the call itself but brings a tool the repository does not have. |
| I | D1, B8, O22 | What check 13 reads | Doxygen with `EXCLUDE_SYMBOLS` limited to `detail`, typedefs and the header's namespace members included, compounds found through `index.xml`, the detail-base limit stated; O22's gating stays the maintainer's in PR 4. |
| J | C5, C13 | The rating for SWE.2 BP1 | Keep L. Write what F would take: the external interfaces (the C ABI by reference to its manifest, `check_failed` as a required interface), the contract layer complete and held to its pages (B), and a BP3 row for the rationale (each part linked to the decisions that shaped it). |
| K | B9, C6, B11, C11 | The generated header's cost and upkeep | Specializations over forward declarations, not includes, measured on a battery translation unit in PR I; the header formatted, guarded and tidy-clean as `tools/tablegen`'s output is; section 10 states the per-change cost (a part's lines, a regeneration, on Linux amd64 where OpenSysML is pinned). |
