<!-- Copyright 2026 Timothy Place -->

# Second audit of the amendment on interfaces and calls

2026-12-11. The first audit of the plan's section 5.7 (`2026-12-11-interfaces-amendment.md`) left
eleven choices, A to K, which the maintainer accepted as recommended; the amendment, its draft and
its prototype were revised by them (`2026-12-11-interfaces-amendment-response.md`), at `2a2eb4d`
on the branch `claude/catenae-ca-interfaces`. Audit choice A asked for a short second audit before
PR I. This is it, and it records what was done for each finding, since the fixes are small and
the choices it leaves are few.

Three independent reviewers each read the revision through one lens:
- the choices: whether each of A to K is done as the maintainer accepted it, and what the
  revision decided that no choice covers;
- the numbers: every count, time and claim of 5.7, sections 9 to 14, the response and the
  findings I11 to I22, against `measured.txt`, the scripts and the tree;
- the prototype: whether the checks refuse what 5.7 says they refuse, by seeds of the reviewer's
  own (29 defects and 10 changes that are no defect), run through every check over a copy of the
  tree.

Each was told that the revision's author wrote the brief and that the author's agreement proved
nothing, and each verified a claim before reporting it, by a command or a program of its own.
Their programs and copies were under the session's scratch directory and do not survive it. The
lead then carried every defect a reviewer seeded into `seeds.sh`, wrote one more for each
finding that had none, and ran `measure.sh` again after the fixes: its output is
`docs/sketches/models-and-design/interfaces/measured.txt`, 111 seeds, each as recorded. Where a
finding below names a seed, that line of the output is its evidence.

No library code changes, so no finding is a defect of the library.

**An incident.** The prototype's reviewer first made its copy of the tree with links to the
worktree's `include/` and `models/`. `measure.sh` copied a link as a link, so for about a quarter
of an hour its runs wrote through into the worktree: `models/tests/` deleted, the draft laid over
`models/`, five headers edited. The reviewer restored all of it and confirmed `git status` clean,
and the lead confirmed it before committing; the revision's commit `2a2eb4d` holds none of it.
The reviewer's first runs were thrown away. `measure.sh` now copies with links resolved, and a
code seed changes a copy of the tree made from `git ls-files` (V23).

## Result

45 findings after merging duplicates, 16 of them major. Of the choices, C, H, I and J are done as
accepted, and A, B, D, E, F, G and K were done with a gap each, now closed or put to the maintainer
below. The prototype passed six kinds of change it was meant to refuse, each now refused and seeded,
and the exact type the first audit's choice D asked for accepted a member template, which the header
now refuses first. The checks found three calls the draft left out once they could see them, and
nothing in the code. Nine questions are the maintainer's (O24 reframed, O25 to O32 new).

## Major

| # | Finding | Reviewer | What was done |
|---|---|---|---|
| V1 | The exact type accepts a member template. `exactly<T>(&P::make)` deduces a template's arguments from `T`, so `template <class S> static int make(const S&)` and a catch-all `template <class... A> run(A...)` pass as any signature the model writes, and the response's claim that PR 4 refuses `agc::make` this way is false | choices | The header asserts that `decltype(&P::name)` is well formed before the type: a template or an overload set is refused, an inherited member accepted (`S2-B-run-catch-all`, `S2-make-template`, `N-code-overload-added`). PR 4 writes `agc`'s `make` `@CallForm`. I23; the response is corrected |
| V2 | "Check 11 asserts only what the traits do not" is false: `run`, `run_held` and `reset` are required by `stage_traits` and asserted by their exact type, as facets' members. The line drawn is the contract's own definition against its facets, which no one chose, and O24 is framed on the other | choices | 5.4 and 5.7 state the line as it is; O24 is reframed on it |
| V3 | The chain page's rows are exempt as a block, while 5.7 says three rows are exempt, and the counts do not add up (83 rows, 61 named, 12 deferred and 13 exempt) | choices, numbers | The chain's part names each of its rows by an `@Row`, `@Unchecked` with its reason where check 11 cannot assert it; check 14 classifies each row once and prints the counts: 71 named, 9 repeating another page's row, 3 exempt |
| V4 | Check 9's rule that a junction's two sides are called from two threads goes past audit choice F, and refuses two clocks on one thread, which D19 allows and `tests/test_async_sim.h` runs | choices | O25 |
| V5 | "Every seed the reviewers made" is false: B's catch-all `run` is missing, and of the first draft's nine seeds `junction-latency-without-state` and `ramped-biquad-undeclared`; I1 still cites the first | numbers, choices | The first two are carried (`S2-B-run-catch-all`, `orig-junction-latency-without-state`, a recorded miss since audit choice B); the third is dropped, since it seeded an include within a family that audit choice C made free, and 5.7 says so. I1 is corrected |
| V6 | I7, I8 and I9 were overturned by the revision and not corrected: `take-value-in` is caught, `make` is checked by its exact type, and I9's counts were the first grouping's and miscounted | numbers | Corrected in `findings.md` |
| V7 | "`measure.sh` prints every number" is false for the audits' counts, the 145 files, the 22 instances and "11 parts", and "0.00 to 0.04 s in the two runs before" has no source | numbers, choices | 5.7 says which numbers come from elsewhere, each with its command in section 14; the sentence is withdrawn from 5.7, the response and I20 |
| V8 | Section 14 still reads 142 files, none unowned, where 5.7 and I16 say 145 | numbers, choices | The row reads 145, with 142 and three unowned at `77d0171` |
| V9 | The plan uses two sets of choices lettered A to K, the plan's own of 2026-12-08 and the amendment's audit's, and a reader cannot tell which is meant | numbers | Every choice of the amendment's audit is written *audit choice X*; 5.7's opening says so |
| V10 | Section 10's hours add to 18 to 33, not 17 to 33 | numbers, choices | Corrected |
| V11 | Check 12 read performs only under an action usage, so an operation written as a calculation lost its calls, and the generator counted it as an operation | prototype | Both read either kind (`S2-calc-run-performs-unnamed`). I24 |
| V12 | Check 12's `detail` rule saw `detail::f(` alone, so an unqualified call from inside a `detail` namespace was invisible; `src/svf_design.cpp` calls `svf_half_damping` so, which the draft did not model | prototype | It searches each name another part defines in its `detail` namespace, unqualified, in a caller's `detail` namespace and after a `using` of `detail` (`R-shift-unqualified-unperformed`). It found `svf_half_damping`, `low_word` and `twos_complement`, now performed. I25, I29 |
| V13 | A port or attribute bound to a literal was dropped without an assertion or a listing | prototype | Refused by the generator (`R-port-channels-literal`, `R-handoff-target-literal`). I26 |
| V14 | An action with no definition was dropped as an operation without a word, and `IirFixed`, drafted, was not among the parts the generator ran over, so no kernel function was checked or listed | prototype, choices, numbers | An untyped action is refused unless it is `@Unchecked` with its reason (`R-numbers-untyped`); `IirFixed` is in, and a part with no class template is listed with its functions. I26 |
| V15 | Check 9 read only interactions, so messages held by a part were skipped, however wrong | prototype | Refused (rule 8, `S2-message-in-a-part`). I27 |
| V16 | `@Pinned` was read for its presence alone: a requirement that does not exist passed | prototype | Each must be one `requirements/` holds (`R-pinned-nonexistent`). That it pins this call is not read (`R-message-wrong-op-consistent`, a recorded miss; O32). I27 |

## Minor

| # | Finding | Reviewer | What was done |
|---|---|---|---|
| V17 | `@Nothrow` on a component's own operation was held one way: dropped from the model, it passed | prototype, choices | Check 11 refuses `noexcept` where the model does not say `@Nothrow`, for a part's own operations (`R-table-nothrow-dropped`). Whether the header is the home of that fact is O29. I28 |
| V18 | A template parameter nothing binds is checked by its kind alone (a name, a format against a type); a parameter's default is not modelled; an enumeration's literal is bound by position | prototype, choices | Recorded misses (`R-design-sections-named-ch`, `R-mailbox-T-format`) and limits in 5.7; O28 |
| V19 | Check 9 does not hold a junction's `reset` to the page's "while neither side runs", since `reset` has no side, and holds that the order is total, not that it is right | prototype | Recorded misses (`R-reset-while-running`, `R-run-before-set`) and limits in 5.7; O32 |
| V20 | The rule against numbers read only doc blocks, so a comment or a metadata reason passed; it refuses `x86-64` and a year as numbers | prototype | It reads comments and reasons (`R-number-in-comment`, `R-number-in-reason`); the false alarm is seeded as the rule's cost (`N-doc-x86-64`); O31 |
| V21 | Check 14's fourth rule reads a trait's required members from messages worded "declares" or "writes", so a reworded message narrows it | prototype | A limit stated in 5.7 |
| V22 | Five parts assert nothing but their template parameters, which "132 over 17 parts" hides, and two of them, `expected` and `table_view`, were never instantiated | prototype, numbers, choices | `conforms.cpp` instantiates both; 5.7 says 12 parts assert members and 5 their parameters alone; whether that is enough is O27 |
| V23 | The seed harness compiled a code seed and ran nothing else, never ran `check_model.py` (so check 3 was never seeded), did not notice a base that failed, and copied links as links | prototype | A code seed changes a copy of the tree and runs every check and `check_model.py` (`R-code-cross-family-include`, caught by check 3); the run fails if the draft fails its own checks; copies resolve links. I30 |
| V24 | `gain_shift` is `@CallForm` because it is static in floating point and a member in fixed point: neither an overload nor a template, which is all audit choice D names | choices | O27 |
| V25 | Audit choice E's "until a call check over a battery instance is prototyped" for `feeding` and `fed_by` is carried by no pull request's row | choices | PR 4's row carries it |
| V26 | I19's limit, an enumeration bound by position, is missing from 5.7's limits | choices | Added; O28 |
| V27 | `HandoffThreads` orders `push` before `pull`, which run concurrently, because check 9 requires one order through every message | choices | Stated in 5.7; O26 |
| V28 | The response marks A14 and D6, A8, C15, B1 and D5 and C11 done where the plan does not carry them, and the views draw an operation checked by its call like one checked by its type | choices | PR I's row carries A8, C15, B1 and D5; section 10 says where the header is written again; the view marks «by its call»; the response's corrections list each |
| V29 | Section 10's "91 parts" has no source, and "745 include edges to declare" contradicts M14 | numbers | The 91 is derived in the row from `families.py`'s counts; the 745 is gone |
| V30 | "Includes nothing" and "no include", where the header includes `catenae/fwd.h` | numbers | Corrected |
| V31 | "Three of its parts asserted" on a battery unit is three instances of two parts | numbers | Corrected in `measure.sh`'s output, 5.7 and the findings |
| V32 | The response's "4 listed" counted parts, section 14's "7 listed" entries | numbers | Section 14 says 27 entries over 9 parts |
| V33 | The response gives B's and D's code seeds on `handoff`; the four are D's | numbers | Corrected in the response |
| V34 | "Five parts and a kernel" for the recursive filters, which are seven parts, two of them kernels | numbers, choices | Corrected |
| V35 | Section 14's "(22 parts)" and "(6 parts)" count parts with an edge, not the families' parts, and a sentence did not parse | numbers | Reworded |
| V36 | The output's rule numbers ("layer: 5", "messages: 6") are the scripts' and 5.4 does not number its rules | numbers | 5.4's checks 9 and 14 number their rules as the scripts print them |
| V37 | The per-change cost leaves out the validation's growth, check 13's Doxygen run and the views | numbers, choices | Section 10 adds the first and says the rest are not counted; O30 |
| V38 | 5.7 lists four of the shapes of the trait-held misses, where there are more | numbers | 5.7 lists them |
| V39 | I13's "the exact type refused it on both compilers" has no recorded output | numbers | `findings.md` says it was seen once and no seed keeps it |
| V40 | O10, O13 and O14 are answered by audit choices A, B, E and G, and section 13 says they wait | choices | Marked answered |
| V41 | O24's framing is incomplete (V2), and the decisions the revision took that no choice covers need questions of their own | choices | O24 reframed; O25 to O32 |
| V42 | The revision added seven kinds of metadata (`@Spelled`, `@Holds`, `@TypeLevel`, `@Unchecked`, `@CallForm`, `@ConstReference`, `@Side`) that no choice names | choices | O29 |
| V43 | O21 is answered on a sketch, `toggled.h`, not on `svf_control`, which D61's later pull request brings | choices | Stated in O21's row; the maintainer confirms the sketch stands for it |
| V44 | The battery unit's difference, a few hundredths of a second, is within the noise between runs: the reviewer measured Clang 1.10 s without the header and 1.01 s with it | prototype | 5.7 says so |
| V45 | Check 3 was never seeded, so a cross-family include was not shown caught by the prototype's runs, though `check_model.py` catches it | prototype | Seeded (`R-code-cross-family-include`), through `check_model.py` on the copied tree |

## The choices left to the maintainer

Each with the audit's recommendation. They are the plan's section 13, O24 to O32, where each row
gives the other way too.

| Question | Findings | Recommended |
|---|---|---|
| O24, a member a trait requires | V2 | Keep the line as it is and state it: a facet's members are asserted by their exact type, though some are required by a trait too; a member of the contract's own definition is left to the trait's call, its name held by check 14. A page's exact signature that its trait does not hold is tightened in the trait, as a contract change of its own |
| O25, both sides of a junction from one thread | V4 | Allowed: drop the second half of check 9's rule 5, and keep rule 4, so a crossing between threads still goes through a junction or a mailbox |
| O26, the order of concurrent messages | V27 | A partial order: each thread's messages in one sequence, an order between threads only where a value passes; `HandoffThreads` loses `first push then pull` |
| O27, a part whose form is not one function | V22, V24 | As prototyped, each listed: `gain_shift` `@CallForm` with its reason, the five value types checked for their template parameters alone, listed as such by the generator |
| O28, defaults and enumeration literals | V18, V26 | Both modelled in PR I, by `@Default` on a parameter and `@Spelled` on an enumeration's literals |
| O29, the new metadata and `@Nothrow` on a component's own operation | V17, V42 | Kept, each defined in `CatenaeMetadata` with the check that reads it; the header is the home of a component's own `noexcept`, held both ways |
| O30, where check 13's Doxygen run belongs | V37 | `docs.yml`, reporting, until O22 is decided |
| O31, the rule against numbers | V20 | Kept strict, its cost stated: a name with a number in it is written on the page the model points to |
| O32, a message's requirement and `reset` | V16, V19 | In PR I, a message's requirements must be its receiver's part's, and `reset` gets the side `neither` |

## The maintainer's answers

The maintainer accepted the nine recommendations the same day. What each changed:

- **O24, O29 and O31** keep what the revision built. The plan now states the line O24 draws, the
  header as the home of a component's own `noexcept` (O29), and the cost of the rule against
  numbers (O31). The thirteen seeds that change a member a trait requires cite O24's answer as
  their reason.
- **O25** is in the prototype: `messages.py` no longer refuses a junction's two sides called from
  one thread. Seed `O25-both-sides-one-thread` passes as no defect.
- **O26** is in the prototype too. `messages.py` requires each thread's messages to be ordered, and
  allows a succession between two threads only from a call of a junction or a mailbox to a call of
  the same one, or where the other successions already imply it. `HandoffThreads` no longer orders
  `push` before `pull`. The sequence views draw each message with the other threads' messages it
  follows, and a legend says the rest may run in either order. Three seeds cover the rule:
  `O26-consumer-unordered` and `O26-order-without-a-value` are caught, and `O26-push-then-pull`
  passes as no defect.
- **O27**: the generator lists the five value types as checked for their template parameters
  alone.
- **O28 and O32** are PR I's: its row in the plan's section 9 now names `@Default`, `@Spelled` on
  an enumeration's literals, a message's requirements held to its receiver's part's documents, and
  `reset` on the side `neither`. Two recorded misses cite O32's answer: one is a `reset` made
  between a running side's calls, which the answer will close; the other is a message whose
  requirement pins another call, which the answer will still pass.
- **O30**: check 13 runs in `docs.yml`, as the plan's 5.4 and PR I's row now say.
