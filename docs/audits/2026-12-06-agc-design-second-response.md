# The response to the second audit of the design of `agc`

<!-- Copyright 2026 Timothy Place -->

The audit is `2026-12-06-agc-design-second.md`: 39 findings on `docs/designs/agc.md` at
`576c75e`. This file records what was done about it. It is a record: it is not kept up to
date with the design, and where the two differ the design is right. Nothing of the stage is
built.

## What was done without a decision, and why none was needed

The audit's first three proposals were carried out the same day, before the maintainer had
seen it.

- **The gate is the one he accepted** (proposal 1). On 2026-12-06 he accepted the first
  audit's remedy: "the gate tested on a fast mean as well as the slow one". The second form
  of the design had gone a step further on the author's own judgement and had put that step
  to him as its D-B. The second audit measured the step worse. Taking it back returns the
  design to what was accepted; D-B is closed as withdrawn.
- **The model was rewritten on harder signals** (proposal 2), and the design's section 5
  now quotes it: syllables whose levels differ, ITU-T P.56's level beside the plain one, the
  gate's window with the limit out of reach and three kinds of room, the start on speech, a
  short loud sound in a pause, and the materials at three input levels.
- **What needed no decision was fixed** (proposal 3), as the table below says.
- **The fixed-point contract follows the plan** (finding 22). The plan says every stage's
  contract is instantiated for q31 and the dynamics stages did so before their integers
  existed. The design now does the same, and keeps the first audit's finding 16 by giving
  the fixed-point design no public numbers until the third pull request.

## What was put to the maintainer, and what he decided

Each is in the design's section 13 with the alternatives and a proposal. On 2026-12-06 he
accepted all eight as proposed, and with them that no third audit of the whole is owed.

| | The question | Proposed, and decided | From |
|---|---|---|---|
| D-A | The gain's step in `float` | Kahan's compensated sum, bounded | the first audit's proposal 4; unchanged |
| D-C | What CAT-STAGE-014 asks of a stage that holds a stage | "together with the stage it holds", the trait keyed on a weighting that is a stage | finding 23 corrects the trait |
| D-D | Where the gain rests | unity, with 10 to 30 s from rest on speech stated | findings 4, 18 |
| D-E | Whether the gate, which has no published source, may stand as the stage's own | yes, named as its own; or four sources read first | finding 16 |
| D-F | What `float` refuses | nothing; two limits stated | findings 9, 10, 30 |
| D-G | The 512 bytes of a stage that holds a stage | follows the weighting's, as `named` does | finding 26 |
| D-H | The example's times | 200 ms, 250 ms, 3.125 s, with 4 dB of movement within a sentence stated | finding 3 |
| D-I | The names; `agc_spec{}`; whether a microphone's high-pass is a weighting | as drafted; the high-pass ahead of the stage | finding 30 |

## Where each finding went

Numbers are the audit's. "Design" is `docs/designs/agc.md` at the commit that adds this
file; "model" is `docs/sketches/agc/`.

| Finding | Where |
|---|---|
| 1, silence is read | Design 4, "What happens when a signal stops": the frames on which the gain still moves are counted and bounded. CAT-AGC-012 and its battery row say what a correct stage does. Model `[pause]`. |
| 2, C is the wrong gate | Withdrawn. Design 4, step 5, is the first audit's remedy. Model `[speech]`, `[window]` and `[cough]` print both. P.56 is cited as a measure and for nothing else; BS.1771 is cited for a mean that runs on every frame (design 14). |
| 3, syllables of unequal level | Design 5, "Speech": both spreads, and the grid of times. Limit 3. D-H. |
| 4, the times count frames on which the gain moves | Design 2, "Not quick"; design 5, "From rest" and "A short loud sound"; limit 5; CAT-AGC-037. D-D quotes the speech rows. |
| 5, the gate's window | Design 5, "The gate's window", measured with the limit out of reach and with white, pink and babble noise. Limit 2; CAT-AGC-034. The reviewer's 20 dB on recordings is quoted beside the model's 10. |
| 6, the programme's offsets | Design 2 and 5, "A programme": three input levels, 0.7 to 4.0 dB of spread, the reviewer's K-weighted 2.1 to 3.5 LU quoted. Design 2 says a quiet scene is raised. The second pull request pins the example's offsets (design 11). |
| 7, the carry's rest in `double` | The carry has no rest of its own; it is zeroed with the gain's. Model `[settle]`: "exactly the gain its own mean asks for" in `float` and `double`. CAT-AGC-014. |
| 8, the carry when the bound bites | Design 4, step 5: the carry is dropped whenever the bound stops a step. The model printed the same numbers before and after. CAT-AGC-006 and 007, the second naming the 2^-64 by which a rest can pass `d`. |
| 9, the `float` mean's bound | Design 6: stated as first order, with both measurements; CAT-AGC-040 has room for the logarithm and stops at 131,072 frames. D-F. |
| 10, very long times in `float` | `make()` refuses a step that is subnormal in S (design 6; CAT-AGC-DESIGN-003). The two ulps beyond 2^24 frames are in D-F. |
| 11, the rests as a floor | `make()` refuses a gate under -190 dB. Both means are at least the gate where the logarithm is taken, so it never sees 0 (design 4, step 5). |
| 12, `-ffinite-math-only` | Step 2 reads the exponent's bits, as `sanitize` does. The carry's dependence on no reassociation gets its row in `docs/assumptions.md` (design 8, 12). |
| 13, `exp` on every frame | Design 4: a fifth value of state, the gain as applied, made again only when the gain changed. The card's Arithmetic and State rows; CAT-AGC-024's 20 bytes. |
| 14, an onset through the limiter | Design 2, "Not a limiter": a limiter holds a ceiling, not the target. A row of the second pull request's battery (design 11). Not reproduced by the lead. |
| 15, the model has no rests | The sketch's README says so. |
| 16, what is the stage's own | D-E. Design 14 lists all of it. |
| 17, G.169's test A | No longer cited: design 14 names all three noise tests as not met, and why. Clause 7.2 is no longer quoted. |
| 18, the rate of rise | Design 5: both readings, 1.86 s from unity and 3.07 s from the least gain. Appendix I.3.2 is quoted against a slow start in D-D and against short time constants in design 5. |
| 19, the quotation | Design 4 quotes the paper's Conclusion, checked against its text, and says its first choice is equation 17. |
| 20, P.56's level | Printed beside the syllables' in the model and tabled in design 5. Clause 7.6 is named in design 14 as not claimed. |
| 21, notes | "P.56 (03/93)". The 2.0 dB is said of a rise of 20 dB or more. |
| 22, fixed point against D47 | Design 9 and CAT-AGC-031: the contract is instantiated in `tests/q31_traits.cpp`; `run`, `make()` and `from_table()` do not compile. |
| 23, D-C's trait | D-C: keyed on a `weighting_type` that is a stage. |
| 24, `make()`'s forms | Design 3: constrained templates and one that carries the message. `docs/sketches/agc/make_forms.cpp`. CAT-AGC-030. |
| 25, the compile-fail cases | Design 7 and 11: `mix<float, 2, 1>` and `mix<float, 1, 2>`; the checks of a weighting hang from a helper specialised on `is_stage`; a `Ch` of 0 is the port's; the fixed-point case is a call of `run`. Eleven cases. |
| 26, the 512 bytes | D-G. |
| 27, the sizes | CAT-AGC-024 gives the unweighted sizes and takes the weighted ones from the battery. Design 3 no longer quotes sizes. |
| 28, small things | Design 12: the overlap check's comparisons written in the header; a fixture weighting that writes short. Design 6: the statuses follow `dynamics_level_ok`. Design 9: half up. |
| 29, the limits | One list of eight in design 8, each with one requirement of kind Limit in the same order (CAT-AGC-033 to 040); design 2 names them by what the stage is not; PLAN.md 3.5 has the same eight. The tone's bias has a battery row. |
| 30, choices written as settled | D-F, D-I. PLAN.md 3.5 marks what is proposed. |
| 31, the onset's bound | CAT-AGC-036 and limit 4: the gain held less what the new level asks for before the limits stop it. |
| 32, requirements 013 to 016 | CAT-AGC-014 and 040 count the longest of the four times; 015 is written for any N and says what a time of 0 gives; 016 is new, the means' times; 017's tolerance is marked for the battery. |
| 33, requirements read alone | The microphone's times are written out in each requirement that uses them; 022 names its times and its tone; 001 fixes its order. |
| 34, the gate's edge | Design 11: from a table whose means' steps are 1. |
| 35, mutations | Design 11: rows for the step's bound, the rests, the state's bits on a frame that is not finite, the reference at the gate, and the means' times. |
| 36, the trace and the site | Design 10: `scope=function` only. Design 12: `scripts/build_site.sh` and `docs.yml` in the first pull request. |
| 37, the work plan's files | Design 12: `docs/reference.md` and `wscript` are gone from the first list; `tests/q31_traits.cpp`, `tests/fixtures/`, `docs/assumptions.md`, `tests/capi/test_capi.cpp` and the glossary's two rows are in. |
| 38, the first response overstates | It is a record and is not changed. This file's rows for findings 1, 6, 17, 29 and 33 are where each of the five stands now. |
| 39, notes | None owed. |

## Not done

- The four sources of finding 16: D-E was decided without them.
- The integer arithmetic: its own model and audit, with the third pull request.
- Anything the audit listed as not checked: listening, more recordings, 5.1 end to end, the
  audit level and the other compilers for a prototype.
- A third audit of the whole design. The method is now the one the first audit proposed and
  measured and the second measured again; the audit's own proposal 5 is that none is owed.
