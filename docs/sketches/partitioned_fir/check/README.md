<!-- Copyright 2026 Timothy Place -->

# The independent check of the second sketch round (issue 131)

Throwaway evidence, as the rest of `docs/sketches/partitioned_fir/` is: one checker's own programs
over `../exchange/`, `../second/` and `../together/`, written without those sketches' test code,
and the report it returned on 2026-12-23. Nothing here is library code.

The checker worked in a scratch directory its report calls `V`. This directory holds that
directory's `src/` (the programs, here at the top), its three scripts and its `out/` (what the
programs printed). The scripts name `V` and the trees the sketches were built in by the paths they
had on the machine that ran them; set `V` at the top of each, and the audit tree in `build.sh`, to
run them elsewhere. `build.sh NAME SOURCE [plain|san|audit|auditsan]` builds one program over the
library's Release build with g++-13.

The lead ran these again on the same day, with the same lines printed:
`exchange_model` (25 PASS, `0 FAIL`), `measure2` (8 PASS, its one FINDING line), `rewrite` (finding
1 below: case 3 differs in 63 values of hop 5 with a fade at a Spread of 1 or more, and in none
with a step or not spread), `two_threads 5000 300` (`0 FAIL`), `two_threads_tsan 3000 300` (no
report, `0 FAIL`) and `two_threads_mistake_1 3000 300` (exit 12).

Its one refutation, finding 1, is the design's to answer: the serial latched with the design's view
does not cover a table written again in place and set again when a design of another view is set
before the next call, in a stage that fades and spreads.

## The report

```
INDEPENDENT CHECK of docs/sketches/partitioned_fir/{exchange,second,together} (issue 131)

Everything I wrote is under /tmp/claude-0/s/118044722914/scratchpad/pfir2/verify/ (V below). Nothing in the repository was written, no git command that changes anything was run, no process of mine is left running. My programs name no header of catenae/detail and no name of catenae::detail. g++-13 throughout; never more than two jobs.

SUMMARY
- One claim is refuted (finding 1, major, narrow): with exchange::fade and Spread >= 1, a table written again in place and set again, followed by a design of another view with no call between, gives a faded hop that is neither design's. The second README's 27 to 29 ("the serial with the view is enough") and 36 do not hold for that sequence.
- Two gaps in the exchange's wording (findings 2 and 3, minor and note). The safety rule itself, as stated, held against every schedule I could make.
- Every number in the three READMEs that I re-ran reproduces: deterministic outputs byte for byte, the four keys' count records equal in every field of 126 workloads, thread counts in kind. Two quoted numbers are printed by no program (finding 5, note).

FILES WRITTEN (all under V)
- src/xmodel.cpp: my own explicit-state model of the exchange, at the mailbox's own steps (post: begin the slot's write, end it, exchange the word; take: load, exchange, read the slot), table write begin/end, table read begin/end, generations kept relative to the acknowledged one. 2 to 4 slots; a stage that steps or fades; four callback orders; first table in slot 0 or elsewhere; stage reset mid-fade; exchange reset; the take left out at will; designs that view no slot; a mutant.
- src/xdiff.cpp: the real exchange_sketch.h, edge cases and a random-call differential against a 64-bit reference from eight first generations; `window` = 2^31 slot-less posts.
- src/xthreads.cpp: two real threads, exchange + sketch2 stage, my own reference, NaN poisoning of every table the rule frees; plain and TSan.
- src/myconv.h: my own partitioned convolver (the stage's order of sum), my own table designer, a long double linear convolution, my fade.
- src/drv.cpp: driver over second/partitioned_fir_sketch2.h (fade exactness, splits, packed table, random matrix of 32 instantiations with strict NaN poisoning, 2^32 sets).
- src/rewrite.cpp: the smallest reproduction of finding 1. src/share.cpp: the share enumerated, with a counting kernel of my own. src/acc.cpp: the designers' accuracy and refusals.
- src/quoted.py (a README's numbers searched in outputs), src/samejson.py (two count records field by field).
- build.sh, threads.sh, post.sh; rerun/{exchange,exchange2,second,second2,host,levels,audit2,together}.sh (the authors' commands again, into fresh trees under V/rerun/). Outputs: V/out/*.txt and V/rerun/**.txt.

A. THE EXCHANGE'S RULE (my model and programs)

Commands: `(ulimit -v 8000000; V/bin/xmodel 2)`, `V/bin/xmodel 3`, `V/bin/xmodel 4` (outputs V/out/xmodel_{2,3,4}.txt), each ends `0 FAIL`, exit 0:
```
PASS  1: no schedule reads a table written since its design was posted, or while it is written; the mailboxes' slots stay a permutation
PASS  1: in every reachable state, once the audio side has taken, settled and released, the control side has a slot
PASS  1: alone, the control side posts N - 1 designs with the first table in a slot and N with it in none
PASS  2: a slot free once its own generation is released (>=) is caught
PASS  2: a fading stage that releases straight after the take is caught
PASS  2: settled asked before the take and believed after it is caught
PASS  2: the same with 3 slots is caught
PASS  3: reset with a stage that steps, or one that fades and has settled, is sound and leaves the control side able to post
PASS  3: reset while a stage is mid-fade, the helper told the new design's slot alone, reads the old table written again (a FINDING)
PASS  4: no schedule reads a table written since its design was posted, or while it is written
PASS  4: once the audio side has taken, settled and released, the control side has a slot
```
Sample rows: `2 slots, stage steps, first table slot 0, take, run, release if settled: 262 states 524 steps; cannot post: 0 states; posts alone 1; largest distance between live generations 1`; `4 slots, stage fades, first table elsewhere, take, run, release if settled, stage reset mid-fade: 568147 states 1213952 steps; cannot post: 0 states; posts alone 4; largest distance between live generations 4`. Section 4 (the take left out at will, as form 4's gate does, and slot-less designs posted beside the slots'): `2 slots, stage fades, ..., takes left out at will, designs of no slot posted: 1007830 states 2383340 steps; cannot post: 0 states`.

Real header: `V/bin/xdiff 2000` (V/out/xdiff.txt), 19 PASS, `0 FAIL`, exit 0: the edge cases with 2, 3, 4 slots (first post before any take; a post never taken; `release()` before any take and twice; take with nothing; reset), and e.g. `PASS  2: from generation 4294967295, stage fades: 2000 runs of 3000 calls with 2, 3 and 4 slots, 16839826 answers compared, 1087650 slots handed out` (first generations 0, 1, 2147483632, 2147483647, 2147483648, 4294967040, 4294967280, 4294967295). `V/bin/xdiff_san 200` (ASan+UBSan): `0 FAIL`, exit 0.

Two threads (V/out/xthreads.txt, written by V/threads.sh): seven plain runs and five TSan runs PASS with no report, e.g.
`$ ./bin/xthreads 30000 2 0 0 0` -> `2 slots, Spread 0, form 0, first table slot 0, first generation 0: 30000 posts, 30000 takes, 37154439 calls, 20901094 hops (30000 faded), ...; 0 of 334417504 values differ, 0 not a number, 0 takes out of order / PASS`
`$ ./bin/xthreads 30000 4 0 16 2147483000` -> `... 30000 posts, 23224 takes ...; 0 of 2478016 values differ, 0 not a number ... PASS`
`$ ./bin/xthreads_tsan 3000 3 0 7 4294967000` -> `... 0 of 627776 values differ ... PASS`, exit 0.
Controls (the mistake, release straight after the take): `$ ./bin/xthreads 30000 2 1 7 0` -> `362064 of 3479376 values differ, 194576 not a number ... FAIL`; `$ ./bin/xthreads_tsan 3000 2 1 7 0` -> `SUMMARY: ThreadSanitizer: data race .../partitioned_fir_kernel2.cpp:38 in first_of<float>`, exit 66.

B. THE SECOND SKETCH (my driver and reference)

`V/bin/drv 70 strict` (V/out/drv.txt): 31 PASS, 17 FAIL, exit 17. The 17 are every fade row with Spread >= 1 of the random matrix, and are finding 1 (below). With the one sequence removed:
`VERIFY_CALL_AFTER_REWRITE=1 V/bin/drv 70 strict` -> 48 PASS, 0 FAIL, exit 0; `VERIFY_NO_REWRITE=1 V/bin/drv 70 strict` -> 48 PASS, 0 FAIL, exit 0. The same two under ASan+UBSan (`V/bin/drv_san 12 strict`): 48 PASS, 0 FAIL, no sanitizer line. At the audit level (`V/bin/drv_audit 70 strict`): the same 31/17 and 48/0, no check fails.
- Fade, before / within / after (8 rows, float and double, Hop 64, 120, 256, Spread 0 to the hop): `PASS  float Hop 64 Spread 0, fade: hops 5 and 9 alone fade (a design set and set back is not heard), every value my convolver's bits in one call and in calls of 1, 7, Hop - 1, Hop + 1 and random with calls of no frame; 0 values differ between the splits`. Against the long double sum, dB re the peak: float Hop 64 before -135.9, within -140.0, after -135.2; double Hop 64 -309.4, -313.8, -310.8.
- Packed table (8 rows, 3 by 2, absent paths, a first path absent, one long path and short ones, the table's unused part and every output NaN before the call): `0 of 11520 values differ from my convolver's, 0 NaN, 0 table values differ; worst against the long double sum -134.1 dB re the peak` (float), -309.0 and -309.3 (double).
- Random matrix, e.g. `PASS  double 2 by 2, Hop 16, Spread 0, fade: 70 scenarios, 2169 calls (28 of no frame), 615 hops (342 faded), 806 sets, 267 rewrites in place, 37 resets, 857 tables made NaN; 0 of 19680 values differ, 0 NaN, settled() wrong 0 times, the count written wrong 0 times, 0 table values differ from my designer's`. Strict poisoning: the moment `settled()` is true every table but the configuration's is made NaN; unsettled, every table but the configuration's and the last completed hop's. No stale read was found: 0 NaN in every row of every run. Control (`VERIFY_NO_REWRITE=1 VERIFY_POISON_EARLY=1 V/bin/drv 70 strict`, the old table poisoned before the stage says settled): 33 fade rows FAIL, e.g. `13032 of 29040 values differ, 13032 NaN`.
- `VERIFY_CALL_AFTER_REWRITE=1 V/bin/drv 2 strict wrap`: `Spread 7, fade: serial 0 after 2^32 sets; values of hops 0 to 5 that are not the table's ...: 0 0 0 0 16 0` (and 0 at Spread 0): the README's finding 29 as stated, one hop.

Share (`V/bin/share`, V/out/share.txt; `V/bin/share_san` under ASan+UBSan the same, 6 PASS, 0 FAIL):
```
PASS  every Spread from 1 to 640, 1469 values of T from 0 to 69820, count from 0 to 700: 659052160 triples, closed form wrong 0, stepped wrong 0, stepped in one jump wrong 0
PASS  nine Spreads from 641 to 32768, 55 values of T to 2^31 - 1, count from 0 to 33000: 16335495 triples, closed form wrong 0
PASS  Spreads 4097, 32767 and 32768, 36 values of T below 2^25: 2556108 triples, stepped wrong 0, stepped in one jump wrong 0
PASS  calls of 1 to 256 frames, a design set before each call of hop 3 in turn (to the 40th): every call sums the formula's terms; in calls of 64 the worst call of a faded exchange is 18 terms at Spread 128, 18 at 192, 21 at 256 and 32 not spread
```
against min(T, ceil(T count / Spread)) in 64 bits; the terms counted by a kernel of my own. The per-call counts are the README's finding 38's (7, 7 + 10, 0, 4 + 4; 7, 7, 0, 4 + 14).

Designers (`V/bin/acc`, V/out/acc.txt; `V/bin/acc_san q` clean): see finding 4.

FINDINGS

1. MAJOR (narrow). Fade with Spread >= 1: a table written again in place and set again, then a design of another view set, no call between: the faded hop is wrong. `V/bin/rewrite` (V/out/rewrite.txt; mono, 4 partitions, Hop 64, calls of 8, 40 frames into hop 5; the sanitized build prints the same lines):
```
Case 3: A written again in place and set again, then B set, no call between
  case 3, Spread  0, step: values of hops 0 to 8 that differ: 0 0 0 0 0 0 0 0 0
  case 3, Spread 32, step: values of hops 0 to 8 that differ: 0 0 0 0 0 0 0 0 0
  case 3, Spread  0, fade: values of hops 0 to 8 that differ: 0 0 0 0 0 0 0 0 0
  case 3, Spread  1, fade: values of hops 0 to 8 that differ: 0 0 0 0 0 63 0 0 0; the largest difference -3.2 dB re the output's peak
  case 3, Spread 32, fade: ... 0 0 0 0 0 63 0 0 0; the largest difference -3.2 dB re the output's peak
  case 3, Spread 63, fade: ... 0 0 0 0 0 63 0 0 0; the largest difference -13.2 dB re the output's peak
  case 3, Spread 64, fade: ... 0 0 0 0 0 63 0 0 0; the largest difference -13.2 dB re the output's peak
```
Case 5 (B set, A written again and set, B set) prints the same. Cases 1 (A rewritten and set), 2 (the README's own finding 27 sequence) and 4 (case 3 with a call of no frame between) print 0 everywhere. The expected hop is the fade from A's new values to B, which is what the stage itself writes not spread, and spread once a call of no frame stands between: so a zero-frame call changes the output. Cause, read in partitioned_fir_sketch2.h `take_design()` (line 1123): where the configuration's view is not the latched one, the latched design's serial is never compared, so the old design's spread partial sums, made from the table's earlier values, are kept and finished over the table's new ones. The configuration holds one serial, the newest, so it cannot say whether the latched design was set again. This refutes "the serial with the view is enough, and the rule that remains is one sentence of the card" (second README 29) for a sequence that sentence allows, and 27's "0, at Spread 1, 32, 63 and 64, step and fade" covers only its own order. measure2 and the eight mutants do not see it. It cannot arise under the exchange's bookkeeping (a slot in use is not handed out), which the together README's 56 says; it arises for a host with no bookkeeping, which is whom the serial is for.

2. MINOR. `exchange.reset()` with `first_is(the new design's slot)` while the stage is mid-fade frees the old table the stage still reads. Model, section 3: `2 slots, stage fades, ..., exchange reset any time between calls: 386 states 820 steps; VIOLATED: the audio side reads a table the control side is writing`, shortest schedule 19 steps (post generation 1 in table 1; take; run, the hop not out; the callback returns; `exchange.reset()`, `first_is`; `free_slot gives slot 0`; `control: begins to write table 0`; `audio: begins to read the old table 0`). With the reset only while the stage has settled, or with a stage that steps, no schedule violates. The exchange README's finding 9 says "for neither side running" and states nothing of the stage: it needs "and the stage settled, or reset too".

3. NOTE. Slot-less posts are unguarded in the type as built. `V/bin/xdiff window` (V/out/xdiff_window.txt), on the real header:
```
  2147483648 designs that view no slot posted, none taken: posted() 2147483648, released() 0
  acquire() gives slot 1
  a design that views slot 1 posted as generation 2147483649; it is not taken
  acquire() again gives slot 1 (none is 2); retired(2147483649) is 1
  the audio side now takes generation 2147483649, whose design views slot 1
```
The exchange README's finding 3 says such a post "needs a guard" and its finding 13 offers slot-less designs posted through the exchange with none. It takes 2^31 posts with the audio side not taking. In the model (2 slots) slot-less posts inside the window are sound.

4. NOTE. The own-type designer, my measurement (float, my own taps): against a long double transform the own-type table is 9 to 13 dB less accurate than the double designer's (`-137.2 dB and the double designer's -148.9 dB` at 3 by 2 Hop 64; -138.5 / -149.2 at Hop 256; -134.8 / -147.5 at one path of 96,000 taps, Hop 1024), which the README does not state; the output does not show it consistently (`-134.6 dB re the peak with the own-type table, -135.7 with the double designer's`; -134.4 / -133.5; -131.5 / -134.1 at Hop 480; 2 s falling 60 dB -130.7 / -131.3, -134.3 / -135.1, -132.1 / -134.0; uniform -124.3 / -123.3, -128.5 / -130.6), so README 41's conclusion holds within 3 dB either way. In double 0 values differ. Refusals: as README 43, and two things more: `64 taps of a 32nd of it: own-type designer: refused (status 2: out of range ...), 65 of 65 bins written, 0 past the table` (made at a 64th; the double designer makes all three), and a refused own-type call has written the whole table (65 of 65), where the README says "in part". A table one bin short, `most_partitions` below a path, a NaN or infinite tap: refused with 0 bins written by both; nothing is ever written past the table.

5. NOTE. Two quoted numbers are printed by no program: the second README's "1,500 frames compared" (a comment, measure2.cpp line 1612) and "150 cells" (15 printed rows of 10 scenarios, counted by hand). The thread programs' counts are one run's (the READMEs say so): e.g. exchange `3 slots ... posts 1518363 never taken 518363` was 1594631 / 594631 in my run; together's finding 55 "4 FAIL ... 5 in an earlier run" was 2 FAIL in mine; its finding 53 and 58 figures differ likewise. Every such row reproduces in kind (PASS/FAIL, exit status, report or none).

6. NOTE. The second README's counts section and the together README both number findings 52 to 64 (the second's 52 to 64, together's 52 to 76); "finding 57" names two things.

WHAT HELD, AND HOW I TRIED TO BREAK IT
- The rule as stated ("the storage a design views, posted as generation g, may be written again only once a generation after g is released"): no schedule reads storage rewritten, at the mailbox's own steps, 2 to 4 slots, both sound callback orders (form 0 and form 3), form 4's gate (takes left out at will), stage reset mid-fade, first table in slot 0 or elsewhere, slot-less designs within the window; the wrap by `reset_at` from eight first generations on the real header and by two threads from 4294967000 and 2147483000 under TSan. Liveness: 0 states where the control side cannot post after a release. My model catches the `>=` mutant and both callback mistakes, so it is not blind.
- Edge cases: first post before any take, a post never taken, `release()` twice and before any take, take with nothing, reset: PASS on the real header.
- Fade exactness before, within, after; a second design mid-fade; a design set and set back; splits of 1, 7, Hop - 1, Hop + 1 and zero-frame calls; reset mid-fade: every value my convolver's bits, except finding 1's sequence.
- No stale read after `settled()`; `settled()` never wrong (it is false from `set_design()` itself, as together's 59 says).
- The share, closed and stepped, to T = 2^31 - 1 and Spread 32768; the per-call term counts.
- The packed table with absent paths; a design longer than the ring's binding is cut as together's 69 says.

THE AUTHORS' COMMANDS AGAIN (fresh trees under V/rerun/; all reproduce)
- exchange: `exchange_model` 25 PASS, `0 FAIL`, byte for byte the authors' output, and the same bytes at audit and under clang++-18; model mutants 1 2 3 5 6 7 each exit 0 as designed; `exchange_sizes` and `nm` byte for byte; threads and reporting `0 FAIL` at boundary, audit, clang; TSan runs no report; thread mutants 1 to 4 exit 4, mutant 6 exit 2; TSan mutants 1, 2, 3, 6 exit 66, mutant 4 exit 4. Warning sets: 0 lines from g++-13 and clang++-18 at C++17, 20, 23. `exchange_count.py mps2-an386`: the README's table (post() 32.0/91.0/339.0, take() 29.0/36.0/180.0, release() 25.0, acquire() 54.8, mailbox::post 23.5/30.5/174.5 ...) reproduces. Interrupt images under QEMU on M4F, M33, M55: `0 FAIL`; mutants 1 and 2 exit 4 and 3 (FAIL), `4,457 torn of 17,917` found.
- second: `measure2` (380 lines) byte for byte at GCC boundary, GCC audit and clang; `measure2_stepped` and `measure2_san` the same lines; `unbound 1 2 3` check 65 at audit; `mutants.sh` 8 of 8 FAIL; `warn.sh` 0 diagnostics, the control 3, six times; `arm.sh` equal but for paths (passes / REFUSED on 21 symbols, 23,168 and 38,844 bytes, 33,038,209). 44 `pfir2_verify_*`: each `0 of 4096` or `0 of 8192`. `count.py` on m4f, m33, m55 and host into my directory: `126 workloads in mine, 126 in theirs, 0 differ in some field` on each of the four keys (the authors' host tree was older than the library it links, so I built it afresh, 361 steps, 0 warnings). `table2.py` byte for byte the authors' saved output; of 164 numbers the counts findings quote, 163 are in its output (the other is 8388608, a source constant). `fused.sh`: `<main> (126 images)` on M4F and M33, `<main>` and `<_dtoa_r>` on M55.
- together: `refused`, `in_chain`, `lengths`, `terms`, `terms_gated` byte for byte; audit `in_chain` and `lengths` byte for byte the authors' audit outputs, `lengths 4 5 6` each `check 73 failed`; `two_threads`, `_tsan`, `_san`, `_ahead`, `_ahead_tsan`, `_gated`, `_gated_tsan`, audit, clang: 18 PASS (12 rows and 6 schedule rows), `0 FAIL`, no report; `mistake_1` and `mistake_2` 6 PASS 12 FAIL exit 12, their TSan builds one report exit 66; `first_slot` 2 FAIL (run-dependent), TSan exit 66. "the most callbacks from a design applied to the stage settled 4" in every row.
- Of the numbers the three READMEs quote (86 exchange, 122 + 164 second, 86 together, by src/quoted.py), none failed to reproduce apart from finding 5's.

WHAT I DID NOT DO OR CHECK
- Hexagon, the soft-float M4, CMSIS-DSP and vDSP; arm64; any weak-memory model (my model is interleavings of sequentially consistent steps; TSan ran on x86-64 only; the boards under QEMU are one core).
- The first sketch's README and its counts (docs/sketches/partitioned_fir/README.md).
- My model with 4 slots has no section 4, and slot-less posts are explored with 2 slots only (3 passed the program's memory limit); the model's stage is abstract (it reads "the old table" and "the new"), and `reset_at` is not modelled (the wrap is by translation in the model and by the differential on the real header).
- In-place rewrites with fade and Spread >= 1 are verified only with a call after each rewrite, since finding 1 fails the rest; I built no mend and tested none.
- xthreads ran plain and under TSan, not under ASan+UBSan; `drv ... wrap` at -O2 only.
- The level-of-fade figures (second 39 and 40), the zero-latency composition (45 to 47) and the bytes tables were reproduced by re-running measure2, not measured by a program of mine.
- In V/rerun/second/verify44.txt the "exit" field is my pipeline's, not the program's; the printed "0 of" lines are the result.
- My first audit build of the second sketch failed to configure (I left out two of the README's arguments); V/rerun/audit2.sh is the README's command, and its result is the one above.
- No time was measured or quoted.
```
