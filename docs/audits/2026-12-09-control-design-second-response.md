# The response to the second audit of the control input's design

The audit is `2026-12-09-control-design-second.md`: 51 findings, 7 of them major, on
`docs/design/control.md` at commit `2f10df8` and on its sketch. This file records what was done
about it. It is a record: it is not kept up to date with the design, and where the two differ
the design is right, and `PLAN.md` over both. Nothing of the design is built, and no contract
header has changed.

## The decisions

The audit left eleven choices to the maintainer, Q38 to Q48, each with the lead's
recommendation. He answered them on 2026-12-09: ten as recommended, and of Q48 he chose
otherwise. They are the design's S64 to S74, in order.

| Choice | The problem | Decided |
|---|---|---|
| Q38 (finding 3) | The fixed-point count is placed by the control's corner, and a shelf's poles are not there, so it accepts a range `make()` refuses inside and in which the kernel saturates. | S64. The fractions are of the row's `g`: a design is counted where its row's `g` is the tangent of a fraction of the rate to 24ths, with a 64th of an octave either side. For every response but a shelf that is the corner itself; for a shelf it is that corner over or times √A. A ramp of a shelf's gain moves those corners and stays under the Limit of a ramp's words. It rewords S44 and S58. |
| Q39 (4, 5, 6) | A shelf's residue is reported up to 56,518 times too small, the deviation is 7.00 % short and not 0.13 %, and a cascade's residue is not the largest over its range. | S65. The extra point is where the row's `g` is 1, a quarter of the rate for every response but a shelf. The deviation, the residue and the tails stay the largest over the points, and each shortfall is a Limit with the figure of a search that rests at either end and holds cascades and shelves. More points to the octave were not taken. It rewords S59 and S60. |
| Q40 (12) | Under a consumer's `-ffinite-math-only` Clang lets a control that is not a number through the clamp. | S66. The clamp's test for it reads the bits, as `sanitize` and `agc` do, and the octave stage's the same, so S32 holds under any flags; what it costs a frame is counted in step 3. |
| Q41 (20) | Where two ranges do not meet, S57 steps `g` where the ramp starts, and a long ramp saturates; holding the old range's end saturates the other way. | S67. S57 stands. The card says `g` steps where the ramp starts and that a state can reach its limit before it lands, with a ramp of 2^20 frames as its test. |
| Q42 (19) | The clamp was not defined when a design is set while a ramp runs. | S68. It is the intersection of every range set since a ramp last landed. It adds to S49. |
| Q43 (18) | Morph cascades at positions the model did not try miss by more than the 1/32, and the sixth stop as worded would fire where nothing saturates. | S69. The 1/32 stands. The stop is worded by the Promise. The model's search takes morphs at more positions and resonances between 0 and 1 and looks for an accepted range that passes a limit, before the design is decided; if it finds one the margin is the maintainer's to choose again. |
| Q44 (23) | A Python generator was to write a library header, which the CS row gives to `tools/tablegen` and no `tablegen.*` check would hold. | S70. The Python generator writes committed rows under `tools/tablegen/`, the C++ generator carries them into the header, and a `tablegen.*` CTest check holds it on every leg, as the third-bands' are. The CS row stands as it reads. It rewords S47. |
| Q45 (24) | Step 3's opening measurement had no public spelling in `bench/`, and came before the table it needs. | S71. The tables first. The two workloads are the sketch's, counted by `bench.yml` on its six keys in a run on demand that gates nothing, and the run is named where the choice is recorded. It bears on S51. |
| Q46 (8) | An event is not exact behind a stage that bursts or changes rate. | S72. S2's exactness is stated for a stage with only frame-synchronous stages of ratio 1 ahead of it. Behind any other it is a Limit: the event is early by up to the shortfall ahead. |
| Q47 (9) | A sub-chain with a control cannot appear twice in a chain, and the chain forms anyway. | S73. A stage with a control has one type or name in the whole chain; two entries of one type are refused where the chain's type is formed, with a message of its own. A holder's name does not qualify an entry. It bears on S36. |
| Q48 (25) | `svf.h`'s card has 8 of its 60 lines left and the design sends nine statements to it. | S74, the maintainer's own choice over the recommendation, which was a header of its own for the controlled stage. The controlled stage stays in `svf.h`, its statements go on that card, and the card's budget is raised. |

What was done for each finding follows when the design is revised by these.
