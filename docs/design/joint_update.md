<!-- Copyright 2026 Timothy Place -->

# A joint update across references: its design

**Status: a draft, of 2026-12-16, over a sketch the same day. The maintainer answered its questions
the same day (section 11: J1 to J3, J5 and J6 as recommended; J4, that the NLMS core's counterpart
is designed within CX, his own choice over the recommendation, and J7, that it is designed in this
draft before the audit). The counterpart was sketched and measured the same day (section 7), and he
answered its question, J8, as recommended: none of its forms is built in CX. No question is open. It
is not yet audited and not decided.** This is the design of a *joint update*: a Kalman canceller's
covariance coupled between its references, so that each reference's gain takes the others into
account, and of the NLMS core's counterpart. It is the maintainer's U of `docs/design/cancellers.md`
section 14, (c), chosen on 2026-12-15 at 12.6's stop: the diagonal form stands, 12.7 goes on, and a
joint update (O7) is designed within CX before 12.8, whose stereo far end on the echo side (O6)
follows its measurement. Where this document and `cancellers.md` disagree, `cancellers.md` is right:
it is CX's decision, D66, and this is a draft within it. No header has changed.

It is written over the branch `AEC` at `8a4f4f9`, 12.7 and V's correction merged. Each number comes
from a throwaway sketch, `docs/sketches/cancellers/joint/`, whose section of
`docs/sketches/cancellers/README.md` gives every command in full; `table.py` there makes each of
this document's tables from what the sketch printed, so none is typed in. In this document a name
in parentheses is the run that prints the number beside it:

| Written | The run |
|---|---|
| (loop) | `run.sh build $W "diagonal joint" loop` and `run.sh build $W full loop`: 7.7's rows, five seed sets; over the NLMS core `run.sh build $W "nlms nlms-own nlms-coupled" loop`, `"nlms-own-s nlms-coupled-s"` and `nlms-coupled-f` |
| (stereo) | `run.sh build $W "diagonal joint full clamp" stereo`: open loop on the echo preset; over the NLMS core `run.sh build $W "nlms nlms-own nlms-coupled nlms-own-s nlms-coupled-s nlms-coupled-f" stereo`, at its defaults |
| (count) | `CMakeLists.txt`'s images under QEMU, `scripts/icount.py --report-only`, on the M55 and the M4F (`counts_m55.json`, `counts_m4f.json`) |

The sketch's *arms*: `diagonal` is the library as it is; `joint` the update of section 3; `full`
the same with its process noise coupled too (3.4); `clamped` the joint arm with each covariance held
to the product of its two variances (3.4); the NLMS core's arms are section 7's. In this document
the *diagonal form* is 5.5's, each partition's variance its own, and the *joint form* this one; a
*pair* is two references of one microphone's filter.


## 1. What it is for

12.6 measured 7.7's rows: a feedback loop of two feeds, each a frequency shifter's output, against
one feed. Shifted alike, two feeds are one signal and the diagonal form holds one feed's stable gain
on every material. Shifted apart (+2 and -2 Hz), each path is identified about as well as one feed's
sum, but the stable gain falls 4.0 and 7.2 dB below one feed's on music and 1.1 and 7.2 on the held
note in MuTap's two rooms, while the shifts alone, the canceller held at 0, hold more than one shift
does: the loss is the canceller's. And open loop on the echo preset, one talker through two
far-room paths (a stereo far end) is not identified (-4.0 and -6.4 dB on speech), and when the talker
moves the suppression falls from 48 dB to 11 for half a second.

The diagonal form is exact for references uncorrelated in each bin (5.5). Two feeds of one bus, or a
stereo far end, are correlated, and where they are the diagonal form's gain for each reference
ignores what the other's error says about it. The question this design answers is whether coupling
them, as the multichannel Kalman literature does, recovers 12.6's loss, and what it does for a stereo
far end, with and without the decorrelator O6 names (Benesty, Morgan and Sondhi's half-wave
nonlinearity).

The answer, in short (section 5): on the loop it recovers part of the loss apart and costs some of
the gain alike; on a stereo far end with the decorrelator it identifies the paths 3 to 19 dB better
than the diagonal form does, the more as the nonlinearity's factor grows, and by 30 s holds 6 to 22
dB more suppression, where the diagonal form with the decorrelator holds less suppression than
without it. So it decides O6, and not the loop's rows. For the NLMS core (section 7) no coupled
normalizer the sketch ran holds every row: the inverse of each hop's cross-power diverges where the
references are nearly alike, one smoothed after the multidelay filter howls on speech in the loop,
and one bounded between them holds the least suppression of the three open loop and lost two of five
sets in one loop row. So none is built in CX (J8).


## 2. Sources

Read in full for this design:

- R. Zhu, F. Yang, Y. Li, S. Shang, "A partitioned-block frequency-domain adaptive Kalman filter for
  stereophonic acoustic echo cancellation", Interspeech 2021, pp. 1837-1841,
  doi:10.21437/Interspeech.2021-135. Its equations (7) to (21) are the multichannel PBFDKF in a
  state of all references' partitions: the full form, a covariance across every partition of every
  reference; the variationally diagonalized form (20), which is 5.5's diagonal form; and the
  submatrix-diagonal form (21), each partition's covariance coupled across the references and not
  across partitions. Its measurements (8 kHz, a filter of 512 taps in 4 partitions, A = 0.9999, P
  initialized to the identity, with a shadow filter) find the submatrix-diagonal form's misalignment
  lower than the diagonal form's and its echo return loss enhancement slightly below it, and the
  full form "computationally inefficient and also has a poor convergence behavior". The joint form of
  section 3 is its submatrix-diagonal form in MuTap's convention.
- H. Buchner, S. Spors, "A general derivation of wave-domain adaptive filtering and application to
  acoustic echo cancellation", Asilomar Conference on Signals, Systems and Computers, 2008 (the venue
  as the University of Rostock's copy files it). Its section 3 reviews Buchner, Benesty and
  Kellermann's generic multichannel FDAF (its eqs. 10 to 13, after their chapter "Multichannel
  frequency-domain adaptive algorithms with application to acoustic echo cancellation", in J. Benesty
  and Y. Huang (eds.), Adaptive Signal Processing, Springer, 2003): recursive least squares in the
  frequency domain, S smoothed by a forgetting factor and the gain `(1 - lambda) S^-1 X^H`; with
  G1 = I/2 S is inverted bin by bin (the extended multidelay filter), and dropping the partitions'
  correlations leaves the multidelay filter. Section 7's coupled NLMS forms are written from it.

Read in part:

- M.-A. Jung, S. Elshamy, T. Fingscheidt, "An automotive wideband stereo acoustic echo canceler
  using frequency-domain adaptive filtering", EUSIPCO 2014, pp. 1452-1456: the stereo FDAF Kalman
  form with the cross-channel covariance blocks kept, its process noise on the blocks of each channel
  alone (its eq. 7), A = 0.998.

Known from their abstracts and from Zhu et al.'s account, not read:

- S. Malik, G. Enzner, "Recursive Bayesian control of multichannel acoustic echo cancellation",
  IEEE Signal Process. Lett. 18(11), 2011, pp. 619-622, doi:10.1109/LSP.2011.2166385: the
  multichannel frequency-domain Kalman form.
- S. Malik, J. Benesty, "Variationally diagonalized multichannel state-space frequency-domain
  adaptive filtering for acoustic echo cancellation", ICASSP 2013, pp. 595-599: the diagonal form,
  5.5's.
- H. Buchner, J. Benesty, W. Kellermann, "Generalized multichannel frequency-domain adaptive
  filtering: efficient realization and application to hands-free speech communication", Signal
  Processing 85(3), 2005, pp. 549-570, doi:10.1016/j.sigpro.2004.07.029: the multichannel FDAF
  derived from recursive least squares, each bin normalized by the inverse of its references'
  cross-power matrix, the NLMS core's counterpart (section 7).

And for the decorrelator, as `cancellers.md` section 1 lists it: J. Benesty, D. R. Morgan, M. M.
Sondhi, IEEE Trans. Speech Audio Process. 6(2), 1998, its half-wave nonlinearity
`x0 + a (x0 + |x0|) / 2` and `x1 + a (x1 - |x1|) / 2`.

Two US patents, US 7,310,425 B1 and US 7,693,291 B2 (J. Benesty, D. R. Morgan, "Multi-channel
frequency-domain adaptive filter method and apparatus", Lucent and then Agere, priority 1999-12-28),
describe a multichannel echo canceller whose filters a frequency-domain recursive least-squares
update estimates. Their Google Patents pages, read on 2026-12-16, give their status as "Expired -
Lifetime", anticipated to expire on 2019-12-28, and "Expired - Fee Related, expires 2020-08-28".
Their claims were not read in full.

**A correction to `cancellers.md`.** Its section 1 cites "the multichannel Kalman form MuTap's
prior-art note lists (S. Malik, G. Enzner, IEEE TASLP 20(7), 2012)". That paper, "State-space
frequency-domain adaptive filtering for nonlinear acoustic echo cancellation", TASLP 20(7), 2012,
pp. 2065-2079, is the nonlinear (Hammerstein) form, one reference. The multichannel form is their
letter above. The pull request of section 10 corrects the citation in `cancellers.md` sections 1 and
5.5 and in U's row, and says which of the two MuTap's note lists.


## 3. The update

### 3.1 What is coupled

Per microphone, partition and bin, the R references' filter values `W_0 ... W_{R-1}` have an R by R
Hermitian covariance P. Its diagonal is 5.5's variances, as the library holds them; above it, each
pair's covariance `P_rs` (r < s), the one below it its conjugate. The partitions are not coupled to
each other, as in Zhu et al.'s submatrix-diagonal form, and the microphones are not: each
microphone's filter is its own, observed by its own error. At bins 0 and Hop every value is real, as
the library's are.

### 3.2 The equations

In MuTap's convention, as the library's are (5.3): the estimate is `Y = sum over p, r of U_r W_r`,
the error `E` is the microphone's spectrum less it, A is the transition, `q = 1 - A^2`, and `nu` the
novelty discount (section 4). For each partition, and each bin within it:

- **Predict.** `P_rr = A^2 P_rr + q |W_r|^2`, the library's; `P_rs = A^2 P_rs`. The process noise
  is each reference's own, as Zhu et al. (their eq. 7) and Jung et al. (their eq. 7) have it.
- **The innovation's power.** `D = floor(noise, |E|^2) + sum over p of (sum over r of |U_r|^2 P_rr
  + sum over r < s of 2 Re(U_r P_rs conj(U_s)))`: the library's, with each pair's term added. It is
  `U^T P conj(U)` summed over the partitions, so it cannot fall below the floor in exact arithmetic.
- **The gain.** `x_r = sum over s of P_rs conj(U_s) = P_rr conj(U_r) + y_r`, where `y_r` is the
  sum of the pairs' terms, `P_rs conj(U_s)` for each other reference s (with `P_sr = conj(P_rs)`).
- **Correct.** `W_r = W_r + x_r E / D`.
- **Downdate.** For every r <= s, `P_rs = P_rs - (nu / 2) x_r conj(x_s) / D`. The 1/2 is the
  library's, Enzner and Vary's ratio of the hop to the segment.

With `y_r = 0` each line is the library's. The downdate takes from P a positive semidefinite matrix
no larger than the full Kalman downdate of one partition's block, `D` being no less than that
block's own term, so it keeps P positive semidefinite in exact arithmetic, and the prediction adds a
diagonal of its own. Every covariance therefore holds `|P_rs|^2 <= P_rr P_ss` but for rounding.

### 3.3 What it reduces to

- **One reference.** There is no pair, and the update is the library's.
- **A reference silent since reset.** Its spectra are 0, so its pairs' covariances are predicted
  from 0 and downdated by 0: they stay 0, every `y_r` is 0, and the other references' update is the
  one-reference update over them, as 5.5's is (CAT-CANCELLER-051). The sketch's arithmetic is
  mathematically that and not the same bits (it forms `x_r / D` where the library forms `P_rr / D`
  first); section 9 orders the library's so that it is the same bits.
- **References uncorrelated in a bin.** The covariance stays near 0 where their spectra are
  independent, and the update near the diagonal form's: the two far ends of section 5.3.

### 3.4 What the sketch tried and dropped

- **The process noise coupled too** (`full`): `P_rs = A^2 P_rs + q W_r conj(W_s)`, the process noise
  `q W W^H`, of rank one along the filter. In the loop with the feeds apart it is below the joint
  form on every material: speech falls to +17.72 dB in both rooms from the joint form's +22.39 and
  +22.03, music to +13.05 and +12.33 from +17.72 and +15.92, the held note to +13.05 and +10.89 from
  +13.41 and +13.05; alike it stands within 1.8 dB of the joint form either way (loop). Open loop
  the stereo far end diverges, its paths +1.8 and +2.4 dB at 30 s on speech and +8.4 and +9.8 on
  white noise, and the suppression falls to 35 and 18 dB (stereo). It is not in the design, which
  keeps the literature's process noise.
- **A clamp** (`clamped`): each covariance held to `|P_rs|^2 <= P_rr P_ss` after its downdate. It
  never acted. Over the loop's runs no covariance passed the product of its variances, 0 of
  2,083,388,320 tested in the joint arm and 0 of 2,110,354,480 in the full arm (loop), nor over the
  stereo runs, 0 of 38,955,936 in each (stereo), all in `float`; the clamped arm prints the joint
  arm's numbers to the digit (stereo). It is not in the design (section 9).
- **Coupling across partitions**, the full form, was not tried: Zhu et al. found it costly and
  slower to converge, and its state is R Partitions by R Partitions per bin.


## 4. The statistics, the shadows, the lift and the readings

- **The novelty discount.** Each reference's is its own (12.6) and scaled its own partitions'
  downdate. A pair's downdate is shared, so the sketch takes the least of the references'
  discounts in each bin and scales the whole matrix's downdate by it, which keeps the downdate
  positive semidefinite. A silent reference's discount is 1 (its numerator 0 over the
  regularization), so at a silent reference the least is the other's, as 3.3 needs. Scaling each
  entry by the square root of the two discounts' product was not tried; it is a congruence by the
  discounts and keeps the property too, and it differs from the least only where the references'
  discounts differ.
- **The narrowband guard** reads the references' power summed bin by bin and holds every reference
  (12.6). It holds the whole update, so it needs no rule here.
- **The transient gate** reads the error alone (12.6), and needs none.
- **The shadow filters**, the rescue's comparator and the guard's, stay diagonal: each is a short
  filter whose residual's power is compared, not used. In the sketch no rescue fired in any stereo
  run of either form (stereo, "lifts 0"); the loop's preset runs no rescue (prewhitening refuses
  one, 12.3).
- **The lift** (`canceller_reinflate`) raises each variance to the prior where it is below it and
  leaves the covariances, which keeps P positive semidefinite (a diagonal added). The sketch did
  this. Clearing the covariances at a lift would keep it too; it was not tried, and no run lifted.
- **The readings.** A microphone's uncertainty, and the guard's A', is the variances' sum over their
  sum at reset: the trace, which the covariances do not enter. Neither changes.
- **The reset** sets every covariance to 0: a priori the references' paths are independent.


## 5. What it measured

### 5.1 Several feeds in the loop

7.7's rows as `tests/test_feedback_feeds.cpp` runs them (12.6): the feedback preset behind the speech
cascade at 48 kHz, hop 64 and 16 partitions, `double`, MuTap's two rooms, its three materials (the
held note is the battery's `voiced`), one feed at +2 Hz against two alike at +2 Hz and two apart at
+2 and -2 Hz, five seed sets, the median. The stable gain, adapting, in dB over the room's open limit
(loop); a gain moves in steps of 0.36 dB, the bisection's grain (`feeds_stable_gain_db`, 46 dB in
seven halvings):

| material | room | one feed | alike, diagonal | alike, joint | apart, diagonal | apart, joint |
|---|---|---|---|---|---|---|
| speech | cabin | +21.31 | +21.67 | +20.95 | +22.75 | +22.39 |
| speech | mt5+mt9 | +22.03 | +22.39 | +22.03 | +22.03 | +22.03 |
| music | cabin | +20.95 | +21.31 | +22.75 | +17.00 | +17.72 |
| music | mt5+mt9 | +22.03 | +22.39 | +20.95 | +14.84 | +15.92 |
| held note | cabin | +13.05 | +14.12 | +11.97 | +11.97 | +13.41 |
| held note | mt5+mt9 | +16.64 | +15.92 | +13.41 | +9.45 | +13.05 |

One feed is the same in both arms (a canceller of one reference, 3.3), and so is every gain held at
0, where the canceller does not run (loop). So:

- **Apart**, the joint form recovers 0.7 and 1.1 dB of music's 4.0 and 7.2, and 1.4 and 3.6 dB of the
  held note's 1.1 and 7.2: the held note in the cabin stands 0.4 dB above one feed, and in mt5+mt9
  3.6 below it. Music stays 3.2 and 6.1 dB below one feed. On speech it moves a grain or none. The
  paths are identified as the diagonal form identifies them on speech and music (-5.54 to -8.53 dB,
  each within 0.12 dB of the diagonal form's); on the held note neither is identified, path 0 less
  badly in the joint form (+0.72 and +1.74 dB against +2.82 and +2.61) and path 1 in the cabin
  (+2.49 against +4.25), but not in mt5+mt9 (+2.85 against +2.14).
- **Alike**, it holds less: the held note 2.2 and 2.5 dB below the diagonal form, 1.1 and 3.2 below
  one feed; music in mt5+mt9 1.4 below the diagonal form and 1.1 below one feed, and in the cabin 1.4
  above it; speech a grain or two below. It finds the sum a little better on speech and music
  (-10.38 and -11.14 dB on speech against -9.77 and -10.20), and a change of the monitor mix raises
  the feedback a little more (+2.99 and +4.13 dB going down against +2.34 and +3.47, +6.95 and +8.89
  going up against +6.46 and +7.81), back in 0.5 s at most and howling in no set.
- **The canceller's share.** Apart, the canceller adds 6.5 and 9.7 dB less than with one feed on
  music in the diagonal form and 5.7 and 8.6 in the joint form; on the held note 3.6 and 9.3, and
  2.2 and 5.7. Most of the loss apart is not the diagonal approximation's.

A reading, not measured: alike, the two references are one signal, and the joint form's posterior
for their sum is the true one, smaller than the diagonal form's, which ignores the pair's negative
covariance; so the joint form takes smaller steps along the sum, and tracks a loop whose path moves
with the shift more slowly.

### 5.2 A stereo far end, open loop

`tests/test_canceller_references.cpp`'s scene (CAT-CANCELLER-055): the echo preset in `float` at
16 kHz, hop 128 and eight partitions, one talker through two far-room paths of 96 taps, moving at
15 s, the references as they are and through the half-wave nonlinearity at a factor a. Each path's
misalignment at 30 s, the suppression's least over 10 to 15 s, in the half second after the move and
over 25 to 30 s, and the time after the move to come back within 3 dB of the first (stereo):

| far end | form | paths at 30 s, dB | 10 to 15 s | after the move | back, s | 25 to 30 s |
|---|---|---|---|---|---|---|
| speech | diagonal | -4.0, -6.4 | 48 | 11 | 5.0 | 50 |
| speech | joint | -4.6, -7.2 | 48 | 13 | 3.5 | 51 |
| white noise | diagonal | -3.2, -5.1 | 56 | 9 | 9.0 | 55 |
| white noise | joint | -3.9, -6.1 | 55 | 10 | 5.0 | 60 |
| speech, a = 0.1 | diagonal | -9.7, -11.3 | 40 | 12 | 3.0 | 39 |
| speech, a = 0.1 | joint | -13.1, -16.1 | 41 | 15 | 2.0 | 45 |
| speech, a = 0.2 | diagonal | -13.5, -13.6 | 37 | 12 | 2.5 | 37 |
| speech, a = 0.2 | joint | -20.9, -23.2 | 40 | 17 | 1.5 | 47 |
| speech, a = 0.3 | diagonal | -15.8, -15.6 | 35 | 13 | 2.5 | 35 |
| speech, a = 0.3 | joint | -27.1, -29.4 | 41 | 21 | 1.5 | 50 |
| speech, a = 0.5 | diagonal | -19.2, -18.9 | 34 | 14 | 2.0 | 35 |
| speech, a = 0.5 | joint | -34.5, -37.5 | 44 | 27 | 1.5 | 54 |
| white noise, a = 0.5 | diagonal | -27.6, -26.0 | 32 | 23 | 1.5 | 40 |
| white noise, a = 0.5 | joint | -46.0, -49.5 | 51 | 43 | 1.5 | 62 |

The diagonal rows without the nonlinearity are CAT-CANCELLER-055's. So:

- **Without a decorrelator** the joint form identifies the paths little better (0.6 to 1.0 dB) and
  comes back sooner after the move (3.5 s against 5.0 on speech, 5.0 against 9.0 on white noise).
- **With it**, the diagonal form identifies the paths better as a grows (-19.2 and -18.9 dB at 0.5)
  but holds less suppression than without it, on speech 34 to 40 dB in either window against 48 and
  50, the less as a grows. The joint form identifies them better again, by 3.4 and 4.8 dB at 0.1 and
  15.3 and 18.6 at 0.5 (-34.5 and -37.5), and by 30 s holds 45 to 54 dB on speech, 6 to 19 more than
  the diagonal form; at 0.3 and 0.5 that is within a dB of what it holds without a decorrelator or
  above it. Over 10 to 15 s it holds 40 to 44 dB, below its 48 without one. After the move it keeps
  21 and 27 dB of suppression on speech at 0.3 and 0.5, against 13 and 14 in the diagonal form, the
  identified paths not depending on the far-end room.

A stereo far end with Benesty, Morgan and Sondhi's decorrelator therefore wants the joint form: in
the diagonal form the decorrelator costs suppression it does not give back by 30 s. How much a is
audible is 12.8's measurement (O6), not this sketch's.

### 5.3 Two far ends of their own

The battery's two talkers on the two references, a held note and speech, in either order, uncorrelated
(stereo): the joint form identifies the speech path within 0.3 dB of the diagonal form under the
preset (-13.3 and -13.7 dB against -13.1 and -13.4), within 1.9 with the discount alone (-28.3 and
-31.6 against -30.2 and -30.8) and within 0.3 with neither statistic, and holds the same suppression
within a dB. The joint form does no harm where the references are independent.

### 5.4 Numerics

In `float` and `double` no covariance passed the product of its variances in any run (3.4). The
joint form adds no division: the sketch divides by `D` once per partition and bin where the diagonal
form divides by it once per reference.


## 6. What it costs

**Memory.** Each microphone holds `R (R - 1) / 2 * Partitions * (Hop + 1)` complex values more: one
pair at two references. In bytes, the state at two references (the workspace does not change), by
`sizeof` (stereo):

| preset | `float`, diagonal | `float`, joint | `double`, diagonal | `double`, joint |
|---|---|---|---|---|
| echo, hop 128, 8 partitions | 55,320 | 63,576 | 110,576 | 127,088 |
| feedback, hop 64, 16 partitions | 71,576 | 79,896 | 143,088 | 159,728 |

8,256 and 8,320 bytes in `float`, 16,512 and 16,640 in `double`: half of what the filter itself holds
at two references. The sketch's state at one reference holds 8 bytes more in `float` and 16 in
`double`, a placeholder the library would not have. The design, a configuration, does not change,
nor its 512 bytes.

**Instructions.** One microphone in `float`, the mean over 400 hops of independent noises on the
references (count):

| key | preset | one reference | two, diagonal | two, joint | the joint form's more |
|---|---|---|---|---|---|
| M55 | echo, 16 kHz, hop 128 | 314,756 | 585,264 | 682,209 | 96,945 (+16.6 %) |
| M55 | feedback, 48 kHz, hop 64 | 3,169,881 | 3,377,779 | 3,468,137 | 90,358 (+2.7 %) |
| M4F | echo, 16 kHz, hop 128 | 380,959 | 705,626 | 804,676 | 99,050 (+14.0 %) |
| M4F | feedback, 48 kHz, hop 64 | 3,587,255 | 3,857,830 | 3,941,288 | 83,458 (+2.2 %) |

About 80 to 96 instructions a partition and bin for the pair, the sketch's code and not the library's
(its loops stride over partitions and gather each bin's references; section 9). At the echo preset
the joint form at two references is 85.3 million instructions a second of audio on the M55 against
the diagonal form's 73.2; at the feedback preset, 2,601.1 million against 2,533.3, the speech
cascade's own cost is most of a hop.
More references than two were not counted: the pairs grow as R (R - 1) / 2 and the gain's terms as
R (R - 1).


## 7. The NLMS core's counterpart

By the maintainer's J4 and J7 (section 11) the NLMS core's counterpart is designed here, sketched
and measured before the audit, so that one audit reads both coupled cores. The sketch's arms over
the NLMS core: `nlms` is the library as it is; `coupled` and `own` the two normalizers of 7.2, each
smoothed as the library's power is; `coupled, smoothed` and `own, smoothed` the same over three
filter lengths with a third of the step; and `coupled, floored` the smoothed matrix with each hop's
own added (7.2). The pair's code runs at two references alone, so at one reference, and with one feed
in the loop, every arm is the library. In this section `library` is the arm `nlms`.

### 7.1 The library's normalizer

`nlms` (`cancellers.md` 5.3 and 5.5, MuTap's `fdaf`) steps every reference's partitions by one
factor in each bin: `W_rp = W_rp + mu conj(U_rp) E / (Pi + eps)`, where `Pi` is the regressor power
summed over the references and the partitions, `sum over r, p of |U_rp|^2`, smoothed by
`power_smoothing` (0 in both presets, so the power of this hop), `eps = regularization +
relative_regularization * Pi's mean over the bins`, and `mu` is 0.5. Over several references `Pi`
is the trace of each bin's cross-power matrix, `S_rs = sum over p of conj(U_rp) U_sp`. Like the
diagonal Kalman form, it is the one-reference form where one reference is silent and otherwise
ignores the pair's correlation. For two references alike it steps their common direction as one
reference's form does; for two uncorrelated references of equal power it steps each by half of what
it would alone.

### 7.2 The update

Buchner, Benesty and Kellermann's generic multichannel FDAF, as Buchner and Spors review it (their
eqs. 10 to 13), is recursive least squares in the frequency domain: `S(m) = lambda S(m - 1) + (1 -
lambda) X^H(m) G1 X(m)`, the gain `K(m) = (1 - lambda) S^-1(m) X^H(m)`, and the filter `H(m) = H(m -
1) + G3 K(m) E(m)`, with a step mu in their Fig. 3. With G1 = I/2, which "provides a very good
approximation for sufficiently large N", S is block-diagonal and is inverted bin by bin over the
references' and the partitions' cross-powers (the extended multidelay filter); dropping the
partitions' correlations leaves the multidelay filter, an R by R matrix per partition and bin. The
sketch takes two forms of it and a third of its own, at two references, in MuTap's convention as
the library's spectra are (the edge bins real), each with the library's `eps` on S's diagonal and its
constraint:

- **Instantaneous** (`coupled`): S summed over the partitions as above and smoothed by
  `power_smoothing`, so with the presets this hop's alone, and `W_rp = W_rp + mu sum over s of
  M_rs conj(U_sp) E`, where `M = (S + eps I)^-1`: the library's normalizer with its trace replaced by
  the matrix. At two references `M = [[S_11 + eps, -S_01], [-conj(S_01), S_00 + eps]] / det`, with
  `det = G + eps (S_00 + S_11) + eps^2` and G the Gram determinant `S_00 S_11 - |S_01|^2`, held at 0
  or above.
- **Smoothed** (`coupled, smoothed`): eqs. 10 and 11 under the multidelay filter's approximation,
  each partition's S taken as the partitions' mean, smoothed with `lambda = 1 - 1 / (3 Partitions)`,
  three filter lengths, and so stepped by `mu (1 - lambda) Partitions = mu / 3` against the sum. The
  three filter lengths are the sketch's choice, not the paper's, and no other was run.
- **Floored** (`coupled, floored`): the smoothed form's matrix, three times the smoothed S, with this
  hop's S added, at the whole step: `M = (3 S_smoothed + S + eps I)^-1`. It is the sketch's own and
  not the paper's, tried after the smoothed form howled in the loop (7.3), to restore the bound that
  the multidelay filter's approximation loses (below).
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
is nearly singular, and what of the gradient lies along its weaker eigenvector is stepped by `mu /
(lambda_min + eps)`, where `lambda_min` is that eigenvector's value: up to `mu / eps`.

**The bound.** In a bin, the library's step against the error is `mu Pi / (Pi + eps)`, never more
than mu, and the instantaneous form's `mu tr(M S)`, never more than mu times the rank of S, two at
most. In eqs. 10 and 11 the current block enters S with the weight `1 - lambda`, and with S over
every partition's cross-powers (the extended multidelay filter) a block's step is at most mu. The
multidelay filter's approximation drops the partitions' correlations, and one smoothed S, no less
than `1 - lambda` times this hop's, then serves every partition: a hop whose power rises fast is
stepped by up to `mu (1 - lambda) Partitions / (1 - lambda)` times the rank, Partitions times the
instantaneous form's bound, eight times at the echo preset and sixteen at the feedback preset. A
speech onset after a pause, which the smoothed power has forgotten, is such a hop. The floored
form's matrix is no less than this hop's, so its bound is the instantaneous form's.

### 7.3 What it measured

**A stereo far end, open loop.** 5.2's scene on the NLMS core's defaults (`canceller_spec<float, 2, 1,
nlms>::defaults(16000)`), the same columns (stereo):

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

- **Without a decorrelator** no coupled form identifies the paths as the library does: the
  instantaneous form's are above 0 dB on speech at 30 s and the floored form's -0.3 and -1.2 dB, and
  each holds less over 10 to 15 s (45, 38 and 35 dB on speech against the library's 48).
- **With it**, the instantaneous form identifies the paths better as a grows, below the library at
  0.1 and above it from 0.2: at 0.5 to -33.8 and -35.7 dB on speech and -69.8 and -73.8 on white
  noise, holding 54 and 83 dB by 30 s against the library's 29: on speech within 1.8 dB of the Kalman
  joint form's paths and its 54 dB, on white noise past them (5.2: -34.5 and -37.5 dB, 54; -46.0 and
  -49.5, 62). The smoothed form identifies them better than the library from 0.2 (-20.5 and -28.0 dB
  at 0.5) and by 30 s holds 39 to 45 dB on speech against 29 to 37, but over 10 to 15 s 3 to 4 dB less
  than the library at 0.1 to 0.3, and as much at 0.5. The floored form stands below the smoothed form
  in every row of the table.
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
form a third as far as the instantaneous one.

**Several feeds in the loop** (loop): 5.1's rows on the NLMS core's feedback preset behind the speech
cascade (its `feedback(48000, 64)`, 16 partitions, in `double`), the stable gain adapting in dB over
the room's open limit, the median of five seed sets. One feed is the library in
every arm, and so is every gain held at 0 (loop). A gain of -6.00 is the bisection's floor: the loop
howled at every gain it tried, and the filter's misalignment was not a number.

| material | room | one feed | two feeds | library | own | coupled | own, smoothed | coupled, smoothed | coupled, floored |
|---|---|---|---|---|---|---|---|---|---|
| speech | cabin | +16.28 | alike | +16.28 | +15.56 | +16.28 | -6.00 | -6.00 | +20.23 |
| speech | cabin | +16.28 | apart | +13.41 | +13.05 | -6.00 | -6.00 | -6.00 | +12.69 |
| speech | mt5+mt9 | +15.92 | alike | +15.92 | +15.92 | +15.92 | -6.00 | -6.00 | +20.23 |
| speech | mt5+mt9 | +15.92 | apart | +13.41 | +12.69 | -6.00 | -6.00 | -6.00 | +12.33 |
| music | cabin | +14.12 | alike | +12.69 | +12.69 | +15.20 | +9.09 | +17.00 | +18.08 |
| music | cabin | +14.12 | apart | +6.58 | +5.86 | -6.00 | +9.45 | +13.41 | +13.05 |
| music | mt5+mt9 | +13.05 | alike | +14.84 | +14.48 | +14.48 | -6.00 | +19.16 | +18.08 |
| music | mt5+mt9 | +13.05 | apart | +6.22 | +5.86 | -6.00 | -6.00 | +13.41 | +11.25 |
| held note | cabin | +10.89 | alike | +8.38 | +10.17 | +10.17 | -6.00 | +11.25 | +11.25 |
| held note | cabin | +10.89 | apart | +6.22 | +5.50 | -6.00 | -6.00 | +9.09 | +4.78 |
| held note | mt5+mt9 | +10.17 | alike | +9.81 | +12.33 | +9.45 | -6.00 | +11.25 | +8.73 |
| held note | mt5+mt9 | +10.17 | apart | +6.58 | +5.50 | -6.00 | -6.00 | +9.45 | +6.58 |

- **The instantaneous form** holds the library's gains alike within a grain, equal on speech, and
  above them on music and the held note in the cabin (+15.20 dB against +12.69, +10.17 against +8.38).
  Apart it howls in every row and every set, and a change of the monitor mix howled in 5 of 5 sets:
  two feeds 4 Hz apart are nearly alike over a hop (7.2).
- **The smoothed form** recovers apart what the library loses on music and the held note: +13.41 dB
  on music in both rooms, 0.7 dB below one feed in the cabin and 0.4 above it in mt5+mt9, where the
  library stands 7.5 and 6.8 below; the held note +9.09 and +9.45 against one feed's +10.89 and +10.17
  and the library's +6.22 and +6.58. Alike it stands 2.9 and 6.1 dB above one feed on music and 0.4
  and 1.1 above on the held note. On speech it howls in all four rows of two feeds, alike and apart,
  and a change of the monitor mix howled in 5 of 5 sets. Each reference's own smoothed power howls on
  speech too, and in 6 of the 8 rows of music and the held note: the smoothing howls, not the
  coupling, as the bound of 7.2 says a speech onset can make it.
- **The floored form** holds every row but one. Alike it stands 4.0 and 4.3 dB above one feed on
  speech, 4.0 and 5.0 on music, and on the held note 0.4 above in the cabin and 1.4 below in mt5+mt9.
  Apart it stands 0.7 and 1.1 dB below the library on speech, recovers music to 1.1 and 1.8 below one
  feed, and holds the held note at the library's +6.58 in mt5+mt9 and 1.4 below it in the cabin, where
  2 of the 5 sets howled at every gain. A change of the monitor mix raises the feedback more than in
  the library, up to +8.64 dB against +2.87, back within 0.4 s and howling in no set.
- **Each reference's own power**, instantaneous, stands 0.4 to 1.1 dB below the library apart; alike
  it holds the held note higher (+10.17 and +12.33 dB against +8.38 and +9.81), and a change of the
  monitor mix up raises the feedback by +8.74 and +11.51 dB against +1.51 and +2.87: the common
  direction is stepped twice (7.1).

**Against the Kalman joint form.** Its step against the error in a bin, `sum over p of U^T P conj(U)
/ D`, is below 1 by construction, `D` holding that sum and the noise floor, however nearly alike the
references are and however fast their power rises; it needed no smoothing and no floor, and held
every row of 5.1 and 5.2. The NLMS counterparts trade one unbounded step for another: the
instantaneous form's where the references are nearly alike, the smoothed form's where their power
rises fast, and the floored form, bounded in both, is the slowest of them open loop, its matrix at
rest about four times S.

### 7.4 What it costs

**Memory.** The pair's cross-power: the sketch holds three complex values a bin for each ring, the
two powers in complex words, so its state at two references holds 3,096 bytes more at the echo preset
in `float` (64,616 against 61,520) and 1,560 at the feedback preset (87,960 against 86,400), and 6,192
and 3,120 in `double` (stereo). A library would hold the two powers as reals, four words a bin and
not six. At one reference the sketch's state holds 8 bytes more in `float` and 16 in `double`, a
placeholder. The workspace does not change.

**Instructions.** The instantaneous form, as section 6 counts the joint form (count):

| key | preset | one reference | two, library | two, coupled | the coupled form's more |
|---|---|---|---|---|---|
| M55 | echo, 16 kHz, hop 128 | 240,398 | 458,868 | 545,838 | 86,970 (+19.0 %) |
| M55 | feedback, 48 kHz, hop 64 | 3,180,468 | 3,398,740 | 3,489,811 | 91,071 (+2.7 %) |
| M4F | echo, 16 kHz, hop 128 | 308,495 | 589,028 | 642,728 | 53,700 (+9.1 %) |
| M4F | feedback, 48 kHz, hop 64 | 3,614,362 | 3,911,314 | 3,965,771 | 54,457 (+1.4 %) |

About 52 to 88 instructions a partition and bin, the sketch's code. The smoothed form runs the same
loops with other constants and the floored form sums each bin's cross-power a second time; neither was
counted.

### 7.5 What is built of it

No coupled NLMS form the sketch ran holds every row. The instantaneous form diverges with two feeds
apart and on a stereo far end without a decorrelator; the smoothed form howls on speech in the loop;
the floored form, which holds the loop but in one row, identifies a stereo far end without a
decorrelator to -0.3 and -1.2 dB against the library's -4.1 and -6.5, and with one less well than
the smoothed form. By the maintainer's J8 none is built in CX (section 11): this section stands
as J4's record, the NLMS core's several-reference rows of 12.6 stand as its Limits, and a stereo far
end with a decorrelator takes `coupled_kalman` (J3). Were one wanted, what would be sketched next is
the extended multidelay filter, S over every partition's cross-powers, whose own form bounds a
block's step (7.2), at an inverse of R Partitions by R Partitions per bin (16 by 16 at the echo
preset, 32 by 32 at the feedback preset), or the smoothing's length and the floor's weight measured
rather than chosen.


## 8. Its type

### 8.1 A core of its own

The draft proposes the joint form as a third core beside `kalman` and `nlms`, chosen in the type,
`canceller<S, Refs, Mics, Hop, Partitions, coupled_kalman, ...>`, the diagonal form staying
`kalman` (section 11, J1 and J2). The covariance changes the state's size, so it is a choice of the
type and not of the design. A core of its own keeps the diagonal form where it holds more, with two
feeds alike (5.1), and gives the joint form where it holds more, a stereo far end with a decorrelator
(5.2) and two feeds apart.

### 8.2 Its spec, design and presets

`coupled_kalman`'s spec is `kalman`'s: the same fields, defaults and presets (`echo(rate)`,
`feedback(rate, hop)`), its designer the same, its design the same numbers. In `canceller.h` it is a
Kalman core wherever `kalman` is (the latch, the rescues, the novelty discount, the guard, the
prewhitening), and differs only in the update of section 3 and the state's covariances.

### 8.3 One reference

At `Refs = 1` it is accepted and is `kalman` bit for bit, there being no pair, so code generic over
the count of references needs no case. Its state then holds no covariance.

### 8.4 Prewhitening and the guard

Either composes as with `kalman`: the joint update runs on the prewhitened pair where the core
adapts on it (12.3), as the loop's rows ran it (5.1), and the guard's and the rescue's shadows stay
diagonal (section 4).

### 8.5 Fixed point

Refused, as every canceller's arithmetic is (D66).

### 8.6 The NLMS core

`coupled_kalman` is a Kalman core alone, and the NLMS core keeps its normalizer. The NLMS core's
counterpart is section 7's, and by J8 none of its forms is built in CX (7.5, section 11).


## 9. The library's arithmetic

- **Order.** Each reference's own terms are computed as `canceller_predict` and `canceller_correct`
  compute them, the variance's gain `P_rr / D` first, and each pair's terms added after them, a pair
  whose covariance is exactly 0 adding nothing: then a silent reference leaves the other's update the
  library's bits (3.3, CAT-CANCELLER-051), and so does `Refs = 1`.
- **Where.** In the compiled core, `src/canceller.cpp`, beside the diagonal form's kernels: a pair's
  prediction and its term of the innovation's power over a partition's bins, the pairs' terms of the
  gains, and a pair's downdate, each a loop over contiguous bins, instantiated for `float` and
  `double`, with contraction off as the core's are.
- **No clamp and no check on the audio path.** In exact arithmetic P stays positive semidefinite
  (3.2), and no run passed (5.4). The battery reads the state after its runs and counts the
  covariances past the product of their variances, a Limit at 0; the audit level does not check it,
  since a rounding past it is not a broken promise of the library's.
- **Pins.** MuTap has no joint form, so its lines are catenae's own (`docs/contracts/conventions.md`,
  "Pins"): a `float` and a `double` line of the joint core over a design given as a table, the
  `double` line where the target's `double` rounds correctly (P).


## 10. Its pull request

The draft proposes it as 12.6's second part: a pull request into `AEC` after V's correction and
before 12.8, its section in `cancellers.md` 12.6's (section 11, J5). It carries:

- `coupled_kalman` (`canceller_design.h`), the covariances in the state and the update in
  `canceller.h`, its kernels in `src/canceller.cpp`; 5.3 and 5.5 of `cancellers.md` amended, and
  the citation of section 2 corrected;
- its requirements in `requirements/canceller.sdoc`: one reference and a silent reference bit for bit
  as `kalman`'s; the covariances within their bound (a Limit at 0); the two far ends within the
  diagonal form's figures; the stereo far end's rows of 5.2 as Limits, with and without the
  decorrelator; and 7.7's six rows with the joint core, as claims;
- its battery: `tests/test_canceller_coupled.cpp` in `catenae_tests_canceller`, its long checks where
  the canceller's are (the M55's two legs and the hosts); 7.7's rows with the joint core through
  `feeds_run<coupled_kalman>`, each material a canary in `catenae_tests_feedback` and a claim in
  `catenae_tests_feedback_claims`; its pins;
- the link gate's canceller probe running the joint core (`bench/probe/canceller_probe.cpp`);
- the half-wave nonlinearity is not part of it: it is 12.8's, with its audibility (O6);
- nor is a coupled NLMS core, which by J8 is not built (7.5).

Its ratchet rows and ceilings are 12.9's, as the other cores' are.


## 11. Questions for the maintainer

The maintainer's answers of 2026-12-16:

| | Answer |
|---|---|
| J1 | (a), a core of its own, the diagonal form staying `kalman` |
| J2 | `coupled_kalman` |
| J3 | (a), O6 in 12.8 over the joint core, with the half-wave decorrelator and its audibility measured |
| J4 | (b), the NLMS core's counterpart designed and measured within CX: his own choice over the recommendation |
| J5 | (a), 12.6's second part |
| J6 | Yes, audited before he decides it |
| J7 | The NLMS counterpart is designed in this draft, sketched and measured before the audit, so that one audit reads both coupled cores |
| J8 | (a), none of section 7's forms built in CX, the section standing as J4's record and the NLMS core's several-reference rows of 12.6 as its Limits |

J7 was asked after J4's answer, and J8 after section 7 was measured. The questions as they were put:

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


## 12. What the draft decides that no answer covers

- The process noise is each reference's own (3.4); the covariance is predicted by A^2 alone.
- The discount is the least of the references' in each bin (section 4).
- The shadows stay diagonal; a lift leaves the covariances; a reset clears them (section 4).
- No clamp and no audit check; the battery counts (section 9).
- At one reference `coupled_kalman` is accepted and is `kalman` (8.3).
- The partitions and the microphones are not coupled (3.1).


## 13. What would stop the work

- **One reference or a silent reference cannot be `kalman`'s bits** in the order of section 9 on
  some leg. Then the identity is a Limit within a stated bound, and the maintainer chooses.
- **A covariance passes its bound** in the battery on some leg, in `float` or `double`. Then a clamp
  (3.4) is designed in and its cost counted, and the maintainer chooses.
- **The stereo far end's rows do not hold** in the library as the sketch printed them (5.2), the
  joint core with the decorrelator identifying less or suppressing less. Then O6 is reported again
  before 12.8.
- **The loop's claims with the joint core howl** at a change of the monitor mix, which neither form
  did in the sketch (5.1).


## 14. What this design has not done

- The full form, coupled across partitions, was not tried (3.4); nor the discount by the square root
  of the two discounts' product, nor clearing the covariances at a lift (section 4).
- More references than two were not measured or counted (section 6); 7.7's rows are two feeds.
- The NLMS counterpart's smoothing was run over three filter lengths alone and the floored form's
  weight at 3 alone; neither the extended multidelay filter nor a regularization relative to the
  trace was tried, and only the instantaneous form was counted (section 7).
- The half-wave nonlinearity's audibility was not measured, and no other decorrelator was tried: that
  is 12.8's (O6).
- The loop was not run with a decorrelator, only the shifts 7.7 names.
- Hexagon, the M4 without an FPU and the M33 were not counted.
- Zhu et al.'s and Jung et al.'s own scenes were not reproduced; Malik and Enzner's letter, Malik and
  Benesty's paper and Buchner, Benesty and Kellermann's chapter and paper were not read, the coupled
  NLMS forms being written from Buchner and Spors's account; the two patents' claims were not read in
  full.
