# The response to the findings

`findings.md` brought six things back to the maintainer. This records what he decided on
2026-12-04, in an interview of eleven questions, and what was set aside. It is a record: where
it and `README.md` differ, `README.md` is right.

| | The question | Decided | Set aside |
|---|---|---|---|
| Near-linear (B22 to B24) | It can be built at every key, and at divisor 1 its latency is 0.62 to 0.77 of the FIR's, not Q13's half | Taken as the near-linear half-band's sibling, in the milestone, not held to that bar | Measuring more first, which was recommended; leaving `near_linear` refused; dropping the `Phase` argument |
| Its designs (B24) | The cheapest designs deviate by 1.2 to 29 times the half-band's; matched ones cost 1 to 3 multiplies and a frame more | The cheapest that holds A + 1 dB at each key | Matched to the half-band's deviation; matched at the three keys that are far off |
| Its tables | The explored designer is Python and factors at 50 digits | Committed rows, written by a pinned Python generator with a `--check` | A port to C++; trying the port first |
| Its unknowns | Its instructions, its fixed point and its guard band orders were not measured | Measured in its own pull request, which stops and reports on a failure | A second exploration first |
| The interpolator by 12 (B18) | The rule's letter gives 232 on 2.8 %, and adds a half-band design at divisor 6 | 322, the stage by 3 at the high-rate end as in the other five | 232; counting again with real designs at the divisors 3, 6 and 12 |
| Q31's joints (B10) | Q2.60 would hold the signal | Q3.59 kept: one rule for the stage | Q2.60 in Q31 beside Q3.28 in Q15 |
| Latency behind a guard band filter (B20) | Which reading Q13 meant | The stage's stated latency, alone | Like for like with guard band filters; the worst delay against the bare FIR |
| The designer's counts (B3, B4) | Three transparent designs are 1.9 to 2.8 dB short of the best | Kept as explored | Iterating to the best; a cheaper check beside the kept counts |
| The guard band's rule (B15, B16) | A stage by 3 folds two frequencies onto one | The power sum of the two aliases at or below -A/2 | Each tone's alias alone; amplitudes in phase |
| The milestone's name | | CT, "Recursive stages by 3" | C7b; C8b |
| What follows | | The decisions recorded here and in `PLAN.md`, then part 1 begun | Recording alone; recording in this directory only |

One answer went against the recommendation: near-linear is in without the further
measurements, so its pull request carries the risk section 6 of `README.md` names.

## After the pull request

The pull request (#46) brought eight more questions back, from its parts, from `findings.md` (B31
and B32) and from main. The maintainer answered them on 2026-12-06, after it merged, in a second
interview, taking each recommendation.

| | The question | Decided | Set aside |
|---|---|---|---|
| The practical tail (B31) | After the count, a drive at the stage's resonance is up to 5.2 dB above -120 dB, in the half-band's rule too | The count grows in both stages until a drive within full scale is at -120 dB | Rewording `docs/contracts/stage.md`; leaving both |
| Hexagon's compiler (B32) | clang 19.1.5 miscompiled one test's caller at -O3 | 19.1.5 kept, the test's body out of line | A newer release; a report upstream |
| The decisions' numbers | #51 and #52 claimed D56, which main holds for the ramped biquad, and CT is D57 | Each takes the next free number when it lands: D58, then D59 | Fixed now, by the pull requests' order or by the decisions' |
| CI's limits | Four jobs passed two thirds of their limits | Raised now to half as much again over the longest measured, in a pull request of their own | Raising one when it runs out; splitting the slow jobs |
| The floating flush window | A frame per coefficient of the whole design, where a frame per section of the longest path would do | Kept per coefficient, the half-band's rule | The longest path in both stages, or in the stage by 3 alone |
| The designer's search | Every count from 2, about 15 seconds of the generator's run | Kept from 2 | A lower bound; the committed count |
| The residue past full scale | Without flush-to-zero, a drive of 1e36 in `float` left far more of the smallest subnormals than the card's 16, in a scratch run not kept | Stated as a limit, measured in both stages and pinned by a test | A bound for any input; leaving it |
| The scipy bound at transparent | 2.44e-10 at divisor 1, the direct form's own rounding, against at most 2.4e-13 elsewhere | Kept | A reference in higher precision; a reference by sections |
