<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the key's design

The audit is `2026-12-11-key-design.md`: 60 findings, 6 of them major, on `docs/design/key.md`
and its sketch at commit `00ada24`. This file records what was done about it. It is a record:
it is not kept up to date with the design, and where the two differ the design is right, and
`PLAN.md` over both. Nothing of the design is built, and no contract header has changed.

"Design" below is `docs/design/key.md` at the commit that adds this file, and a number one of
its sections. The sketch was revised with it: the patch, `key_sketch.h` and every program, with
two programs added, `harness_check.cpp` and `length_check.cpp`. The numbers below are the revised
sketch's, each with the program that prints it, written as the design writes them (its opening
table): `host_check`, `chain_check`, `harness_check`, `length_check` with its case, `measure`
with its section, `refusals` with its case, and `table` with its number, over the counts made
again on the four cores. The sketch's `README.md` has each command in full.

The lead's checks under `docs/sketches/key/audit/` were left as they were, and run again over the
revised sketch. `lead_stage in_place` now prints "0 of 96000 samples differ, by up to 0.00 dB":
the filter reads its input. `held` prints what it printed, which is what K23 means and what the
reworded promise states. `mono` prints what it printed, since it builds its mono key of each
frame's magnitude and not of the sample, which the design no longer says (finding 7).
`agc_sum` prints what it printed: by K33 the channels add. `refusal_counts.sh` loops over the
thirteen cases the sketch had; `refusals.sh` now prints every message of all 24, one each. The
expander's workloads under `audit/` still count what they counted; the sketch's own workloads now
carry the same comparison (finding 4).

## The decisions

The audit left seven choices to the maintainer, Q12 to Q18, each with the lead's recommendation.
He answered them on 2026-12-11, each as recommended. They are the design's K31 to K37, in order.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| Q12 (finding 5) | K20 puts the harness after the keyed stages, and section 11 had rows and a probe in the first and third pull requests. | K31. Each pull request brings the ratchet's rows and the probe's figures of what it builds; K20's "then the harness" is the generic harness's checks of a key and the probe set `key`, in the last. | design 7.2, 11 |
| Q13 (1, 2, 22) | A holder could not tell a key from a control with the two traits it had, so refusals printed in pairs; the held form's promise contradicted K23. | K32. `has_controls` is a control besides the key, `has_key` the key, and the published list is walked as a list. The held form's promise, the control page's rows, the traits' shared refusals and the harness's driver are reworded. | design 3.1, 2.3, 7.1, 11 |
| Q14 (8) | A keyed leveler's powers add, so a mono key reads 3 dB below a stereo key of the same programme. | K33. They add, as an unkeyed leveler's do, and the card states the 3.01 dB and the weight of 2 that restores it. | design 5.2, 5.4 |
| Q15 (4) | The keyed expander cost a third more than its unkeyed self, which was never counted. | K34. The expander's loops write its rest in their source, and the counts carry the unkeyed expander. | design 2.3, 5.1, 5.3, 11 |
| Q16 (16) | A keyed stage whose filter holds a view did not say so, and D54 was not addressed. | K35. `holds_view` and `is_chain` follow the filter, and D54's 512 bytes the filter's. | design 4.3, 11 |
| Q17 (34) | The key's contract page was undecided. | K36. A section of `docs/contracts/control.md`. | design 2.3, 10, 11 |
| Q18 (31) | K22's two spellings are two types, or an alias D24 refuses; the example and the Leveling page write the weighting alone. | K37. Two types with the same bits, said so; the example and the page move to the `detect` form in the fourth pull request. | design 2.3, 4.5, 7.4, 11 |

## What the revision found that the audit did not have

- **The chain's refusals in a key's words cost no new test of the call's facts.** Each of the
  eight facts is asked of the controls' entries and of the key's apart, and a key's message is
  printed where the controls pass. With it every one of the 24 cases prints one message, the
  holders' included (`refusals`). Two of the control's messages name both, since a bare span is
  neither and a type is one stage's whatever it takes (design 3.2).
- **The expander's rest is cheaper keyed than unkeyed.** Counted like for like, the keyed
  expander writing the input where it is open and at rest costs 120.9 instructions a stereo frame
  on the M4F against the library's 130.9, and the sketch's unkeyed expander, with the same
  branch, 130.9 too (`table` 1). In q31 the library's expander is 214.4 and the keyed one 147.6,
  the same bits; the difference was not traced, and the third pull request counts the library's
  loops as K34 writes them (design 5.1).
- **A filter not in place reading the input is cheaper.** The de-esser's filter now reads the
  input and writes the workspace in `float`: 25.8 instructions a stereo frame on the M4F above the
  unfiltered compressor, where the copy made it 29.4 (`table` 2; design 4.4).
- **The flush's limit is wider than a gate's.** Behind a delay of 300 frames a keyed gate holds
  a hit at its range, 60 dB down, in the flush where the key's last frames would pass it 2.16 dB
  down, and a ducker does not duck it at all where it would by 4.31 dB (`measure flush`). The
  card states it, and says that a caller who wants the tail detected gives its last frames by
  `process` (design 3.5).
- **Through a chain on the M4 without an FPU** the keyed call costs 70.0 instructions more than
  the bare stage, of some 217,000, where the audit's like-for-like count had it cheaper (`table`
  4; design 5.1).

## Major findings

| Finding | What was done | Where |
|---|---|---|
| 1. The held form's promise, the control page and the harness contradict K23. | By K32: CAT-STAGE-020 and 021 and the control's requirements and page are reworded in the key's port pull request, the key silent in the held comparison. The patch's harness gives each entry its `values_per_frame` and a key silence after its last frame; `harness_check` runs every generic check over keyed stages, mono and stereo, a filter in place and not, q15 too, and tells a silent key from one repeating its last value. | design 2.3, 3.1, 7.1; `key.patch`, `harness_check.cpp` |
| 2. Refusals do not print alone; case 11 prints a false message. | By K32: the traits find a key anywhere in the list, so case 11 prints only that the key is not first, and the holders ask `has_key` and `has_controls` apart. Every case prints one message (`refusals`, all 24). | design 3.1, 3.6; `key.patch` |
| 3. The sketch runs every filter in place over its copy. | The filter reads the detected signal and writes the workspace in `float`, `double` and Q4.27, with `Block` frames of zeros for a flush where it is not in place, and runs in place over the Q4.27 copy in q15 and q31. A filter that exchanges two channels, not in place, gives the library's bits (`host_check`). The de-esser was counted again: 250.1 on the M4F (`table` 2). | design 4.2, 4.3, 4.4; `key_sketch.h` |
| 4. The keyed expander costs a third more than its unkeyed self. | By K34: the sketch's expander writes its input where it is open and at rest, and the counts carry the library's expander and the sketch's unkeyed one beside the keyed, each key drawn from the input so the three write the same bits: 130.9, 130.9 and 120.9 on the M4F (`table` 1, 5). | design 5.1, 5.3; `key_sketch.h`, `key_main.cpp` |
| 5. Section 11 departs from K20's order. | By K31: section 11 is in K20's order, the harness's key checks and the probe set `key` in the fourth, each part's ratchet rows with it. | design 7.2, 11 |
| 6. Section 8 leaves out the rows the key makes false. | Section 8 has D10, D27, D50, section 3.2's table, section 3.4's bullet, section 4's controls and `parallel` bullets, 3.5's table, D59's body and 7.5, beside what it had, and says which pull request changes each. | design 8 |

## Minor findings

| Finding | What was done | Where |
|---|---|---|
| 7. A mono key of the larger magnitude is not a stereo key's gain at the most negative word. | The words say the sample of larger magnitude, its sign kept. `host_check`'s programme reaches q15's and q31's most negative word (10 frames each) and its mono case is strict in every format: 0 of 96,000 samples differ. | design 5.1, 7.1; `host_check.cpp` |
| 8. A keyed leveler's powers add. | K33. | design 5.2, 5.4 |
| 9. The late key's test moves the kick and not the bass. | `measure late` delays the whole audio: late by 16, 64 and 256 frames +4.26, +11.33 and +11.46 dB; leading -2.99, -9.01 and -10.35 dB, the audit's figures. | design 3.4, 5.4; `measure.cpp` |
| 10. "The louder vowel decides" is not what the test shows. | `measure deess` runs each part alone over four seeds: the sibilant alone 7.01 to 7.17 dB, the vowel 11.92; the high-pass 15.23 dB down at 2,160 Hz. The design says each is cut by its own level and the filter stops the vowel being compressed. | design 4.4; `measure.cpp` |
| 11. "At most 36 units" is one programme's figure; the level's figures are of positive samples. | `measure copy` rounds the signed value: 0.0646 dB at -120 dBFS and 0.5993 at -140 for a negative sample. The bound is stated as a level, and `host_check`'s figure, now 1,962 samples by at most 48 units over its new programme, is called that programme's and no bound. | design 6, 7.1; `measure.cpp` |
| 12. A flush behind a matched latency detects against silence. | `measure flush`, and a limit on the card. | design 3.5, 5.4; `measure.cpp` |
| 13. A filter's latency is not 3.4's numbers; `detect::input<F>` cannot be realigned. | `measure fir`: a linear-phase FIR of 15, 31 and 63 taps against the same realigned, at most 0.12, 0.26 and 0.49 dB over a sibilant's onset and under 0.01 dB in the mean. The audit's reviewer measured another comparison, 0.35 to 1.15 dB; its program did not survive, so the design quotes `measure fir`'s. The design says only the key's form can be realigned. | design 4.2, 5.4; `measure.cpp` |
| 14. Four bits of headroom is for an input within full scale. | `measure headroom`: 8.0 through +12 dB, 40.56 dB in Q4.27 against 45.05 in `float`, the audit's 4.49 dB gap. | design 6; `measure.cpp` |
| 15. The harness cannot run a key of two channels; two of 7.1's checks cannot be made as worded. | The patch's driver gives each entry its values a frame (`harness_check`, a stereo key). 7.1 says the length's check is the chain's entry's and `has_key`'s agreement a compile-fail case. | design 7.1; `key.patch` |
| 16. A keyed stage over a filter that holds a view does not say so. | K35: the sketch publishes `holds_view` and `is_chain` as its filter does. | design 4.3; `key_sketch.h` |
| 17. `Block = 0` compiles. | Refused: "a detector's block is at least one frame" (`refusals`, case 20). | design 4.1, 4.2; `key_sketch.h` |
| 18. The filter is a holder the design does not list. | Refused with a message of its own (case 19), in 3.6's table, and checked for its ports (22) and for being in place in q15 and q31 (21). | design 3.6, 4.2 |
| 19. Table 4 is "at most 11 more". | Recounted like for like: at most 3 instructions more on the M4F, M33 and M55; on the M4 without an FPU 93.8 fewer unkeyed and 70.0 more keyed. | design 5.1 |
| 20. The keyed rows read another signal. | Every workload reads one input and draws its key from it outside the count, and hashes every sample: the keyed compressors, expanders and the leveler keyed by two channels give their unkeyed selves' checksums (`table` 5). Section 12's sentence has the like-for-like figures, 2.0 for the compressor and 4.1 and 7.6 for the leveler. | design 5.3, 12; `key_main.cpp`, `table.py` |
| 21. The chain meets more than six of a key's mistakes. | The table of 3.2 has eight rows, every refusal in a key's words where a key is the mistake (`refusals`, cases 1 to 6, 23 and 24). | design 3.2; `key.patch` |
| 22. The traits' shared refusals speak of controls. | They name a key or controls. | design 3.1; `key.patch` |
| 23. The holders' refusals are cited to cases that do not try them. | Cases 14 to 17 try `feeding`, `fed_by`, `oversample` and an STFT region, each one message. | design 3.4, 3.6; `refusals.cpp` |
| 24. Section 13's list is short. | Section 13 lists the formats not counted, the compilers, the patch's class against the design's plain port, and the audit's notes 56 and 58. The run-time length check is shown (`length_check`), `measure silent` runs `run_held` too, and `chain_check`'s fifth case both orders. | design 13; `length_check.cpp`, `measure.cpp`, `chain_check.cpp` |
| 25. The strike in section 13 breaks the sentence that stays. | The rewording gives the sentence whole, strikes "a gain keyed by a second signal (D59, section 3.5)" with its comma, and rewords "and stays above". | design 8 |
| 26. Other sentences on a side chain or two signals. | The charter's, section 4's, D59's body, 3.5's table and `control.md`'s S1 are in section 8. | design 8 |
| 27. `oversample` refuses by the rule's message. | Said: K11's "message of its own" holds of the five that refuse by one; `oversample` and an STFT region refuse by the rule, which names a key. | design 3.6 |
| 28. S34 and 8.5 are read as more than they say. | 2.1 says S34 speaks of a control and 8.5 leaves the key's case to that design. | design 2.1 |
| 29. The Frontiers paper is characterised beyond what it says. | 2.2 quotes its use of *external-adaptive* for an unheard signal, calls K29's voice-over its cross-adaptive case, and quotes "an application of cross-synthesis"; 3.8 no longer gives the paper a vocoder of band-pass filters. | design 2.2, 3.8 |
| 30. Two citations. | Verfaille, Zölzer and Arfib as the Frontiers paper lists them; Reiss and McPherson's as sections, probably within one chapter. | design 2.2 |
| 31. K22's two spellings. | K37. | design 4.5 |
| 32. "Key" and "detector" each have two senses. | 2.3 gives the two glossary rows and what each tells apart; the design calls the bench's targets cores. | design 2.3, header |
| 33. The de-esser is written `detect::input<>` of a high-pass. | `detect::input<F>`. | design 7.4 |
| 34. "Nothing now" leaves two things open. | K35 and K36; section 10 says so. | design 10 |
| 35. Section 8 and section 11 disagree on when the plan's words change. | Section 8 says which pull request changes each, and section 11 follows it. | design 8, 11 |
| 36. K24 changes the generator's refusal. | 3.6 has `generator_traits` refuse a generator that declares `key_port`, and 3.1 a `key_port` that is not an interleaved port of samples. Whether `keyed<>` is public is the second pull request's; the third refusal cannot be written by a stage in K24's form. | design 3.1, 3.6 |

## Notes

| Note | What was done | Where |
|---|---|---|
| 37. A key in a format sharing storage compiles. | Said, as a control's limit. | design 3.1 |
| 38. A local named `key` hides `key<Stage>`. | Said; the guide names no buffer `key`. | design 3.2 |
| 39. The eighth kind's count. | A count of values, the frames times the key's channels. The macros' parameter is the fourth pull request's. | design 7.3 |
| 40. The sketch's unkeyed compressor publishes another state. | Section 13 says the sketch's state is laid out apart from the library's and has no `set_design()`, `make()` or `filter()`; the bits are the library's. | design 13 |
| 41. `host_check`'s q31 line accepts any count. | It is reported as measured, and the design calls it that programme's figure. | design 6 |
| 42. The duck's 1,404 frames are from -4.56 dB. | From rest 1,508 frames (31.42 ms), from a pause 1,404 (29.25 ms), recovery to unity 955.4 ms after a single burst (`measure duck`). | design 5.1 |
| 43. `measure silent`'s leveler cannot fail. | It is keyed inside its limits: 8.92 dB, held within 0.06 dB over 2 s of silence. | design 3.5 |
| 44. A keyed gate fed no key attenuates by its range. | Said. | design 3.5, 5.4 |
| 45. "3.05 dB lower" is a peak. | Said, "the peak over the kick's first 20 ms", and the figures are the delayed audio's. | design 3.4 |
| 46. The checksums hash two samples a call and `table.py` does not print them. | Every sample is hashed, and `table.py` prints the workloads that wrote the same bits as its table 5. | design 5.3 |
| 47. The voice is a sawtooth's spectrum. | Said. | design 4.4 |
| 48. "The last second" is one vowel and one sibilant. | Said: frames 144,000 to 168,000. | design 4.4 |
| 49. `measure duck` runs over a constant. | Said, and why the numbers stand. | `measure.cpp` |
| 50. On the M55 a filtered `run_held` costs more than `run`. | Said. | design 3.5 |
| 51. The counted de-esser is not 4.4's measured one. | Said. | design 4.4 |
| 52. "126 lines ... in ten headers" names no command. | The patch's size is (`patch`), `git diff --stat`. | design 3, header |
| 53. "Moves no bit" is overclaimed. | "What it checks of what takes no key, its pinned outputs among them, does not move." | design 3 |
| 54. The oscillator's second part had landed. | "the oscillator's first two parts landed". | design header |
| 55. The charter's new sentence. | The charter's sentence is reworded to keep K2's words: a key is a second signal a stage reads and does not output. | design 8 |
| 56. The audit level's overlap is caught. | Section 13 says no sketch program shows it. | design 13 |
| 57. K23 held where it was tried. | Nothing to do. | |
| 58. The de-esser in q31 and q15 cuts as `float` does. | Section 13 says so, the figure not printed by a sketch program. | design 13 |
| 59. A planar `key_port` is refused alone in K24's prototype. | Nothing to do: 3.1 has it. | |
| 60. The library's sources are cited as its headers cite them. | Nothing to do. | |

## What stands

The library's own battery passes over the revised patch, the compile-fail cases with it
(`battery`). The design's sections 2 to 13 carry every figure above with its command, and the
plan's words are reworded only in the pull requests section 8 names.
