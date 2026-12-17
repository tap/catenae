<!-- Copyright 2026 Timothy Place -->

# Audit of the breakout's plan

2026-12-16. The plan of CB, `docs/design/breakout.md`, was drafted today over two spikes and
revised the same day by the maintainer's answer to an assessment of it. By its own E9, and by the
method of the design audits, it is audited before its second pull request is written. This is that
audit, of the document, its sketch `docs/sketches/breakout/` and the seam's change, at `376f516`.
Five independent reviewers each read it through one lens (the line and the premises; the seam as
code; the build, a consumer and the workshop; conformance with the plan, the decisions and the
maintainer's words, and the steps' order; the evidence and the counts), each told that the spikes
and their scripts were the author's and proved little by agreeing with the author, and each
required to verify a claim before reporting it. The lead, who wrote the plan, then re-ran what
stands behind every major finding, and behind the minor ones that bear on a settled answer, with
programs of the lead's own under `docs/sketches/breakout/audit/`: `checks.sh` and the five sources
it builds. A line quoted below as *lead:* is that script's output, and its section is named. The
reviewers' programs were under the session's scratch directory and do not survive it.

| Written | The command |
|---|---|
| *lead (`section`)* | `docs/sketches/breakout/audit/checks.sh . build WORK section`, over a tree built as `CLAUDE.md` builds it (`cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build`), GCC 13; with no section it runs all thirteen; `ratchet` needs valgrind |

The seam is written, so a finding of it is of code on this branch, not yet on `main`. Nothing else
of the plan is built, and nothing has been written to catedyn. The plan is not revised in this
change, nor the seam: the choices in the last section are the maintainer's, and both are revised
by them.

## Result

46 findings: 17 major, 22 minor and 7 notes. What the work most needed to be true held, and was
tried hard. The dynamics, carried by one script into a namespace of their own, build on
catenae's public surface with no private name, pass their 313 tests and print the bits they
print in catenae, under GCC 13 and Clang 18, at C++17, 20 and 23, and against a library built at
`audit`; all 32 compile-fail cases still refuse; eight ported rows of the ratchet compile to the
same instructions; and a consumer's build takes catenae by `add_subdirectory` or `FetchContent`
with no flag leaking either way ("What held", below). The seam moved what it said and no more.
What does not stand is the plan around that core, in five places.

**What is settled.** Rows E4 to E8 of section 1, which the plan and D66 state as the
maintainer's choices, rest on one sentence of his, and each row's detail is the lead's (9). D66
amends rows of the plan it does not name, and says two things of when the stages leave (10).

**The stage written new and the roadmap.** The gate that E8 has written new is `expander` at a
ratio of infinity, with its range, its hold and its key: hysteresis alone is new (1). A
multiband compressor is a composition catenae's holders already make, and what it cannot have is
a keyed band, not a band split (2). And the second answer at 5.2, that the stages stay, leaves
catedyn's own stages needing a detector and a kernel that are private to catenae (3).

**A hole in the surface.** The check level, which catenae spells into every one of its own
names so that two levels never link, does not reach a function of an outside library: an object
built at `boundary` links into an image built at `audit` and runs unchecked, silently, and five
functions of the dynamics are of that kind (5). It is the finding the work was meant to
make, and it has a mend that is general.

**The workshop.** By E6 catedyn uses catenae's tools from a checkout, by path. Five of the
source checks fail on a second tree for reasons beyond the two prefixes the plan names (6); the
ratchet, the ceilings and the notebooks' bridge are written to catenae's names and no pull
request changes them (7); and what the battery takes from catenae's tree is more than CB2 lists
(8).

**The steps and the tests of done.** The seed and the harness include the examples' tables,
which the plan moves two steps later (12). The gate is one pull request where the method gives
a stage a design, an audit and a decision (13). The rule for the time two copies exist cannot be
kept (14). Of section 6's six tests, the second names a record that does not exist (15), the
third allows 3 % where the move changes no instruction and where catenae's own row stands 2.66 %
from its baseline on this host (16), and the first, fourth, fifth and sixth cannot be run as
worded (6, 19, 20). Part of the key's last pull request has no home (11), and one probe set the
plan sends away holds two of catenae's own stages (17).

The line itself, section 2, drew one finding of substance: its second test, read by its letter,
does not sort the keyed stages and catches things that stay (24). Whether a second repository is
the right vehicle was settled before the plan; the audit records that the plan never measures
what focus gains or sets the alternative beside itself (4), and leaves the question his.

## Major

### The line and the premises

**1. The roadmap's first stage, the one E8 has written new, is `expander`.** Section 8, row 1: "A
gain that closes below a threshold: two thresholds for hysteresis, a hold, a range it closes to,
and a key". E8: "a new one shows whether [the surface] is enough for the next". `expander.h`
opens "a downward expander, at a ratio of infinity a gate, with a range and a hold", and since
D65's third part it takes `detect::key<K>`. Of the row's five properties the library has four;
hysteresis is the one that is new. A gate written beside it would share catedyn's kernel and
detector, as the four do, so it tries little of catenae's surface that the carried stages did
not. Two reviewers. *Lead (`gate`):* "130: double ratio; ///< R, 1 to infinity (infinity: a
gate)", "132: double range_db; ///< the most it cuts, dB, above 0", "134: std::uint32_t
hold_frames; ///< frames it stays open after the level falls". What the stage written new is,
is Q14.

**2. A multiband compressor can be written today, and what it lacks is not a band split.**
Section 8, row 3, asks of catenae "A band split (L9), which catenae does not have", and L9 shows
it by "`grep -rliE 'crossover\|linkwitz' include src examples` finds nothing". The search is for
two words. A fourth-order Linkwitz-Riley split is two equal Butterworth sections of order 2 a
side, which the cookbook's low-pass and high-pass at Q = 0.7071 are, and `mix` fans a port out
and sums it. One reviewer composed two bands from them, and the lead composed it again: `mix<float,
2, 4>`, a `parallel` of (two low-pass sections, a compressor) and (two high-pass sections, a
compressor), `mix<float, 4, 2>`. *Lead (`multiband`):* "50 Hz: the split +0.00, the multiband
-17.62 (the low band's curve -17.98)", "8000 Hz: the split -0.00, the multiband -4.35 (the high
band's curve -4.48)", the split within 0.005 dB of flat at each of seven tones from 50 Hz to
15 kHz, and "the multiband is a chain: configuration 384 bytes, state 312, workspace 4624". What
cannot be written is a band whose compressor is keyed. *Lead (`multiband`):* "static assertion
failed: catenae: parallel<> carries no key". So the row's third and fourth columns are wrong as
they stand: holders do compose outside stages into one chain, a split is a composition and by
rule 6 could be catedyn's own, and the thing to ask of catenae is whether `parallel` carries a
key, which D65 decided it does not. L9 and Q12's second half are asked again with this in hand
(Q15).

**3. "Either answer leaves both libraries sound" is not true of the second answer.** 5.2: "The
stages stay. catedyn drops its copies of the four and holds the gate and the roadmap's stages,
built on catenae's own". A gate and a ducker are a level, a gain computer and ballistics: they
need the detector's forms and the kernel. Both are private: `detail/dynamics_kernel.h` by its
path, and `detect.h` by its contents. *Lead (`gate`):* "detect.h: 286 of 362 lines are namespace
detail". So under that answer catedyn either keeps its carried copy of the kernel and the
detector beside catenae's for good, two homes for one fact, or catenae publishes them, which
rule 4 refuses ("not a detector with a general name"). The plan chooses neither and says the
answer is sound. Two reviewers. What the second answer means is Q16.

**4. The plan never measures what focus gains, and never sets the alternative beside itself.**
E4 records that "focus alone would not pay for a second repository", and 5.2 has the maintainer
weigh the removal's cost; the plan gives him no figure for the other pan. *Lead (`focus`):* the
nine files are 3,452 of the 36,586 lines of `include/` and `src/` that no generator writes, 7 of
103 public headers, 129 of 789 requirements and 2 of 24 test images; the build reviewer counted
313 of 2,170 tests and 36 of the battery's 518 seconds. The alternative that keeps one
repository, a second library and namespace built in catenae's own tree and held to the public
surface by `check_detail.py`, has a precedent the plan does not mention. *Lead (`words`):*
"28:CODE_DIRS = ("examples", "bench", "trial")". It would prove the same surface and cost none
of 4.2. E1 and D66 name `tap/catedyn`, so the audit does not reopen it; what is owed is that the
plan says what the repository buys over that alternative (a roadmap, a pin, a version and a CI
budget of its own) and what it costs (findings 6 to 8 and 14, note 44), with the figures above,
before 5.2 asks for a decision. Whether he wants the alternative weighed is Q17.

### The seam as code

**5. The check level does not reach an outside library's functions, and the case that matters is
not the one F3 shows.** F3 counts the carried designer's 9 functions, none of which holds an audit
check: a benign case. The functions that do are in the headers. *Lead (`kernel`):* `narrow`, which
is checked at the audit level, at `detail/dynamics_kernel.h:143`, `149`, `165` and `172` (the
one-pole step, the two gain computers and the knee) and at `agc.h:414`, each in a function that
takes and returns integers, so that once in `catedyn::detail` its mangled name carries no word of
catenae's and is the same at both levels. An object of catedyn's built at `boundary` then links
into an image built at `audit`, and the image runs the unchecked body. The lead built an outside
function with one audit check and one `narrow` at both levels. *Lead (`level`):* "plain: the
function's symbol at boundary: _ZN7outside11design_wordEl", the same at audit, and "plain: an
audit image over the boundary object links, and prints: design_word(-1) returned -1: no check
ran". CAT-ABI-001 promises of catenae's own files that such a link fails. It holds for an outside
library only if every declaration of that library is in an inline namespace of its own, named for
the level. *Lead (`level`):* "tagged: the function's symbol at boundary:
_ZN7outside8boundary11design_wordEl", "tagged: an audit image over the boundary object does not
link: undefined reference to `outside::audit::design_word(long)'". The carry builds plain
`namespace catedyn`, and CB2's words ("the level's word and the check macros stated public") do
not say which of the two an author is asked to do, nor that `namespace.h` now says "The macros are
the library's own". Members that take a `catenae::span` and the fixed-point stages
(`compressor<catenae::boundary::q31, 2>`) are protected already, by their arguments. One reviewer.
Q18.

### The build and the workshop

**6. F8's "Two options mend it" is false: five of the source checks fail on a second tree, and
the two prefixes are the least of it.** The lead pointed each at a mock tree of one header, one
source, one requirement and one test in catedyn's spellings. *Lead (`scripts`):* "check_guards
--root: include/catedyn/gate.h: does not open with #ifndef CATENAE_INCLUDE_CATEDYN_GATE_H"
(the path under `include/catenae/` is written in, at `check_guards.py:22`, beside the prefix);
"check_layout --root: include/catedyn/gate.h:13: two blank lines around a definition at the left
margin and inside the namespace macros" (the marker is `CATENAE_(BEGIN|END)..._NAMESPACE`,
`check_layout.py:35`); "check_umbrella --root: include/catenae/catenae.h: missing";
"check_detail --root: 0 source(s) and 0 page(s) of the guide: none reaches into catenae::detail",
over a source that names `catenae::detail::k_audit_level`, because it reads `examples`, `bench`
and `trial` alone, so section 6's first test ("over the whole of catedyn, library included")
cannot be run by it; and "check_requirements --root: requirements/gate.sdoc:9: a requirement
without a UID of the form CAT-<AREA>-<nnn>". The last has a second half no option covers: the
carried tests cite requirements of catenae's that stay (`tests/test_agc.cpp:1012`,
CAT-STAGE-017; three compile-fail cases, CAT-CONTROL-008 and -016), and a trace over catedyn's
tree alone finds no document that declares them. `scripts/tidy.sh` takes no root, and a reviewer
saw it pass a file it should refuse until catenae's `.clang-tidy` was copied beside it, which
Q9's list of catedyn's own files omits. One reviewer. Q19.

**7. F9 and F11 need changes in catenae, and no pull request carries them.** The plan says of
each "not yet known". It is known now. *Lead (`workshop`):* `scripts/icount.py:52`, "PREFIX =
"catenae_icount_""; `scripts/ceilings.py:63`, the probe sets and their calls a table in the
script, with the core's archive ("libcatenae.a", `:186`), its call graphs ("catenae.dir", `:468`),
the probes' roots ("_ZN13catenae_probe", `:87`) and the record's page (`bench/README.md`) written
in; the bridge, `notebooks/catenae_py.py:146`, opens one library and one manifest by name, which
`capi/catenae_c.h:174` expands once. A reviewer found the same of `scripts/notebooks.py:37` and
`scripts/build_site.sh:17`, which fix their root, and of the functions in `bench/CMakeLists.txt`
that build a workload and a probe. By E6 catedyn uses these "from a checkout of catenae at its
pin, by path", and as they stand none can be so used: CB6 (the 29 rows, the four probe sets and
their gates) and CB7 (the notebooks, the C ABI's sections) cannot be written as the plan orders
them. Either catenae's tools learn a second tree in a pull request the plan does not have, or
catedyn copies them, which E6 was chosen against, or the ceilings, the C ABI and the notebooks
wait. One reviewer. Q19.

**8. CB2's list is not what the carried battery takes from catenae's tree.** F4 names the two
sources and the headers of `tests/support/catenae_test/`. The battery also takes the function
that makes a test image, with GoogleTest's pinned commit, its definitions for bare metal and the
bare-metal `main` (`tests/CMakeLists.txt:35` to `103`, `tests/bare_metal_main.cpp`); the fixture
stages; and the legs' definitions. *Lead (`order`):* "tests/test_agc.cpp: #include
"catenae_fixtures/stages.h"", and `CATENAE_TEST_EMULATED` in thirteen conditions in four of the
nine files. The examples take two headers of catenae's examples (`examples/leveling.h:24`,
`loudness.h`; `examples/leveling.cpp:21`, `flush_to_zero.h`). A reviewer found too that the
coverage and RTSan options stop at catenae's own directory, that GoogleTest is built with
exceptions in a consumer's tree, and that the compile-fail and link harnesses pass
`${PROJECT_BINARY_DIR}` (`tests/compile_fail/CMakeLists.txt:53`, `tests/link/CMakeLists.txt:75`),
so that moved into functions as they are they fail in a project that is not the top one. CB2
makes each thing it offers part of what C9 freezes, and the plan asks no question about how much
that is. Two reviewers. Q20.

### Conformance and the steps

**9. E4 to E8, and D66's "he chose six more things", rest on one sentence of the maintainer's.**
His answer to the assessment was, whole: "Yes, and I would like the 4 you mentioned to be put on
its roadmap." The assessment had proposed four changes to the plan and had named four stages
catedyn might grow by. The lead read "the 4" as the stages and "Yes" as the four changes, said so
in reply, and was not corrected; the other reading, that the four changes go on catedyn's
roadmap, is possible. Beyond that, each row's detail is the lead's, worded as chosen: E5's second
answer ("The stages stay"), E6's "by path, from a checkout of catenae at its pin", E7's "among
the examples", E8's choice of the gate as the stage written new, and E9's "before its second
pull request is written". `PLAN.md`'s D66 and `CLAUDE.md` repeat them as his choices. One
reviewer. The rows are put to him one by one (Q13), and until he has answered, section 1's
"Nothing in it is decided but section 1" claims more than he said.

**10. D66 amends settled rows of the plan and names none, and says two things of the order.** The
charter's list of what is in catenae reads "dynamics without a side chain" (`PLAN.md:119`, *lead
(`words`)*); D59 and section 3.5 decide `agc` as catenae's; D65 decides the keyed `compressor`,
`expander` and `agc` and has the fourth part of its work in catenae; section 3.3 names "D59's
`agc` and its weighting" as the stage that holds another, and its examples write `compressor_spec`
and `compressor<float, 2>::make(spec)`; the rows of C3 and C6 list the dynamics among what each
built. D61's row names each row it amends and says that each "keeps its words until the pull
request that changes the header it describes"; D66 names none and says nothing of when their words
change. And D66 says both "The stages leave catenae last, when catedyn's battery is green on its
own legs" and, after the revision, "a decision of his stands between them", and the CB row still
reads "and last the stages, and what cites them, leave catenae". One reviewer. The row is his
decision's wording, Q21.

**11. Q4 splits D65's fourth pull request in two and places a third of it.** `docs/design/key.md`
lists that part. *Lead (`words`):* "The generic harness's checks of a key, the probe set `key`
and its ceilings (K31); the example, `examples/leveling.h` and the Leveling page in the `detect`
form (K37); the C ABI's eighth kind and its section; the notebook; the guide's page; and the rest
of section 8's words." Q4 gives catenae "the keyed example and its page" and catedyn "ducking and
a de-esser". The harness's checks of a key, the probe set and its ceilings, the C ABI's eighth
kind of row, the notebook, and K37 have no pull request, and three of them (the harness's
checks, the eighth kind, the probe) are catenae's whatever is chosen, since they are of the
contract and not of a stage. Whether CB is taken up ahead of what remains of CC is not asked
either. Two reviewers. Q22.

**12. CB4 and CB6 cannot be built in the plan's order.** CB4 seeds "the library, its batteries
and compile-fail cases"; CB6 the rows and the probes; the examples and their tables are CB7's,
after the decision. The batteries, the workloads and the probes include the examples' tables.
*Lead (`order`):* "tests/test_agc.cpp:36:#include "leveling.h"", and twelve more: six of the nine
test files, both of the stages' workloads and all four probes include `dynamics_tables.h`,
`leveling.h` or `leveling_tables.h`. The carry passed because it carried the examples with the
library. One reviewer. No choice: the table headers go with the seed, as the battery's own
constants, and CB7 keeps the programs, the pages and the notebooks; `leveling.h`'s K-weighting
table, which is `examples/loudness.h`'s, is catedyn's to write.

**13. CB5 is one pull request, and the project's method gives a stage a design, an audit and a
decision first.** Section 8 says each of the roadmap's four "gets a design and a decision of its
own in catedyn, as a stage does in catenae"; CB5 is "its design, its stage, its battery and its
requirements" in one, ahead of 5.2. `svf`, `agc`, the key and the oscillator each took a design
document, an audit, the maintainer's choices and three or four pull requests. As worded CB5
either breaks that method or holds 5.2 behind a milestone of its own, and with finding 1 the
stage it writes is in doubt. One reviewer. Q14.

**14. The rule for the time two copies exist cannot be kept.** 5.1: "a fix in that time is made
in catedyn, and catenae's copy is only ever removed". A fix made in catedyn alone moves a pin
that section 6's second test holds to "the value it was in catenae"; under 5.2's second answer
the fix is lost with catedyn's copy; and the dynamics' files do not sit still. *Lead
(`history`):* 21 commits to the nine files from 2026-12-05 to the seam, of which eight were
changes that began elsewhere in the library and reached them (the control's port, the key's
port, the public `with` and `made`, D64's names, the log domain's word, the seam). "Nothing else
is taken up in the dynamics meanwhile" does not stop a change to a contract reaching them, and
D65's fourth part edits `examples/leveling.h`. Two reviewers. Q23.

### The evidence

**15. Section 6's second test names a record that does not exist.** "each workload prints the
checksum catenae's baseline records". `bench/baselines.json` records a count for each row and
nothing else. *Lead (`words`):* "bench/baselines.json: lines that say checksum: 0". A checksum is
in a Bench run's `measured-<key>.json` alone, which `scripts/icount.py --record` writes and no
file of the repository keeps. Three reviewers. No choice: the test names the run's artifact, or
by Q24 it compares with catenae measured in the same job.

**16. Section 6's third test is too loose to show the same cost, and stands at its edge before
anything moves.** "within the ratchet's tolerance of catenae's baseline on every key". The
tolerance is 3 %, two-sided. One reviewer ported eight of the 29 rows with the sketch's script,
built them with catenae's flags and compared the disassembly of each before and after the move:
no line differs in any, nor in the designer's 998, and six gated on the host counted the same to
the instruction either side. So an exact comparison is achievable, and 3 % would pass a
regression of a kind the move is claimed not to make. It can also fail with no move at all: on
the host a count follows the C library. *Lead (`ratchet`):* "dynamics: 30789648 insns vs
31630736 (-841088, -2.6591%) ok", catenae's own row on this machine, 0.34 % inside the gate;
"dynamics_q31: 32932540 insns vs 32932540 (+0, +0.0000%) ok". And "every key" is 21 rows on the
host, whose key has no `callmax_` row. One reviewer. Q24.

**17. The probe set `dynamics_fixed` is not the dynamics' alone.** 3.1 sends "the probe sets
`dynamics`, `dynamics_fixed`, `agc`, `agc_fixed` and their link gates" to catedyn. That set is
also where fixed-point `gain` and `mix` are measured and held to no software double. *Lead
(`workshop`):* "scripts/ceilings.py:71: "dynamics_fixed": ["reset", "process_q31", "gain_q31",
"mix_q31"],", and no other set names either call. Removed as 3.1 has it, catenae loses its only
ceilings and its only link gate for two stages that stay. Two reviewers. No choice: the set is
split as L7 splits the designers', catenae's half measured again in CB8.

## Minor

| | Where | Finding |
|---|---|---|
| 18 | 5, Q7 | **Whether CB is taken up ahead of what remains of CC is not asked.** CC's row still has the key's fourth part, the MIDI queue and the chain that holds the chain that makes its control; D62 has its later parts. Q7 asks only where CB stands to C9. One reviewer. With Q22. |
| 19 | 6 | **Tests 4 and 5 are judgments, and "every leg" is not defined for catedyn.** "nothing was added to catenae that only the gate could use" and "each row of 4.1 was general" name no one who judges and nothing that is run. CB4 lists catedyn's legs as "the hosted, sanitizer, Cortex-M and Hexagon legs"; tests 2 and 4 say "every leg" and catenae's table has thirteen rows. Two reviewers. |
| 20 | 6 | **Test 6's search does not find what it is for.** `\bagc\b` does not match `agc_design` or `agc_f32`, and nothing matches `detect`, `dynamics` or a leveler. Its scope leaves out `capi/`, `guide/`, `notebooks/`, `docs/`, `scripts/`, `wscript` and `README.md`, though rule 7 names guide pages and records. By its letter it fails on `src/pink_noise_design.cpp:11`, a citation of the literature that stays, and on 62 lines of `bench/README.md`, the harness's record of runs that happened. Three reviewers. |
| 21 | 3 | **What section 3 does not list.** `docs/assumptions.md` (AOU-016 is `agc`'s, AOU-007 names it); `docs/contracts/control.md:107`; `requirements/log_domain.sdoc:11`; `guide/src/about.md`, `SUMMARY.md:14` and `15`, five figures under `guide/src/figures/dynamics/` and `leveling/` and `library_map.svg`; `capi/catenae_manifest.h:93` to `125` and `373`; `scripts/ceilings.py:69` to `77`; `wscript:276` and `283`; `include/catenae/with.h:5`, whose example is a `compressor_spec`; the fixture `short_writer`, used by `test_agc.cpp` alone; and `examples/spectral_gate.h`, which the second test would sort (24). Four reviewers. |
| 22 | 3.1, L6 | **Three counts.** "35 of the 784 lines of `capi/exports.txt`": the search prints 35 and the two sections export 93, its pattern missing `unlinked`, `floor_gate`, `microphone` and `programme`. "Their batteries, in two images": `test_dynamics*.cpp` are the main image's (`tests/CMakeLists.txt:127`), and the carry builds three. L6's "rows *leveler* and a leveler's *gate*": seven rows of the glossary are the dynamics' (`docs/contracts/glossary.md:67` to `73`: leveler, weighting, detector, envelope, gate, gain asked for, carry). One reviewer. |
| 23 | L2 | **Fixed point is an example, a section of the C ABI, a notebook and a test, not a page alone.** *Lead (`order`):* "examples/fixed_point.h:26:#include "dynamics_tables.h"". With it go `examples/fixed_point.cpp`, `capi/fixed_point.cpp`, `notebooks/fixed_point.ipynb` and `wscript:275`, and `tests/test_biquad_fixed.cpp:29` includes the example, so CB8 breaks that test unless the example is rewritten in the same pull request. L2's "largest cost inside catenae" is larger than it says. Three reviewers. |
| 24 | 2 | **The second test's letter does not sort what it is for.** "from the signal's own content": a keyed stage decides from another signal's. It catches things that stay: `sanitize`, a soft clip and a saturating section each treat a sample by its value, and the spectral gate of `examples/spectral_gate.h` measures, decides and acts. And for `limiter` and `agc` the two tests disagree, since nearly every output path wants both: rule 2 says that then "the maintainer chooses, and the choice is recorded", and the plan records none. Two reviewers. Q25. |
| 25 | 2 | **Rule 3's "neither the compiler nor catenae knows where a stage came from" is false of `\|`.** Argument-dependent lookup finds catenae's operator only for a type with a catenae type among its bases or arguments. *Lead (`adl`):* "adl.cpp : error: no match for 'operator\|' (operand types are 'const outside::pass<2>' and 'const outside::pass<2>')", "adl.cpp -DUSING: compiles". The carried stages join because each derives from `catenae::one_to_one`; a stage of catedyn's written without that base does not, until `namespace catedyn` holds `using catenae::operator\|;`. `CLAUDE.md` says as much of any other namespace. Two reviewers. |
| 26 | L8 | **The key's client as described shows little of the contract.** "a gain that follows a key's level" is a ducker without its gain computer, which section 8 gives catedyn. And a keyed stage's held form, its key silent in a flush, is seen only in a stage with a tail: one with none is never flushed. The example needs a release, or a look-ahead, for its battery to hold what the fixtures hold. One reviewer. |
| 27 | 3.2 | **After the removal four of the published names have no caller in catenae.** 3.2: "The log domain has a client that stays, `octaves_to_frequency`." *Lead (`clients`):* `exp2_q31` in `octaves_to_frequency.h` and `apply_q4_27` in `gain.h`; "log2_q7_24:", "exp2_q4_27:", "one_q7_24:", "one_q4_27:" with no file of `include`, `src`, `examples`, `bench` or `capi` after them. Their own tests stay. `convert<>::value`'s two callers both leave, CAT-STAGE-014's clause for a stage that holds another loses its one instance, and no row of the ratchet passes a key. One reviewer. |
| 28 | CB1 | **`check_audit`'s card says more than the function does.** `check.h`: an audit check "costs nothing otherwise". Its condition is an argument, evaluated in every build, and the library relies on that. *Lead (`kernel`):* "include/catenae/agc.h:728: check_audit(weigh_fixed(st, ws, detected, done, piece) == piece, check::invariant);". CAT-CHECK-007, now a promise to an outside author, does not say whether `ok` is evaluated at `boundary`. One reviewer. |
| 29 | CB1 | **The log domain's public contract names no number.** CAT-LOG-DOMAIN's requirements read "within the battery's bound", and the card "the battery's (`test_log_domain.cpp`)". The bounds are in the test alone (1.01 of Q7.24's last bit for the logarithm; half of Q4.27's and 7e-9 of the value for the exponential, as one reviewer read them). A function an outside library computes its gains by states its accuracy as a Limit. One reviewer. |
| 30 | CB1 | **Outside its domain the log domain is undefined or unstated.** The card "assumes of its caller v >= 1 and e below 4 bits". `exp2_q4_27(4 * one_q7_24)` shifts by a negative count (`shift.h:40`); `apply_q4_27<T>` takes any `T`; `leading_zeros(0)` is 31 and `log2_q7_24(0)` is 0, neither stated. Private, the callers were the library's and the assumption enough; public, each wants an audit check or a stated result. One reviewer. |
| 31 | CB1 | **Words the seam left behind.** *Lead (`words`):* "261:the signed shifts stay `detail`'s" in `PLAN.md`; `docs/deviations.md:22`, DEV-007's place; `tests/test_convert_shift.cpp:2`; `NOTICE.md:40`. And `check.h:61` heads the audit codes "the library's own promises", which an outside library now reports its own by. Two reviewers. |
| 32 | CB1, F1 | **"the twelve names public": eleven are.** The twelfth, `converter`, stays private, and its two callers were moved to `convert<From, To, Ch>::value`, which D66 says and CB1's row does not. One reviewer. |
| 33 | F2 | **The compile-fail cases carry, with seven that the script leaves wrong.** A reviewer carried all 32 through the sketch's script: under GCC 13 and Clang 18 each control compiles and each case fails. 25 match their `// Expect:` as written; seven match only once `catenae:` reads `catedyn:`, because the script rewrites a message and not the line that expects it; four include catenae's fixtures by path. Section 9 says the cases were not carried. One reviewer. |
| 34 | F2 | **"Mechanical" is true of the build and not of the seed.** The carried `detect.h` uses `CATENAE_ALWAYS_INLINE`, a macro of `compiler.h` that nothing promises; three carried files include `catenae/namespace.h`; the examples keep `CATENAE_EXAMPLES_` guards; the script's output draws 8 findings from `check_layout.py`, leaves a trait's comment apart from the trait it moved, and leaves each `@reqref{CAT-...}` as it was. Two reviewers. |
| 35 | Q8 | **"No (rule 7)" reads more into rule 7 than it says.** A job of catenae's that builds catedyn against a change and reports, required by nothing, does not make catenae need catedyn "in order to build, pass or be read". The recommendation may still be right for its cost (44); its reason is not rule 7. One reviewer. |
| 36 | 3, sketch | **Numbers with no command beside them, and two words of the sketch's.** 129, 32, 29, "24 of its 26" and CB1's "four requirements" each reproduce and none has its command. The sketch's `README.md` says "GCC 13 and Clang 18" where `carry.sh` compiles with `g++` alone (section 9 has it right), and the spikes build at `-O2` where the library's Release is `-O3`. One reviewer. |
| 37 | F8 | **"Every `scripts/check_*.py` has `--root`".** `check_links.py` does not: it takes the built site. One reviewer. |
| 38 | CB3, CB8 | **waf.** `wscript:275`, `276` and `283` name the examples that go and the one rewritten, and CB3's example is added there; neither row says so. Q9 has catedyn on CMake alone, and waf offers a consumer nothing: both stand. One reviewer. |
| 39 | Q9 | **Which of catenae's rules bind catedyn is not said.** Q9 lists files. The rules (C++17 on one path, no exceptions, RTTI or heap, the naming, the warning sets as errors, a requirement for each promise, the guide's chapters by their own process) are decisions of catenae's, and catedyn's `PLAN.md` either adopts each by name or says which it does not. One reviewer. |

## Notes

| | Where | Note |
|---|---|---|
| 40 | CB1 | The seam publishes `shift_left` and `exp2_q31`, which the nine files never call. Each completes a pair that is general, and each has a caller that stays. |
| 41 | 8 | catenae already ships chains by name: `rational_chain.h:144` to `146` are alias templates over a chain's type. Row 4's last column asks for what exists. |
| 42 | CB1 | `held_t<T>` accepts a type that is no stage, and `const T&`. Its compile-fail case covers `const T`. |
| 43 | CB1 | `catenae::leading_zeros(std::uint32_t)` is public beside a private `leading_zeros(std::uint64_t)` of the FFT's trigonometry, in a namespace of its own. |
| 44 | Q8, CB4 | CI. The dynamics are 313 of the battery's 2,170 tests and 36 of its 518 seconds. A reviewer's estimate for a pull request of catedyn's is 60 to 130 runner-minutes against catenae's 930, from the account's same 20 jobs at once. Nothing in Q3's arrangement checks that a checkout beside catedyn is at the pin. |
| 45 | 5.1 | Two copies do not collide: catenae's and the carried headers compile in one translation unit. |
| 46 | F3 | F3's own case extended: the carried designer built at `boundary` links into the carried tests built at `audit`, and the 87 pass. It is harmless there, the designer's code being the same at both levels, and is finding 5's hole seen from its safe side. |

## What held

The two spikes reproduce to the digit and survived what was tried against them. `lift --list`
over `893ec57` prints the twelve names, `lift --public` at this commit "seam: none", and both
examples print what catenae's print; `carry` passes 87, 144 and 82 tests and discovers its 62
names as committed. The twelve are complete: over `893ec57` with the sketch's `seam.h` every
test file of the dynamics' passes Clang's syntax check. The carried tests are catenae's but for
the namespace (no line of the 14 test and example files differs once it is put back, and the
lists of tests are the same), they test catedyn's code (no test object holds a symbol of the
dynamics in `catenae::`), and the carried library holds no `catenae::detail` name and no
`catenae/detail/` include, by text, by symbol and by a query over Clang's tree. The carry is
clean under catenae's library warning sets for GCC and Clang with every warning an error, each
header alone, and its three images pass under Clang 18 at C++17, under GCC 13 and Clang at C++20
and C++23, and against a library built at `audit`. Every pair of the carried stages joins with
`|`. Eight ported rows of the ratchet compile to the same instructions as catenae's.

The seam's tests pass at `boundary` and at `audit`, `held_const_stage` refuses under GCC and
Clang, and the source checks pass at this commit. Q1's spellings drew no objection from any
lens. A consumer takes catenae as the plan hopes: `add_subdirectory`, `FetchContent` over a
directory and `FETCHCONTENT_SOURCE_DIR_CATENAE` all configure, the first two build and pass a
small battery, the options default to off in a subproject, no flag of catenae's reaches the
consumer's own targets, and `-DCATENAE_CHECKS=audit` reaches the consumer's includes. F4, F5,
F6, F7 and F10 are true as stated. Section 3.1's sizes reproduce (2,854, 362, 236 and 6,443
lines; 28 and 4 cases; 129 requirements; 29 rows; 784 lines), as do "24 of its 26", L2's three
claims of the page and every file and line the findings cite. Q3, Q6, Q10 and Q11 conform with
the plan's decisions, and the document's references to itself resolve.

## Not checked

MSVC, AppleClang, arm64, the Cortex-M legs, Hexagon and waf: every build here was x86-64 Linux,
GCC 13 and Clang 18. The counts under QEMU, and the 21 rows no one ported. The notebooks, the
C ABI's build and the site. Whether a dependent call inside the carried library reaches
`catenae::detail` by argument-dependent lookup: the checks were of text, symbols and Clang's
tree, not of every instantiation. Whether the seam moved a count: one row here is the
baseline's to the instruction (`dynamics_q31`, finding 16), and the rest wait for a Bench run.
No literature was read for the roadmap's stages. Nothing was tried in catedyn, which is empty.

## What is the maintainer's

Each with the lead's recommendation. None is acted on in this change. Their numbers follow the
plan's own questions, Q1 to Q12.

| | Choice | Recommended |
|---|---|---|
| Q13 | **Section 1's rows E4 to E8, one by one** (9). His words were "Yes, and I would like the 4 you mentioned to be put on its roadmap." | He says of each whether it is his. E4, if "the 4" were the four stages. E5's separation, its second answer by Q16. E6, with Q19 deciding how. E7, with Q22 placing the rest of the key's last part. E8 by Q14. Until then D66 and `CLAUDE.md` say "read as" and not "chose" of whatever he has not confirmed. |
| Q14 | **The stage written new, and where it stands** (1, 13). | The gate stays the roadmap's first and is said to be what it is: `expander`'s sibling, whose one new behaviour is hysteresis. It gets catedyn's first design, audit and decision, after the seed and the rows (CB4, CB6), in as many pull requests as it takes, and 5.2 waits for its stage and battery in `float`. Beside it the seed's battery composes two bands from catenae's holders and catedyn's compressor, the lead's `multiband.cpp` as a test, since that is where an outside stage meets catenae's composition and it has already found something (2). The other ways: the two-band compressor is E8's stage and the gate waits; or the gate follows 5.2 and the proof rests on the carried stages. |
| Q15 | **A band split, and a key in a band** (2). | L9 is withdrawn and Q12's second half answered "not now": a split is a composition of sections catenae has, and catedyn ships it with its multiband compressor (rule 6). If a `crossover` is wanted for its own sake it is catenae's by the first test, by a decision of its own. Whether `parallel` carries a key is a question for D65, raised when the multiband compressor's design needs a keyed band, and not assumed. |
| Q16 | **What the second answer at 5.2 is** (3). | The way out if the proof fails, and not an equal outcome: catedyn then keeps only what composes catenae's public stages (a broadcast chain, a multiband compressor), gives up its copies, and a gate's hysteresis is `expander`'s to gain in catenae. "Either answer leaves both libraries sound" goes. The other ways: catedyn keeps its carried kernel and detector for its own stages, two homes for good; or catenae publishes the detector and the kernel, which rule 4 refuses. |
| Q17 | **Whether the alternative inside catenae's tree is weighed** (4). | Not reopened: E1 names the repository. The plan gains a paragraph that says what a repository buys over a second library in catenae's tree (a roadmap, a pin, a version and a CI budget of its own, and a catenae without the dynamics' requirements, pages and rows) and what it costs (6 to 8, 14, 44), with finding 4's figures. The other way is to weigh it now: a `dynamics/` directory and namespace built as `trial/` is, held to the public surface by `check_detail.py`, proves the same surface at none of 4.2's cost and leaves the repository until the roadmap's stages exist. |
| Q18 | **The check level for a library outside** (5). | catenae states the level's word public, a macro of `namespace.h` whose name is his; a library outside opens its namespace through a macro of its own that spells that word into an inline namespace, as catenae does; CB2's consumer project holds a link test that an object of one level does not link into an image of the other; and `namespace.h`'s sentence becomes that the macros are catenae's and the word is anyone's. The other ways: one symbol named for the level that each outside object must reference, which protects only an object that does; or a sentence on the page that an outside library is built at its image's level and nothing checks it. |
| Q19 | **How the workshop reaches a second tree** (6, 7). | One pull request in catenae before the seed: each source check reads a tree's names (its guard prefix and include directory, its namespace macros, its umbrella, the directories held to the public surface, its requirements' prefix, and the checkout whose requirements a citation of catenae's is found in) from one small file at the tree's root, and `icount.py` gates the prefix it is given. Nothing of it is promised to anyone: E6 stands, and these are still catenae's scripts. The ceilings, the C ABI and the notebooks' bridge wait for CB7, after 5.2, each with its own finding then; CB6 is the ratchet's rows. The other ways: catedyn copies the scripts, two copies against E6; or the seed runs no source check. |
| Q20 | **What CB2 offers an author, and whether C9 freezes it** (8). | One target for the test support (the generic harness, the check trap, the instruments), the function that makes a test image on each leg with its `main` for bare metal, and the flags' targets; the compile-fail and link cases as functions that take the calling project's own directories. Each is stated public and provisional, outside C9's freeze, having had one consumer. The fixtures stay catenae's, and catedyn writes the one its tests use. The other way: all of it is workshop, named by path under E6, and CB2 is the level's word and the consumer's project alone. |
| Q21 | **D66's words** (10). | D66 names what it amends (the charter's "dynamics without a side chain", D59 and section 3.5, D65's keyed stages and its fourth part, section 3.3's examples, the rows of C3, C6 and CC, section 13's key) and says that each keeps its words until the removal's pull request. It says once that the stages leave by his decision after the proof. The CB row says the same. |
| Q22 | **The key's fourth part, piece by piece, and CB's place to CC** (11, 18). | catenae's, in CB3: the generic harness's checks of a key; the keyed example with its battery, its page and its notebook; the C ABI's eighth kind of row, with the example as its section; the probe set `key` over the example (K31). catedyn's, in CB7: ducking and the de-esser (K29), and `leveling.h` and the Leveling page in the `detect` form (K37). CC's row is amended in CB3's pull request, and CB3 is taken up ahead of the MIDI queue and the chain that holds a chain, since it is what finishes the key. |
| Q23 | **Which copy is the source while there are two** (14). | catenae's, until the removal. catedyn's copy of the nine files and their tests is the carry's output at the pin, made again when the pin moves and never edited by hand; what the script cannot carry (F7's two names, the seven expected messages of 33, the macros of 34) is mended in catenae first, or in the script. A fix is made in catenae and reaches catedyn by the pin. Section 6's second test is then a property of the script, 5.2's second answer loses nothing, and a change to a contract reaches both at once. What is written by hand in catedyn in that time is what is new: its build, its requirements' prefix, the gate. The other way is the plan's, catedyn the source from the seed, with each fix made twice. |
| Q24 | **What "the same cost" is measured against** (15, 16). | catenae, in the same job: catedyn's Bench builds catenae's rows at the pin and its own with one toolchain and compares counts and checksums exactly (`icount.py --compare-json`), as the check of the three standards does. A difference of one instruction is a finding. The other way keeps 3 % against `bench/baselines.json`. |
| Q25 | **The second test's words, and the two stages the tests disagree on** (24). | "A stage that measures a level, of its input or of a key, computes a gain from that level and applies it belongs outside." It sorts the keyed stages, keeps `sanitize`, a soft clip and a saturating section, and sorts a spectral gate outside, which is an example and may stay one. `limiter` and `agc` go with the other two by his recorded choice under rule 2: an output path wants them whatever its subject, and they leave because the four share one kernel, one detector and one designer. The other way keeps the limiter in catenae, with a copy of the kernel's part it uses. |

Four of the plan's own questions change with these. Q4 is replaced by Q22. Q8's reason is not
rule 7 (35), and its recommendation stands on cost (44). Q9 gains `.clang-tidy` (6) and the
rules catedyn adopts (39). Q12's second half is Q15.

The rest are corrections owed without a choice. The seam's, before its pull request is opened:
`check_audit`'s card and requirement say that the condition is evaluated at every level (28);
the log domain's accuracy becomes Limits with their numbers and its domain is checked or stated
(29, 30); the words it left behind are changed (31); CB1's row says eleven and one (32). The
plan's: the examples' table headers go with the seed and catedyn writes its own K-weighting
table (12); section 6's tests are worded so that each can be run, the second naming a record
that exists, the fourth and fifth saying who judges and by what, the sixth by a search that
finds what it is for (15, 19, 20); the probe set `dynamics_fixed` is split (17); section 3
gains the rows of 21, its three counts are corrected (22) and L2 lists the example, the C ABI's
section, the notebook and the test (23); rule 3's sentence says what is true of `|`, and
catedyn's namespace brings the operator (25); L8's example is a stage with a tail (26); 3.2 says
which of the log domain's names keep a caller (27); F2 says what the script leaves undone (33,
34); each number has its command (36); and the notes.

## What this does to the plan

Nothing of section 5 after CB1 can be written from the plan as it stands. The seam is sound in
what it moved, and owes the corrections above before it is a pull request. CB2 waits for Q18 and
Q20. A pull request the plan does not have, the workshop's, stands between CB2 and the seed
(Q19). CB3 waits for Q22, and may be written first. The seed waits for Q10, Q13 and Q23, and
carries the examples' tables; CB6 becomes the rows alone, compared as Q24 chooses; the gate
follows by Q14 as a design of its own; and 5.2 is reworded by Q16. CB7 gains the probes, their
ceilings and gates, and CB8 the split of finding 17 and the whole of finding 23. Section 2 is
reworded by Q25, section 8's first and third rows by Q14 and Q15, and D66 by Q13 and Q21. What
the audit found sound is the thing the work most needed to be true: the dynamics build, pass
and print the same bits outside catenae on its public surface, under two compilers and three
standards, and a consumer's build takes catenae as it is.
