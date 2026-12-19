<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the design of the line and the multitap

The audit is `2026-12-18-taps-design.md`: 46 findings, 8 of them major, on `docs/design/taps.md`
and its sketch at `130985f`. This file records what was done about it. It is a record: it is not
kept up to date with the design, and where the two differ the design is right, and `PLAN.md` over
both. Nothing of the line or the multitap is built, and no contract header has changed.

"Design" below is `docs/design/taps.md` at the commit that adds this file, and a number one of
its sections. The sketch was revised with it, over `9f0203a`, pull request 146's head: the patch
(`line.patch`), the multitap (`multitap_sketch.h`), `measure.cpp` (now nine sections, `measure N`
running one), the workloads' driver (32 workloads where there were 16), `count.py`, `table.py`
and `line_table.py`. The numbers below are the revised sketch's, each with the program that
prints it, written as the design writes them. The sketch's `README.md` has each command in full.

The sketch as it was audited is kept in `docs/sketches/taps/as_audited/`, and the lead's
programs in `docs/sketches/taps/audit/` build against it, so `checks.sh` still prints what the
record quotes. The record names `130985f`; that branch was since rebased over pull request 146's
last commit, and `8c4f7e3` holds the same sketch and design.

## The decisions

The audit left nine choices to the maintainer, Q1 to Q9, each with the lead's recommendation.
The maintainer answered them on 2026-12-18, each as recommended. They are the design's H9 to
H17, in order.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| Q1 (findings 1, 7, 22) | `mix` is not tap.multitap~'s pan; the Hexagon cost H5 was chosen at was not the shipping build's; the joint is workspace. | H9. H5 stands. The card and page state that `mix` ramps coefficients and not a pan: a pan across over 960 frames dips to -3.01 dB, a change to any coefficient starts every ramp again, and a host's new matrix every 64 frames along the equal-power path holds -0.012 dB. The cost is stated on each key in the ratchet's build: the `mix` of 8 to 2 adds 35.1 to 38.1 instructions a frame where `float` is hardware on a Cortex-M against 45.0 to 67.5 for a sum inside, and 55.8 packets on Hexagon against 13.0 to 16.1 (`table.py`). The memory is stated: 2,308 bytes of workspace and 196 of `mix`'s state at 8 taps, 16,132 and 1,492 at 62 (`measure 1`). A pan stage is an issue of its own after CH. | design 2.1, 4.7, 4.8, 4.9, 8 |
| Q2 (2, 19, and 3) | One `glide_frames` for every tap re-tuned every running glide. | H10. Each tap keeps the two words its glide started with. A design's `glide_frames` reaches a tap only in the design that gives that tap a new time; a `glide_frames` of 0 jumps the taps whose time is new. `measure 7`: tap 0 rests on the same frame, and 0 of its 300,000 values differ, whatever length tap 1 is given 72 frames in (48,000, 4,800 or 0). A tap's state is 48 bytes in `float` with a truncated or linear read, 56 with Hermite, 96 in `double`. One tap's own corner remains, stated with `measure 8`'s numbers. | design 4.3, 4.4, 4.7; `multitap_sketch.h` |
| Q3 (3) | The library's fixed-point `feedback_delay` did not take a running glide's speed to a new glide's scale. | H11. Fixed in pull request 146, `9f0203a`: where a design is taken up with a glide running the speed is shifted by the difference of the two sigmas, toward zero where it narrows and saturated where it widens; the requirement, the model and the battery follow. | pull request 146; design 5 |
| Q4 (18) | The read point's `int64` overflows in the library's `feedback_delay` in `float` and `double`, on `main`. | H12. A pull request of its own after 146 merges and before CH's first. The sketch's step saturates, and `measure 8` runs the audit's case under the sanitizer: the point runs to 2.14748e+09 frames, is held, and the tap rests. A step that does not saturate fails that build. | design 4.4, 10 |
| Q5 (20, 3) | The refusals where the two stages differ, and the longest time. | H13. `feedback_delay`'s: a fraction at the longest time is `out_of_range`, a truncated read's fraction is accepted and dropped, `glide_frames` at most 2^24, the longest time 2^31 - 1 less the read's `before` in every format. `measure 9` prints each. Fixed point's 8,388,607 frames are not carried. | design 4.2, 5 |
| Q6 (12, note 38) | What the line checks. | H14. The audit level only, with finding 12's set and three more (`line_frames_for`, `line_most_frames`, `before`), each `check::index_out_of_range`; no clamp. The bounds a stage holds a time to are `line_least_frames` and `line_most_frames`, for a frame it names. | design 3.3, 3.4; `line.patch` |
| Q7 (8) | The order of the loop was measured for one read. | H15. Not contract. Counted in both orders in the ratchet's build on five keys for fourteen shapes: truncated frame by frame, Hermite tap by tap, and linear frame by frame (cheaper at rest on four keys of five by 3.4 % to 14.5 %). The line is `Chunk - 1` frames longer for every read. | design 4.3, 4.8 |
| Q8 (13, 17) | What the freeze takes in. | H16. The aggregate with its three members public, inside the freeze; finding 13's six points settled (below); the frozen surface listed. | design 3.2, 3.8 |
| Q9 (3, 34) | A model before fixed point. | H17. Yes. The design says what the model is written from and what it is asked. | design 5, 10 |

## What the revision found that the audit did not have

- **The kernel's copy is a code generator's effect.** Finding 15 asked that a kernel work on a
  local copy of the line. On the M4F, eight Hermite taps at rest tap by tap cost 239.4
  instructions a frame through the state, through one copy made in the kernel and through one
  copy made by `run` and passed in, all three; a copy of `run`'s copy made for each chunk costs
  207.1, with the same bits. Hexagon's clang counts the two forms within 3.5 % of each other.
  The design states it and promises nothing of it (design 3.6; the sketch's `README.md`).
- **Three probe sets pass a ceiling over the patch, not one.** The audit found `delay_line`'s
  `stack.reset` past its ceiling on the two M4 keys. Measured for the three sets on five keys:
  `feedback_delay`'s and `feedback_delay_fixed`'s `stack.reset` pass theirs too, 76 to 84
  against 80, and `delay_line`'s `code.reset` passes its own, 372 to 386 against 384; on the M33
  and the M55 the three sets' `stack.reset` reach their ceilings. Hexagon has nothing above
  (`line_table.py`).
- **Two other orders of the reset do not bring the frame back.** `bind`'s stores ahead of its
  loop leave the stack as it is and bring `code.reset` to 382; a local line bound first takes
  the stack 8 bytes higher still. So the first pull request records the ceilings again (design
  3.5, 9 item 14, 11).
- **Four Hexagon rows pass the gate over the surface as settled, and one of them rises.** The
  audited patch moved one, a fall of 12.74 %. With the audit checks, the bounds as functions
  and `Read` deduced, three fall past it (-4.03 %, -5.17 %, -12.74 %) and
  `delay_line_truncated_f32` rises 5.79 %, every checksum the same. The rise is the design's
  first stop, and is the maintainer's to see (design 3.5, 9 item 14, 11).
- **The mix after the taps and the sum inside print one checksum on every key**, in the ratchet's
  build (`table.py`).
- **Pull request 146's own probes.** Measuring the plain tree's probes found
  `feedback_delay_fixed`'s `code.process` and `unit.text` above their ceilings on the M4 without
  an FPU and `code.process` on the M55, from that pull request's last commit, before its Bench
  run reported them. They are recorded again in that pull request.
- **The two library stages read through their state in the patch**, not through a copy, and
  their Cortex-M rows do not move; the design says which form is counted.

## Major findings

| Finding | What was done | Where |
|---|---|---|
| 1. `mix` is not tap.multitap~'s pan | Q1, H9. The card's limits state the dip, the re-timing and the host's remedy, the first two from the lead's `pan`, the third the audit's. 2.1 and 6.3 follow: the example's host moves a pan along the equal-power path, and the notebook measures the dip and the remedy. | design 2.1, 4.7, 6.3 |
| 2. One `glide_frames` parks a moving tap | Q2, H10. Each tap's own two words; `measure 7`. A `glide_frames` of 0 jumps only the taps whose time is new, and the design says so. | design 4.4; `multitap_sketch.h` (`take_design`) |
| 3. The fixed-point speed's scale | Q3, H11, in the library; in the design, each tap keeps its sigma and a tap given a new time in the middle of its glide has its speed taken to the new scale; the longest time is stated with its reason; the glide's words are 12 bytes and the design holds 61 taps. Section 5 no longer says "no numeric design of its own". | design 4.2, 5 |
| 4. The hold | The sketch holds every time to the line its state holds, `line_most_frames<Read>(length, -(Chunk - 1))`, where a design is taken up and on each gliding frame. `measure 6`: the audit's case reads 0 of 3,900 values wrong in each read, under the address sanitizer. `longest<Read>()` is gone. The card gains `delay_line`'s row for a longest not the one bound. | design 3.2, 3.3, 4.3, 4.7; `multitap_sketch.h` |
| 5. The account of CatTools | 2.2 and 2.3 are written from the files as the audit read them: a table of the five, what each keeps and whether the line holds it. One stage, not three. 2.1 no longer lists CatTools' stages as what the line is for. | design 2.1, 2.2, 2.3 |
| 6. The probes | The sketch measures the three sets on five keys before the patch and after, and the link gate on four. 3.5 says what it found; section 11 has the ceilings beside the rows. | design 3.5, 11; `line_counts/`, `line_table.py` |
| 7. Contraction | The workloads are built at the compiler's default, as the ratchet builds a header stage's, and counted again on five keys; the host's two programs keep contraction off, as the battery does, and `CMakeLists.txt` and the README say which. 4.3, 4.8 and section 8 are reworded for every key. | design 4.8, 8; `CMakeLists.txt`, `counts_<key>.json` |
| 8. The order | Q7, H15. Fourteen shapes in both orders, three reads at rest and gliding, one tap, one of eight gliding, stereo, the mix, the sum inside and the worst calls. The 11 % of the memory paragraph is stated by key: 12.5 % to 12.7 % on three keys, 0.3 % without an FPU, and 6.0 % the other way on Hexagon. | design 4.3, 4.8 |

## Minor findings

| Finding | What was done | Where |
|---|---|---|
| 9. The forward recipe | Stated in its two cases; `measure 5` reads 8500.0 and 8000.0 in `double` and in q31. | design 3.3 |
| 10. The frame a time is counted from | The rule is stated for any `from`, its two halves told apart, with the three stages as instances; `line_least_frames` and `line_most_frames` take the frame. `measure 5`: 754,120 reads from every frame of lines of 1 to 17 frames, 0 failed. | design 3.3; `line.patch` |
| 11. `frames_for` wraps | The second way: a free function with a stated precondition, a public constant `delay_read_longest<Read>` a designer refuses by, and an audit check. `delay_line`'s designer refuses by it in the patch. | design 3.3, 3.4 |
| 12. The audit checks | `push`, `bind`, `after`, `before` and `frame` are checked with the reads; both batteries pass at the audit level over the patch. The two misuses no check can see are stated as the stage's. | design 3.4 |
| 13. The surface in six places | 1: the design says `feedback_delay` writes through `values`, the form counted. 2: `oldest_in` is private and `oldest` gone. 3: the numbers are defined in the line's header, not aliased. 4: `longest<Read>()` is gone for `line_most_frames`. 5: `before(index)` is added, and `before(write)` is the newest frame. 6: no member commits `write`; the design says it is the stage's to keep, as a choice. | design 3.2, 9 items 9 and 12; `line.patch` |
| 14. `.template` | `Read` is deduced in `sum` and `read`; `line_frames_for` is a free function. Neither stage has the keyword in the patch. | design 3.2 |
| 15. "Without knowing" | The sentence is gone. What a copy buys was measured (above). | design 3.6 |
| 16. The weights' domain | [0, 1] in `float` and `double`; the card states the bound on a read's own weights. | design 3.3 |
| 17. The freeze, written twice | The item is gone from section 9; what the freeze takes in is 3.8. | design 3.8, 9 |
| 18. The point's overflow | Q4, H12 for the library. The sketch's step saturates, and the shared glide carries it. | design 4.4 |
| 19. "Stops there" | Reworded: the point runs past, the tap reads at its least time and leaves with a kink; the card's table is `measure 8`'s. | design 4.4, 4.7 |
| 20. The refusals | Q5, H13. Listed as the multitap's own with each status; the sketch's `make()` refuses them and `measure 9` prints each. 4.1 says "at any time both designers accept". | design 4.1, 4.2 |
| 21. "62 taps" | The design holds its spec and the glide's words and nothing else; the count is stated for each format, 62, 30 and 61, with a fixed-point row. A tap's state is stated with its own words. | design 4.2, 4.3 |
| 22. H5's memory | A section of its own, for 8, 16 and the most taps at one channel in and at two. "Fits" is said of one channel in. | design 4.2, 4.9 |
| 23. The comparison's reach | Stated: the point's state everywhere, the output at or above that stage's least time, a model elsewhere. `measure 3` runs to rest, tries the truncated read, and compares bits. | design 4.4, 6.1, 11 |
| 24. The fold | The feedback delay's card's sentence, with s defined. | design 4.7 |
| 25. TapTools' ramp | A paragraph, with the audit's numbers quoted as the audit's and the notebook to measure them again. | design 4.4, 12 |
| 26. The limits left out | A moving read's error, reading backward, and how long a tap stays gliding, the last with `measure 7`'s three glides beside the audit's range. | design 4.7 |
| 27. The line still filling | Each workload runs 157 calls that are not counted first. The M4 without an FPU now counts 2,752.9 a frame for eight taps at rest. | design 4.8; `taps_main.cpp` |
| 28. 29 rows, and the shared glide | The 29 are counted before and after on five keys, the four designers' rows not moving. The shared glide is listed as not done and the second pull request has the first's stops. | design 3.5, 11, 12 |
| 29. The baselines | Each row more than 2 % from its baseline is quoted, on every key, before the patch and after. | design 3.5; `line_table.py` |
| 30. The first form | The explanation is gone from the design. The record stays in `as_audited/line_counts/` as a number. | design 3.5 |
| 31. The worst calls | The table is of the chosen order, and a workload takes up eight new times before every call: 1,195.5 a frame on the M4F and 440.7 on Hexagon at worst. | design 4.8 |
| 32. Section 9 | Complete as the revision can make it: the names, the sum's format as surface, the spec's members and setters, `stage.h`, the check's code, `has_exact_latency`, and what findings 11, 13, 17 and 20 settled. | design 9 |
| 33. The glossary | Section 7 is written from the file: *tap* at three senses, a *line* row, *chunk* amended, and what becomes of `span`, `least_frames` and "reach". | design 7 |
| 34. The files | Listed by pull request. The reads' requirements stay `delay_line`'s. The C ABI's sections have other names than `line_*`. The line example's battery is not in the main image. Fixed point has its model first (H17). | design 6.1, 6.3, 6.4, 10 |

## Notes

| Note | What was done | Where |
|---|---|---|
| 35 | `Chunk - 1` is said to be exactly right, and the tail a bound up to a frame long, with the audit's three numbers. | design 4.3, 4.5 |
| 36 | The two orders write the same values, and the design says that does not reach a NaN's bits. | design 4.3 |
| 37 | One sentence where a call takes up the design. | design 4.3 |
| 38 | The clamp's cost is quoted as the audit's; H14 took no clamp. | design 3.4 |
| 39 | 16 bytes on the host and 12 on the Cortex-M keys. | design 3.2, 3.8 |
| 40 | The member is declared through an alias in both stages; the patch still qualifies `feedback_delay`'s, which the design says. The one source that no longer compiles as it did is stated. | design 2.3, 3.7 |
| 41 | H5 reads "no sum of taps of its own"; a tap's read saturates, and section 5 cites the four requirements that apply. | design 1, 4.7, 5 |
| 42 | `before(index)` is added. A member that steps by k frames is not, and is listed as a choice. | design 9 item 9 |
| 43 | 2.1 and 2.2 say what tap.multitap~ has that the multitap does not: a read and a count of taps set at run time, and its floors. | design 2.1, 2.2 |
| 44 | `feedback_delay`'s loop stage is in the list. The compile-fail cases are the multitap's own. | design 4.6, 6.1 |
| 45 | The message is an assert of the multitap's own. No patent search for gliding taps was made, and the design says so twice. | design 4.2, 11, 12 |
| 46 | Like for like: 25.9 against 29.2. The README names `9f0203a`, says how the records before the patch are made, and `count.py` takes its count of jobs. 8 bytes a tap's time, 9,666 and 9,603 are `measure 1`'s. Of the 82 tests 11 are the DC blocker's. `line_table.py` names no row that did not move as a fall. | design 3.5, 4.8; the sketch's `README.md` |

## What the revision did not do

- The multitap is still not a stage through the library's chain, the glide is not shared, and
  fixed point has no model yet: design 12.
- The audit's reviewers' programs do not survive, so what only they measured is quoted as the
  audit's and marked to be measured again where it lands: TapTools' ramp beside the glide, the
  host's remedy for `mix`'s dip, a clamp's cost, the port of `scrub.h`, the outside stage, and
  the fixed-point tap composed from the two stages.
- The kernel's copy is measured in `float` only.
- The four Hexagon rows and the ceilings are not recorded again here: they are the first pull
  request's, from its own Bench run.
