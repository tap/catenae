<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the joint update's design

The audit is `2026-12-16-joint-update-design.md`: 49 findings, 12 of them major, on
`docs/design/joint_update.md` and its sketch at commit `3987675`. This file records what was done
about it. It is a record: it is not kept up to date with the design, and where the two differ the
design is right, and `cancellers.md` and `PLAN.md` over both. Nothing of the design is built, and no
contract header has changed.

"Design" below is `docs/design/joint_update.md` at the commit that adds this file, and a number one
of its sections. It now calls the update *coupled* where the audited draft said *joint* (finding 6),
and this file does the same, but in quotations. The sketch was revised with it:

- `joint.patch`: the clamp a switch of its own, out of the count's (23); the innovation's power held
  to its floor (`CATENAE_EXPLORE_JOINT_FLOOR`, J9); the discounts' weighted mean
  (`CATENAE_EXPLORE_JOINT_DISCOUNT_MEAN`, J11); the diagonal form in the patch's order of arithmetic
  as a control (`CATENAE_EXPLORE_JOINT_UNCOUPLED`, with `_DISCOUNT_OWN`; 14); and the count's
  predicate (22).
- `run.sh` and `arm.h`: the arms renamed by what they run, `coupled` the design's update with both
  holds and `bare` the update as audited.
- `alike.cpp`, a fourth driver: the lead's `float` scene of finding 9, as the battery would run it.
- `stereo.cpp`: the two far ends with neither statistic in both orders (14).
- `table.py`: a median not a number (33), the loop's diverged cells (3), the alike scenes, the counts
  summed by arm and place, and the figures derived per partition and bin and in bytes (32).
- `CMakeLists.txt`: the coupled form counted with its two holds.
- `README.md`'s section: its switches, its commands and their times, and the plugin's line (24).

The numbers below are the revised sketch's, written as the design writes them (its opening table):
(loop), (stereo), (alike) and (count), and the audit's lead's own, (algebra), (reading) and
(diverged). The sketch's `README.md` has each command in full.

The lead's checks under `docs/sketches/cancellers/joint/audit/` were kept, and their `run.sh` now
applies `audit/joint_as_audited.patch`, the sketch's patch as it was audited, since the revised patch
renames its arms and moves the clamp out of the count's switch. Run again:

- `lead_algebra.py` prints what it printed, in 17.6 s.
- `lead_reading.cpp` prints what it printed, in 53 s, as audited and over the revised patch's
  coupled arm alike (`run.sh build DIR "diagonal coupled" audit/lead_reading`, which labels that arm
  `joint`): the holds do not act there, and 4's table and the guarded feedback preset's figures are
  the revised form's too (reading).
- `lead_diverged.py` prints what it printed, "810 sets; 101 at -6.00, 101 of them with a filter not
  a number; 0 not a number at another gain", over the revised Kalman loop and the NLMS core's loops,
  which were not run again (the patch did not change their arms).
- `lead_float_alike.cpp` was not run again: `alike.cpp` runs its scenes over the revised patch, and
  every cell of finding 9's table reproduces (alike).


## The decisions

The audit left seven choices to the maintainer, J9 to J15, each with the lead's recommendation. He
answered them on 2026-12-16, each as recommended. They are the design's J9 to J15, in its section 11.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| J9 (findings 9, 13, 22) | In `float`, with two alike references and paths shorter than the filter, the coupled form's residual stopped being a number in up to half the sets. | (a): the clamp and the innovation's power held to its floor on the audio path; the battery's `float` scenes of alike references and short paths, on both presets, as Limits beside the count. | design 3.2, 3.5, 5.4, 9, 13 |
| J10 (1) | With two alike references the coupled form's uncertainty reads high, and a guard over it never declares. | (a): the guard is refused, its assertion `kalman`'s alone, CAT-CANCELLER-046 unchanged, the card saying why. | design 4, 8.4, 10 |
| J11 (10, 14) | Any scalar discount keeps P positive semidefinite, and only the least was measured. | (b): the discounts' mean weighted by the references' powers, sketched, to take the least's place if it held every row at least as well. It did not, and the least stays. | design 4, 5.3 |
| J12 (15) | `kalman`'s spec, numbers and request are specializations, and a third core has none. | (a): `kalman`'s, through a trait mapping the core to its spec's. | design 8.2 |
| J13 (5) | D66 names two cores and nine pull requests. | (a): the decision that accepts the design amends D66, each place changed in the pull request that lands the core. | design 10 |
| J14 (13, 17) | At three references the pairs' bounds do not make P positive semidefinite, and the gains need a gather. | (a): two references at most, more refused with a message of their own and a compile-fail case. | design 3.1, 3.2, 8.1, 9 |
| J15 (16) | The library's convention for an unused member is an array of one, 8 or 16 bytes in every canceller's state. | (a): the covariances in a base of the state chosen by the core, empty otherwise. | design 6, 8.3 |


## What the revision found that the audit did not have

- **The weighted mean holds less on a stereo far end, more on two far ends of their own.** By J11 the
  mean was sketched (`coupled, mean`). With the decorrelator it identifies each path 0.1 to 1.3 dB
  less well than the least, on white noise at a factor of 0.5 holds 1 dB less suppression over 10 to
  15 s and by 30 s, and at 0.2 on speech comes back 0.5 s later (stereo). With the discount alone and
  the held note first it holds -29.6 dB against the least's -28.3, and under the preset 0.2 dB more in
  either order (stereo). J11 asked for every row at least as well, so the least stays, and its cost on
  two far ends is stated (design 4, 5.3).
- **At 30 s the cost on two far ends is the coupling's, at 15 s the discount's.** The controls that
  write no covariance (`uncoupled`, `uncoupled, least`, `uncoupled, mean`) tell them apart. The least
  discount alone prints the coupled form's -26.6 and -27.1 dB at 15 s, as the audit's reviewer
  found, but -30.3 at 30 s with the held note first, against the coupled form's -28.3 and the
  diagonal form's -30.2. The patch's order of arithmetic alone moves that row by 0.5 dB and no other
  (stereo; design 5.3).
- **Where no hold acts the coupled form is the unheld form, to the digit.** In every stereo row and
  every loop row the coupled arm prints the audited joint arm's numbers (stereo, loop). Where two
  references are alike in `float` both holds acted, rarely: in a scene's six sets at most 666
  innovations of 5,850,000 below their floor, and at most 140 covariances of 23,220,000 past their
  bound (alike).
- **The holds do not give the alike scenes back the diagonal form's identification.** With both
  holds the coupled form identifies a noiseless alike sum in `float` to -58.1 dB at worst on the
  feedback preset and -67.5 on the echo preset, against the diagonal form's -92.3 and -99.9, as the
  audit's lead printed; in `double`, where no hold acts, it is short of the diagonal form too (note
  49). With noise at 1e-4 it stands within 1.5 dB of it (alike; design 3.5).
- **The count catches the set it missed.** With the count's new predicate the set not finite from
  4.87 s with none counted past its bound is counted: 11,801,936 of 15,600,000 covariances (alike).
- **Open loop, eleven scenes.** The two far ends with neither statistic now run in both orders, so
  the stereo driver tests 42,825,936 covariances in `float` in each coupled arm, eleven times
  3,870,000 and twice 127,968, and none passed its bound and no innovation fell below its floor
  (stereo; design 5.4).
- **The holds cost about 9 to 12 instructions a partition and bin.** Counted beside the coupled form
  as audited, whose output's checksums they print again, they are 10,100 and 12,700 instructions a
  hop on the M55 and 9,536 and 11,801 on the M4F, at the echo and feedback presets; the coupled form
  over the diagonal is then 103.7 and 99.1 instructions a partition and bin on the M55 and 105.2 and
  91.6 on the M4F (count; design 6).


## Major findings

| Finding | What was done | Where |
|---|---|---|
| 1. A guarded `coupled_kalman` never declares with alike references. | By J10 the coupled core takes no guard: its assertion stays `kalman`'s, CAT-CANCELLER-046 unchanged, a compile-fail case refuses one, and the card says why. Section 4 gives the reading's table, the guarded feedback preset's figures and the guard's threshold, and says that a reading from the observed part of P would be a design of its own. | design 4, 8.4, 10 |
| 2. A third core is not a Kalman core where the library asks for `kalman`. | One trait that a core is a Kalman core, asked in each place the audit names (`k_kalman`'s 17, the core's assertion, `composes()`, `request()`, the q31 rows); the guard's assertion alone asks for `kalman` (J10). By J12 a second trait maps a core to its spec's. Section 10 lists the places, the cards and CAT-FEEDBACK-LOOP-018. | design 8.2, 10 |
| 3. The loop's -6.00 cells are filters that diverged before the bisection. | `table.py` prints such a median "diverged (n of 5)" with the count of its sets there, and prints no mix change where the median diverged. 7.3 says what `feeds_run` and `feeds_stable_gain_db` do and quotes the lead's count, 101 of 810 sets, every one a filter not a number (diverged). The rejection stands, its words "diverged" for "howled". | design 7.3, 7.5; `table.py` |
| 4. 7.3's first bullet is false of the smoothed form. | It is of the instantaneous and floored forms, and gives the smoothed form's rows: -3.3 and -5.6 dB on speech, -4.6 and -8.2 on white noise, its loss the suppression. | design 7.3 |
| 5. The design does not say J1 and J5 change D66. | By J13 section 10 lists D66's three update rules in `PLAN.md` and `cancellers.md` section 13, ten pull requests in the CX row, `CLAUDE.md` and choice L's count, section 12's following, and `cancellers.md` 7.7, 12.8, O6's "waits" and section 15's stop brought up to date. | design 10, 11 |
| 6. No *coupled* in the glossary; *joint* and *pair* collide. | The design writes *coupled* of the update, the form and the core, keeps U's word in the file's name and says why, and writes "each two references' covariance" where it wrote *pair*; *pair* is the glossary's again (8.4's prewhitened pair). The glossary gains *coupled*, and *core* names three, in the pull request. | design status, 3.1, 8.4, 10 |
| 7. The form rests on Malik and Enzner's letter, which no one read. | Section 2 attributes the form to the letter, with Zhu et al.'s and Jung et al.'s sentences, says it was not read, and has it read before 12.6's second part by `cancellers.md` section 1's rule; section 13 makes its absence, or a form other than section 3's, a stop. Buchner, Benesty and Kellermann's paper is listed as known from its abstract alone. | design 2, 10, 13, 14 |
| 8. MuTap's prior-art note names a patent the design does not cite. | Section 2 cites US 8,924,337 B2 with its title, status, legal event and claim 1 as the audit's lead read them, and says what was not read; what the patents mean is O5's. | design 2 |
| 9. In `float` the coupled form loses positive semidefiniteness with two alike references and short paths. | By J9 the clamp and the floor run on the audio path. `alike.cpp` runs the lead's scene over the revised patch in each arm, in `float` and `double`, and reproduces finding 9's table; the coupled arm, with both holds, kept every set finite. 3.5 gives the table and what the holds cost the identification; 3.2's "but for rounding", 5.4's "in any run" and section 9's "no clamp and no check" are gone; section 9 says where the holds run and what the battery counts; 13's stop names the holds failing and J9's (b) and (c). | design 3.2, 3.5, 5.4, 9, 13, 14; `joint.patch`, `alike.cpp` |
| 10. The discount's reason is wrong. | 3.2 proves that any scalar in [0, 2] keeps P positive semidefinite; section 4 says the least buys the silent reference's identity, gives the lead's draws and the example's eigenvalues, and by J11 measures the weighted mean, which does not take the least's place. | design 3.2, 4 |
| 11. The diagonal form is not exact for uncorrelated references. | Section 1 and 3.3 call it an approximation there, with the lead's one-bin figures; section 10 corrects `cancellers.md` 5.5 in the pull request, and section 12 lists it. | design 1, 3.3, 10, 12 |
| 12. 7.3 mixes two measures, and the floored form is not "bounded in both". | 7.3 compares the forms by their step against the error and by their step along S's weaker eigenvector, apart, with the lead's table, and says the floored form shares the instantaneous form's step there; "bounded in both" is gone. 7.2's bound says the same. J8's reasons stand. | design 7.2, 7.3 |


## Minor findings

| Finding | What was done | Where |
|---|---|---|
| 13. Each pair's bound is positive semidefiniteness at two references alone. | 3.2 says so; by J14 three are refused; the battery counts `D` against its floor as well as each covariance against its bound. | design 3.1, 3.2, 8.1, 9 |
| 14. 5.3's figures are not what they say. | 5.3's table has the controls that write no covariance and the weighted mean; the prose gives the narrowband guard's 124 of 3,750 hops, the order of arithmetic's 0.5 dB in one row, the least discount's share at 15 s and the coupling's at 30 s; "neither" now runs in both orders; "does no harm" is replaced by what it costs. | design 5.3; `stereo.cpp`, `joint.patch` |
| 15. A third core has no spec. | By J12, `kalman`'s through a trait; 8.2 says why a derived spec would not do. | design 8.2 |
| 16. The array of one, and "no covariance" at one reference. | By J15 a base of the state chosen by the core. Sections 6 and 7.4 say the sketch's states at one reference hold the patch's array of one, which the design does not have. | design 6, 7.4, 8.3 |
| 17. Divisions, and the third reference's gather. | R + 1 divisions a partition and bin, where the library has R; the gather is three references', which J14 refuses. | design 5.4, 9 |
| 18. Section 10's list leaves things out. | It lists `canceller_design.sdoc`'s rows, the glossary, the CX row, the three cards, the probe at two references, 7.7's rows in `feedback_loop.sdoc`, the nonlinearity as a fixture, the claims' time and the stale places of `cancellers.md`. | design 10 |
| 19. Section 12 leaves out what the draft decides. | Section 12 lists the guard and the rescue as they now compose, the spec, the citation's and 5.5's corrections, the decorrelator's rows pinned now, the comparator's departure and the reset to 0. | design 12 |
| 20. The last stop has no "Then". | It has one. | design 13 |
| 21. "All in `float`" is wrong of the loop. | 5.4 says the loop's counts are `double`'s and the stereo runs' `float`'s, and `table.py` sums each arm's counts by where they were made. | design 5.4; `table.py` |
| 22. The count misses a covariance not a number and two negative variances. | The patch counts `!(|P_rs|^2 <= P_rr P_ss) || P_rr < 0 || P_ss < 0`; section 9's battery counts the same after the holds. The set the audit's count missed is counted. | `joint.patch`; design 9 |
| 23. The clamp is inside the count's switch. | It is a switch of its own; the counted images define it with the floor. | `joint.patch`, `CMakeLists.txt`, `README.md` |
| 24. The README's switches, times and a command. | Its section names every switch, `CATENAE_EXPLORE_NLMS_FLOORED` and the floored form's whole step among them, gives this revision's commands with the times they took, and the plugin's line. | `README.md` |
| 25. The windows are of 62 hops. | 5.2 says so, with "back"'s convention. | design 5.2 |
| 26. Section 1's ranges mix materials. | They are given by material. | design 1 |
| 27. "Every material", and "about as well as one feed's sum". | Section 1 gives the held note in mt5+mt9 two grains below one feed and the paths apart 0.5 to 2.65 dB worse than one feed's sum; 8.1 says the diagonal form holds more alike on every material but music in the cabin. | design 1, 8.1 |
| 28. "For half a second". | Section 1 says 11 dB in the half second after the move and back within 3 dB in 5 s, as CAT-CANCELLER-055 does. | design 1 |
| 29. J3's figures are speech's, by 30 s. | 5.2 says so; J3's question keeps its words as put. | design 5.2, 11 |
| 30. "The least suppression of the three open loop" is of a stereo far end. | Section 1 and 7.5 say "on a stereo far end"; 7.3 gives the two far ends' figures, where the floored form holds the most, and white noise without a decorrelator as the one row where the floored form comes back sooner than the smoothed. J8's question keeps its words as put. | design 1, 7.3, 7.5 |
| 31. Recovery times are the medians'. | 5.1 and 7.3 give the single sets beside the medians. | design 5.1, 7.3 |
| 32. Figures derived without their command. | `table.py` prints each: the instructions a partition and bin, each form's bytes over the library's, and the differences in dB. The speech cascade's cost is no longer quoted. | design 6, 7.4; `table.py` |
| 33. `table.py` drops a median not a number. | It prints "not a number". | `table.py` |
| 34. The correction's scope. | Section 2 says only section 1's citation is wrong, and U's row is a record. | design 2 |
| 35. Zhu et al.'s set-up and their start. | Section 2 gives N = 2048, P = 4 and L = 512, and their start at the identity; section 4 and section 12 call the reset to 0 the design's own. | design 2, 4, 12 |
| 36. Citations. | Corrected as the audit gives them. | design 2 |
| 37. U's date. | 2026-12-12. | design status |
| 38. "The draft proposes". | Gone: the answers decided it. | design 8.1, 10 |
| 39. "A block's step". | "A hop's step". | design 7.2 |
| 40. The rescue's comparator departs from 5.7. | Section 4 says so, and section 12 lists it. | design 4, 12 |
| 41. "The transient gate" is the NLMS core's. | Section 4 names the Kalman core's transient floor, from which 3.5's floor is formed. | design 3.5, 4 |
| 42. Buchner and Spors's conventions. | 7.2 gives G1 = I/2 against the sketch's I, the reordering, and the partitions' mean as the sketch's choice. | design 7.2 |
| 43. Jung et al.'s process noise. | 3.2 gives its form, its factor and its A. | design 2, 3.2 |
| 44. The mapping to Zhu et al.'s form. | 3.2 states it, with the reviewer's 5.466e-15, and their A on the filter. | design 3.2 |
| 45. eps and the smoothed S. | 7.2 says so, and why the bound at 1 % is 5.376. | design 7.2 |


## Notes

| Note | What was done | Where |
|---|---|---|
| 46. CAT-CANCELLER-051 says "the gains" where the code scales the downdate. | The pull request of section 10 rewords it, since it touches that document. | design 10 |
| 47. The feedback preset computes no discount. | Section 4 says so, and that the loop's rows do not read the rule. | design 4 |
| 48. The Benesty and Morgan patents' assignee and factors. | Section 2 gives them. | design 2 |
| 49. In `double` too the coupled form identifies a noiseless alike sum less well. | 3.5's table gives `double`'s rows beside `float`'s. | design 3.5 |


## What stands

- J1 to J8 stand, as the audit found. J3's grounds are 5.2's rows, which the coupled arm prints
  again to the digit; J8's are section 7's, whose words findings 3, 4 and 12 corrected.
- 5.1's and 5.2's figures stand: the holds do not act there.
- Section 6's sizes, and the workspace's and the design's bytes.
- Section 6's counts of the diagonal form and of one reference, and 7.4's of the NLMS core, whose
  arms the patch did not change: every image printed its records again to the last digit (count).
  The coupled Kalman form's counts moved by the holds alone.
- 12.8 waits on the pull request of section 10, as J3 has it. Malik and Enzner's letter is read
  before that pull request is written. Nothing here touches 12.7 or V.
