# The response to the library audit of 2026-12-01

<!-- Copyright 2026 Timothy Place -->

The audit is `2026-12-01-library.md`: 41 findings on the library at `ac41e3f`, the head of pull
request #33. Its first seven findings were fixed in pull request #36, whose body said no
response would be written. This file is written later instead, on 2026-12-07 at `main`'s
`31e309d`, 227 commits after the audited head, to give each finding's state, what of the audit
still stands, and an order for what remains. It is a record: it is not kept up to date, and
where it and the tree differ the tree is right.

## In short

| State | Findings | Count |
|---|---|---:|
| Done, or made moot by a decision | 1, 2, 3, 4, 5, 7, 15, 16, 18, 21, 22, 33, 41 | 13 |
| Done in part | 6, 9, 14, 19, 30, 35, 39 | 7 |
| Still stands | 8, 10, 11, 12, 13, 17, 27, 28, 29, 31, 34, 36, 37, 38, 40 | 15 |
| Notes, nothing owed | 20, 23, 24, 25, 26, 32 | 6 |

Of the 13 major findings eight are done (1, 2, 3, 4, 15, 16, 33, 41), one is done in part (39),
and four stand: no consumer and no hardware (11), no person's review (12), no license (27), and
notebooks that verify and do not explain (36). Every defect the audit reproduced is fixed and
pinned by a requirement. What stands is mostly outside the code: who uses the library, who has
read it, on what terms it may be used, and whether its notebooks teach.

## What stands out

**The library has grown, and its first user has not come.** Since the audit the library has
gained the recursive stages by 3 and their cascades (CT), the ramped biquad (D56), the
state-variable filter (CS, in `float` and `double`), the leveler (D59), the generators (D55,
proposed) and saturating fixed-point sections. Library code without its tables grew by a quarter
and the tests doubled (finding 26). The audit's order put a first consumer and a board at its
sixth step, and that step has not begun. Every embedded number is still an emulator's. Hexagon's
clang 19.1.5 has twice miscompiled a test at -O3 since the audit
(`docs/sketches/third-band/findings.md` B32, `docs/sketches/fixed-ramp/findings.md` R13), and it
was caught only because the battery runs on Hexagon. A consumer's build of the library code
itself would get no such warning.

**No person has read the code.** Of the 24 pull requests merged since the audit (#34 to #57),
ten had a review (#36, #37 and #40 to #47), and an agent generated each one. The other fourteen,
including every one from #48 on, had none.

**`main` has been red since 2026-12-06.** GCC 13 at C++20 and C++23 fails
`-Werror=array-bounds` in `tools/tablegen/iir_tables.cpp` from `5c1cfd6` (pull request #54) on:
CI runs 47701881111 and 47719571643, the jobs `Linux GCC 13, C++20` and `C++23`. A pull request
builds C++17 alone (the maintainer's choice of 2026-12-05), so the break showed only after the
merge, and four pull requests (#51, #55, #56, #57) merged on top of it. The fix is `8ae0aa9`, on
open pull request #58 (the leveler in fixed point), and lands only with it.

**Nothing has moved on the terms.** The repository is public with no license (27), and the
notices' gaps (28, 29), the missing citations (30) and the amalgamation's banner (31) are as the
audit found them. The version is still 0.0.0, with no tag (13).

**The notebooks are as the audit found them.** There are 18 notebooks with 30 figures between them,
two with none; the guide shows one figure, `steady.svg`, which is drawn by a script and not by a
notebook. The eleven figures of finding 37 and the ten plots of finding 38 have not been touched.
Whether the notebooks are meant to teach is still undecided (36).

## A suggested order for what remains

1. **Make `main` green.** Land `8ae0aa9` alone, ahead of #58, so the fix does not wait on
   the leveler's review. Then ask whether a pull request that touches `tools/tablegen/`, or one
   C++20 compile-only job on every pull request, should catch the next such break before a merge.
   That is a decision for the maintainer: it adds to the CI the choice of 2026-12-05 removed.
2. **A first consumer and a board, ahead of further stages** (11, and the audit's step 6). The
   WAV processor (a command line over `unpack`, a chain and `pack`, built against an installed
   library) and one M33- or M55-class board that runs the battery's one-shot image, its cycle
   counter set beside the ratchet's counts. This needs `install()` and a version first (13).
3. **Release hygiene**, in the audit's order. The license (27), which the amalgamation's banner
   (31) waits on; `NOTICE.md`'s gaps (28) and DspTap's Ooura caveat (29); the literature for the
   ring, the mailbox and the converter (30); then 0.1.0, meaning `project()`'s version, a tag,
   `CHANGELOG.md` and the README's status line (13, 14).
4. **The decisions that hold work back.** D55's shape, proposed since 2026-12-02 (accepted on
   2026-12-09 with D61). The trial's other four (`trial/README.md`, "What to decide", whose
   first is D55): events and control inputs (T1, T2), which `svf`'s signal-rate cutoff also
   waits on (decided on 2026-12-09 as D61, *Controls and events*); storage the caller supplies (T5), which is the
   run-time delay of finding 39; `convert` in `double` (T8); and public `with.h` and `made.h`
   (T14). Whether the notebooks teach (36). Whether Hexagon's toolchain moves past clang 19.1.5
   (B32, R13).
5. **A person's reading before C9.** The freeze makes the contracts binding. Before it, someone who
   did not write them should read the contract pages and the core headers (chain, stage,
   junction, mailbox, check). The library should also have a second audit of its code: CT, CS,
   D56 and D59 landed after this one and have had only their own design audits.
6. **The small fixes, each about an afternoon:** MSVC's atomic loads (8), a line on the limiter's
   card about peaks between samples (10), the redundant bound (19), the C ABI's first lines
   (35), the formats no card states (40), a page that names the layers and a script that holds
   the include direction (34), and scipy references in `tools/reference/` for the Butterworth,
   the Kaiser designs, the STFT, and now `svf` and `agc` (17).
7. **The notebooks and figures, if they are to teach** (36 to 38): the eleven figures fixed,
   the ten plots drawn, and the guide showing them.

Then C9.

## Each finding

| # | Then | Now | What and where |
|---:|---|---|---|
| 1 | major | Done | `feeding` and the junctions refuse at compile time a chain whose largest push is above the junction's (CAT-FEEDING-002, CAT-JUNCTION-006); #36. |
| 2 | major | Done | A fixed-point design's zero at DC or at Nyquist is exact (CAT-BIQUAD-DESIGN-010); #36. |
| 3 | major | Done | `float`'s error is stated and pinned from 1e-4 of the rate up (CAT-BIQUAD-DESIGN-011, `min_frequency`), and a form that holds its gain lower exists: `svf`, measured against `butterworth` in `PLAN.md` section 13. |
| 4 | major | Done | After a stall, a resync drops the backlog and is counted (CAT-HANDOFF-006); #36. |
| 5 | minor | Done | `make()` refuses a hold that rounds to no frame with `out_of_range` (CAT-ASYNC-SERVO-001, `async_servo.h:216`); #36. |
| 6 | minor | In part | The wrap is stated and pinned (CAT-BIQUAD-010), and saturation can be chosen with `biquad_overflow::saturates` (CAT-BIQUAD-018, CAT-IIR-FIXED-004; #55). The default still wraps, as decided. |
| 7 | minor | Done | A handler that returns reaches the trap (CAT-CHECK-006, DEV-018, DEV-019); #36. |
| 8 | minor | Stands | `compiler.h` still loads through `_InterlockedOr` on MSVC (lines 102 to 107 and 146 to 151). |
| 9 | minor | In part | The two rows `ebu_ppm` misses are limits that tests pin (`requirements/ppm_meter.sdoc`). The name is unchanged. |
| 10 | note | Stands | The card says "no sample above it" (`limiter.h:36`) and says nothing about peaks between samples. The fix is one line. |
| 11 | major | Stands | No consumer and no board. Every embedded number is still QEMU's. |
| 12 | major | Stands | Of the 24 merged since, ten had a review (#36, #37, #40 to #47), each generated by an agent; fourteen had none. |
| 13 | minor | Stands | `project(catenae VERSION 0.0.0 ...)` (`CMakeLists.txt:10`); no tag, no `CHANGELOG.md`, no `install()`. |
| 14 | minor | In part | The site exists (22). The status paragraph (`README.md:13`) still opens "the chain, its first stages, the first junction and the mailbox". |
| 15 | major | Done | Each converter's quality is measured on catenae's own output: `catenae_tests_rational_quality`, `_iir_quality`, `_async_quality`, and bridge's within `catenae_tests_bridge` (#37). |
| 16 | major | Done | Saturation and non-finite input are tested for every converter, in the same images (#37). |
| 17 | minor | Stands, and wider | `tools/reference/` holds only the converters' scipy generators. The Butterworth, the Kaiser designs, the STFT and the dynamics still have none. The stages by 3 are checked against scipy, but `svf` and `agc` are held against references the stage's author rewrote in the test tree (`tests/svf_reference.h`, `test_agc.cpp`'s model). |
| 18 | minor | Moot | The out-of-tree generator is gone. The pins are catenae's own and move only in a change that means to move them (D15; `docs/contracts/conventions.md`, "Pins"). |
| 19 | minor | In part | The bound's reason is stated beside it. The `EXPECT_GE` that the `EXPECT_NEAR` above it already implies is still there (`tests/test_biquad_fixed.cpp:1269`). |
| 20 | note | Note | Limits are now 180, 115, 100, 80, 100, 120, 55, 30 and 35 minutes, with arm64 split into 45 and 90 (#40). A pull request builds C++17 alone on Linux and Windows, and prose skips CI (the maintainer's choices of 2026-12-05). |
| 21 | minor | Done | `fit/` was removed on 2026-12-03; its findings are in `docs/fit.md`. |
| 22 | minor | Done | `docs.yml` is green, and the guide, the reference and the requirements are published. |
| 23 | note | Note | First use is still good; the shorter forms of 2026-12-02 and 2026-12-03 made it shorter. |
| 24 | note | Note | The one change to the ring since, the resync (#36), runs under TSan on x86-64 and arm64. No one has reviewed it again. |
| 25 | note | Note | The twenty checks covered what existed then. For what came after, see 17. |
| 26 | note | Updated | See the table below. |
| 27 | major | Stands | Public, with no license (D33 unchanged). |
| 28 | minor | Stands | `NOTICE.md`'s "Fetched at build time" names GoogleTest, waf, QEMU, the Hexagon toolchain and mdBook. It does not name CMSIS-DSP, CMSIS_6, Accelerate, the notebooks' Python environment, Doxygen or StrictDoc (StrictDoc is new since the audit), and it records neither `figures.py` nor `docs/audits/layout-a78`. |
| 29 | minor | Stands | Neither `src/` nor `NOTICE.md` mentions Ooura. |
| 30 | minor | In part | `ppm_design.h` now says it worked from EBU Tech 3205-E. `async.h`, `async_servo.h`, `detail/async_resampler.h`, `handoff.h` and `mailbox.h` still cite nothing. |
| 31 | minor | Stands | `scripts/amalgamate.py`'s banner is unchanged. It waits on 27. |
| 32 | note | Note | Not cleared. The stages added since (CT, CS, D56, D59) were not looked at for patents either. |
| 33 | major | Decided | D15 as it now reads: SampleRateTap and DspTap are retired and catenae stands alone, so each converter exists once and its proof is catenae's own battery (15, 16). |
| 34 | minor | Stands | No page names the layers, and no script holds the include direction. |
| 35 | note | In part | `docs/contracts/c_abi.md` says who uses the ABI (the notebooks and the C11 consumer), but neither it nor the README says it is not a general binding. |
| 36 | major | Stands | 18 notebooks and 30 figures, two notebooks with none (`meters`, `one_channel_many`). The guide shows `steady.svg` alone. Not decided. |
| 37 | minor | Stands | The eleven figures are as they were. |
| 38 | minor | Stands | None of the ten plots is drawn. |
| 39 | major | In part | Generators (D55, proposed; accepted with D61 on 2026-12-09); ramps (D56's ramped biquad, `svf`'s ramped design); `svf`'s ten responses, a high-pass among them, in `float` and `double`. Still missing: a run-time or fractional delay, `convert` to and from `double`, a multi-rate helper, a side chain or control input, partitioned convolution, and `float`, 8-bit, 20-bit and companded wire formats. |
| 40 | minor | Stands | `stft`, `istft` and the windows still have no Q4.27; `fft_fir_any` has no fixed-point form; `dither`'s card still leaves out q15 without saying why. |
| 41 | major | Done | `trial/` ran `delay` and `vco` (its `svf` gave way to CS), and its findings T1 to T14 are in `trial/README.md`. Its five decisions are open (step 4 above). |

Finding 26's numbers, then and now:

| | `ac41e3f` | `31e309d` |
|---|--:|--:|
| Public and core headers (`include/catenae`, `src`, `.h`) | 96 | 120 |
| Library lines, without generated tables | 23,897 | 29,932 |
| Test lines, without pinned data and compile-fail cases | 22,961 | 48,104 |
| Compile-fail cases | 110 | 151 |
| StrictDoc requirements, and the tests that cite them | (the `@req` form) | 610, 1,080 |

```sh
R=31e309d   # or ac41e3f
git ls-tree -r --name-only $R -- include/catenae src | grep -E '\.h$' | wc -l
git ls-tree -r --name-only $R -- include/catenae src | grep -E '\.(h|cpp)$' \
  | grep -Ev '_tables\.h$|async_bank_' | xargs -I{} git show $R:{} | wc -l
git ls-tree -r --name-only $R -- tests | grep -E '\.(cpp|h)$' | grep -v '^tests/compile_fail/' \
  | grep -Ev '(fingerprints|vectors|matrix_rows|reference)\.h$' | xargs -I{} git show $R:{} | wc -l
git ls-tree -r --name-only $R -- tests/compile_fail | grep -c '\.cpp$'
python3 scripts/check_requirements.py        # at 31e309d: 610 requirement(s), 1080 test(s)
```

## Decided the same day

The maintainer decided finding 36 on 2026-12-07, after this record was first written
(`PLAN.md` section 11.1). A notebook has two jobs: it is its page's measurement record, and it
is where the page's figures are drawn. It is not a document read on its own. Each chapter shows
at least one figure, its key one, and as many more as teach. They are drawn by matplotlib in
one style, `notebooks/figures.py`'s, which follows `steady.svg`, and exported as SVG into
`guide/src/figures/<notebook>/`, where `scripts/notebooks.py check` compares them byte for
byte. Each figure's digest moved from a printed line into its output's metadata, so the reader
no longer sees it (finding 37's tenth point).

The first point of finding 37 was looked into the same day, and the library is not at fault.
`fir_q15` is, bit for bit, an exact integer sum of its Q1.14 taps rounded once. The guide page
already says that what remains is the taps' own rounding. The notebook's sentence was wrong:
above its floor each fixed-point curve rises with the level for two reasons, each measured on
its own. Q15's taps make a filter whose difference from the golden design follows the signal
72 dB under it, and that difference is most of Q15's distance above about -20 dBFS. Every path
hands its output back as `float`, whose rounding is most of Q31's distance above about
-36 dBFS and of Q4.27's near full scale. The notebook now says so and draws both as reference
curves (`notebooks/what_arithmetic_costs.ipynb`, `guide/src/figures/what_arithmetic_costs/`).

## Findings 37 and 38, drawn

On branch `ccr-ccd245b7-spjknc`, each figure in its notebook (or by hand, for a structure), each
notebook checked by `python3 scripts/notebooks.py check NAME`. Eleven figures on six pages were
placed in the commits that drew them, with their notebooks: `d82eb15` (what_arithmetic_costs),
`0e1d703` (dynamics), `04b6113` (meters), `6b32b04` (loudness), `f8d756f` (two_clocks) and
`2d9825e` (long_filters). The rest were placed in nineteen commits of their own, from `0b3506a`
to `1498bf7`, and `b544d76` reworded a sentence of writing_a_stage's. Every page's text in those
commits was written by the Fable model (D53); every page was within its 1600 words, and those
that were full were shortened to make room. The maintainer then
raised the budget to 1700 words (2026-12-08), and the two figures that had waited for words,
`audio_callback`'s tails and `rate_and_latency`'s round trip, are placed too. Test signals,
whose notebook is CG's last part (`61494f1`), places its figure, pink noise's octaves and the
clip's tilt (`3ceb43c`). A filter that moves reached the branch from main without one; its
notebook draws the sweep, callback by callback, in the house style (`253ac9a`), and the page
places it (`2c31523`). So every chapter now shows at least one figure.

Finding 37, point by point:

- `what_arithmetic_costs`: above. The library is not at fault, and the notebook draws the two
  reasons the fixed-point curves rise.
- `rate_and_latency`, first figure: the legend is off the fundamental and the 5th harmonic's
  alias at 0.326, and each harmonic is labelled where it folds (`b30bc19`).
- `rate_and_latency`, third figure: each half-band is on its own output rate's axis (`b30bc19`).
- `dynamics`: the static curves are each stage's settled gain against a steady tone's level, the
  knee shaded and the line at 0 dB drawn (`0e1d703`).
- `audio_callback`, third figure: the flushed zeros are left out, and the figure says where they
  start, frame 380 (`62db4a1`).
- `long_filters`: the notebook prints and asserts both the design's 80 dB from 0.111 of the rate
  and the 90.1 dB from 0.13 (`2d9825e`).
- `rate_within_a_family`, guard band: the stop edge at 0.4530 and 70 dB are drawn, and the
  stopband's lobes magnified; the second, at 0.471, is 0.014 dB short of 70 (`54bff21`).
- `two_clocks`: the backlog has a scale of its own, and the estimate's axis shows the clamp's
  1,500 ppm (`f8d756f`).
- `bursts_and_buffering`: two panels, each axis named, no series under another (`3063e1c`).
- The printed `[ figure ]` lines are gone (`d82eb15`).
- The pages' notebook links to `blob/main` resolve: every notebook is on `main` but
  `test_signals.ipynb`, which this branch adds and whose link resolves when it merges.

Finding 38's ten plots are drawn: the dynamics burst (`0e1d703`); the spectral gate's bins
(`ee58f75`) and the squared windows against the natural code's 1.5 (`8e0eb5d`); the PPM on the
EBU bursts (`04b6113`); the loudness programme and a peak between samples (`6b32b04`); dither on
the edges (`9686638`); two_clocks' estimate in its three stages (`f8d756f`) and the block beat in
the output's spectrum, pushes of 47 standing in for frame-by-frame ones, which take minutes
through ctypes (`6de8d01`); the half-bands with a passband inset (`54bff21`), bridge's filter with
one phase picked out (`c03e465`) and tones stepped across its band (`0b3879c`); the long filter's
click (`2d9825e`); the annotated aliases (`b30bc19`) and the round trip's response (`99637e1`);
and instructions an output by format and core, read from `bench/baselines.json` (`cc8a873`).

Every chapter now has a figure drawn for it, Test signals' the last, from its notebook
(`notebooks/test_signals.ipynb`, `61494f1`). The structure figures are drawn by hand: the memory map, the two meetings, the FFT
engines, the two gates and About's map of the library (`605edf0`, `1034591`, `9a7bac5`,
`963dd9e`, `912c7da`).
