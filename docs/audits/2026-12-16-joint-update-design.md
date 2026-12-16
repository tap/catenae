<!-- Copyright 2026 Timothy Place -->

# Audit of the joint update's design

2026-12-16. The design of a joint update across references, `docs/design/joint_update.md`, was
drafted today over a throwaway sketch and its questions answered by the maintainer (its J1 to J8).
By his J6 it is audited before he decides it. This is that audit, of the document and its sketch
`docs/sketches/cancellers/joint/` at `3987675`. Five independent reviewers each read it through
one lens: the contract in C++; the numerics and the literature; the sketch tried against the
design's words; conformance with the library, the plan, D66, the answers and the sources; and the
evidence and the counts. Each was told that the sketch, its patch and its tables were the author's
and proved little by agreeing with the author, and each was required to verify a claim before
reporting it. The lead, who wrote the design, then re-ran what stands behind every major finding
with programs of the lead's own under `docs/sketches/cancellers/joint/audit/`:

- `lead_reading.cpp` and `lead_float_alike.cpp`, built by the directory's `run.sh` against the
  library and against the sketch's `joint.patch`, with `lead_floor.patch`, the lead's own, applied
  over it;
- `lead_diverged.py`, over the loop's outputs;
- and `lead_algebra.py`.

A line quoted below as *lead:* is that program's output, and its section is named. The reviewers'
programs were under the session's scratch directory and do not survive it.

| Written | The command |
|---|---|
| *lead (`reading`)* | `docs/sketches/cancellers/joint/audit/run.sh build $W lead_reading`, 1 min 20 s |
| *lead (`float`)* | `docs/sketches/cancellers/joint/audit/run.sh build $W lead_float_alike`, its five arms, about 14 min |
| *lead (`diverged`)* | `python3 docs/sketches/cancellers/joint/audit/lead_diverged.py loop*.txt`, over what the design's (loop) commands print, saved one file a run |
| *lead (`algebra`)* | `python3 docs/sketches/cancellers/joint/audit/lead_algebra.py`, 22 s |

Nothing of the design is built, so nothing here is a defect of the library. Every finding is of
the design, its sketch or its patch, except one note on the words of a requirement of the
library's (46). The document is not revised in this change: the choices in the last section are
the maintainer's, and it is revised by them.

## Result

49 findings. The update held where it was tried hardest:

- **The equations.** Section 3.2's equations are Zhu, Yang, Li and Shang's submatrix-diagonal form
  in MuTap's convention, and the patch computes them: to 5.466e-15 against the complex matrix form
  over 2,000 bins, and expression by expression against a long-double recomputation over 600 hops.
- **The identity.** In the order of section 9 a silent reference leaves the other's update the
  library's bits, 0 of 64,000 frames differing in `float` and `double`.
- **The bound.** The bound of 7.2 is attained where it says.
- **The record.** Every table and every count reproduced: the stereo runs of all ten arms, the
  joint arm of the loop, and the counts on the M55 and the M4F to the last digit ("What held",
  below).

What does not stand is in four places.

**`float`.** Section 9 puts no clamp and no check on the audio path, because in exact arithmetic
P stays positive semidefinite and no run passed. But every run with two references alike was in
`double`. In `float`, with two alike references and paths shorter than the filter, the coupled
form loses positive semidefiniteness. Its innovation's power falls to its floor or below, and its
residual stops being a number:

- in two to three of six seed sets of the lead's own scene on each preset;
- once with no covariance counted past its bound.

Neither the clamp nor a floor on D alone prevents it; with both, every set was finite.
Section 13's second stop is reached in the sketch (9).

**The guard.** Section 4 says the guard's reading does not change, the trace being what the
covariances do not enter. Its value does change. With two alike references nothing observes their
difference, the trace stays near its prior, and a guarded coupled canceller never declares (1).

**The algebra's words.** Three claims are wrong as worded:

- the discount's reason (a congruence it is not, and any scalar keeps the property; 10);
- the diagonal form "exact" for uncorrelated references (11);
- the floored NLMS form "bounded in both" (12).

The loop's -6.00 cells are filters that diverged before the bisection began (3), and one sentence
of 7.3 is false of the smoothed form (4).

**The record.** The design does not say that J1 and J5 change D66's two cores and nine pull
requests (5), nor give the glossary its rows (6). The library asks whether a core is `kalman` in
places the design does not list, one of which would let a third core through silently (2). And
the form the design rests on is Malik and Enzner's 2011 letter, which `cancellers.md`'s rule asks
to be read and no one read (7). MuTap's prior-art note names a patent of theirs on it, lapsed,
which the design does not cite (8).

| Severity | Count | Meaning |
|---|---:|---|
| major | 12 | a claim that does not hold, a promise the design cannot keep, a contract it contradicts, or a settled answer it departs from |
| minor | 33 | a real point with a small fix or a narrow reach |
| note | 4 | recorded so the record is whole |

No answer of J1 to J8 is contradicted by a finding:

- J1's core of its own stands, and what it changes in D66 is J13.
- J3's grounds stand: 5.2's rows reproduced in every arm.
- J5's tenth pull request stands.
- J8 stands, three of its reasons' words corrected (3, 4, 12).

Seven choices are the maintainer's (the last section).

## Major

### The contract in C++

**1. With two alike references the coupled core's uncertainty stays high, and a guarded
`coupled_kalman` never declares.** Section 4: "A microphone's uncertainty, and the guard's A', is
the variances' sum over their sum at reset: the trace, which the covariances do not enter. Neither
changes." 8.4: "Either composes as with `kalman`". The definition is unchanged; the value is not.
With two alike references nothing observes the difference between their filters, so its variance
is not downdated, and the trace stays near its value at reset. The guard declares only below
-23.842 dB (`howl_guard.h`), so the coupled form arms until it times out unprotected. No run of
the sketch had a guard: `feeds_loop.h` and `stereo.cpp` both run `no_guard`. Two reviewers.

*Lead (`reading`).* On the echo preset at 30 s, A' in the diagonal form against the joint:

| References | Diagonal | Joint |
|---|---|---|
| both one talker | -37.2 dB | -9.2 dB |
| the second half the first | -35.5 | -9.3 |
| two talkers | -34.2 | -33.5 |
| a stereo far end | -36.5 | -34.1 |

The suppression was the same in either form. On the feedback preset behind the speech cascade,
with the guard at its preset:

- the diagonal form declared by 2.0 s, at -30.4 dB, and ended "declared 1, unprotected 0";
- the joint form armed throughout, its A' rising to -18.2 dB, and ended "declared 0,
  unprotected 1".

A reviewer found the same without prewhitening (-18.1 dB) and with the second reference half the
first (-18.6 dB). Two feeds shifted 4 Hz apart, or a short path between them, do declare, 1.5 to
2.5 dB inside the threshold. J10.

**2. Where the library asks whether its core is `kalman`, a third core is not a Kalman core,
and in one place is let through silently.** 8.2: "In `canceller.h` it is a Kalman core wherever
`kalman` is (the latch, the rescues, the novelty discount, the guard, the prewhitening)". The
library asks `std::is_same<Core, kalman>`:

- `canceller.h`'s `k_kalman`. Where it is false the core is NLMS, in 17 places; 13 of them bind
  `canceller_numbers<real>`, whose default is `kalman`'s.
- The core's assertion in `canceller_design.h` (CAT-CANCELLER-017, its compile-fail case
  `canceller_unknown_core`).
- The guard's assertion (CAT-CANCELLER-046, "A Kalman canceller", its case
  `canceller_guard_nlms`).
- `composes()`. Its other branch returns true, so a third core would take a rescue with
  prewhitening, which CAT-CANCELLER-DESIGN-014 refuses of a Kalman core.
- `request()`.
- The q31 contract's rows (`tests/q31_traits.cpp`).
- `canceller.h`'s card, whose Refuses row changes and whose Limit "a stereo far end unidentified"
  becomes the diagonal form's.
- CAT-FEEDBACK-LOOP-018, "Whether an update across the references recovers the difference is not
  measured here", with `feedback_loop.h`'s card.

Section 10 names none of them. Two reviewers; the lead read each at `8a4f4f9`.

Correction: one trait that a core is a Kalman core, each place asking it, and section 10 listing
the places. The spec's form is J12.

### The sketch

**3. The loop's -6.00 cells, and its "howled in 5 of 5 sets", are filters that diverged before
the bisection began.** 7.3 says:

- "A gain of -6.00 is the bisection's floor: the loop howled at every gain it tried, and the
  filter's misalignment was not a number";
- "Apart it howls in every row and every set, and a change of the monitor mix howled in 5 of 5
  sets";
- of the smoothed form, "On speech it howls in all four rows".

`feeds_run` drives the loop for 20 s at the open limit less 3 dB, reads the misalignment, and only
then bisects. `feeds_stable_gain_db` returns its lowest gain at once if the loop howls there, so
one gain is tried, and the mix change is measured on the same loop. So those cells measure
divergence while converging, 3 dB below the open limit, not a stable gain. Their mix-change counts
are of filters already not a number. The rejection of those forms stands; the words do not. One
reviewer.

*Lead (`diverged`):* "810 sets; 101 at -6.00, 101 of them with a filter not a number; 0 not a
number at another gain". Each of the ten rows whose mix change "howled in 5 of 5 sets" has every
set at -6.00:

- the instantaneous form apart on speech, in both rooms;
- the smoothed form, and each reference's own smoothed power, on speech, alike and apart, in both
  rooms.

Correction: those cells read "diverged before the probe", and their mix-change counts are
dropped.

### The evidence

**4. "Without a decorrelator no coupled form identifies the paths as the library does" is false
of the smoothed form.** 7.3's first bullet. 7.3's own table shows otherwise:

- on white noise the smoothed form identifies the paths to -4.6 and -8.2 dB, against the
  library's -4.0 and -6.2;
- on speech it reaches -3.3 and -5.6 dB, against -4.1 and -6.5, within 0.9 dB.

What it loses is suppression, 38 and 46 dB over 10 to 15 s against the library's 48 and 53. One
reviewer; the lead read it from 7.3's table. J8 stands: the smoothed form diverges in the loop
(3). Correction: the sentence is of the instantaneous and floored forms, and gives the smoothed
form's rows.

### Conformance

**5. D66 names two cores and nine pull requests, and the design does not say J1 and J5 change
them.** The places that give the counts:

- `PLAN.md`'s D66: "with its update rule (`kalman`, `nlms`)", and `cancellers.md` section 13 the
  same;
- `cancellers.md`'s choice L: "nine pull requests", and its section 12's count;
- `PLAN.md`'s CX row, and `CLAUDE.md`'s "its nine pull requests".

J1, a core of its own, changes the first; J5, a tenth pull request as 12.6's second part, changes
the second. Section 10 lists only 5.3 and 5.5 of `cancellers.md` and the citation. One reviewer;
the lead read each place. J13.

**6. The glossary has no *coupled*, its *core* names two, and the draft's *joint* and *pair*
collide with rows it has.** J2's recommendation promised that "the glossary gains *coupled*", and
the glossary's *core* row names `kalman` and `nlms`.

- *Joint* already has two senses there: a chain's, and a fixed-point recursion's. The draft uses
  "joint form", "joint update" and "the joint core" as terms.
- The draft's *pair* means "two references of one microphone's filter". The glossary's pair is the
  raw and prewhitened pair, and 8.4 then uses it in that sense ("the joint update runs on the
  prewhitened pair").

One reviewer. Correction: *coupled* gets its row and *core* names three; the draft writes
*coupled* of the update where it writes *joint*, and another word for two references.

**7. The form the design rests on is Malik and Enzner's letter, which no one read.** Section 2
attributes the submatrix-diagonal form to Zhu et al. and lists the letter as "known from their
abstracts and from Zhu et al.'s account, not read". Both papers say they take the form from it:

- Zhu et al.: "We adopt the approximation [14]", where [14] is S. Malik and G. Enzner's 2011
  letter;
- Jung, Elshamy and Fingscheidt: "Our approach is based on [20]", the same letter, and "Following
  [20], only the intra-channel process noise covariance".

`cancellers.md` section 1 lists its sources new to the design "each to be read before the part
that rests on it is written". And Buchner, Benesty and Kellermann's paper of 2005, listed "from
Zhu et al.'s account", is not cited by Zhu et al. One reviewer; the lead read the sentences in the
two papers' text.

Correction: the form is attributed to the letter, which is read before 12.6's second part is
written; if it cannot be reached, that is a stop for the maintainer.

**8. MuTap's prior-art note names a patent on the multichannel form, and the design does not
cite it.** MuTap's `THIRD_PARTY_NOTICES.md` (at `f26ec91`, unchanged since `c6ce7a7`) names
US 8,924,337 B2 (Malik, Enzner and others, Nokia, priority 2011-05-09) as "the closest family, and
lapsed". It lists the TASLP paper of 2012 as single-channel prior art, not the 2011 letter, so
section 2's question of which of the two the note lists has its answer already. One reviewer.

*Lead:* its Google Patents page, read on 2026-12-16:

- its title is "Recursive Bayesian controllers for non-linear acoustic echo cancellation and
  suppression systems";
- its status reads "Expired - Fee Related", with a legal event, "PATENT EXPIRED FOR FAILURE TO PAY
  MAINTENANCE FEES", of 2023-02-06;
- its claim 1 is a method for a handheld portable communication device, with a radio receiver and
  transmitter.

Its abstract and its other claims were not read. Correction: section 2 cites it with its status
as read, beside the two Benesty and Morgan patents.

### Numerics

**9. In `float` the coupled form loses positive semidefiniteness where two alike references see
paths shorter than the filter; its innovation's power falls to its floor or below, and its
residual stops being a number.** What the draft claims:

- 3.2: "Every covariance therefore holds `|P_rs|^2 <= P_rr P_ss` but for rounding."
- 5.4: "In `float` and `double` no covariance passed the product of its variances in any run."
- 9: "No clamp and no check on the audio path. In exact arithmetic P stays positive semidefinite
  (3.2), and no run passed (5.4)."
- 13's second stop: "A covariance passes its bound in the battery on some leg, in `float` or
  `double`. Then a clamp (3.4) is designed in".

But the loop's rows ran in `double` (21). The stereo runs' references are decorrelated or apart,
and their paths are of the filter's length. With two alike references, and the microphone the one
source through two paths shorter than the filter, the late partitions' filters are near 0. Their
covariance is then near the product of the variances, and `float`'s rounding takes it past.

One reviewer, with an instrumented copy, on the feedback preset (white, 64 taps, no near-end
noise):

- "2470 of 46,800,000" covariances past their bound, the first at 1.53 s;
- D at or below 0 from 1.55 s;
- the residual not finite from 4.01 s;
- `double` and the diagonal form finite.

*Lead (`float`)*, the lead's own scene over six seed sets: how many sets' residual was not finite,
in 20 s on the feedback preset and 30 s on the echo preset.

| Scene, in `float` | diagonal | coupled | the clamp | D held to its floor | both |
|---|---|---|---|---|---|
| feedback preset, paths of 64 taps, no near-end noise | 0 | 2 | 2 | 2 | 0 |
| the same, noise at 1e-4 | 0 | 1 | 1 | 1 | 0 |
| echo preset, the talker through paths of 128 taps, no noise | 0 | 3 | 3 | 4 | 0 |
| the same, noise at 1e-4 | 0 | 0 | 0 | 0 | 0 |
| feedback preset, paths of 1024 taps, no noise | 0 | 0 | 0 | 0 | 0 |

What else the lead's run printed:

- In `double` every arm was finite in every set, and no covariance passed its bound.
- One set went not finite from 4.87 s with no covariance counted past its bound: "breaks 0 of
  15600000, not finite from 4.87 s". There the innovation's power, a sum whose pair's term is
  negative and nearly as large as its own terms, falls without any covariance passing; or the
  count misses it (22).
- D held to its floor alone went not finite in one set more than the coupled form, and one echo
  set that stayed finite ended at +54.2 dB.
- With the clamp and the floor both, every set was finite. The sum was identified in `float`, with
  no noise, to -58.1 to -93.3 dB on the feedback preset and -67.5 to -116.6 on the echo preset,
  against the diagonal form's -92.3 to -119.2 and -99.9 to -118.8; at noise 1e-4 it was within
  1.5 dB of the diagonal form.

The reviewer's own scene gave the same: the clamp alone not finite from 1.85 s, the floor alone
from 3.18 s, both finite at -80.6 dB. The reviewer also proposes two remedies, neither tried:

- each partition's term of D formed from its LDL factors, nonnegative by construction;
- a factored covariance (G. J. Bierman, *Factorization Methods for Discrete Sequential
  Estimation*, 1977; M. Verhaegen and P. Van Dooren, IEEE Trans. Automatic Control 31(10), 1986).

So section 13's second stop is reached in the sketch, on x86-64 in `float`, and its "then a
clamp" is not enough. J9.

**10. The discount's reason is wrong: the rule is not a congruence, and any scalar keeps P
positive semidefinite.** Section 4 says the least of the discounts "keeps the downdate positive
semidefinite". Of each entry scaled by the square root of the two discounts' product, it says "it
is a congruence by the discounts and keeps the property too".

But `P - N Delta N` is not a congruence of `P - Delta`; only `N (P - Delta) N` is. The downdate
`x x^H / D` is no larger than P, so any one scalar c in [0, 2] leaves `P - (c / 2) x x^H / D` no
less than `(1 - c / 2) P`. What the least buys is a silent reference's identity, not the property.
Two reviewers.

*Lead (`algebra`)*, over 200,000 random draws, the result not positive semidefinite:

| Rule | Draws |
|---|---:|
| the least discount | 0 |
| the larger discount | 0 |
| the square root of the two discounts' product | 10,854 |
| each variance its own discount, the covariance the least | 26,768 |

At P = [[1, .99], [.99, 1]], U = (1, 0), nu = (1, 0.1), the least gives "eigenvalues 0.010,
1.891", and the square root "eigenvalues -0.138, 1.589". J11.

**11. The diagonal form is not exact for uncorrelated references.** Section 1: "The diagonal form
is exact for references uncorrelated in each bin (5.5)", as `cancellers.md` 5.5 says too. 3.3:
"The covariance stays near 0 where their spectra are independent".

The downdate's `x_r conj(x_s) / D` is not 0 for two references both present in a bin, so the
covariance does not stay 0 over finite data even where the references are independent. Zhu et
al. describe the diagonalized form as one "that ignores all the cross-channel terms". One
reviewer, within 0.33 dB on one bin of eight partitions.

*Lead (`algebra`)*, one bin, two independent white references:

- "after one update from a diagonal prior |rho| = 0.3326; largest |rho| over 20000 hops 0.638";
- the misalignment over hops 50 to 5000, "joint -30.60 dB, diagonal -30.37 dB";
- over hops 5000 to 20000, -27.56 dB against -27.33.

Correction: an approximation, measured within a few tenths of a dB, in both documents (5.5 of
`cancellers.md` in the pull request, as section 10 has it).

**12. The comparison of the NLMS forms with the Kalman joint form mixes two measures, and "the
floored form, bounded in both" is false.** 7.3 says the Kalman form's step against the error "is
below 1 by construction", and that "the NLMS counterparts trade one unbounded step for another:
the instantaneous form's where the references are nearly alike, the smoothed form's where their
power rises fast, and the floored form, bounded in both".

These are two measures. The step against the error, `mu tr(M S)`, is what 7.2 bounds: at most mu
times the rank for the instantaneous and floored forms. The step "unbounded where the references
are nearly alike" is the step along S's weaker eigenvector, `mu / (lambda_min + eps)`. The floored
form shares it: at rest its matrix is about 4 S, so it steps `mu / (4 lambda_min + eps)` along that
direction, bounded by eps alone, as the instantaneous form is. The Kalman form's step there is held
by P, which decays by A^2 and grows by its process noise. One reviewer.

*Lead (`algebra`)*, the step along the weaker eigenvector over the library's, eps 1 % of the trace:

| rho | instantaneous | smoothed | floored |
|---|---:|---:|---:|
| 0.9 | 16.83 | 5.61 | 4.81 |
| 0.999 | 96.19 | 32.06 | 84.17 |
| 1 | 101.00 | 33.67 | 101.00 |

Correction: 7.3 compares the forms by their step along the weaker direction, and drops "bounded in
both"; J8's reasons are unchanged.

## Minor

| | Where | Finding |
|---|---|---|
| 13 | 3.2, 9, 13 | **The bound of each pair is positive semidefiniteness only at two references, and D above its floor only in exact arithmetic.** At three references or more, every `|P_rs|^2 <= P_rr P_ss` holding does not make P positive semidefinite, and the Limit of 9 and the stop of 13 say nothing there. With finding 9, D against its floor is the property to state and count. A reviewer counted D never below its floor in the stereo and loop runs: 0 of 483,750 bins on the echo preset and 0 of 1,462,500 on the feedback preset, the least D 1.02 times its floor. One reviewer. J14. |
| 14 | 4, 5.3 | **5.3's figures are not what they say.** Under the preset the narrowband guard held the update in all but 124 of 3,750 hops (127,968 covariances tested, 124 times 1,032; the other scenes 3,870,000). "Within 1.9 with the discount alone" is the least discount's in part: a reviewer's library with the least discount and no covariance prints the joint form's -26.6 and -27.1 dB at 15 s, and -30.1 and -31.5 at 30 s against the joint form's -28.3 and -31.6 and the diagonal form's -30.2 and -30.8. "Neither statistic" ran in one order alone, where the text says "in either order". And "within 0.3 dB" lies inside the floor that the arithmetic's order sets: with the covariances held at 0 and each reference its own discount, the patch prints the diagonal form's numbers in every row but one, the speech path -29.7 against -30.2. "The joint form does no harm where the references are independent" does not hold with the discount on. Three reviewers. J11. |
| 15 | 8.2 | **`kalman`'s spec, numbers and request are specializations, and a third core has none.** `canceller_spec`, `canceller_numbers` and `request` are specialized on `kalman` (`canceller_design.h`), and `canceller_design`'s `spec_type` and `numbers_type` name the core, so for `coupled_kalman` they are incomplete. Deriving from `kalman`'s spec does not work: `echo()` and the setters return `kalman`'s type ("could not convert"), and `with()` cannot deduce from an inherited member. Two reviewers. J12. |
| 16 | 6, 7.4, 8.3 | **"A placeholder the library would not have", and "Its state then holds no covariance".** The library's convention for a member a configuration does not use is an array of one (`canceller.h`): 8 bytes more in `float` and 16 in `double` in every canceller's state, the echo preset's at one reference going from 28,496 to 28,504 bytes. An empty type at the state's end measured 0 there and up to 8 bytes elsewhere. No size is pinned. Two reviewers. J15. |
| 17 | 5.4, 6, 9 | **Divisions, and the third reference.** "The joint form adds no division": in section 9's order each reference's own gain is `P_rr / D`, as the library forms it, and the pairs' terms need `1 / D`, so R + 1 divisions where the library has R, each per partition and bin (the library divides once per reference, partition and bin, not "once per reference"). At three references every `x_r` of a bin must be formed before any covariance is written: a gather of R values a bin on the stack, or R (Hop + 1) complex values in the workspace, which section 6 says does not change. Two reviewers. J14. |
| 18 | 10 | **The pull request's list leaves things out.** `canceller_design.sdoc`'s rows (`from_spec` and `from_table` give `kalman`'s numbers); the glossary (6); `PLAN.md`'s CX row (5); the cards of `canceller.h` (63 of its 72 lines, its cores, its State row, its Limit "a stereo far end unidentified") and of `canceller_design.h` ("the Kalman core or the NLMS core"); and the probe, which runs `canceller<float, 1, 1, 64, 4>`, at one reference `kalman`'s code by 8.3, and so must run two. 7.7's rows are CAT-FEEDBACK-LOOP-018 to 021, in `feedback_loop.sdoc` and not `canceller.sdoc`. The stereo far end's rows with the decorrelator need the nonlinearity as a fixture of the battery, the decorrelator being 12.8's. The claims' time is not estimated. `cancellers.md` 7.7, 12.8, O6's "waits" and section 15's stop on several feeds go stale. Two reviewers. |
| 19 | 12 | **Section 12 leaves out what the draft decides:** the guard and the rescue composing (1), the spec being `kalman`'s (15), the citation's correction, the decorrelator's rows pinned now (18), and the comparator departing from 5.7 (40). One reviewer. |
| 20 | 13 | **The last stop has no "Then".** One reviewer. |
| 21 | 3.4 | **"All in `float`" is wrong of the loop.** The loop runs `feeds_loop<double, ...>`, so the 2,083,388,320 and 2,110,354,480 covariances tested are `double`'s (1,162,236,400 + 453,496,160 + 467,655,760 in the joint arm). `float`'s evidence is the stereo runs' 38,955,936 in each arm, ten times 3,870,000 and twice 127,968. Two reviewers. |
| 22 | `joint.patch` | **The count misses a covariance not a number, and two negative variances.** `if (m2 > dr * ds)` is false of a NaN, and a pair of negative variances whose product exceeds `m2` passes. `!(m2 <= dr * ds) \|\| dr < 0 \|\| ds < 0` counts both. With finding 9's set, not finite with none counted, the battery's count needs it. One reviewer. |
| 23 | `joint.patch`, README | **The clamp is inside the count's switch.** `CATENAE_EXPLORE_JOINT_CLAMP` acts only under `CATENAE_EXPLORE_JOINT_CHECKS`, where the patch's comment and the README say the clamp holds the bound by itself. `run.sh`'s clamped arm defines both, so no number moves. One reviewer. |
| 24 | README | **The README's switches, times and a command.** It never names `CATENAE_EXPLORE_NLMS_FLOORED`, and says the smoothed form takes "a third of the step", false under the floor. It gives the stereo driver's four arms 3 min 3 s where the runs' record has 2 min 36 s; the loop's two arms' 12 min 23 s and the counts' times appear in no record. And the count's plugin is used without the line that builds it, which the other sketches give. Two reviewers. |
| 25 | 5.2 | **The windows are of 62 hops, not half seconds.** "The half second after the move" is 62 hops, 0.496 s, from 14.88 to 15.38 s; "10 to 15 s" is 9.92 to 14.88; "25 to 30 s" is 24.80 to 29.76. "Back, s" is (i + 1) times 0.5 where the time is (i + 1) 0.496 - 0.12 (5.0 is 4.84). It follows `test_canceller_references.cpp`'s convention, which the words should say. One reviewer. |
| 26 | 1 | **Section 1's ranges mix materials.** On speech the paths gain 3.4 to 18.6 dB and the suppression 6 to 19 dB; on white noise at 0.5 the paths gain 18.4 and 23.5 dB and the suppression 22. Two reviewers. |
| 27 | 1, 8.1 | **"Holds one feed's stable gain on every material", and "each path identified about as well as one feed's sum".** Alike, the diagonal form stands at +15.92 dB on the held note in mt5+mt9 against one feed's +16.64, two grains below (CAT-FEEDBACK-LOOP-018 allows 1.5 dB there). Apart, its paths on speech and music are 0.5 to 2.65 dB worse than one feed's sum (music in the cabin -6.67 and -5.49 against -8.14). 8.1's "holds more" alike is the diagonal form's except music in the cabin (+22.75 against +21.31). One reviewer. |
| 28 | 1 | **"Falls from 48 dB to 11 for half a second".** It is 11 in the half second after the move and back within 3 dB in 5 s (11, 15, 24, 31, 36, 39, 42, 43, 44, 46), as CAT-CANCELLER-055 says. One reviewer. |
| 29 | 11 (J3) | **J3's figures are speech's, by 30 s.** Over 10 to 15 s the joint form holds 40 to 44 dB, and on white noise at 0.5 it holds 62 dB with paths at -46.0 and -49.5. The answer stands, and its question keeps its words as put; the revised text says "on speech, by 30 s" where it quotes them. One reviewer. |
| 30 | 1, 11 (J8), 7.3 | **"The least suppression of the three open loop" is of a stereo far end.** With two far ends of their own, also open loop, the floored form holds the most by 30 s: 42 and 37 dB, against 41 and 37 and against 38 and 33. And "the floored form stands below the smoothed form in every row": on white noise without a decorrelator it comes back sooner, 6.5 s against 7.0. One reviewer. |
| 31 | 5.1, 7.3 | **Recovery times are the medians'.** "Back in 0.5 s at most": single sets of the joint form alike come back in 0.70 s (cabin) and 1.20 s (mt5+mt9, where one feed's set also takes 1.20). "Back within 0.4 s" of the floored form apart: one set takes 0.50 s. One reviewer. |
| 32 | 6, 7.4 | **Figures derived without their command.** "80 to 96 instructions a partition and bin" is 96,945 / 1,032 = 93.9, 90,358 / 1,040 = 86.9, 99,050 / 1,032 = 96.0 and 83,458 / 1,040 = 80.2; 7.4's "52 to 88" is 84.3, 87.6, 52.0 and 52.4. The bytes and the differences in dB are likewise derived. "The speech cascade's own cost is most of a hop" is read from 3,169,881 against 314,756, not counted. Each figure is right, and `table.py` prints none of them. One reviewer. |
| 33 | `table.py` | **`table.py` drops a median that is not a number.** Its pattern does not match `nan`, so 83 lines print blank. Among them is the floored form's held note in the cabin apart, whose three finite sets give medians of +5.01, +5.60 and +5.16 dB. One reviewer. |
| 34 | 2 | **The correction's scope.** `cancellers.md` 5.5 and U's row say "Malik and Enzner" alone, which is right of the 2011 letter; only section 1's citation is wrong, and U's row is a record, not edited. One reviewer. |
| 35 | 2 | **Zhu et al.'s set-up, and their start.** Their filter is "N = 2048" taps, "L = 512" in "P = 4" partitions; the 512 taps are the far-end room's. Both they and Jung et al. start every block, the cross blocks too, at the identity ("Pi,j,p,q (k) = IM"), which in a bin is [[1, 1], [1, 1]], singular along the difference. "P initialized to the identity" misreads it, and the reset to 0 of section 4 is the draft's own choice. Two reviewers; the lead read Zhu et al.'s sentence. |
| 36 | 2 | **Citations.** Buchner and Spors: 42nd Asilomar Conference, October 2008, pp. 816 to 823, doi:10.1109/ACSSC.2008.5074523. The 2003 chapter is titled "Multichannel Frequency-Domain Adaptive Filtering with Application to Multichannel Acoustic Echo Cancellation", pp. 95 to 128, doi:10.1007/978-3-662-11028-7_4. Malik and Benesty: doi:10.1109/ICASSP.2013.6637717. The TASLP paper: doi:10.1109/TASL.2012.2196512. Benesty, Morgan and Sondhi: their title, pp. 156 to 165, doi:10.1109/89.661474. One reviewer, from the publishers' listings. |
| 37 | status | **U was chosen on 2026-12-12**, not on the 15th, which is V's date. One reviewer. |
| 38 | 8.1, 10 | **"The draft proposes"**, after J1, J2 and J5 decided it. One reviewer. |
| 39 | 7.2, 7.5 | **"A block's step" is "a hop's step"** by D64. One reviewer. |
| 40 | 4 | **The rescue's comparator stays diagonal, where `cancellers.md` 5.7's table has "the main core's configuration cloned".** It is a departure, and section 12 should list it. One reviewer. |
| 41 | 4 | **"The transient gate reads the error alone" is the NLMS core's gate.** The Kalman core has the transient floor (`canceller_design.h`). One reviewer. |
| 42 | 7.2 | **Buchner and Spors's conventions.** With G1 = I/2 the fast rise steps up to 2 mu along a direction, while the sketch's S has no 1/2 (G1 = I). "Each partition's S taken as the partitions' mean" is the sketch's choice; the paper's multidelay filter keeps each partition's block. And the matrix is block-diagonal only after a reordering (their "blockwise diagonal structure ... with diagonal sub-matrices"). One reviewer. |
| 43 | 3.2 | **Jung et al.'s process noise is not the draft's.** On each channel's block it is (1 - A^2) [H H^H + P_jj], with an overestimation of 1.5 and A = 0.998; "as Zhu et al. and Jung et al. have it" hides the P term and the factor. One reviewer. |
| 44 | 2, 3.2 | **The mapping to Zhu et al.'s form is not stated.** A reviewer matches the patch to their complex matrix form to 5.466e-15 over 2,000 bins under N = 2 psi_v, their D = psi + X P X^H / 2, a gain of P X^H / (2 D), and a downdate of x x^H / (4 D). They apply A to W, where MuTap and the draft do not, and the cross blocks start differently (35). Section 3 should say so. One reviewer. |
| 45 | 7.2 | **eps follows this hop's power, while the smoothed S follows three filter lengths.** So after a loud passage the smoothed form is lightly regularized, and after a pause heavily, which is why its bound is 5.376 at 1 % and not 8. One reviewer. |

## Notes

| | Where | Note |
|---|---|---|
| 46 | CAT-CANCELLER-051 | The requirement says each reference's discount "scales the gains of its own partitions alone", where `src/canceller.cpp` scales the downdate alone. It is the library's requirement, not the design's, recorded for the requirement's owner. |
| 47 | 4 | The feedback preset's novelty smoothing is 0, so no discount is computed there (`discount()` returns none). The least-of-discounts rule is exercised by the stereo far end's rows and the two far ends' alone. |
| 48 | 2 | Of the two Benesty and Morgan patents, Google lists Agere as US 7,310,425 B1's original assignee. Their text's forgetting factors are 1 - 1/(20 L) and lambda^L = 0.95. |
| 49 | 5.1, 9 | In `double` too, the coupled form identifies a noiseless alike sum less well than the diagonal form: *lead (`float`)*, -69.5 to -103.3 dB against -106.8 to -165.3 on the feedback preset, and -109.0 to -142.9 against -248.3 to -266.6 on the echo preset. At noise 1e-4 it does as well: -53.2 to -77.3 dB against -54.4 to -77.1. |

## What held

- **The equations.** 3.2's equations are Zhu et al.'s submatrix-diagonal form in MuTap's
  convention (44), and the patch computes them. A long-double recomputation over 600 hops, with
  the discount on and off, matches it expression by expression:
  - in `double`, W to 4e-13, P_rr to 6e-15, P_rs to 3e-15 and D to 5e-14;
  - at three references, W to 3.4e-12;
  - in `float`, W to 1.6e-4.

  In exact arithmetic D holds its floor, the downdate leaves P no less than (1 - nu / 2) P, and the
  step against the error is below 1 (0.5268 to 1.000000 measured).
- **The reductions.** At one reference, and at a reference silent since reset, a silent
  reference's discount is exactly 1. Section 9's order gives one reference's bits: 0 of 64,000
  frames differ in `float` and `double`, with the discount and the narrowband guard on and off,
  the silent reference first or second. The sketch's own order differs from the first hop
  (60,308 of 64,000), as 3.3 says. `kalman`'s and `nlms`'s kernels are unchanged behind their
  switches. 7.1's and 7.2's reductions check by hand.
- **The bound of 7.2.** It is at most mu times the rank for the instantaneous and floored forms
  (0.980, and 0.873 and 0.924, at eps 1 %), and mu Partitions times the rank for the smoothed
  form, attained as eps goes to 0 (8.000 and 16.000).
- **The patch.** It applies, and builds without a warning under g++ 13.3 at C++17 and 20 over
  twelve combinations of its switches, and under clang++ 18 at C++17 over six. Those builds
  instantiate the echo preset in `float` and `double` at two references, one, and two
  microphones, NLMS at one and two, and the feedback preset.
- **The numbers.** Every table of 5.1, 5.2, 5.3, 6, 7.3 and 7.4 reproduces cell by cell from the
  runs' outputs and the counts' records, and so does every other prose figure, but where findings
  26 to 31 qualify it. Reproduced too:
  - the stereo runs of all ten arms, identical;
  - the joint arm of the loop, to 111 identical lines, its covariance counts with it;
  - the counts on the M55 and the M4F, rebuilt with arm-none-eabi-gcc 13.2.1 under QEMU 8.2.2,
    to the last digit, twice on the M55;
  - the clamped arm, the joint arm's byte for byte;
  - one feed, and every gain held at 0, the same in every arm.
- **The sizes.** Section 6's state sizes; the workspace, 3,608 bytes, unchanged; the
  configuration, 84, 152, 112 and 308 bytes, unchanged. The strict upper triangle holds R (R -
  1) / 2 covariances per microphone, partition and bin, the edge bins real, and the shadows stay
  diagonal.
- **The record.** J1 to J8 are recorded as answered, and no choice of D66 is reopened. Also as
  said: the type's template order; D64's words, but for 39; the figures quoted from
  CAT-FEEDBACK-LOOP-018 to 021 and CAT-CANCELLER-053 to 055; the quotations of Zhu et al., Jung et
  al. and Buchner and Spors, word for word; the two Benesty and Morgan patents' status; and
  section 6's arithmetic.
- **The rest.** Fixed point is refused by the assertions that refuse every core at q31.
  `feedback_loop` and `howl_guard` depend on the core only through the design's assertion. The
  cost is O(Partitions (Hop + 1) R^2), with no heap, and subnormals are covered by flush-to-zero.

## Not checked

- **Compilers and targets.** MSVC, AppleClang and Hexagon for the patch; the Arm legs for
  anything but the counts.
- **Scenes not run.** The loop in `float`; the guard over the loop's rows with the coupled core
  (only `lead_reading`'s open-loop guarded preset); more references than two.
- **Remedies not tried.** Finding 9's LDL and factored forms; the clamp and the floor's cost; a
  discount other than the least.
- **Sources not read.** Malik and Enzner's letter, which no one reached; Buchner, Benesty and
  Kellermann's chapter and paper; Malik and Benesty's paper; the patents' claims beyond
  US 8,924,337's first.
- **Not re-run by the lead.** The reviewers' long-double recomputation and their rebuilt counts,
  and the minor findings, which the lead read against the files and the runs' outputs.

## What is the maintainer's

Each with the lead's recommendation. None is acted on in this change. Their numbers follow the
design's own questions, J1 to J8.

| | Choice | Recommended |
|---|---|---|
| J9 | **What keeps the coupled form finite in `float`** (9, 13, 22). (a) The clamp, and D held to its floor, on the audio path; the battery's `float` scenes of alike references and short paths on both presets as Limits (finite, the sum's misalignment stated), beside the count. (b) Each partition's term of D formed from its LDL factors, with the clamp. (c) A factored covariance, a Cholesky or UD factor per partition and bin. | (a): it kept every set of the lead's runs and the reviewer's finite, and costs one comparison per pair and one per bin. Neither part acts in 5.1's or 5.2's rows, where no covariance passed and D never fell to its floor, so their numbers stand. Section 9's "no clamp and no check" and 13's second stop are rewritten by it, and the count, which also counts what is not a number (22), stays the battery's. (b) and (c) are untried, (c) the larger change; one of them is sketched if (a)'s Limits fail on a leg. |
| J10 | **A guard over the coupled core** (1). (a) Refused: the guard's assertion stays `kalman`'s (CAT-CANCELLER-046 unchanged), and the card states that the coupled core's uncertainty reads high where its references are alike. (b) A' read from the observed part of P, a reading designed and measured for the coupled core. (c) Accepted, with a Limit stating that it never declares with alike references, and a stop. | (a): the coupled core's use is the echo side's stereo far end (J3), where no guard runs, and 5.1's loop rows were measured unguarded. (b) is a design of its own that no row waits for, and (c) ships a guard that stays unprotected. |
| J11 | **The discount's scalar** (10, 14). (a) The least, its reason corrected (the silent reference's identity), its cost on two far ends stated. (b) The mean of the references' discounts weighted by their powers in the bin, which keeps the identity too: sketched on 5.2's and 5.3's scenes in the revision, and taking the least's place if it holds every row at least as well. | (b): any scalar in [0, 1] keeps P positive semidefinite, so the rule is chosen by what it costs, and only the least was measured. The feedback preset computes no discount (47), so only the echo side's rows can move, in a run of about 3 min. |
| J12 | **The coupled core's spec** (15). (a) `kalman`'s: the spec, numbers and request of either Kalman core are `canceller_spec<S, Refs, Mics, kalman, ...>`'s, a trait mapping the core to the spec's, so the presets, the setters and the designer are `kalman`'s and one spec serves either core. (b) A specialization of its own: a copy of some 240 lines, with its setters (CAT-STAGE-015). | (a): the two cores differ in the state and the update alone (8.2), and a copy would drift. |
| J13 | **D66's words** (5). (a) The decision that accepts this design amends D66: three update rules, ten pull requests in CX's row, choice L's count and section 12's following, each changed in the pull request that lands the core, as D61's rows were. (b) The coupled core is a decision of its own, numbered when it lands, D66 unchanged. | (a): U placed the work within CX, and J5 in 12.6. |
| J14 | **Three references and more** (13, 17). (a) `coupled_kalman` takes two references at most (at one it is `kalman`), more refused with a message of its own and a compile-fail case, until a design measures them. (b) Any count, its gains gathered per bin, the clamp's bound argued at two alone. | (a): nothing at three was measured or counted, and the clamp of each pair does not keep P positive semidefinite there. |
| J15 | **The covariance where it is not used** (16). (a) Held in a base of the state chosen by the core, empty otherwise, so `kalman`'s and `nlms`'s states keep their bytes (an aggregate may have a base in C++17). (b) The library's convention, an array of one: 8 or 16 bytes more in every canceller's state. | (a): a third core then costs the other two nothing. |

The rest are corrections the design document owes without a choice:

- **Words of section 1 and the attribution:**
  - the guard's reading in section 4 and 8.4, by J10 (1);
  - the places that ask for `kalman`, and section 10's list (2, 18);
  - the loop's -6.00 cells and their mix-change counts (3);
  - 7.3's first bullet (4);
  - the glossary's rows and the draft's words (6);
  - the form attributed to Malik and Enzner's letter, read before the pull request, a stop if it
    cannot be reached (7), and the patent MuTap's note names (8).
- **The algebra:**
  - 3.2's, 5.4's, 9's and 13's words by J9, the lead's scene among the battery's (9);
  - the discount's reason (10);
  - the diagonal form "approximate" in both documents (11);
  - 7.3's comparison (12);
  - three references (13), and the divisions (17).
- **The record:**
  - 5.3's figures (14);
  - sections 12 and 13 (19, 20);
  - "all in `float`" (21);
  - the patch's count, its clamp, and the README (22 to 24);
  - the windows (25);
  - the figures of sections 1, 5.1, 6, 7.3 and J3 (26 to 32), and `table.py` (33);
  - the sources and their citations (34 to 36, 42 to 45);
  - the dates and words (37 to 39), and the comparator and the gate (40, 41);
  - and the notes (46 to 49).

## What this does to the plan

The pull request of section 10, 12.6's second part, cannot start from section 9 as written:

- J9 decides its arithmetic, and the battery's `float` scenes of finding 9 go into it;
- J10, J12, J14 and J15 decide its type, and J13 its words;
- Malik and Enzner's letter is read before it is written (7).

12.8 waits on it, as J3 has it. Section 7 and J8 stand, with findings 3, 4 and 12 correcting
their words. Nothing here touches 12.7 or V.
