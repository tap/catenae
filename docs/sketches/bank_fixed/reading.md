<!-- Copyright 2026 Timothy Place -->

# The filter bank and the band meter in fixed point: what the model found, for the maintainer

**Answered on 2026-12-31: neither the bank nor the meter is built in fixed point**, choice 1's (d) and choice 2's (e)
(`docs/design/multiband.md`, MB86), so choices 3 to 6 do not arise. What follows is the reading as it was put.

CQ's ninth pull request waited for this reading. A band is one to four *sections* in a row; a *joint* is what one
hands the next, the *port* the band's output, which ends at 16.0 in Q4.27 and 1.0 in q31 and q15. Names in brackets are
files of `out/`. A peak is for the worst input of peak 1.0; over moves it is **the largest a search met, no bound**.

## The worst, first

- **With an FPU, converting to `float` is about ten times cheaper.** Instructions a frame, 31 third-octaves of three
  sections, mono (`cost`):

  | | No FPU | M4F | M55, the dearest |
  |---|---|---|---|
  | `float` | 43,843.0 | 955.8 | 926.7 |
  | Q4.27 on `svf`'s kernel | 15,531.5 | 15,438.5 | 16,864.0 |
  | `float` between two converts | 53,604.5 | 1,639.7 | 1,659.7 |
  | Q4.27, the direct form below | 3,335.9 | 3,333.9 | 3,368.7 |

  Q4.27 is 0.35 of `float` with no FPU, still 745 million a second at 48 kHz, and 18.2 times it on the M55.
- **A band moved far passes its port.** Centres to 20 kHz at 48 kHz, one to four sections (`moves-once`, `moves-turns`,
  `moves-rule`):

  | Move | By the edges, the default | By the centre |
  |---|---|---|
  | One step, Q 0.35 to 20 | 72, 233, 279, 462 | 283, 425, 618, 799 |
  | One ramp of 480 frames | 26, 69, 173, 500 | the same |
  | One ramp of 4,800 | 12, 25, 59, 169 | the same |
  | Sixteen ramped designs, section 10.3's rules | 2.2, 3.4, 4.8, 6.5 | 2.3, 3.4, 4.8, 6.5 |
  | One step, every Q 4.32 | 1.6, 2.1, 2.5, 2.9 | 5.0, 5.5, 6.1, 6.6 |

  Steps by turns come to 1,592 by the centre; at one every frame, four sections by the edges come to 21,060 and pass a
  state's limit too, 31,190 against 2,880. In the one step played the port stands at its end for up to 1,281 frames, and
  the band is within 1e-4 after 1,426 and within 1e-6 after 6,872 (`step`). To 20 kHz at 44.1 kHz a step at Q 4.32 comes
  to 6.0 and 11.8. **The rules do not cover a band that leaves a centre above 20 kHz**: 5.0, 9.7, 16.4 and 22.5 by the
  centre.
- **q31 and q15 clip ordinary signals.** A square wave of full scale comes to +2.10 dB in its third-octave (`square`),
  and the worst input to 3.77 at rest (`rest`).
- **The Q4.27 meter clips a loud input.** A square wave of 14.0 reads 0.33 dB low, and one of 15.99, 1.03; 12.5 is
  whole (`loud`). q15 and q31 inputs cannot reach that at rest.
- **No fixed-point designer exists**: its cost, the latency and the exact tail are unknown.

## The other facts

- The model and the kernel agree bit for bit over 432 scenarios (`agree`); each of 20 changes is caught (`mutants`).
- At rest an input within 1.0 passes nothing in Q4.27 but a state at 0.489 of the rate, by the centre, past a Q of 50.
  An input of 16.0, or q31, passes one at 20 kHz past a Q of 20 to 30 by the centre, none by the edges (`corners`).
- The moving form at rest costs at most 1.5 % over the static, called bare (`cost`); section 16's stop, 3 % in a chain,
  is the pull request's to count.
- Noise through third-octaves at 48 kHz leaves -130.0 dB of error, `float` -119.1. A tone at a 20 Hz band's edge leaves
  -104.5 at Q 4.32 and -76.9 at Q 100, `float` -90.7 and -71.0 (`error`).
- The meter's level has no dead band. A quiet tone reads within 0.06 dB at -120 dB, and at -140 within 0.96 from Q4.27
  and 0.36 from q31, `float` within 0.002 (`tones`). From q15 it is 0.04 off at -60, 0.17 at -80, and 0 from -100
  (`meter`).
- **The direct form** is a difference equation over 32-bit joints, its rounding fed back, and not `svf`'s bits. It
  leaves -111.0 dB, worse than `float` (`error`), reads a tone at -140 dB up to 1.69 off (`tones`), and holds up to 6
  last bits in silence (`direct`). It was not tried in a ramp.

## Choices

1. **The bank.** Is a fixed-point bank built, and in which formats? (a) Q4.27 on `svf`'s kernel, both forms; the
   message for q15 and q31 names `float` where there is an FPU and Q4.27 where there is none. (b) q31 and q15 too,
   whose ports clip; q15 takes 8,917.6. (c) Q4.27 in the direct form: a fifth of the cost, the static form alone. (d)
   Not built, today's message kept. *Recommended: (a). Only cores with no FPU gain; if none is meant, (d).*
2. **The meter.** The same, for an analyzer that writes no audio. (a) q15, q31 and Q4.27 inputs over choice 1's bank in
   Q4.27, a Limit giving the input it clips: 16,100.6 with no FPU, 16,007.6 on the M4F, a converted `float` one 965.8.
   (b) Q4.27 input alone. (c) The direct form, 3,975.7. (d) q15 input in q15's own kernel, 9,253.6, which clips sooner.
   (e) Not built. *Recommended: (a), its design Q4.27's; (e) if choice 1 is (d).*
3. **A move that passes the port.** A designer sees one design and not the move, so the kernel holds it and a Limit
   gives the table. What does the page say? (a) Section 10.3's rules for a far move: sixteen designs, each ramped over
   480 frames or more, the whole at least the sharper Q over the lower centre; they hold an input of 2.4 at four
   sections, where one step holds 0.02. (b) Ramp once over 480 frames, which holds 0.03. The static form and the meter
   cannot ramp, and have the Limit alone. *Recommended: (a).*
4. **A pair's scale.** Two sections of a band share one gain, *d*, and `float` gives them *d r* and *d / r*, *r* set by
   how far apart their corners stand. (a) *d* on each, so a table's gains differ from `float`'s; 23 of 1,347 bands do
   not fit the words and are refused, wide ones by the edges (Q 0.063 to 0.133, centres 0.029 to 0.135 of the rate).
   (b) `float`'s, refusing 217 (`words`). *Recommended: (a).*
5. **What the meter gives a host.** (a) `std::int64_t` mean squares in units of 2^-54, with `decibels()`, integers as
   `rms_meter`'s are. (b) `float` mean squares, as `loudness_meter`'s. *Recommended: (a).*
6. **What a band can hold in silence**, which the design states. (a) 0: `bound`'s sums over a grid, no proof, 300 times
   to spare, which the battery repeats. (b) A closed form in the designer, as the crossover's; none is written.
   *Recommended: (a).*
