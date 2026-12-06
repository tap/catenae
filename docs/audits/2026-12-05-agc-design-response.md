# The response to the audit of the design of `agc`

<!-- Copyright 2026 Timothy Place -->

The decision this record calls D56 is D59 since 2026-12-06: `ramped_biquad`'s row, the
stages by 3's and the state-variable filter's reached `main` first as D56, D57 and D58. The
record is left as it was written.

The audit is `2026-12-05-agc-design.md`: 38 findings on `docs/designs/agc.md` at `59049b4`.
This file records what was done about it. It is a record: it is not kept up to date with
the design, and where the two differ the design is right. Nothing of the stage is built.

## The decisions

The audit ended with six proposals. On 2026-12-06 the maintainer accepted five as made and
asked a question of the fourth.

| Proposal | Decided | What was done |
|---|---|---|
| 1. Change the method before anything is built, and audit again (findings 1 to 4, 6) | Accepted. | The design's section 4 is a new method: a fast mean, the envelope, decides whether a frame is read, and a frame that is not read moves neither the level's mean nor the gain. Its section 5 gives the numbers the audit asked for (the pause, the gate's window, the bias, the onset, the start), from a model, `docs/sketches/agc/`. The example's numbers were chosen against them. The second audit is still to run. |
| 2. Decide what the programme use is (finding 3) | Accepted: a leveler, its offsets by material stated. | The design's section 2 no longer says "at one loudness"; its section 5 has the offsets of four materials at six pairs of times; limit 2 and CAT-AGC-034 carry them. |
| 3. Put O1 again (findings 7, 10, 11) | Accepted as proposed. | The first O1 is withdrawn. The design's section 14 cites BS.1771-1 Annex 2 for the K-weighted detector, the compressor paper's equation 10 otherwise, P.56 for the principle of a level taken while the signal is present, and G.169 for the maximum gain, the rate of rise, unity at the start and test A's form, with its scope and its tests B and C named as not met. |
| 4. Decide the `float` gain (finding 5) | Open. He asked how long the releases refused would be. | Answered with the model's `[stall]`: at a bound of 0.1 dB, releases above 96000 frames, 2 s at 48 kHz, which the example's own passes. A third way was found and is proposed: Kahan's compensated sum, kept between the gain and the gain asked for, which arrives at every release tried with one more `float` of state. It is the design's D-A, and the design is written with it. |
| 5. Decide the fixed-point detector now (findings 12, 13, 16) | Accepted: a copy in Q4.27, `Weighting` over that port. | The design's sections 3, 7 and 9, and D56's sentence. K-weighting is made in Q4.27 at eight rates from 8 to 192 kHz (`docs/sketches/agc/k_weighting_formats.cpp`). In the first pull request a fixed-point `agc` does not compile. |
| 6. Rewrite sections 3 and 9 to 11 from the findings that need no decision | Accepted. | The design's sections 3 and 10 to 12. |

Three things in the new design go past what the audit proposed, and each is put to the
maintainer as a decision of the design's section 13:

- **D-B.** The audit's remedy for finding 1 was to test the gate on a fast mean as well as
  the slow one. The design goes one step further and stops the slow mean too while the
  envelope is under the gate. Both were modelled; the difference is in D-B.
- **D-C.** Finding 19 needs a contract's sentence changed (CAT-STAGE-014) or the stage's
  surface bent around it.
- **D-D.** Finding 36's start from unity is kept and stated as a limit; the alternative is
  a member of the spec.

## Where each finding went

Numbers are the audit's. "Design" is `docs/designs/agc.md` at the commit that adds this
file; "model" is `docs/sketches/agc/`.

| Finding | Where |
|---|---|
| 1, the gain rises in a pause | Design 4, step 4; design 5, "A pause" and "Speech": the rise across a pause is 0.002 to 0.030 dB by level and 0.00 dB on the speech-like signal. CAT-AGC-007. The first design's O3 is closed. |
| 2, a fixed gate and a talker who moves | Stated, not removed. Design 5, "The gate's window": at least 2 dB above the room and 10 dB below the talker. Limit 1, CAT-AGC-032 and 033. An adaptive gate is named in design 13 as not designed. |
| 3, a fluctuating signal settles low | Reduced by slower times and stated. Design 5, "A fluctuating signal" and "A programme": 0.4 to 2.0 dB under on modulated noise where the first numbers gave 1.5 to 2.7; 1.57 dB of spread over four materials where the audit measured 3.6 LU. Limit 2, CAT-AGC-034. The finding's second half, that a slow detector made finding 1 fatal, is gone with finding 1: the pause's rise at 400 ms of integration is 0.001 to 0.016 dB. |
| 4, an onset overshoots | Stated. Design 5, "An onset": 18 dB over for a 20 dB step, within 3 dB after 564 ms; the trade against the times is tabled. Limit 3, CAT-AGC-035. The times that level well make the onset longer than the first design's 208 ms; a smaller maximum gain is the lever that bounds the overshoot itself. |
| 5, the `float` gain stops short | D-A: the compensated step. Design 4, step 4; design 5, `[stall]` and `[settle]`. The step is written with the complement alone, so it cannot settle past a limit. The mean, which is not compensated, has a stated bound and a refusal in `make()` (design 6; CAT-AGC-014, CAT-AGC-DESIGN-004). |
| 6, a frame not read does not hold the gain | Design 4, step 2: nothing moves. Model `[unread]`. CAT-AGC-007 and 037. |
| 7, G.169 does not say what O1 said | The first O1 is withdrawn (design 13, "Closed"); design 14 cites G.169 for what its text bears and names what is not claimed. The battery's pause row keeps test A's form and no longer says the Recommendation is met. |
| 8, O2's reason for branching | Design 4: the paper's own reason, quoted, with its caveat. |
| 9, where the mean stands | Design 4, "Two smoothers stand in series": said, with why the lag is wanted here; and that 1 - 1/e is the power's, the level 2.0 dB short. |
| 10, sources missed | Design 14: BS.1771-1 Annex 2, P.56 and ANSI S3.22 (through Moore) are cited; Stone and others, and Reiss and McPherson, are listed as not read. |
| 11, G.169's numbers read closely | The example's release is 150000 frames, past the 3.07 s a 36 dB range needs; model `[rise]` measures 7.80 dB in a second. Clause 5.2 and the unity reset are cited (design 14, D-D). Clause 7.4.1's limit on the fall is its DTMF test's and is not cited. |
| 12, the q15 mean has no resolution | Design 9: a requirement on the integer design, which is made and audited with the third pull request. |
| 13, K-weighting in q15 | Design 9: the detector's copy is Q4.27. |
| 14, the floored gain stalls | Design 9: the integer step carries its remainder. |
| 15, the power's widths | Design 9: a requirement on the integer design. |
| 16, the first pull request fixed what the third contradicts | Design 9: no fixed-point `agc` compiles until the third; CAT-AGC-030. |
| 17, a mean of 0 and `log2_q8_24` | Design 9. |
| 18, the surface cannot be written | Design 3: `weighting()` and each constructor on its own form by a constrained template, `make()` by an asserted body, `state` and `workspace` as the detector's names, and `make(spec, weights)` on the unweighted stage. |
| 19, a weighted `agc` is not constructible from its design | D-C. |
| 20, the 512 bytes | Design 3: `is_chain` follows the weighting's. CAT-AGC-031. |
| 21, a const `Weighting` | Design 7: `detail::held_t`. CAT-AGC-024. |
| 22, what rounding to S does | Design 6: the weights are checked in S; a difference that is not finite is `out_of_range`; `from_table` checks what the struct says and not the 200 dB. CAT-AGC-DESIGN-003 and 006. |
| 23, requirement 013's bound | CAT-AGC-016: over R frames, for a gain within its limits. CAT-AGC-019 covers a gain outside them. |
| 24, `float` beside `double` at the gate | CAT-AGC-020 excludes a passage resting within 0.1 dB of the gate. |
| 25, requirement 009 against the step order | CAT-AGC-008 and 035: a frame's gain is as its own steps left it. |
| 26, the sum moves the target and the gate | Design 4, step 1; limit 4; CAT-AGC-036. The unweighted stage can now be given weights. |
| 27, notes | Taken where they asked for something: the stage derives from `one_to_one_immediate`; `is_stage` is asked before any trait; the sentence on `parallel` is corrected; the sentence on deduction guides is gone. `weights_type` stays an array of `double`, the spec's type. |
| 28, `check_requirements.py` | Design 10 and 11: the sizes test cites CAT-AGC-023, the fixed-point case CAT-AGC-030, `test_designs.cpp` CAT-STAGE-014, 015 and 017. |
| 29, the work plan's omissions | Design 12: `README.md` within its budget, the float probe and the designers' probe, the card's Arithmetic row, an image of its own, short times on the emulated legs, `examples/CMakeLists.txt`, `wscript`, and the test that the example's tables are `make()`'s. |
| 30, the limits had drifted | One list of seven: design 8, PLAN.md 3.5, and the requirements of kind Limit. D56 and the design's section 1 name the same open decisions. |
| 31, the requirements' form | Design 10: a title each, the equations in the requirement, one promise each, a number or a mark that says which run supplies it. |
| 32, behaviour with no requirement | CAT-AGC-009 (unity), 015 (a time of 0), 011 (silence is never read, so a low gate no longer lets the gain rise in it), 017 and its battery row (a weighting that does not run in place), 022 (the audit level), 028 (`Ch`), 031 (`holds_view`). `weighting()` changed between calls is the weighting's own promise (design 7). |
| 33, what the battery would not catch | Design 11: unequal weights and five channels; in place with a weighting; the gate's edge; the analytic times; the hold across calls; the reference left at 0. |
| 34, the compile-fail cases | Design 11: twelve cases, one defect each; `fft_fir` for frame-synchronous. |
| 35, order, and what becomes of the document | Design 12: the third follows the second; the order within the second; each pull request changes `PLAN.md` and `CLAUDE.md`; the third removes the design and the sketch and repoints the plan. |
| 36, the examples' numbers | The microphone high-passes its audio ahead of the stage and is unweighted; its times are slower (design 3, 5). The start from unity is D-D. |
| 37, notes | LUFS throughout. The glossary's row for *gate* is in the first pull request's list. The TI documents are called white papers. `reference_db` is kept as a convenience. `docs/designs/` is named in `CLAUDE.md`. |
| 38, a cycle of period 2 | The bounded step arrives and stays: model `[settle]`, CAT-AGC-013 and 014. |

## Not done

- The second audit.
- The integer arithmetic (findings 12, 14, 15, 17): its own model and audit, with the third
  pull request.
- Anything the audit listed as not checked: real recordings, listening, 5.1 end to end, the
  audit level and the other compilers for a prototype, the M55 image's size.
