<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the design of storage the caller supplies

The audit is `2026-12-16-caller-storage-design.md`: 63 findings, 10 of them major, on
`docs/design/caller_storage.md` and its sketch at commit `2e2835f`. This file records what was
done about it. It is a record: it is not kept up to date with the design, and where the two differ
the design is right, and `PLAN.md` over both. Nothing of the design is built, and no contract
header has changed.

"Design" below is `docs/design/caller_storage.md` at the commit that adds this file, and a number
one of its sections. The sketch was revised with it: the stage, the patch and every program, with
two programs added, `audit_check.cpp` and `wrap_check.cpp`. The numbers below are the revised
sketch's, each with the program that prints it, written as the design writes them: `host_check`,
`chain_check` and `length_check` with their cases, `audit_check` with its case, `wrap_check`,
`harness_check`, `measure` with its section, `refusals` with its case, and `table` with its
number, over the counts made again on the five keys. The sketch's `README.md` has each command in
full.

The lead's program under `docs/sketches/caller_storage/audit/` now builds over
`audit/delay_line_sketch_as_audited.h`, a copy of the stage as it was audited, so it prints what
the record quotes; `wrap_m33.sh` takes a third argument, the source to build, and builds
`wrap_check.cpp` over the revised stage with it. `host_check`'s two new cases fail over the stage
as audited: the two splits differ in 236 and 252 values, and the constant moves in 1344.

## The decisions

The audit left nine choices to the maintainer, Q1 to Q9, each with the lead's recommendation.
The maintainer answered them on 2026-12-16, each as recommended. They are the design's M17 to
M25, in order.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| Q1 (findings 2, 14) | A smaller longest left the tail short, and the boundary's clamp left the latency false. | M17. A state's longest is fixed while it is bound: a design whose longest differs is refused at the audit level by M18, and at the boundary level the tails and the latency hold only while it is the same, a Limit. | design 3.5, 4.5, 4.6 |
| Q2 (5) | The audit check of a design against its backing could not be written by a stage outside the library, and contradicted "nothing is checked per call". | M18. The chain's state records each backing's size at the audit level and every call compares it, code 73, `check::backing_changed` (renamed from `backing_outgrown`, since a smaller one is refused too). `audit_check`: longer, smaller, inner and flush each code 73, same none. | design 3.3; `backing.patch`, `audit_check.cpp` |
| Q3 (3, 19, 42) | The practical tail missed an older fade and a waiting design. | M19. The practical tail is the exact one: a flush writes 1003 frames for a longest of 1000 and Hermite's reach (`chain_check flush`). | design 4.5; `delay_line_sketch.h` |
| Q4 (7) | The time at signal rate was moved onto the echo without an answer. | M20. It is the echo's. | design 1, 2.1, 7, 12 |
| Q5 (11) | Five holders did not refuse as 3.6 said. | M21. Each refuses in a backing's words (`refusals`, cases 19 to 23). | design 3.6; `backing.patch` |
| Q6 (13) | Nothing gave a member's size through a holder, and the harness refused every holder. | M22. The chain, `steady` and `parallel` publish `backing_sizes()` (`chain_check sizes`: 2006 and 672), and the harness's driver allocates from it and drives four holders (`harness_check`). | design 3.6, 6.1; `backing.patch`, `harness_check.cpp` |
| Q7 (16) | Hermite at 0 is not the truncated read for -0 or an infinity. | M23. The claim is qualified; `host_check` labels its case "finite input other than -0". | design 4.3, 4.6 |
| Q8 (18, 47) | The fade's gain and its form were not the ones stated, and a constant moved. | M24. `a + g(b - a)`, `g = k·(1/L)`, `b` on the last frame: a constant through 600 calls of fades, 0 values off, where the old form moves 1344 (`host_check`). Counted again on the five keys (`table` 1, 2). | design 4.4, 4.7; `delay_line_sketch.h` |
| Q9 (15) | "Nominal, with no deviation" is not true of an interpolated read. | M25. The designer reports the group delay's largest departure at nine points to half of Nyquist, equal to a grid of 4096 at every fraction measured (`measure deviation`). | design 4.5; `delay_line_sketch.h`, `measure.cpp` |

## What the revision found that the audit did not have

- **The waiting design is taken where a fade ends, inside a call.** The stage looks for a
  waiting design on the frame the third fade ends and starts it there, so its fade starts on that
  frame under any split. With it and M24's form the counts moved: at rest by -1.7 to +3.3
  instructions a stereo frame on the Arm keys, and in a crossfade on the M4F from 22.1 fewer
  (linear's three reads) to 4.2 more (truncated's three); Hexagon's rows within 2.1 packets but
  Hermite at rest in the Horner form, which is now the stage's (finding 36). Every checksum is
  the same on every key (`table` 1, 2 and 5).
- **The trusted reset of a holder could bind nothing.** Its list is now asserted in
  `reset_member`, so `c.reset_backings(m.state)` with no backing does not compile (`refusals`,
  case 24, "a stage of this chain takes a backing the reset does not give").
- **The traits' own reset printed a second error.** A stage with a backing reset through
  `stage_traits<T>::reset` printed the assertion and then the call it guards; the call is now
  under the same condition, so case 15 prints one error.
- **Clang's cascade is the library's.** After a stage written wrongly, Clang prints the
  assertion and two errors of `controls_enter_where_they_may`, a check the patch does not touch;
  after `oversample`'s refusal, one of its own. GCC prints one error in each of the 24 cases
  (`refusals`).
- **The library's battery passes over the revised patch** (`battery`, the README's figure).

## Major findings

| Finding | What was done | Where |
|---|---|---|
| 1. On a 32-bit target `backing_size()` wraps. | `backing_size()` returns `SIZE_MAX` where its product would wrap, which no backing reaches, so the chain's boundary check refuses it: on the M33, stereo at 2^31 and 8 channels at 536,870,909 each give 4294967295, and the check over 6 values refuses (`wrap_check`). `from_spec` keeps its refusal of a longest past 2^32 - 1 less the reach. | design 3.3, 4.1, 9 (D5); `delay_line_sketch.h`, `wrap_check.cpp` |
| 2. A smaller longest leaves the tail short. | M17 and M18. | design 3.5, 4.5 |
| 3. The practical tail understates the output. | M19. | design 4.5 |
| 4. M15's design is taken at a call's top. | It is taken on the frame the third fade ends. `host_check` runs each read under calls of 37 frames and of 0 to 80, designs set at the same frames, fades spanning calls and a fourth waiting: the same bits. | design 4.4; `delay_line_sketch.h`, `host_check.cpp` |
| 5. `backing_outgrown` cannot be written outside the library. | M18: the check is the chain's, and a stage writes nothing for it. 3.3 says what is checked on every call at the audit level. | design 3.3 |
| 6. Section 7 rewords neither D10 nor D37. | Section 7 has D10's third exception and D37's sentence, with every row of finding 26. | design 7 |
| 7. M4's later part was moved without an answer. | M20. | design 2.1, 7, 12 |
| 8. The Hermite read is Keys' cubic convolution. | 2.2 cites Keys 1981 and Catmull and Rom 1974, keeps Laakso et al. for linear and the framing, and says M6's citation is checked against Keys and not against the paper; M6's row carries a note. 4.3 writes the weights. | design 1, 2.2, 4.3 |
| 9. The crossfade has a published treatment. | 2.2 cites Välimäki's §3.5.4 for the crossfade and its linear law, records US 5,781,461 as prior art, its status to be confirmed, and says M10's third read is this design's own extension; section 11 stops the work if the patent is found in force. | design 2.2, 11 |
| 10. The trial's 17.7 times on Hexagon has another cause. | 4.7 states the cause per key, from the audit's variants: on Hexagon most of it the mix's branch, the speculated `cosf` and `sinf` and the sysroot's unoptimized libm, 212.1 packets with the branch removed; "which Hexagon has no instruction for" is gone. | design 4.7; README finding 3 |

## Minor findings

| Finding | What was done | Where |
|---|---|---|
| 11. The other holders do not refuse as worded. | M21. | design 3.6 |
| 12. `backing()` over a value no span views prints raw errors. | The facts of `backing()` ask whether a span views the value, and a value or a pointer is refused with "a backing is a container a span views", one error on GCC and Clang (`refusals`, cases 17 and 18). | design 3.2; `backing.patch` |
| 13. Nothing gives a member's size; the harness refuses holders. | M22. 6.1 names the harness's checks as they are and no longer says the harness copies states. | design 3.4, 6.1 |
| 14. Under the clamp `latency()` is false. | M17: a Limit of the boundary level, with the audit's figures. | design 3.5, 4.6 |
| 15. "Nominal, with no deviation". | M25. | design 4.5 |
| 16. Hermite at 0 and the truncated read. | M23. | design 4.3, 4.6 |
| 17. Three reads spread a NaN three times. | 4.6 says three times in three reads, and why (`measure nan`: 1, 2, 3; 2, 4, 6; 4, 8, 12). | design 4.6 |
| 18. The fade's gain is `k·(1/L)`, and sums to 1 only to rounding. | M24 states the form; 4.4 says that above 2^24 frames the gain is a staircase. | design 4.4, 4.6 |
| 19. The practical tail omits the reach. | M19: it is the exact tail, the reach in it. | design 4.5 |
| 20. 4.1's type and refusals. | `delay_line_design<S, Read>`, and every refusal the sketch makes, listed. | design 4.1 |
| 21. No `with_` setters or `from_spec()`. | 4.1 gives the stage its `from_spec()` and the spec its setters, as CAT-STAGE-015 and 017 ask; the sketch has neither, being throwaway. | design 4.1 |
| 22. "As every spec in the library is". | The reason is the glossary's rule that a time is counted in frames and D58's spec in the stage's type; 4.1 names the specs in the caller's units. | design 4.1 |
| 23. The overlap check is not named in the prototype. | Section 12 says the overlap checks are not prototyped, and the record and code 73 are. | design 3.3, 12 |
| 24. `views_backing` is not in the patch and cannot be composed. | The trait is `has_backing`, keyed on the stage, with `backings` and `owns_backing`; 3.1 says why a trait on a state cannot be composed. | design 3.1, 10 |
| 25. The trusted resets bind nothing and mark the state ready. | `reset_member` asserts that every stage with a backing is given one (`refusals`, case 24); 3.4's sentence on `ready` holds again. | design 3.2, 3.4; `backing.patch` |
| 26. Section 7 leaves out other places. | Section 7 lists `PLAN.md` 3.2, 3.4, 4, 7.5 and 9.7, D50's `memory_of`, the glossary's rows, the three contract pages, the assumptions and `CLAUDE.md`. | design 7 |
| 27. The assumptions of use are incomplete. | 3.4 has three: a copy is not a second instance; a backing's lifetime and exclusive use; a backing is not a call's buffer, which the audit level checks (3.3). | design 3.3, 3.4 |
| 28. "A dry and wet pair through `parallel`" misdescribes D43. | 3.6 and 6.3 say how the pair is built: a `mix` duplicating, `parallel` by the caller, a `mix` summing. | design 3.6, 6.3 |
| 29. 4.6 does not carry M9's wording. | It does: an echo that repeats cannot be built from it, a chain having no cycles. | design 4.6 |
| 30. Hermite's overshoot. | 4.6 states it, 1.25 at a fraction of 0.5 (`measure overshoot`), and the clip ahead of a `convert`. | design 4.6; `measure.cpp` |
| 31. 3.7's C ABI. | The status follows the key's 11; the size is `_backing_sizes`, after the table designs' `_<maker>_layout`, and section 7 rewords D45 rather than quoting it; a null pointer has a status, a misaligned one is an assumption; the row's `init` is its own; a Python buffer is held by the bridge's object. | design 3.7, 7 |
| 32. A chain with a backing answers a detection of `reset(state&)`. | Kept, for the message it prints: 3.2 says the variadic reset is visible to detection, and D7 that holders dispatch on `has_backing`. 3.2 names `reset(memory&, ...)`. | design 3.2, 9 |
| 33. `planar_section`'s reason. | "one backing<Stage> cannot bind the Ch states it resets" (`refusals`, case 10). | design 3.6; `backing.patch` |
| 34. "16 cases, 16 messages" is weaker than it reads. | The test file's specializations are inside its namespace; `refusals.sh` counts every error; 24 cases, one error each on GCC, 20 distinct messages, and Clang's extra errors said to be the library's cascade. | design 3.2; `refusals.cpp`, `refusals.sh` |
| 35. The reset's cost on Hexagon is already a `memset`. | 4.7 says both compilers make the loop one `memset`, Hexagon's 3.13 a value the sysroot's; README finding 5 too. | design 4.7; README |
| 36. The Horner workload is not the stage's read in the Horner form. | Workload 12 is now the stage with Hermite's read in the Horner form (`CS_HORNER_READ`), counted on the five keys beside the weights' form (`table` 1). | design 4.3, 4.7; `delay_main.cpp`, `delay_line_sketch.h` |
| 37. A truncated read's cost has another cause. | 4.7 gives the two indices as the likelier cause, and the ratios on the M55 and Hexagon. | design 4.7; README finding 1 |
| 38. "A third read costs 1.4 times two" is Hermite's on Arm. | 4.7 gives the ratios per read and key, and section 11 the figures of the M4F and Hexagon. | design 4.7, 11; README finding 4 |
| 39. The tone's figure is a phase; the fade's an estimate. | 4.6 quotes the law `|1 - 2g|`, its largest over the middle 128 frames 3.125e-02 against the stage's 1.096e-02, and the fade's expectation of -3.005 dB beside the measured -2.99 (`measure fade`). | design 4.6; `measure.cpp` |
| 40. The README's negative control overstates. | The README no longer quotes it. | README |
| 41. "0 values differing over 100 frames". | A time of 100 frames, compared over 5,800 frames. | design 4.3; README finding 1 |
| 42. A design at the time fading in, with another fade, is never taken. | D6: it starts nothing, the running fade keeping its own length; with M19 the tail no longer depends on it. | design 4.4, 9 |
| 43. A name on a holder does not name the backings inside it. | 3.6 says so, as for controls, and that the advice is reworded in the first pull request. | design 3.6 |
| 44. A holder outside the library needs `detail`. | 3.6 and 12 say so, for backings and controls alike, and leave a public form to a later change. | design 3.6, 12 |
| 45. D47 is not addressed. | Section 5 says why D47's later clause holds: the crossfade multiplies and the reads are filters. | design 5 |

## Notes

| Note | What was done | Where |
|---|---|---|
| 46. The weights' form is the more accurate. | `measure weights` prints both against the read in long double: 4.264e-07 (rms 4.20e-08) against 8.630e-07 (rms 5.30e-08). | design 4.3; `measure.cpp` |
| 47. Neither the reads nor the crossfade pass a constant exactly. | The crossfade does, by M24; the reads' rounding of a constant stays, Hermite at rest giving it back at most fractions. | design 4.4 |
| 48. 9.537e-07 is the largest of 10^6 draws. | Said: "over those draws, which is not a bound". The section now draws from a seed of its own, so its figures do not depend on the sections run before it; the largest is 1.013e-06 over its draws. | design 4.3; `measure.cpp` |
| 49. The ratios are derived, not printed. | Each ratio is of two figures `table` prints, named in 4.7. | design 4.7 |
| 50. The trial's line is `MaxFrames + 4` a channel. | Said. | design 4.2 |
| 51. A `std::span` temporary is refused in C++20. | Said, a Limit of the first version. | design 3.2 |
| 52. The overlap check cannot see a call's buffers. | 3.3 adds the entries' check at the audit level. | design 3.3 |
| 53. Existing code does not move. | Nothing to do. | |
| 54. A chain with a backing needs its own `init`. | Said, with the Python buffer's lifetime. | design 3.7 |
| 55. *Backing* has other senses nearby. | The glossary's row tells them apart. | design 7 |
| 56. `echo_chain` blurs M9's line. | The example is `slap_chain`. | design 3.2 |
| 57. The README's finding 4 is the M4F's. | Qualified. | README |
| 58. The trial's ramps and conversion. | 4.7 and the README's finding 3 name them. | design 4.7; README |
| 59. Laakso et al. could not be read. | 2.2 says so. | design 2.2 |
| 60. A fade of 2^32 - 1 holds a design for a day. | Said. | design 4.4 |
| 61. Clang's "no type named 'body'". | Said, among the library's cascade. | design 3.2 |
| 62. 2.2's request is answered by finding 9. | Nothing to do: 2.2 cites the answer. | |
| 63. T5 is closed by the mechanism. | Nothing to do. | |

## What stands

The library's own battery passes over the revised patch, the compile-fail cases with it
(`battery`). The design's sections 2 to 12 carry every figure above with its command, and the
plan's words are reworded only by the decision, in the pull requests section 10 names.
