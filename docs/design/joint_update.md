<!-- Copyright 2026 Timothy Place -->

# A coupled update across references: its design

**Status: decided on 2026-12-16.** It was drafted the same day over a
sketch, and the maintainer answered its questions the same day (section 11: J1 to J3, J5 and J6 as
recommended; J4, that the NLMS core's counterpart is designed within CX, his own choice over the
recommendation; J7, that it is designed in the draft before the audit; and J8, once it was measured,
as recommended: none of its forms is built in CX). It was audited the same day
(`docs/audits/2026-12-16-joint-update-design.md`, 49 findings, 12 major; the lead's checks are
`docs/sketches/cancellers/joint/audit/`, over the sketch as it was audited, kept there as
`joint_as_audited.patch`). The maintainer made that record's seven choices the same day, each as
recommended (J9 to J15), and the design and its sketch are revised by them and by every finding
(`docs/audits/2026-12-16-joint-update-design-response.md` says what was done for each). No question
is open, and the maintainer decided the design as revised the same day: by J5 it is built in 12.6's
second part (section 10), and by J13 it amends D70 (D66 until the dynamics' breakout took that number
on `main`, and D67 until storage the caller supplies took that one) when that pull request lands.

This is the design of a *coupled update*: a Kalman canceller's covariance coupled between its
references, so that each reference's gain takes the others into account; and of the NLMS core's
counterpart, which is not built. It is the joint update of the maintainer's U
(`docs/design/cancellers.md` section 14), (c), chosen on 2026-12-12 at 12.6's stop: the diagonal
form stands, 12.7 goes on, and a joint update across the references (O7) is designed within CX
before 12.8, whose stereo far end on the echo side (O6) follows its measurement. It is called
*coupled* here, as its core is (J2), since *joint* has two senses in the glossary already; the file
keeps U's word in its name. Where this document and `cancellers.md` disagree, `cancellers.md` is
right: it is CX's decision, D70, and this is a design within it, which by J13 amends D70 when it
lands. No header has changed.

It is written over the branch `AEC` at `8a4f4f9`, 12.7 and V's correction merged. Each number comes
from a throwaway sketch, `docs/sketches/cancellers/joint/`, whose section of
`docs/sketches/cancellers/README.md` gives every command in full; `table.py` there makes each of
this document's tables, and the figures derived from them, from what the sketch printed, so none is
typed in. In this document a name in parentheses is the run that prints the number beside it:

| Written | The run |
|---|---|
| (loop) | `run.sh build $W "diagonal coupled" loop` and `run.sh build $W full loop`: 7.7's rows in `double`, five seed sets; over the NLMS core `run.sh build $W "nlms nlms-own nlms-coupled" loop`, `"nlms-own-s nlms-coupled-s"` and `nlms-coupled-f` |
| (stereo) | `run.sh build $W "diagonal coupled coupled-mean bare full uncoupled uncoupled-least uncoupled-mean" stereo`: open loop on the echo preset in `float`; over the NLMS core `run.sh build $W "nlms nlms-own nlms-coupled nlms-own-s nlms-coupled-s nlms-coupled-f" stereo`, at its defaults |
| (alike) | `run.sh build $W "diagonal bare clamp floor coupled" alike`: two alike references open loop, six seed sets, in `float` and `double` (3.5) |
| (count) | `CMakeLists.txt`'s images under QEMU, `scripts/icount.py --report-only`, on the M55 and the M4F (`counts_m55.json`, `counts_m4f.json`) |
| (algebra), (reading), (diverged) | the audit's lead's checks, over the sketch as audited: `python3 docs/sketches/cancellers/joint/audit/lead_algebra.py`; `docs/sketches/cancellers/joint/audit/run.sh build $W lead_reading`, which prints the same over the revised patch (`run.sh build $W "diagonal coupled" audit/lead_reading`); `python3 docs/sketches/cancellers/joint/audit/lead_diverged.py` over the loop's outputs |

The sketch's *arms*: `diagonal` is the library as it is; `coupled` the update of section 3 with its
clamp and its floor (3.5) and the least discount (section 4), which is the design; `bare` the same
update with neither, as it was drafted and audited, and `clamp` and `floor` with one of them;
`coupled, mean` the coupled arm with the discounts' weighted mean (section 4); `full` the bare update
with its process noise coupled too (3.4); and three controls that write no covariance, the diagonal
form in the patch's order of arithmetic, each reference's variance downdated by its own discount
(`uncoupled`), by the least (`uncoupled, least`) or by the mean (`uncoupled, mean`). The NLMS core's
arms are section 7's. In this document the *diagonal form* is 5.5's, each partition's variance its
own, and the *coupled form* this one; the *coupled core* is `coupled_kalman`. The glossary gains
*coupled*, and its *core* names three (section 10).


## 1. What it is for

12.6 measured 7.7's rows: a feedback loop of two feeds, each a frequency shifter's output, against
one feed. Shifted alike, two feeds are one signal, and the diagonal form holds one feed's stable gain
on every material but the held note in mt5+mt9, two grains below it there (+15.92 dB against
+16.64), within CAT-FEEDBACK-LOOP-018's 1.5 dB. Shifted apart (+2 and -2 Hz), each path is
identified 0.5 to 2.65 dB less well than one feed's sum on speech and music, and the stable gain
falls 4.0 and 7.2 dB below one feed's on music and 1.1 and 7.2 on the held note in MuTap's two
rooms, while the shifts alone, the canceller held at 0, hold more than one shift does: the loss is
the canceller's. And open loop on the echo preset, one talker through two far-room paths (a stereo
far end) is not identified (-4.0 and -6.4 dB on speech), and when the talker moves the suppression
falls from 48 dB to 11 in the half second after it and comes back within 3 dB in 5 s
(CAT-CANCELLER-055).

The diagonal form is the update for references uncorrelated in each bin, and an approximation even
there: over finite data their covariance is not 0, and in one bin of two independent white
references the coupled form identifies the path 0.23 dB better (3.3). Two feeds of one bus, or a
stereo far end, are correlated, and where they are the diagonal form's gain for each reference
ignores what the other's error says about it. The question this design answers is whether coupling
them, as the multichannel Kalman literature does, recovers 12.6's loss, and what it does for a stereo
far end, with and without the decorrelator O6 names (Benesty, Morgan and Sondhi's half-wave
nonlinearity).

The answer, in short:

- **The loop** (5.1): the coupled form recovers part of the loss apart, and costs some of the gain
  alike.
- **A stereo far end with the decorrelator** (5.2): on speech it identifies the paths 3.4 to 18.6 dB
  better than the diagonal form does, the more as the nonlinearity's factor grows, and by 30 s holds
  6 to 19 dB more suppression; on white noise at a factor of 0.5 it identifies them 18.4 and 23.5 dB
  better and holds 22 dB more. In the diagonal form the decorrelator costs suppression. So the
  coupled form decides O6, and not the loop's rows.
- **In `float`** (3.5), with two alike references and paths shorter than the filter, the coupled
  form's covariance loses positive semidefiniteness and its residual stops being a number unless each
  covariance is held to its bound and the innovation's power to its floor, which by J9 the audio path
  does. With both, every set was finite.
- **A guard** (section 4): with alike references the coupled form's uncertainty reads high, so a howl
  guard over it would never declare. By J10 the coupled core refuses one.
- **The NLMS core** (section 7): no coupled normalizer the sketch ran holds every row. The inverse of
  each hop's cross-power diverges where the references are nearly alike; one smoothed after the
  multidelay filter diverges on speech in the loop; and one floored between them holds the least
  suppression of the three on a stereo far end, and diverged in two of five sets of one loop row. So
  none is built in CX (J8).


## 2. Sources

**The form.** The multichannel frequency-domain Kalman filter and its submatrix-diagonal
approximation, which section 3 is, are S. Malik and G. Enzner's: "Recursive Bayesian control of
multichannel acoustic echo cancellation", IEEE Signal Process. Lett. 18(11), 2011, pp. 619-622,
doi:10.1109/LSP.2011.2166385. Zhu et al. write "We adopt the approximation [14]", and Jung et al.
"Our approach is based on [20]", each citing that letter. It was not read: neither the draft nor the
audit reached it, and on 2026-12-16, before 12.6's second part, it could not be reached (IEEE Xplore
and Semantic Scholar refused it, and neither its authors' publication lists in Oldenburg and Bochum
nor the latter's page on the state-space FDAF, which cites it, offers a copy). That is section 13's
first stop, and by the maintainer's J16 section 3 stands on Zhu et al.'s account: their (21) is the
form's written source, and the letter is cited as its origin, as they cite it, and not read.

Read in full for this design:

- R. Zhu, F. Yang, Y. Li, S. Shang, "A partitioned-block frequency-domain adaptive Kalman filter for
  stereophonic acoustic echo cancellation", Interspeech 2021, pp. 1837-1841,
  doi:10.21437/Interspeech.2021-135. Its equations (7) to (21) are the multichannel PBFDKF in a
  state of all references' partitions: the full form, a covariance across every partition of every
  reference; the variationally diagonalized form (20), one "that ignores all the cross-channel
  terms", which is 5.5's diagonal form; and the submatrix-diagonal form (21), each partition's
  covariance coupled across the references and not across partitions. Its measurements (8 kHz, a
  filter of N = 2048 taps in P = 4 partitions of L = 512, A = 0.9999, with a shadow filter) find the
  submatrix-diagonal form's misalignment lower than the diagonal form's and its echo return loss
  enhancement slightly below it, and the full form "computationally inefficient and also has a poor
  convergence behavior". Every block of its covariance, the cross blocks too, starts at the identity
  ("Pi,j,p,q (k) = IM"), which in a bin is [[1, 1], [1, 1]], singular along the references'
  difference; this design's reset of the covariances to 0 (section 4) is its own. 3.2 maps its form
  to MuTap's convention.
- H. Buchner, S. Spors, "A general derivation of wave-domain adaptive filtering and application to
  acoustic echo cancellation", 42nd Asilomar Conference on Signals, Systems and Computers, October
  2008, pp. 816-823, doi:10.1109/ACSSC.2008.5074523. Its section 3 reviews Buchner, Benesty and
  Kellermann's generic multichannel FDAF (its eqs. 10 to 13, after their chapter "Multichannel
  Frequency-Domain Adaptive Filtering with Application to Multichannel Acoustic Echo Cancellation",
  in J. Benesty and Y. Huang (eds.), Adaptive Signal Processing, Springer, 2003, pp. 95-128,
  doi:10.1007/978-3-662-11028-7_4): recursive least squares in the frequency domain, S smoothed by a
  forgetting factor and the gain `(1 - lambda) S^-1 X^H`. With G1 = I/2 S has a "blockwise diagonal
  structure ... with diagonal sub-matrices", and after a reordering is inverted bin by bin (the
  extended multidelay filter); dropping the partitions' correlations leaves the multidelay filter.
  Section 7's coupled NLMS forms are written from it.

Read in part:

- M.-A. Jung, S. Elshamy, T. Fingscheidt, "An automotive wideband stereo acoustic echo canceler
  using frequency-domain adaptive filtering", EUSIPCO 2014, pp. 1452-1456: the stereo FDAF Kalman
  form after Malik and Enzner's letter, the cross-channel covariance blocks kept and, "following
  [20], only the intra-channel process noise covariance" (its eq. 7): on each channel's block
  `(1 - A^2) [H H^H + P_jj]`, overestimated by a factor of 1.5, with A = 0.998.

Known from their abstracts, not read:

- S. Malik, J. Benesty, "Variationally diagonalized multichannel state-space frequency-domain
  adaptive filtering for acoustic echo cancellation", ICASSP 2013, pp. 595-599,
  doi:10.1109/ICASSP.2013.6637717: the diagonal form, 5.5's.
- H. Buchner, J. Benesty, W. Kellermann, "Generalized multichannel frequency-domain adaptive
  filtering: efficient realization and application to hands-free speech communication", Signal
  Processing 85(3), 2005, pp. 549-570, doi:10.1016/j.sigpro.2004.07.029: the multichannel FDAF
  derived from recursive least squares, each bin normalized by the inverse of its references'
  cross-power matrix, the NLMS core's counterpart (section 7).

And for the decorrelator, as `cancellers.md` section 1 lists it: J. Benesty, D. R. Morgan, M. M.
Sondhi, "A better understanding and an improved solution to the specific problems of stereophonic
acoustic echo cancellation", IEEE Trans. Speech Audio Process. 6(2), 1998, pp. 156-165,
doi:10.1109/89.661474, its half-wave nonlinearity `x0 + a (x0 + |x0|) / 2` and
`x1 + a (x1 - |x1|) / 2`.

**Patents.** What they mean for catenae is O5's, which waits on counsel; this records what was read.

- US 8,924,337 B2 (S. Malik, G. Enzner and others, Nokia, priority 2011-05-09), "Recursive Bayesian
  controllers for non-linear acoustic echo cancellation and suppression systems", which MuTap's
  `THIRD_PARTY_NOTICES.md` (at `f26ec91`, unchanged since `c6ce7a7`) names as "the closest family,
  and lapsed". Its Google Patents page, read on 2026-12-16, gives its status as "Expired - Fee
  Related", with a legal event, "PATENT EXPIRED FOR FAILURE TO PAY MAINTENANCE FEES", of 2023-02-06;
  its claim 1 is a method for a handheld portable communication device with a radio receiver and
  transmitter. Its abstract and its other claims were not read.
- US 7,310,425 B1 and US 7,693,291 B2 (J. Benesty, D. R. Morgan, "Multi-channel frequency-domain
  adaptive filter method and apparatus", priority 1999-12-28; Google lists Agere as the first's
  original assignee) describe a multichannel echo canceller whose filters a frequency-domain
  recursive least-squares update estimates, their text's forgetting factors 1 - 1/(20 L) and
  lambda^L = 0.95. Their Google Patents pages, read on 2026-12-16, give their status as "Expired -
  Lifetime", anticipated to expire on 2019-12-28, and "Expired - Fee Related", expiring 2020-08-28.
  Their claims were not read in full.

**A correction to `cancellers.md`.** Its section 1 cites "the multichannel Kalman form MuTap's
prior-art note lists (S. Malik, G. Enzner, IEEE TASLP 20(7), 2012)". That paper, "State-space
frequency-domain adaptive filtering for nonlinear acoustic echo cancellation", TASLP 20(7), 2012,
pp. 2065-2079, doi:10.1109/TASL.2012.2196512, is the nonlinear (Hammerstein) form, one reference,
and MuTap's note lists it as single-channel prior art. The multichannel form is their letter. The
pull request of section 10 corrects section 1's citation. Its 5.5 and U's row say "Malik and Enzner"
alone, which is right of the letter, and U's row is a record, not edited.


## 3. The update

### 3.1 What is coupled

Per microphone, partition and bin, the R references' filter values `W_0 ... W_{R-1}` have an R by R
Hermitian covariance P. Its diagonal is 5.5's variances, as the library holds them; above it, each
two references' covariance `P_rs` (r < s), the one below it its conjugate. The partitions are not
coupled to each other, as in the submatrix-diagonal form, and the microphones are not: each
microphone's filter is its own, observed by its own error. At bins 0 and Hop every value is real, as
the library's are. By J14 the coupled core takes two references at most, so P is 2 by 2 and holds
one covariance a partition and bin; the equations are written for R.

### 3.2 The equations

In MuTap's convention, as the library's are (5.3): the estimate is `Y = sum over p, r of U_r W_r`,
the error `E` is the microphone's spectrum less it, A is the transition, `q = 1 - A^2`, and `nu` the
novelty discount (section 4). For each partition, and each bin within it:

- **Predict.** `P_rr = A^2 P_rr + q |W_r|^2`, the library's; `P_rs = A^2 P_rs`. The process noise
  is each reference's own, as Zhu et al. have it after the letter. Jung et al. keep it to each
  channel too, but its form on a channel's block is `(1 - A^2) [W W^H + P_jj]`, overestimated by 1.5;
  the form here is the library's.
- **The innovation's power.** `D = floor(noise, |E|^2) + sum over p of (sum over r of |U_r|^2 P_rr
  + sum over r < s of 2 Re(U_r P_rs conj(U_s)))`: the library's, with each covariance's term added.
  It is `U^T P conj(U)` summed over the partitions, so in exact arithmetic it does not fall below the
  floor.
- **The gain.** `x_r = sum over s of P_rs conj(U_s) = P_rr conj(U_r) + y_r`, where `y_r` is the
  sum of the covariances' terms, `P_rs conj(U_s)` for each other reference s (with
  `P_sr = conj(P_rs)`).
- **Correct.** `W_r = W_r + x_r E / D`.
- **Downdate.** For every r <= s, `P_rs = P_rs - (nu / 2) x_r conj(x_s) / D`. The 1/2 is the
  library's, Enzner and Vary's ratio of the hop to the segment.
- **Hold** (3.5). A covariance past `|P_rs|^2 <= P_rr P_ss` after its downdate is scaled to the
  bound, and a `D` below its floor is held at it.

With `y_r = 0` each line but the last is the library's.

Zhu et al.'s complex matrix form is the same update under N = 2 psi_v: their D is
`psi + X P X^H / 2`, their gain `P X^H / (2 D)` and their downdate `x x^H / (4 D)`, to which the
audit matched the sketch to 5.466e-15 over 2,000 bins (its finding 44). They apply A to the filter
too, where MuTap and the library do not, and their cross blocks start at the identity (section 2).

**Why P stays positive semidefinite.** One partition's term of `D` is `u^H P u` for the partition's
regressor u (its entries `conj(U_r)`), and its x is `P u`, so its downdate's `x x^H / D` is no
larger than `P u u^H P / (u^H P u)`, which is no larger than P. Any scalar `nu` in [0, 2] therefore
leaves `P - (nu / 2) x x^H / D` no less than `(1 - nu / 2) P`, and the prediction adds a diagonal
of its own: in exact arithmetic P stays positive semidefinite, and `D` no less than its floor. At two
references that is `|P_rs|^2 <= P_rr P_ss` with both variances at or above 0, which the clamp of 3.5
restores where rounding breaks it. At three it is not: every such inequality holding does not make P
positive semidefinite, which is one reason J14 refuses three.

### 3.3 What it reduces to

- **One reference.** There is no covariance, and the update is the library's.
- **A reference silent since reset.** Its spectra are 0, so its covariances are predicted from 0
  and downdated by 0: they stay 0, every `y_r` is 0, its discount is 1 (section 4), and the other
  reference's update is the one-reference update over it, as 5.5's is (CAT-CANCELLER-051). The
  sketch's arithmetic is mathematically that and not the same bits (it forms `x_r / D` where the
  library forms `P_rr / D` first). In section 9's order it is the same bits: the audit's lead found
  0 of 64,000 frames differing in `float` and `double`, with the discount and the narrowband guard
  on and off and the silent reference first or second, where the sketch's order differs from the
  first hop.
- **References uncorrelated in a bin.** The covariance does not stay 0: the downdate's
  `x_r conj(x_s) / D` is not 0 wherever both references are present, independent or not. In one bin
  of two independent white references, |rho| is 0.3326 after one update from a diagonal prior and at
  most 0.638 over 20,000 hops, and the misalignment over hops 50 to 5,000 is -30.60 dB in the coupled
  form and -30.37 in the diagonal form, over hops 5,000 to 20,000 -27.56 and -27.33 (algebra). So the
  diagonal form is an approximation there, within a few tenths of a dB, and not exact as
  `cancellers.md` 5.5 says; the pull request of section 10 corrects 5.5. Two far ends of their own
  (5.3) are such references.

### 3.4 What the sketch tried and dropped

- **The process noise coupled too** (`full`): `P_rs = A^2 P_rs + q W_r conj(W_s)`, the process noise
  `q W W^H`, of rank one along the filter. In the loop with the feeds apart it is below the coupled
  form on every material: speech falls to +17.72 dB in both rooms from the coupled form's +22.39 and
  +22.03, music to +13.05 and +12.33 from +17.72 and +15.92, the held note to +13.05 and +10.89 from
  +13.41 and +13.05; alike it stands within 1.8 dB of the coupled form either way (loop). Open loop
  the stereo far end diverges, its paths +1.8 and +2.4 dB at 30 s on speech and +8.4 and +9.8 on
  white noise, and the suppression falls to 35 and 18 dB by 30 s (stereo). It is not in the design,
  which keeps the literature's process noise.
- **Coupling across partitions**, the full form, was not tried: Zhu et al. found it costly and
  slower to converge, and its state is R Partitions by R Partitions per bin.

### 3.5 In `float`: the clamp and the floor

By the maintainer's J9 two holds run on the audio path. In exact arithmetic neither acts (3.2). In
`float` both are needed where two references are alike and their paths are shorter than the filter
(the audit's finding 9). There the late partitions' filters are near 0 and nothing observes the
references' difference, so each such partition's covariance stands near the product of its
variances, and rounding takes it past. The innovation's power, a sum whose covariance's term is
negative and nearly as large as the variances' terms, then falls to its floor or below, and the
residual stops being a number.

- **The clamp.** After each covariance's downdate, where `|P_rs|^2` passes `P_rr P_ss`, the
  covariance is scaled to the bound, by `sqrt(P_rr P_ss / |P_rs|^2)`: a comparison a covariance, and
  a square root and a division where it acts.
- **The floor.** After every term of `D` is summed, a `D` below its floor is held at it, the floor
  formed again as `src/canceller.cpp`'s `innovation_floor` forms it: the noise's power, or `|E|^2`
  where the transient floor raises it to that, plus the regularization. A comparison a bin.

Neither acts in 5.1's or 5.2's rows, where no covariance passed and no `D` fell below its floor
(5.4), and there the coupled arm prints the bare arm's numbers to the digit (stereo, loop). Where
they act (alike) is the scene of the audit's lead: open loop, both references the one source and the
microphone that source through two paths summed, over six seed sets. On the Kalman core's feedback
preset without prewhitening, at 48 kHz, hop 64 and 16 partitions, white noise goes through paths of
64 taps for 20 s, and through paths of 1,024, the filter's length; on the echo preset, at 16 kHz, hop
128 and eight partitions, the stereo driver's talker goes through paths of 128 taps for 30 s; each
with no near-end noise and with noise at 1e-4. How many of the six sets' residual was not finite:

| scene | precision | diagonal | bare | clamp | floor | coupled | the diagonal form's misalignment | the coupled form's |
|---|---|---|---|---|---|---|---|---|
| feedback, paths 64, noise 0 | float | 0 of 6 | 2 of 6 | 2 of 6 | 2 of 6 | 0 of 6 | -92.3 to -119.2 | -58.1 to -93.3 |
| feedback, paths 64, noise 0 | double | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | -106.8 to -165.3 | -69.5 to -103.3 |
| feedback, paths 64, noise 1e-4 | float | 0 of 6 | 1 of 6 | 1 of 6 | 1 of 6 | 0 of 6 | -54.4 to -77.1 | -54.1 to -77.4 |
| feedback, paths 64, noise 1e-4 | double | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | -54.4 to -77.1 | -53.2 to -77.3 |
| feedback, paths 1024, noise 0 | float | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | -117.3 to -118.9 | -117.7 to -119.3 |
| echo, paths 128, noise 0 | float | 0 of 6 | 3 of 6 | 3 of 6 | 4 of 6 | 0 of 6 | -99.9 to -118.8 | -67.5 to -116.6 |
| echo, paths 128, noise 0 | double | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | -248.3 to -266.6 | -109.0 to -142.9 |
| echo, paths 128, noise 1e-4 | float | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | -54.9 to -56.9 | -55.6 to -58.4 |
| echo, paths 128, noise 1e-4 | double | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | 0 of 6 | -54.9 to -56.9 | -54.7 to -57.8 |

The misalignment is the sum's, over the sets that stayed finite, the worst first. Without the holds
`float` lost two, one and three of six sets in the three scenes whose paths are shorter than the
filter and whose noise is 0 or 1e-4 on the feedback preset and 0 on the echo preset, the first at
1.00 s. Either hold alone lost as many: the floor alone lost four on the echo preset, and a fifth set
there stayed finite with the sum's misalignment at +54.2 dB. With both holds every set was finite
(alike). `double` lost none in any arm, and with paths of the filter's length no arm lost a set.

Where both held a set they acted rarely. Counted inside the update, before the holds:

- on the feedback preset, 35 and 50 covariances past their bound of 93,600,000, and 238 and 666
  innovations below their floor of 5,850,000;
- on the echo preset, 140 and 208 of 23,220,000 and 2,902,500 with no noise, and 0 and 3 with it
  (alike).

The holds do not give back the diagonal form's identification. With no noise the coupled form's sum
is identified to -58.1 dB at worst in `float` on the feedback preset and to -67.5 on the echo preset,
against the diagonal form's -92.3 and -99.9; in `double`, where neither hold acts, to -69.5 and
-109.0 against -106.8 and -248.3. A reading, not measured: alike, the coupled form steps the sum by
its smaller posterior (5.1), so in 20 or 30 s it converges less far. With noise at 1e-4 the two
forms stand within 1.5 dB of each other at either end of the span.

*In the library (12.6's second part), whose order is not the patch's, every set stays finite with 0
bins past their holds, and the coupled form's sum is identified further: -92.0 to -110.3 dB on the
feedback preset with no noise, -58.1 to -76.4 with it, -117.6 to -119.4 with paths of 1,024, and on
the echo preset -125.1 to -127.6 with no noise and -58.5 to -61.5 with it
(`./build/tests/catenae_tests_canceller --gtest_filter='canceller_coupled.AlikeReferencesInFloat'`;
CAT-CANCELLER-064). Over vDSP's transforms the first is -75.1 to -111.1 dB, the rounding's.*

The battery takes these scenes in `float`, on both presets, as Limits: every set finite and the
sum's misalignment stated, beside the counts of section 9. Two remedies the audit named were not
tried: each partition's term of `D` formed from its LDL factors, nonnegative by construction; and a
factored covariance, a Cholesky or UD factor per partition and bin (G. J. Bierman, *Factorization
Methods for Discrete Sequential Estimation*, 1977; M. Verhaegen, P. Van Dooren, IEEE Trans.
Automatic Control 31(10), 1986). One of them is sketched if a leg breaks these Limits (section 13).


## 4. The statistics, the shadows, the lift and the readings

- **The novelty discount.** Each reference's is its own (12.6) and scales the downdate of its own
  partitions. A covariance's downdate is shared between two references, so the coupled form scales
  the whole matrix's downdate in a bin by one scalar. Any scalar in [0, 2] keeps P positive
  semidefinite (3.2), so the scalar is chosen by what it costs, not by the property. Two rules were
  run:
  - **The least** of the references' discounts in the bin. A silent reference's discount is exactly
    1, its numerator 0 over the regularization, so at a silent reference the least is the other's
    and the update is the one-reference update (3.3). That identity is what the least buys.
  - **The mean weighted by the references' powers in the bin** (J11): each discount weighted by its
    denominator, the smoothed product of the reference's spectrum's magnitude this hop and the last.
    A reference of weight 0 takes no part, so at a silent reference the mean is the other's discount
    and keeps the identity too; with no reference heard it is 1.

  Two rules that give each entry its own scalar do not keep the property: each entry scaled by the
  square root of its two discounts' product left P not positive semidefinite in 10,854 of 200,000
  random draws, and each variance by its own discount with the covariance by the least in 26,768,
  where the least and the larger left none (algebra). At P = [[1, .99], [.99, 1]], U = (1, 0) and
  nu = (1, 0.1) the least leaves eigenvalues 0.010 and 1.891, the square root -0.138 and 1.589
  (algebra).

  By J11 the mean took the least's place only if it held every row at least as well. It does not
  (stereo). On a stereo far end it identifies each path 0.1 to 1.3 dB less well than the least: with
  the decorrelator at 0.5 on white noise, -44.7 and -48.3 dB against -46.0 and -49.5, with 1 dB less
  suppression over 10 to 15 s and by 30 s; and at 0.2 on speech it comes back 0.5 s later. On two far
  ends of their own it does better: with the discount alone and the held note first, -29.6 dB against
  the least's -28.3 and the diagonal form's -30.2; under the preset, -13.5 and -13.9 dB against -13.3
  and -13.7. So the least stays, and its cost on two far ends is stated in 5.3. The discount runs on
  the echo side alone: the feedback preset's novelty smoothing is 0, so it computes none, and the
  loop's rows do not read the rule.
- **The narrowband guard** reads the references' power summed bin by bin and holds every reference
  (12.6). It holds the whole update, so it needs no rule here.
- **The transient floor**, the Kalman core's (`canceller_design.h`: the innovation's floor raised to
  `|E|^2` where that passes `transient_floor` times the noise's power), reads the error alone and
  needs no rule; the floor of 3.5 is formed again from it.
- **The guard's reading** (J10). A microphone's uncertainty, and the howl guard's A', is the
  variances' sum over their sum at reset: the trace, which the covariances do not enter. Its
  definition does not change; its value does. With two alike references nothing observes the
  difference between their filters, so that direction's uncertainty is not downdated, and the trace
  stays near its value at reset. On the echo preset at 30 s, A' (reading):

  | references | diagonal | coupled |
  |---|---|---|
  | both one talker | -37.2 dB | -9.2 dB |
  | the second half the first | -35.5 | -9.3 |
  | two talkers | -34.2 | -33.5 |
  | a stereo far end | -36.5 | -34.1 |

  The suppression was the same in either form. On the feedback preset behind the speech cascade,
  with the guard at its preset, the diagonal form declared by 2.0 s at -30.4 dB, and the coupled form
  armed throughout, its A' rising to -18.2 dB, and ended unprotected (reading); the guard declares
  only below -23.842 dB (`howl_guard.h`). So by J10 the coupled core takes no guard: the guard's
  assertion stays `kalman`'s alone (CAT-CANCELLER-046 unchanged), and the card says why. The coupled
  core's use is the echo side's stereo far end (J3), where no guard runs, and 5.1's rows were
  measured without one. A reading from the observed part of P, which a guard over the coupled core
  would need, is a design of its own that no row waits for.
- **The shadow filters.** The rescue's comparator stays diagonal, as the guard's shadow does: each is
  a short filter whose residual's power is compared, not used. The comparator departs from
  `cancellers.md` 5.7's table, whose comparator is "the main core's configuration cloned": cloned, it
  would be a coupled shadow (section 12). No rescue fired in any stereo run of either form (stereo,
  "lifts 0"); the loop's preset runs no rescue (prewhitening refuses one, 12.3).
- **The lift** (`canceller_reinflate`) raises each variance to the prior where it is below it and
  leaves the covariances, which keeps P positive semidefinite (a diagonal added). The sketch does
  this. Clearing the covariances at a lift would keep it too; it was not tried, and no run lifted.
- **The reset** sets every covariance to 0: a priori the references' paths are independent. Zhu et
  al. and Jung et al. start each cross block at the identity (section 2); the reset to 0 is this
  design's own, and with it a reference silent since reset leaves the other's update the library's
  (3.3).


## 5. What it measured

### 5.1 Several feeds in the loop

7.7's rows as `tests/test_feedback_feeds.cpp` runs them (12.6): the feedback preset behind the speech
cascade at 48 kHz, hop 64 and 16 partitions, `double`, MuTap's two rooms, its three materials (the
held note is the battery's `voiced`), one feed at +2 Hz against two alike at +2 Hz and two apart at
+2 and -2 Hz, five seed sets, the median. The stable gain, adapting, in dB over the room's open limit
(loop); a gain moves in steps of 0.36 dB, the bisection's grain (`feeds_stable_gain_db`, 46 dB in
seven halvings):

| material | room | one feed | alike, diagonal | alike, coupled | apart, diagonal | apart, coupled |
|---|---|---|---|---|---|---|
| speech | cabin | +21.31 | +21.67 | +20.95 | +22.75 | +22.39 |
| speech | mt5+mt9 | +22.03 | +22.39 | +22.03 | +22.03 | +22.03 |
| music | cabin | +20.95 | +21.31 | +22.75 | +17.00 | +17.72 |
| music | mt5+mt9 | +22.03 | +22.39 | +20.95 | +14.84 | +15.92 |
| held note | cabin | +13.05 | +14.12 | +11.97 | +11.97 | +13.41 |
| held note | mt5+mt9 | +16.64 | +15.92 | +13.41 | +9.45 | +13.05 |

*In the library (12.6's second part) every median of the coupled form is these but four, which
moved with the order of the arithmetic: the held note apart +14.48 and +13.41, alike in the cabin
+10.89, and music alike in the cabin +22.03 (`./build-claims/tests/catenae_tests_feedback_claims
--gtest_filter='*Coupled*'`; CAT-FEEDBACK-LOOP-022). What follows reads the sketch's.*

One feed is the same in both arms (a canceller of one reference, 3.3), and so is every gain held at
0, where the canceller does not run (loop). So:

- **Apart**, the coupled form recovers 0.7 and 1.1 dB of music's 4.0 and 7.2, and 1.4 and 3.6 dB of
  the held note's 1.1 and 7.2: the held note in the cabin stands 0.4 dB above one feed, and in
  mt5+mt9 3.6 below it. Music stays 3.2 and 6.1 dB below one feed. On speech it moves a grain or
  none. The paths are identified as the diagonal form identifies them on speech and music (-5.54 to
  -8.53 dB, each within 0.12 dB of the diagonal form's, and 0.5 to 2.65 dB less well than one feed's
  sum); on the held note neither is identified, path 0 less badly in the coupled form (+0.72 and
  +1.74 dB against +2.82 and +2.61) and path 1 in the cabin (+2.49 against +4.25), but not in
  mt5+mt9 (+2.85 against +2.14).
- **Alike**, it holds less: the held note 2.2 and 2.5 dB below the diagonal form, 1.1 and 3.2 below
  one feed; music in mt5+mt9 1.4 below the diagonal form and 1.1 below one feed, and in the cabin 1.4
  above it; speech a grain or two below. It finds the sum a little better on speech and music
  (-10.38 and -11.14 dB on speech against -9.77 and -10.20), and a change of the monitor mix raises
  the feedback a little more (+2.99 and +4.13 dB going down against +2.34 and +3.47, +6.95 and +8.89
  going up against +6.46 and +7.81). The medians come back within 0.5 s; single sets take 0.70 s in
  the cabin and 1.20 s in mt5+mt9, as the diagonal form's do, and one feed's set in mt5+mt9 takes
  1.20 s too. No set howled.
- **The canceller's share.** Apart, the canceller adds 6.5 and 9.7 dB less than with one feed on
  music in the diagonal form and 5.7 and 8.6 in the coupled form; on the held note 3.6 and 9.3, and
  2.2 and 5.7. Most of the loss apart is not the diagonal approximation's.

The coupled arm, with its holds, prints the audited draft's numbers to the digit: neither hold acted
(5.4).

A reading, not measured: alike, the two references are one signal, and the coupled form's posterior
for their sum is the true one, smaller than the diagonal form's, which ignores the covariance; so the
coupled form takes smaller steps along the sum, and tracks a loop whose path moves with the shift
more slowly.

### 5.2 A stereo far end, open loop

`tests/test_canceller_references.cpp`'s scene (CAT-CANCELLER-055): the echo preset in `float` at
16 kHz, hop 128 and eight partitions, one talker through two far-room paths of 96 taps, moving at
15 s, the references as they are and through the half-wave nonlinearity at a factor a. Each path's
misalignment at 30 s, the suppression's least over 10 to 15 s, in the half second after the move and
over 25 to 30 s, and the time after the move to come back within 3 dB of the first (stereo). The
windows are the test's, 62 hops of 0.496 s each: "10 to 15 s" is 9.92 to 14.88 s, "after the move"
14.88 to 15.38 s and "25 to 30 s" 24.80 to 29.76 s, and "back" counts windows as half seconds, a time
of (i + 1) 0.496 - 0.12 s printed as (i + 1) 0.5 (5.0 is 4.84).

| far end | form | paths at 30 s, dB | 10 to 15 s | after the move | back, s | 25 to 30 s |
|---|---|---|---|---|---|---|
| speech | diagonal | -4.0, -6.4 | 48 | 11 | 5.0 | 50 |
| speech | coupled | -4.6, -7.2 | 48 | 13 | 3.5 | 51 |
| white noise | diagonal | -3.2, -5.1 | 56 | 9 | 9.0 | 55 |
| white noise | coupled | -3.9, -6.1 | 55 | 10 | 5.0 | 60 |
| speech, a = 0.1 | diagonal | -9.7, -11.3 | 40 | 12 | 3.0 | 39 |
| speech, a = 0.1 | coupled | -13.1, -16.1 | 41 | 15 | 2.0 | 45 |
| speech, a = 0.2 | diagonal | -13.5, -13.6 | 37 | 12 | 2.5 | 37 |
| speech, a = 0.2 | coupled | -20.9, -23.2 | 40 | 17 | 1.5 | 47 |
| speech, a = 0.3 | diagonal | -15.8, -15.6 | 35 | 13 | 2.5 | 35 |
| speech, a = 0.3 | coupled | -27.1, -29.4 | 41 | 21 | 1.5 | 50 |
| speech, a = 0.5 | diagonal | -19.2, -18.9 | 34 | 14 | 2.0 | 35 |
| speech, a = 0.5 | coupled | -34.5, -37.5 | 44 | 27 | 1.5 | 54 |
| white noise, a = 0.5 | diagonal | -27.6, -26.0 | 32 | 23 | 1.5 | 40 |
| white noise, a = 0.5 | coupled | -46.0, -49.5 | 51 | 43 | 1.5 | 62 |

The diagonal rows without the nonlinearity are CAT-CANCELLER-055's. So:

- **Without a decorrelator** the coupled form identifies the paths little better (0.6 to 1.0 dB)
  and comes back sooner after the move (3.5 s against 5.0 on speech, 5.0 against 9.0 on white
  noise).
- **With it**, the diagonal form identifies the paths better as a grows (-19.2 and -18.9 dB at 0.5)
  but holds less suppression than without it, on speech 34 to 40 dB in either window against 48 and
  50, the less as a grows. The coupled form identifies them better again, by 3.4 and 4.8 dB at 0.1
  and 15.3 and 18.6 at 0.5 (-34.5 and -37.5), and on speech by 30 s holds 45 to 54 dB, 6 to 19 more
  than the diagonal form; at 0.3 and 0.5 that is within a dB of what it holds without a decorrelator
  or above it. Over 10 to 15 s it holds 40 to 44 dB on speech, below its 48 without one. After the
  move it keeps 21 and 27 dB of suppression on speech at 0.3 and 0.5, against 13 and 14 in the
  diagonal form, the identified paths not depending on the far-end room. On white noise at 0.5 it
  identifies the paths to -46.0 and -49.5 dB and holds 51 dB over 10 to 15 s and 62 by 30 s.

A stereo far end with Benesty, Morgan and Sondhi's decorrelator therefore wants the coupled form: in
the diagonal form the decorrelator costs suppression it does not give back by 30 s. How much a is
audible is 12.8's measurement (O6), not this sketch's. J3's figures, 47 to 54 dB at a of 0.2 to 0.5
with the paths at -21 to -38 dB, are speech's by 30 s.

### 5.3 Two far ends of their own

The battery's two talkers on the two references, a held note and speech, in either order,
independent (stereo). The speech path's misalignment at 30 s, in dB, under the preset, with the
discount alone and with neither statistic:

| statistics, first reference | diagonal | coupled | coupled, mean | uncoupled | uncoupled, least | uncoupled, mean |
|---|---|---|---|---|---|---|
| the preset, the held note | -13.1 | -13.3 | -13.5 | -13.1 | -13.3 | -13.5 |
| the preset, speech | -13.4 | -13.7 | -13.9 | -13.4 | -13.5 | -13.8 |
| the discount alone, the held note | -30.2 | -28.3 | -29.6 | -29.7 | -30.3 | -29.7 |
| the discount alone, speech | -30.8 | -31.6 | -31.7 | -30.8 | -31.5 | -31.6 |
| neither, the held note | -30.8 | -30.5 | -30.5 | -30.8 | -30.8 | -30.8 |
| neither, speech | -33.0 | -33.2 | -33.2 | -33.0 | -33.0 | -33.0 |

The suppression by 30 s stands within 2 dB of the diagonal form's in every row and arm (stereo).
So:

- **Under the preset** the narrowband guard holds the update in all but 124 of the 3,750 hops (the
  coupled arm tested 127,968 covariances, 124 hops of 1,032), and every arm stands within 0.5 dB of
  the diagonal form.
- **The order of arithmetic** moves one row alone: `uncoupled`, the diagonal form's update in the
  patch's order, prints the diagonal form's numbers in every row but the discount alone with the
  held note first, -29.7 dB against -30.2. Half a dB there is the floor that order sets.
- **With the discount alone**, the coupled form stands 1.9 dB below the diagonal form with the held
  note first (-28.3 against -30.2) and 0.8 above it with speech first (-31.6 against -30.8). At 30 s
  the first is the coupling's: the least discount without it holds -30.3. At 15 s it is the
  discount's: the least alone prints the coupled form's -26.6 and -27.1 dB there, against the
  diagonal form's -28.5 and -28.4.
- **With neither statistic** the coupled form stands within 0.3 dB of the diagonal form in either
  order.

So where the references are independent the coupled form costs nothing with neither statistic, and
with the discount on up to 1.9 dB in one order and none in the other.

*In the library (12.6's second part) the rows are the same to the digit but one: with the discount
alone and the held note first the coupled core's speech path ends at -30.1 dB, 0.1 from the diagonal
form's -30.2, where the sketch's order left -28.3 (`./build/tests/catenae_tests_canceller
--gtest_filter='canceller_coupled.TwoFarEnds'`). Half a dB in that row is the order's, as
`uncoupled` showed.*

### 5.4 Numerics

In 5.1's and 5.2's runs neither hold acted. Open loop in `float`, 0 of 42,825,936 covariances passed
their bound and 0 of 5,353,242 innovations fell below their floor, in each coupled arm (stereo); in
the loop in `double`, 0 of 2,083,388,320 covariances passed and 0 of 130,211,770 innovations fell
(loop). The count counts a covariance not a number, or beside a variance below 0, as past its
bound (section 9). Where two references are alike and their paths short, `float` needs both holds
and `double` neither (3.5).

The coupled form adds one division a partition and bin: each reference's gain is `P_rr / D`, as the
library forms it, and the covariance's terms take `1 / D`, so R + 1 divisions a partition and bin
where the library has R.


## 6. What it costs

**Memory.** Each microphone holds `R (R - 1) / 2 * Partitions * (Hop + 1)` complex values more: one
covariance a partition and bin at two references. In bytes, the state at two references, by `sizeof`
(stereo):

| preset | `float`, diagonal | `float`, coupled | `double`, diagonal | `double`, coupled |
|---|---|---|---|---|
| echo, hop 128, 8 partitions | 55,320 | 63,576 | 110,576 | 127,088 |
| feedback, hop 64, 16 partitions | 71,576 | 79,896 | 143,088 | 159,728 |

8,256 and 8,320 bytes more in `float`, 16,512 and 16,640 in `double` (stereo): half of what the
filter itself holds at two references. By J15 the covariances are held in a base of the state that
the core chooses, empty for `kalman`, for `nlms` and for `coupled_kalman` at one reference, so a
third core costs the other two nothing. The sketch's states at one reference hold 8 bytes more in
`float` and 16 in `double`, the patch's array of one, which the design does not have. The workspace
does not change (3,608, 6,628, 7,216 and 13,256 bytes; stereo), nor the design, a configuration,
nor its 512 bytes.

**Instructions.** One microphone in `float`, the mean over 400 hops of independent noises on the
references, the coupled form with its clamp and its floor (count):

| key | preset | one reference | two, diagonal | two, coupled | the coupled form's more | a partition and bin | the holds a hop |
|---|---|---|---|---|---|---|---|
| M55 | echo, 16 kHz, hop 128 | 314,756 | 585,264 | 692,309 | 107,045 (+18.3 %) | 103.7 | 10,100 |
| M55 | feedback behind the speech cascade, 48 kHz, hop 64 | 3,169,881 | 3,377,779 | 3,480,837 | 103,058 (+3.1 %) | 99.1 | 12,700 |
| M4F | echo, 16 kHz, hop 128 | 380,959 | 705,626 | 814,212 | 108,586 (+15.4 %) | 105.2 | 9,536 |
| M4F | feedback behind the speech cascade, 48 kHz, hop 64 | 3,587,255 | 3,857,830 | 3,953,089 | 95,259 (+2.5 %) | 91.6 | 11,801 |

About 92 to 105 instructions a partition and bin for the covariance, the sketch's code and not the
library's (its loops stride over partitions and gather each bin's references; section 9). The holds
are 9,536 to 12,700 of them a hop: the coupled form as audited, without its holds, is counted in
`audit/counts_<key>_as_audited.json`, which `table.py` reads beside the revised counts, and the
output's checksums are the same with and without them. At the echo preset the coupled form at two
references is 86.5 million instructions a second of audio on the M55 against the diagonal form's
73.2; at the feedback preset, 2,610.6 million against 2,533.3.
More references than two were not counted, and are refused (J14).


## 7. The NLMS core's counterpart

By the maintainer's J4 and J7 (section 11) the NLMS core's counterpart is designed here, sketched
and measured before the audit, so that one audit read both coupled cores. The sketch's arms over the
NLMS core: `nlms` is the library as it is; `coupled` and `own` the two normalizers of 7.2, each
smoothed as the library's power is; `coupled, smoothed` and `own, smoothed` the same over three
filter lengths with a third of the step; and `coupled, floored` the smoothed matrix with each hop's
own added (7.2). The code for two references runs at two references alone, so at one reference, and
with one feed in the loop, every arm is the library. In this section `library` is the arm `nlms`.

### 7.1 The library's normalizer

`nlms` (`cancellers.md` 5.3 and 5.5, MuTap's `fdaf`) steps every reference's partitions by one
factor in each bin: `W_rp = W_rp + mu conj(U_rp) E / (Pi + eps)`, where `Pi` is the regressor power
summed over the references and the partitions, `sum over r, p of |U_rp|^2`, smoothed by
`power_smoothing` (0 in both presets, so the power of this hop), `eps = regularization +
relative_regularization * Pi's mean over the bins`, and `mu` is 0.5. Over several references `Pi`
is the trace of each bin's cross-power matrix, `S_rs = sum over p of conj(U_rp) U_sp`. Like the
diagonal Kalman form, it is the one-reference form where one reference is silent and otherwise
ignores the references' correlation. For two references alike it steps their common direction as one
reference's form does; for two uncorrelated references of equal power it steps each by half of what
it would alone.

### 7.2 The update

Buchner, Benesty and Kellermann's generic multichannel FDAF, as Buchner and Spors review it (their
eqs. 10 to 13), is recursive least squares in the frequency domain: `S(m) = lambda S(m - 1) + (1 -
lambda) X^H(m) G1 X(m)`, the gain `K(m) = (1 - lambda) S^-1(m) X^H(m)`, and the filter `H(m) = H(m -
1) + G3 K(m) E(m)`, with a step mu in their Fig. 3. With G1 = I/2, which "provides a very good
approximation for sufficiently large N", S has a blockwise diagonal structure with diagonal
sub-matrices and, reordered, is inverted bin by bin over the references' and the partitions'
cross-powers (the extended multidelay filter); dropping the partitions' correlations leaves the
multidelay filter, an R by R matrix for each partition and bin. The sketch takes two forms of it and
a third of its own, at two references, in MuTap's convention as the library's spectra are (the edge
bins real), each with the library's `eps` on S's diagonal and its constraint. Its S has no 1/2 (G1 =
I, where the paper's is I/2, with which a fast rise steps up to 2 mu along a direction), and its
smoothed S is the partitions' mean, one matrix serving every partition, which is the sketch's choice:
the paper's multidelay filter keeps each partition's own.

- **Instantaneous** (`coupled`): S summed over the partitions as above and smoothed by
  `power_smoothing`, so with the presets this hop's alone, and `W_rp = W_rp + mu sum over s of
  M_rs conj(U_sp) E`, where `M = (S + eps I)^-1`: the library's normalizer with its trace replaced by
  the matrix. At two references `M = [[S_11 + eps, -S_01], [-conj(S_01), S_00 + eps]] / det`, with
  `det = G + eps (S_00 + S_11) + eps^2` and G the Gram determinant `S_00 S_11 - |S_01|^2`, held at 0
  or above.
- **Smoothed** (`coupled, smoothed`): eqs. 10 and 11 under the multidelay filter's approximation,
  each partition's S taken as the partitions' mean, smoothed with `lambda = 1 - 1 / (3 Partitions)`,
  three filter lengths, and so stepped by `mu (1 - lambda) Partitions = mu / 3` against the sum. The
  three filter lengths are the sketch's choice, not the paper's, and no other was run. Its `eps`
  follows this hop's power while its S follows three filter lengths, so after a loud passage it is
  lightly regularized and after a pause heavily.
- **Floored** (`coupled, floored`): the smoothed form's matrix, three times the smoothed S, with this
  hop's S added, at the whole step: `M = (3 S_smoothed + S + eps I)^-1`. It is the sketch's own and
  not the paper's, tried after the smoothed form diverged in the loop (7.3), to restore the bound on
  the step against the error that the multidelay filter's approximation loses (below).
- **Each reference's own power** (`own`, `own, smoothed`): S's off-diagonal dropped, each reference
  normalized by its own power, a control that tells the coupling from the change of the trace.

**What it reduces to.** At a silent reference `S_11` and `S_01` are 0, `M_00` is `1 / (S_00 + eps)`,
and the instantaneous form's step on the other reference is the library's, mathematically and not
the same bits (the sketch forms `(S_11 + eps) / det`). The smoothed forms at a silent reference are
a one-reference form of their own, and not the library's. Where S is diagonal, two references of
equal power uncorrelated in the bin, the coupled forms step each as it would alone, the
instantaneous form twice the library's step. For two alike the gradient lies along their common
direction, an eigenvector of S, and the instantaneous form steps it as the library does. For two
nearly alike, as a stereo far end is in each bin and two feeds shifted 4 Hz apart are over a hop, S
is nearly singular, and what of the gradient lies along its weaker eigenvector is stepped by
`mu / (lambda_min + eps)`, where `lambda_min` is that eigenvector's value: up to `mu / eps`.

**The bound.** In a bin, the library's step against the error is `mu Pi / (Pi + eps)`, never more
than mu, and the instantaneous form's `mu tr(M S)`, never more than mu times the rank of S, two at
most. In eqs. 10 and 11 the current hop enters S with the weight `1 - lambda`, and with S over every
partition's cross-powers (the extended multidelay filter) a hop's step is at most mu. The
multidelay filter's approximation drops the partitions' correlations, and one smoothed S, no less
than `1 - lambda` times this hop's, then serves every partition: a hop whose power rises fast is
stepped by up to `mu (1 - lambda) Partitions / (1 - lambda)` times the rank, Partitions times the
instantaneous form's bound, eight times at the echo preset and sixteen at the feedback preset (the
audit's lead attained 8.000 and 16.000 as eps goes to 0; at eps 1 % of the trace, following this
hop's power, 5.376 at the echo preset). A speech onset after a pause, which the smoothed power has
forgotten, is such a hop. The floored form's matrix is no less than this hop's, so its step against
the error is bounded as the instantaneous form's is; along the weaker eigenvector it is not (7.3).

### 7.3 What it measured

**A stereo far end, open loop.** 5.2's scene on the NLMS core's defaults (`canceller_spec<float, 2, 1,
nlms>::defaults(16000)`), the same columns and windows (stereo):

| far end | form | paths at 30 s, dB | 10 to 15 s | after the move | back, s | 25 to 30 s |
|---|---|---|---|---|---|---|
| speech | library | -4.1, -6.5 | 48 | 12 | 6.5 | 48 |
| speech | coupled | +0.9, +1.4 | 45 | 3 | 7.5 | 43 |
| speech | coupled, smoothed | -3.3, -5.6 | 38 | 8 | 4.0 | 43 |
| speech | coupled, floored | -0.3, -1.2 | 35 | 0 | 5.0 | 38 |
| white noise | library | -4.0, -6.2 | 53 | 11 | 9.0 | 51 |
| white noise | coupled | -0.1, -0.3 | 52 | 7 | 12.0 | 47 |
| white noise | coupled, smoothed | -4.6, -8.2 | 46 | 10 | 7.0 | 48 |
| white noise | coupled, floored | -1.5, -3.7 | 38 | 4 | 6.5 | 38 |
| speech, a = 0.1 | library | -6.6, -8.8 | 37 | 12 | 2.0 | 37 |
| speech, a = 0.1 | coupled | -4.5, -5.8 | 35 | 5 | 2.5 | 38 |
| speech, a = 0.1 | coupled, smoothed | -6.2, -9.3 | 33 | 9 | 2.5 | 39 |
| speech, a = 0.1 | coupled, floored | -3.4, -5.6 | 31 | 1 | 4.0 | 34 |
| speech, a = 0.2 | library | -9.1, -10.8 | 34 | 12 | 1.5 | 33 |
| speech, a = 0.2 | coupled | -10.8, -11.8 | 34 | 9 | 2.0 | 39 |
| speech, a = 0.2 | coupled, smoothed | -10.4, -15.0 | 31 | 11 | 2.5 | 39 |
| speech, a = 0.2 | coupled, floored | -7.1, -10.0 | 30 | 3 | 4.0 | 36 |
| speech, a = 0.3 | library | -10.8, -11.9 | 33 | 13 | 1.5 | 31 |
| speech, a = 0.3 | coupled | -18.1, -19.0 | 35 | 13 | 1.5 | 43 |
| speech, a = 0.3 | coupled, smoothed | -14.1, -20.0 | 30 | 13 | 2.0 | 41 |
| speech, a = 0.3 | coupled, floored | -10.7, -13.5 | 29 | 5 | 3.5 | 37 |
| speech, a = 0.5 | library | -13.4, -13.6 | 31 | 13 | 1.5 | 29 |
| speech, a = 0.5 | coupled | -33.8, -35.7 | 38 | 22 | 1.5 | 54 |
| speech, a = 0.5 | coupled, smoothed | -20.5, -28.0 | 31 | 18 | 1.5 | 45 |
| speech, a = 0.5 | coupled, floored | -17.3, -20.1 | 30 | 9 | 3.0 | 40 |
| white noise, a = 0.5 | library | -14.1, -14.1 | 24 | 15 | 1.0 | 29 |
| white noise, a = 0.5 | coupled | -69.8, -73.8 | 51 | 51 | 0.5 | 83 |
| white noise, a = 0.5 | coupled, smoothed | -37.9, -49.7 | 35 | 30 | 1.0 | 56 |
| white noise, a = 0.5 | coupled, floored | -34.9, -43.7 | 32 | 25 | 1.5 | 52 |

- **Without a decorrelator** the instantaneous and floored forms do not identify the paths as the
  library does: the instantaneous form's are above 0 dB on speech at 30 s, and the floored form's
  -0.3 and -1.2 dB. The smoothed form identifies them about as the library does, -3.3 and -5.6 dB on
  speech against -4.1 and -6.5 and -4.6 and -8.2 on white noise against -4.0 and -6.2. Each coupled
  form holds less suppression over 10 to 15 s: on speech 45, 38 and 35 dB against the library's 48,
  on white noise 52, 46 and 38 against 53.
- **With it**, the instantaneous form identifies the paths better as a grows, below the library at
  0.1 and above it from 0.2: at 0.5 to -33.8 and -35.7 dB on speech and -69.8 and -73.8 on white
  noise, holding 54 and 83 dB by 30 s against the library's 29: on speech within 1.8 dB of the Kalman
  coupled form's paths and its 54 dB, on white noise past them (5.2: -34.5 and -37.5 dB, 54; -46.0
  and -49.5, 62). The smoothed form identifies them better than the library from 0.2 (-20.5 and
  -28.0 dB at 0.5) and by 30 s holds 39 to 45 dB on speech against 29 to 37, but over 10 to 15 s 3 to
  4 dB less than the library at 0.1 to 0.3, and as much at 0.5. The floored form stands below the
  smoothed form in every row of the table but one, white noise without a decorrelator, where it
  comes back sooner, 6.5 s against 7.0.
- **Each reference's own power** (stereo, the arms `own` and `own, smoothed`): the instantaneous one
  within 2 dB of the library on speech with or without a decorrelator, and on white noise without
  one losing the paths (-0.4 and -2.7 dB) and its suppression after the move (33 dB by 30 s, never
  back within 3 dB); the smoothed one below the library in every row of the scene. What the coupled
  forms gain with a decorrelator is the coupling's, not a reference's own normalization's.

**Two far ends of their own** (stereo): the speech path, with the held note on the other reference,
is identified to -13.5 and -14.2 dB by the instantaneous form, the speech second or first, -14.1
and -14.5 by the floored form, and -8.5 and -8.7 by the smoothed form, against the library's -10.6
in both, and the suppression by 30 s is 41 and 37, 42 and 37, and 38 and 33 dB against 37 and 32.
Where S is diagonal the coupled forms step each reference as it would alone (7.2), and the smoothed
form a third as far as the instantaneous one. Here the floored form holds the most of the three.

**Several feeds in the loop** (loop): 5.1's rows on the NLMS core's feedback preset behind the speech
cascade (its `feedback(48000, 64)`, 16 partitions, in `double`), the stable gain adapting in dB over
the room's open limit, the median of five seed sets. One feed is the library in every arm, and so is
every gain held at 0 (loop). A cell "diverged (n of 5)" is a median at the bisection's floor,
-6.00 dB, with the number of its sets there. `feeds_run` drives the loop for 20 s at the open limit
less 3 dB, reads the misalignment, and only then bisects, and `feeds_stable_gain_db` returns its
lowest gain at once where the loop howls there. So such a set is a filter that diverged while
converging, 3 dB below the open limit, and not a stable gain: of the 810 sets, the 101 at -6.00 dB
had each a filter not a number, and none at another gain had (diverged). A change of the monitor mix
is measured on the same loop, so where the median diverged it is not given.

| material | room | one feed | two feeds | library | own | coupled | own, smoothed | coupled, smoothed | coupled, floored |
|---|---|---|---|---|---|---|---|---|---|
| speech | cabin | +16.28 | alike | +16.28 | +15.56 | +16.28 | diverged (5 of 5) | diverged (5 of 5) | +20.23 |
| speech | cabin | +16.28 | apart | +13.41 | +13.05 | diverged (5 of 5) | diverged (5 of 5) | diverged (5 of 5) | +12.69 |
| speech | mt5+mt9 | +15.92 | alike | +15.92 | +15.92 | +15.92 | diverged (5 of 5) | diverged (5 of 5) | +20.23 |
| speech | mt5+mt9 | +15.92 | apart | +13.41 | +12.69 | diverged (5 of 5) | diverged (5 of 5) | diverged (5 of 5) | +12.33 |
| music | cabin | +14.12 | alike | +12.69 | +12.69 | +15.20 | +9.09 | +17.00 | +18.08 |
| music | cabin | +14.12 | apart | +6.58 | +5.86 | diverged (5 of 5) | +9.45 | +13.41 | +13.05 |
| music | mt5+mt9 | +13.05 | alike | +14.84 | +14.48 | +14.48 | diverged (4 of 5) | +19.16 | +18.08 |
| music | mt5+mt9 | +13.05 | apart | +6.22 | +5.86 | diverged (5 of 5) | diverged (5 of 5) | +13.41 | +11.25 |
| held note | cabin | +10.89 | alike | +8.38 | +10.17 | +10.17 | diverged (5 of 5) | +11.25 | +11.25 |
| held note | cabin | +10.89 | apart | +6.22 | +5.50 | diverged (5 of 5) | diverged (5 of 5) | +9.09 | +4.78 |
| held note | mt5+mt9 | +10.17 | alike | +9.81 | +12.33 | +9.45 | diverged (5 of 5) | +11.25 | +8.73 |
| held note | mt5+mt9 | +10.17 | apart | +6.58 | +5.50 | diverged (5 of 5) | diverged (5 of 5) | +9.45 | +6.58 |

- **The instantaneous form** holds the library's gains alike within a grain, equal on speech, and
  above them on music and the held note in the cabin (+15.20 dB against +12.69, +10.17 against
  +8.38). Apart it diverged in every row and every set: two feeds 4 Hz apart are nearly alike over a
  hop (7.2).
- **The smoothed form** recovers apart what the library loses on music and the held note: +13.41 dB
  on music in both rooms, 0.7 dB below one feed in the cabin and 0.4 above it in mt5+mt9, where the
  library stands 7.5 and 6.8 below; the held note +9.09 and +9.45 against one feed's +10.89 and +10.17
  and the library's +6.22 and +6.58. Alike it stands 2.9 and 6.1 dB above one feed on music and 0.4
  and 1.1 above on the held note. On speech it diverged in all four rows of two feeds, alike and
  apart, in every set. Each reference's own smoothed power diverged on speech too, and in 6 of the 8
  rows of music and the held note: the smoothing diverges, not the coupling, as the bound of 7.2
  says a speech onset can make it.
- **The floored form** holds every row but one. Alike it stands 4.0 and 4.3 dB above one feed on
  speech, 4.0 and 5.0 on music, and on the held note 0.4 above in the cabin and 1.4 below in mt5+mt9.
  Apart it stands 0.7 and 1.1 dB below the library on speech, recovers music to 1.1 and 1.8 below one
  feed, and holds the held note at the library's +6.58 in mt5+mt9 and 1.4 below it in the cabin,
  where 2 of its 5 sets diverged. A change of the monitor mix raises the feedback more than in the
  library, up to +8.64 dB against +2.87; the medians come back within 0.4 s, one set in 0.50 s, and
  no set howled.
- **Each reference's own power**, instantaneous, stands 0.4 to 1.1 dB below the library apart; alike
  it holds the held note higher (+10.17 and +12.33 dB against +8.38 and +9.81), and a change of the
  monitor mix up raises the feedback by +8.74 and +11.51 dB against +1.51 and +2.87: the common
  direction is stepped twice (7.1).

**Against the Kalman coupled form.** Two measures tell the forms apart. The step against the error in
a bin (the Kalman form's `sum over p of U^T P conj(U) / D`, the NLMS forms' `mu tr(M S)`) is below 1
in the Kalman form by construction, `D` holding that sum and the noise floor; it is at most mu times
the rank in the instantaneous and floored forms, and up to Partitions times that in the smoothed form
(7.2). The step along S's weaker eigenvector, where two references nearly alike differ, is
`mu / (lambda_min + eps)` in the instantaneous form, bounded by eps alone, and the floored form
shares it: at rest its matrix is about 4 S, so it steps `mu / (4 lambda_min + eps)` there. Over the
library's step along that direction, at eps 1 % of the trace (algebra):

| rho | instantaneous | smoothed | floored |
|---|---:|---:|---:|
| 0.9 | 16.83 | 5.61 | 4.81 |
| 0.999 | 96.19 | 32.06 | 84.17 |
| 1 | 101.00 | 33.67 | 101.00 |

The Kalman form's step along that direction is held by P, which decays by A^2 and grows by its
process noise: it needed no smoothing and no floor, and held every row of 5.1 and 5.2. The NLMS
counterparts trade one unbounded step for another: the instantaneous and floored forms' along the
weaker direction where the references are nearly alike, the smoothed form's against the error where
their power rises fast. And the floored form is the slowest of them on a stereo far end, its matrix
at rest about four times S.

### 7.4 What it costs

**Memory.** The cross-power of the two references: the sketch holds three complex values a bin for
each ring, the two powers in complex words, so its state at two references holds 3,096 bytes more at
the echo preset in `float` (64,616 against 61,520) and 1,560 at the feedback preset (87,960 against
86,400), and 6,192 and 3,120 in `double` (stereo). A library would hold the two powers as reals, four
words a bin and not six. At one reference the sketch's state holds 8 bytes more in `float` and 16 in
`double`, the patch's array of one. The workspace does not change.

**Instructions.** The instantaneous form, as section 6 counts the coupled Kalman form (count):

| key | preset | one reference | two, library | two, coupled | the coupled form's more | a partition and bin |
|---|---|---|---|---|---|---|
| M55 | echo, 16 kHz, hop 128 | 240,398 | 458,868 | 545,838 | 86,970 (+19.0 %) | 84.3 |
| M55 | feedback behind the speech cascade, 48 kHz, hop 64 | 3,180,468 | 3,398,740 | 3,489,811 | 91,071 (+2.7 %) | 87.6 |
| M4F | echo, 16 kHz, hop 128 | 308,495 | 589,028 | 642,728 | 53,700 (+9.1 %) | 52.0 |
| M4F | feedback behind the speech cascade, 48 kHz, hop 64 | 3,614,362 | 3,911,314 | 3,965,771 | 54,457 (+1.4 %) | 52.4 |

About 52 to 88 instructions a partition and bin, the sketch's code. The smoothed form runs the same
loops with other constants and the floored form sums each bin's cross-power a second time; neither was
counted.

### 7.5 What is built of it

No coupled NLMS form the sketch ran holds every row. The instantaneous form diverges with two feeds
apart and on a stereo far end without a decorrelator; the smoothed form diverges on speech in the
loop; the floored form, which holds the loop but in one row, where two of five sets diverged,
identifies a stereo far end without a decorrelator to -0.3 and -1.2 dB against the library's -4.1 and
-6.5, and with one less well than the smoothed form. By the maintainer's J8 none is built in CX
(section 11): this section stands as J4's record, the NLMS core's several-reference rows of 12.6
stand as its Limits, and a stereo far end with a decorrelator takes `coupled_kalman` (J3). Were one
wanted, what would be sketched next is the extended multidelay filter, S over every partition's
cross-powers, whose own form bounds a hop's step (7.2), at an inverse of R Partitions by R Partitions
per bin (16 by 16 at the echo preset, 32 by 32 at the feedback preset), or the smoothing's length and
the floor's weight measured rather than chosen.


## 8. Its type

### 8.1 A core of its own

The coupled form is a third core beside `kalman` and `nlms`, chosen in the type,
`canceller<S, Refs, Mics, Hop, Partitions, coupled_kalman, ...>`, the diagonal form staying `kalman`
(J1, J2). The covariance changes the state's size, so it is a choice of the type and not of the
design. A core of its own keeps the diagonal form where it holds more, with two feeds alike on every
material but music in the cabin (5.1), and gives the coupled form where it holds more, a stereo far
end with a decorrelator (5.2) and two feeds apart (5.1). It takes one or two references (J14): three
or more are refused with a message of their own, `catenae: coupled_kalman takes two references at
most`, and a compile-fail case, until a design measures them.

### 8.2 Its spec, design and presets

By J12 the two Kalman cores differ in the state and the update alone, so `coupled_kalman`'s spec,
numbers and request are `kalman`'s. A trait maps a core to its spec's core, `coupled_kalman` to
`kalman` and each other core to itself, and `canceller_design`'s `spec_type`, `numbers_type` and
`request()` name that core. So `canceller_spec<S, Refs, Mics, kalman, ...>` serves either Kalman
core, with its presets (`echo(rate)`, `feedback(rate, hop)`), its setters and its designer, and a
design's numbers are the same for either. `canceller_spec`, `canceller_numbers` and `request` are
specialized on `kalman`, and a spec derived from `kalman`'s would not do: its presets and setters
return `kalman`'s type, and `with()` cannot deduce from an inherited member (the audit's finding 15).

Where the library asks whether its core is `kalman`, it asks instead whether the core is a Kalman
core, one trait true of `kalman` and `coupled_kalman`:

- `canceller.h`'s `k_kalman`, where false means NLMS, in 17 places, 13 of them binding
  `canceller_numbers<real>`, whose default is `kalman`'s;
- the core's assertion in `canceller_design.h` (CAT-CANCELLER-017; `canceller_unknown_core` still
  refuses a core of neither kind);
- `composes()`, whose other branch returns true, so that the coupled core refuses a rescue with
  prewhitening as a Kalman core does (CAT-CANCELLER-DESIGN-014);
- `request()`;
- the q31 contract's rows (`tests/q31_traits.cpp`), which gain the coupled core.

The guard's assertion alone asks for `kalman` itself (8.4). In `canceller.h` the coupled core is a
Kalman core wherever `kalman` is (the latch, the rescues, the novelty discount, the prewhitening), and
differs in the update of section 3, the state's covariances and the guard.

### 8.3 One reference

At `Refs = 1` it is accepted and is `kalman` bit for bit, there being no covariance (3.3), so code
generic over the count of references needs no case. By J15 the covariances were to be held in a base
of the state chosen by the core and the count of references, empty for `kalman`, for `nlms` and for
`coupled_kalman` at one reference. An aggregate may have a base in C++17, but a state is a plain
aggregate, standard-layout as the stage contract asks (`stage_traits.h`'s `k_is_plain_storage`), and
a class with data members both of its own and in a base is not. So by J17 the covariances are held
in the state's `cross`, the member where the NLMS core holds its cross-spectra and a Kalman state one
value: `Mics Partitions (Hop + 1)` complex values for `coupled_kalman` at two references, one
otherwise. A third core costs the other two nothing, and their states keep their bytes, which the pull
request pins (`canceller_coupled.ItsCovariancesCostTheOtherCoresNothing`).

### 8.4 Prewhitening, the rescue and the guard

Prewhitening composes as with `kalman`: the coupled update runs on the prewhitened pair where the
core adapts on it (12.3), as the loop's rows ran it (5.1). The rescue composes as `kalman`'s, its
comparator diagonal (section 4), and is refused with prewhitening as `kalman`'s is. The howl guard is
refused (J10): its assertion stays `kalman`'s alone, CAT-CANCELLER-046 unchanged, a compile-fail case
refuses a guard over `coupled_kalman`, and the card says why (section 4).

### 8.5 Fixed point

Refused, by the assertions that refuse every core at q31 (D70).

### 8.6 The NLMS core

`coupled_kalman` is a Kalman core alone, and the NLMS core keeps its normalizer. The NLMS core's
counterpart is section 7's, and by J8 none of its forms is built in CX (7.5, section 11).


## 9. The library's arithmetic

- **Order.** Each reference's own terms are computed as `canceller_predict` and `canceller_correct`
  compute them, the variance's gain `P_rr / D` first, and the covariance's terms added after them, a
  covariance exactly 0 adding nothing: then a silent reference leaves the other's update the
  library's bits (3.3, CAT-CANCELLER-051), and so does `Refs = 1`.
- **Two references.** Each partition and bin's two gains are formed in registers before its
  covariance is written, so the workspace does not change. Three references would need a gather of R
  values a bin, on the stack or in the workspace; J14 refuses them.
- **Divisions.** R + 1 a partition and bin, where the library has R (5.4).
- **The holds** (J9, 3.5). The clamp after each covariance's downdate, and the floor after every term
  of `D`, formed again from the noise and the error as `innovation_floor` forms it. Where neither
  acts the bits are the bare update's.
- **Where.** In the compiled core, `src/canceller.cpp`, beside the diagonal form's kernels: a
  covariance's prediction and its term of the innovation's power over a partition's bins, the
  covariance's terms of the gains, and its downdate with the clamp, each a loop over contiguous bins,
  and the floor's hold, instantiated for `float` and `double`, with contraction off as the core's are.
- **The battery's count.** The sketch counts inside the update, before the holds
  (`CATENAE_EXPLORE_JOINT_CHECKS`): a covariance past the product of its variances, not a number, or
  beside a variance below 0 (`!(|P_rs|^2 <= P_rr P_ss) || P_rr < 0 || P_ss < 0`), and a `D` below its
  floor. The library carries no such count. The battery reads the state after each hop and counts
  what the holds cannot hide: a covariance or a variance not a number, a variance below 0, and a
  covariance past the product of its variances by more than the clamp's own rounding, four units in
  the last place of the product; each a Limit at 0, in every scene. Its `float` scenes of alike
  references are Limits of their own: every set finite, the sum's misalignment stated (3.5). The
  audit level does not check them: a rounding past the bound is what the holds are for, and not a
  broken promise.
- **Pins.** MuTap has no coupled form, so its lines are catenae's own (`docs/contracts/conventions.md`,
  "Pins"): a `float` and a `double` line of the coupled core over a design given as a table, the
  `double` line where the target's `double` rounds correctly (P).


## 10. Its pull request

By J5 it is 12.6's second part: a pull request into `AEC` after V's correction and before 12.8, its
section in `cancellers.md` 12.6's. Malik and Enzner's letter, which was to be read before it was
written, could not be reached, and by J16 section 3 stands on Zhu et al.'s account (section 2). It
carries:

- **The core.** `coupled_kalman` (`canceller_design.h`), the trait that maps a core to its spec's
  and the trait that a core is a Kalman core, asked in each place 8.2 lists; the covariances in the
  state's `cross` (J17, where J15 had a base of the state chosen by the core), and the update with its holds in `canceller.h`, its
  kernels in `src/canceller.cpp`; three references refused (J14).
- **Its words.** D70 amended by J13: in `PLAN.md`, D70's three update rules (`kalman`,
  `coupled_kalman`, `nlms`), and its CX row's and `CLAUDE.md`'s ten pull requests; in
  `cancellers.md`, section 13's rules, choice L's count and section 12's following, 5.3 and 5.5
  amended (5.5's diagonal form an approximation for uncorrelated references, 3.3), section 1's
  citation corrected (section 2), and 7.7, 12.8, O6's "waits" and section 15's stop on several feeds
  brought up to date. The glossary gains *coupled*, and its *core* names three. The cards:
  `canceller.h`'s (its cores, its State row, its Refuses row, and its Limit "a stereo far end
  unidentified", which becomes the diagonal form's), `canceller_design.h`'s ("the Kalman core or the
  NLMS core"), and `feedback_loop.h`'s with CAT-FEEDBACK-LOOP-018, whose "Whether an update across
  the references recovers the difference is not measured here" is now measured.
- **Its requirements.** In `requirements/canceller.sdoc`: one reference and a silent reference bit
  for bit as `kalman`'s; three references and a guard refused; the holds; the covariances finite and
  within their bound, a Limit at 0; the alike scenes in `float` finite, Limits with the sum's
  misalignment stated; the two far ends within the diagonal form's figures as 5.3 gives them; and the
  stereo far end's rows of 5.2 as Limits, with and without the decorrelator. CAT-CANCELLER-051's
  "scales the gains of its own partitions alone" says "the downdate", as `src/canceller.cpp` does
  (the audit's note 46). In `canceller_design.sdoc`: `from_spec()` and `from_table()` give either
  Kalman core `kalman`'s numbers. In `feedback_loop.sdoc`, beside CAT-FEEDBACK-LOOP-018 to 021: 7.7's
  rows with the coupled core, as claims.
- **Its battery.** `tests/test_canceller_coupled.cpp` in `catenae_tests_canceller`, its long checks
  where the canceller's are (the M55's two legs and the hosts), with the half-wave nonlinearity as a
  fixture of the battery, the decorrelator itself being 12.8's; compile-fail cases for three
  references and for a guard over the coupled core; 7.7's rows with the coupled core through
  `feeds_run<coupled_kalman>`, each material a canary in `catenae_tests_feedback` and a claim in
  `catenae_tests_feedback_claims`, three claims about as long as the Kalman core's three (the
  sketch's loop ran the two forms in 9 min 27 s on four threads, and 12.6's six claims took 8.5
  minutes); its pins.
- **The probe.** The link gate's canceller probe (`bench/probe/canceller_probe.cpp`) runs the coupled
  core at two references; at one it would run `kalman`'s code (8.3).

It does not carry the half-wave nonlinearity as a stage, which is 12.8's with its audibility (O6),
nor a coupled NLMS core, which by J8 is not built (7.5). Its ratchet rows and ceilings are 12.9's, as
the other cores' are.


## 11. Questions for the maintainer

The maintainer's answers of 2026-12-16:

| | Answer |
|---|---|
| J1 | (a), a core of its own, the diagonal form staying `kalman` |
| J2 | `coupled_kalman` |
| J3 | (a), O6 in 12.8 over the coupled core, with the half-wave decorrelator and its audibility measured |
| J4 | (b), the NLMS core's counterpart designed and measured within CX: his own choice over the recommendation |
| J5 | (a), 12.6's second part |
| J6 | Yes, audited before he decides it |
| J7 | The NLMS counterpart is designed in the draft, sketched and measured before the audit, so that one audit reads both coupled cores |
| J8 | (a), none of section 7's forms built in CX, the section standing as J4's record and the NLMS core's several-reference rows of 12.6 as its Limits |
| J9 | (a), the clamp and `D` held to its floor on the audio path, the battery's `float` scenes of alike references and short paths on both presets as Limits beside the count (3.5, section 9) |
| J10 | (a), the guard refused: its assertion stays `kalman`'s, CAT-CANCELLER-046 unchanged, and the card says why (section 4, 8.4) |
| J11 | (b), the discounts' mean weighted by the references' powers sketched, to take the least's place if it held every row at least as well; it did not, and the least stays (section 4) |
| J12 | (a), `kalman`'s spec, a trait mapping the core to the spec's (8.2) |
| J13 | (a), the decision that accepts this design amends D70, each place changed in the pull request that lands the core (section 10) |
| J14 | (a), two references at most, more refused with a message of their own and a compile-fail case (8.1) |
| J15 | (a), the covariances in a base of the state chosen by the core, empty otherwise (8.3) |
| J16 | (a), section 3 stands on Zhu et al.'s account: their (21) is the form's written source, and the letter it adopts is cited as its origin and not read (section 2, section 13's first stop) |
| J17 | (a), the covariances in the state's `cross`, where the NLMS core holds its cross-spectra and a Kalman state one value, sized by the core: J15's base would leave the state not standard-layout (8.3) |

J7 was asked after J4's answer, and J8 after section 7 was measured. J9 to J15 are the audit's
choices, put in its record's last section with the lead's recommendations, and answered there as
recommended. J16 was asked after the design was decided, when the letter could not be reached
(section 13), and answered as recommended: (a) section 3 standing on Zhu et al.'s account, every
equation the core uses being in a paper read in full; (b) the maintainer sending the letter, to be
read before the core is written; (c) the pull request held until it is obtained. J17 was asked the
same day while the core was written, when J15's base could not be had, and answered as recommended. The questions J1 to J8 as they were put (J3's figures are speech's by 30 s, 5.2):

| | Question | Recommended |
|---|---|---|
| J1 | Whether the joint form is built: (a) as a core of its own, the diagonal form staying `kalman`; (b) in place of the diagonal form wherever there are two references or more; (c) not built, the diagonal form's rows standing as its Limits and O6 decided without it | (a): it is what a stereo far end with a decorrelator needs (5.2), and it costs two feeds alike up to 3.2 dB below one feed on the held note (5.1), where the diagonal form holds; (b) would move 12.6's alike rows below one feed's, and (c) leaves O6's stereo far end with a decorrelator that costs suppression |
| J2 | Its name: `coupled_kalman`; `joint_kalman`; or a parameter of `kalman` | `coupled_kalman`: *joint* already has two senses in the glossary (a chain's and a fixed-point recursion's), and a parameter of `kalman` would change a name that 12.1 to 12.7 use; the glossary gains *coupled* |
| J3 | O6, the echo side's stereo far end: (a) in 12.8, over the joint core, with the half-wave decorrelator and its audibility measured; (b) a later milestone | (a): the joint core with the decorrelator holds 47 to 54 dB at a of 0.2 to 0.5 and identifies the paths to -21 to -38 dB (5.2), which is what O6 waited for |
| J4 | The NLMS core's counterpart (Buchner, Benesty and Kellermann): (a) not in CX, its several-reference rows standing as its Limits; (b) designed and measured within CX | (a): the presets are the Kalman core's, the counterpart needs an R by R inverse per bin and a design of its own, and nothing in CX waits on it |
| J5 | Where it lands: (a) 12.6's second part, a pull request before 12.8, `cancellers.md` 12.6 gaining its record and CX's row a tenth pull request; (b) a section 12.10 landing before 12.8; (c) folded into 12.8 | (a): 12.6 reached the stop it answers, and no reference to 12.8 or 12.9 in the tests and the records moves |
| J6 | Whether this draft is audited before he decides it, as `cancellers.md` was | Yes, the audit's lead checking the sketch's equations against Zhu et al.'s and the rows against their runs, the response revising it, as the other designs were |
| J7 | Where the NLMS counterpart is designed: (a) in this draft, before the audit; (b) a document of its own after this one is decided | (a): one audit reads both coupled cores |
| J8 | The NLMS core's counterpart: (a) none of section 7's forms built in CX, the section standing as J4's record and the NLMS core's several-reference rows of 12.6 as its Limits; (b) the floored form built as a core of its own, `coupled_nlms`, its loop row on the held note apart and its stereo rows without a decorrelator stated as Limits; (c) a further form sketched before the audit: the extended multidelay filter, or the smoothing's length and the floor's weight measured | (a): no form holds every row (7.5), and a stereo far end with a decorrelator has `coupled_kalman` (J3), which held every row; (b) would ship a core that howled in two of five sets of one of 7.7's rows and holds the least suppression of the three open loop, and (c)'s extended multidelay filter inverts a matrix of 16 by 16 to 32 by 32 per bin |


## 12. What the design decides that no answer covers

- The process noise is each reference's own (3.4); the covariance is predicted by A^2 alone.
- The covariances reset to 0, where Zhu et al. and Jung et al. start the cross blocks at the
  identity (section 4).
- The shadows stay diagonal, the rescue's comparator departing from `cancellers.md` 5.7's table; the
  rescue composes as `kalman`'s; a lift leaves the covariances (section 4).
- The floor of 3.5 is formed again from the noise and the error, as the library's floor is, and the
  workspace keeps its bytes.
- The battery counts what the holds cannot hide (section 9).
- At one reference `coupled_kalman` is accepted and is `kalman` (8.3).
- The partitions and the microphones are not coupled (3.1).
- `cancellers.md` section 1's citation and 5.5's "exact" are corrected (section 2, 3.3).
- The stereo far end's rows with the decorrelator are pinned in this pull request, the nonlinearity a
  fixture of the battery (section 10).


## 13. What would stop the work

- **Malik and Enzner's letter cannot be reached**, or the form it gives differs from section 3's.
  Then the maintainer chooses whether section 3 stands on Zhu et al.'s account. *Reached on
  2026-12-16, the letter not reached (section 2); the maintainer chose the same day that section 3
  stands on Zhu et al.'s account (J16).*
- **One reference or a silent reference cannot be `kalman`'s bits** in the order of section 9 on
  some leg. Then the identity is a Limit within a stated bound, and the maintainer chooses.
- **The holds do not keep the coupled form finite** on some leg: an alike scene in `float` not
  finite, or in any scene a covariance or a variance not a number, a variance below 0, or a
  covariance past its bound by more than the clamp's rounding. Then J9's (b) or (c), `D` from its
  LDL factors or a factored covariance, is sketched and counted, and the maintainer chooses.
- **The stereo far end's rows do not hold** in the library as the sketch printed them (5.2), the
  coupled core with the decorrelator identifying less or suppressing less. Then O6 is reported again
  before 12.8.
- **The loop's claims with the coupled core howl** at a change of the monitor mix, which neither form
  did in the sketch (5.1). Then the rows are reported, and the maintainer chooses whether they stand
  as Limits or the core is measured again before 12.8.


## 14. What this design has not done

- The full form, coupled across partitions, was not tried (3.4); nor clearing the covariances at a
  lift (section 4). The discount by the square root of the two discounts' product was not run in a
  scene: it does not keep P positive semidefinite (section 4).
- J9's (b) and (c), `D` from its LDL factors and a factored covariance, were not tried (3.5), and the
  holds were not counted apart from the update (section 6 counts them with it).
- More references than two were not measured or counted, and the coupled core refuses them (J14);
  7.7's rows are two feeds.
- The loop was not run in `float`, nor with a decorrelator, only with the shifts 7.7 names; no guard
  ran over the coupled core in the loop (J10 refuses one).
- The NLMS counterpart's smoothing was run over three filter lengths alone and the floored form's
  weight at 3 alone; neither the extended multidelay filter nor a regularization relative to the
  trace was tried, and only the instantaneous form was counted (section 7).
- The half-wave nonlinearity's audibility was not measured, and no other decorrelator was tried: that
  is 12.8's (O6).
- Hexagon, the M4 without an FPU and the M33 were not counted; MSVC, AppleClang and Hexagon did not
  build the patch.
- Zhu et al.'s and Jung et al.'s own scenes were not reproduced. Malik and Enzner's letter, Malik and
  Benesty's paper and Buchner, Benesty and Kellermann's chapter and paper were not read, the coupled
  NLMS forms being written from Buchner and Spors's account; the patents' claims were not read beyond
  US 8,924,337's first.
