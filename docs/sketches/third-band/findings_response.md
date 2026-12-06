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
