<!-- Copyright 2026 Timothy Place -->

# The multiband model

Throwaway evidence, as the rest of this sketch is: a numpy and scipy model that prints the
signal-processing numbers the multiband design quotes, and one C++ program that runs the float
figures again on the library's own kernels. Nothing in the library builds on it and nothing is
copied from it unread. Each script answers one question and prints small tables; what it printed is
kept in `out/`, and a number quoted from here is quoted from one of those files.

It is not the library. Responses are the sections' transfer functions in double; where a claim is
about `float`, the recurrences run a frame at a time in `np.float32`, every operation in that type
and no multiply and add fused, with `g = tan(pi f)` made by numpy's `float32` tangent (a C
library's may differ in the last bit). The state-variable section is the frame of
`include/catenae/detail/svf_kernel.h` and the biquad the transposed direct form II of
`detail/biquad_kernel.h` with `src/biquad_design.cpp`'s cookbook rows, each written again in
numpy; `kernel_check.cpp` includes the two headers themselves. No fixed-point kernel runs here:
question 8 is double arithmetic. Nothing was run on Hexagon (there is no Hexagon toolchain here,
and nothing is estimated for it) or on any Cortex-M target, and no instruction was counted.

## Running

Commands are run from `docs/sketches/multiband`. The interpreter needs numpy and scipy, which the
notebooks' pinned environment has (`pip install -r notebooks/requirements.txt` at the repository's
root, in a virtual environment); `out/` was written by Python 3.13.18 with numpy 2.5.5 and scipy
1.18.1, the two pins; `q5_bank` and `q9_bank_motion`, whose tables of held bands were added since, were
run again under numpy 2.5.3, and every line they had before came out the same. A system `python3` without scipy does not run the model: name the
environment's interpreter with `PYTHON`.

```sh
model/run.sh                                  # every script
model/run.sh q3_centres q7_limits             # the ones named
PYTHON=/path/to/python model/run.sh           # with another interpreter
model/kernel_check.sh                         # the float figures on the library's kernels (g++, clang++-18)
```

`run.sh` writes `out/<name>.txt`, sets `PYTHONDONTWRITEBYTECODE` so that no `__pycache__` is left
in the sketch, and prints each script's seconds as it ends. On four cores the nine take about
half an hour: `q8_headroom` some fourteen minutes, `q2_tree` and `q7_limits` some five each,
`q4_low_corners`, `q5_bank`, `q6_motion` and `q9_bank_motion` under a minute each, `q1_family` and `q3_centres`
seconds. `kernel_check.sh` takes about two and a half minutes. This paragraph is the only
statement of the times.

Run twice here, `run.sh` wrote the same files byte for byte. The first line of
`out/q1_family.txt` names the numpy that wrote it; an earlier state of the first eight scripts, run under
numpy 2.5.3 and under 2.5.5, differed in that line alone. Another machine's maths library may move
a last printed digit of the `float32` figures. `out/kernel_check.txt` is this host's and these compilers' (x86-64, g++
13.3.0 and clang 18.1.3).

| File | What it is |
|---|---|
| `common.py` | The family's transfer functions, the sections and the tree as recurrences over lanes and as scipy's digital filters, the tone fit, and a recurrence as matrices (for noise through a filter that moves). |
| `bands.py` | Band centres: the base-10 series, its labels, the nominal maker in two forms (a tolerance, a table of labels), the log-even maker, crossovers, band edges, and what of a list lies past Nyquist. |
| `bank.py` | A Butterworth band-pass on state-variable sections from two edges, or from a centre and a Q. |
| `q1_family.py` to `q9_bank_motion.py` | A question each, below. |
| `kernel_check.cpp`, `kernel_check.sh` | The float figures of questions 2, 4 and 7 on `svf_frame` and `biquad_cascade_frame`, built with multiply and add never fused and fused. |
| `run.sh` | Runs the nine, or the ones named, and writes `out/<name>.txt`. |
| `out/` | What they printed. |

## 1. The family of orders 1 to 16

*What are the two sides at each order, what does a split cost on state-variable sections, what does
the sum do, and what happens when the bands' gains differ?* (`model/run.sh q1_family`)

- Odd orders are a Butterworth pair, even orders Linkwitz-Riley. The high side is inverted at 2, 6,
  10 and 14 and nowhere else. `low + sign * high` is all-pass to 1.7e-14 dB at every order, and
  each side is within 1.1e-13 of `scipy.signal.butter`'s.
- A split shares its first section between the two sides. It costs N - 1 second-order sections at
  an even order N (LR4 3, LR8 7, LR16 15) and N - 1 second-order sections and one one-pole at an odd
  one (order 3: 2 + 1). The split needs a one-pole at the odd orders alone; orders 4, 8, 12 and 16
  need none anywhere. One section of Q 1/2 stands in for a one-pole (its low - high is the
  first-order all-pass to 4.6e-16 in double and 3.6e-07 in `float32`).
- The compensating all-pass needs a one-pole at 2, 6, 10 and 14, and at an odd order by the sign of
  its high side: with the sign the tables take (not inverted) an odd order's all-pass has none at 1,
  5, 9 and 13, and with the high side inverted every odd order's has one where the other sign has
  none (order 3: a section of Q 1 not inverted, a one-pole inverted). So "no one-pole in an odd
  order's all-pass" is a statement about a sign that no answer has chosen.
- The compensating all-pass is one section of Q 0.7071 at LR4 and two (Q 0.5412 and 1.3066) at
  LR8. Its group delay peaks at 5.434 ms for a 100 Hz crossover at LR4 (260.8 frames at 48 kHz)
  and 12.444 ms at LR8 (597.3 frames); at 1 kHz, 0.544 and 1.247 ms; LR16 29.614 ms at 100 Hz.
- With one side 12 dB up, the sum's magnitude never leaves the range of the two gains (to 1.5e-14
  dB). At an even order the sum's phase does not move (0.000 degrees) and it stands at 7.926 dB at
  the crossover; at an odd order the phase turns 36.761 degrees, a first-order shelf's, and it
  stands at 9.255 dB. An even order summed with the wrong sign has a null at the crossover; an odd
  order is all-pass with either sign.

## 2. The compensated tree

*What does D'Appolito's tree cost for 2 to 10 bands, does its sum stay all-pass, and is another
order of splits cheaper?* (`model/run.sh q2_tree`)

Four layouts of crossovers: between the lowest IEC octave centres from 31.6 Hz ("octave"), a third
of an octave apart about 1 kHz ("third"), a third of an octave apart from 22.4 Hz up ("low third",
the lowest third-octave bands' edges) and evenly in the logarithm from 40 Hz to 12 kHz ("wide").

- The tree splits at the middle crossover, the smaller half below, and each side passes through
  the all-passes of the crossovers the other side goes on to split at. At LR4 it costs 3, 7, 11, 16,
  21, 26, 31, 37 and 43 sections a channel for 2 to 10 bands; at LR8 7, 16, 25, 36, 47, 58, 69, 82
  and 95. Uncompensated it would be 3 and 7 a crossover (27 and 63 at ten bands).
- It is the least of every tree of two-way splits that compensates in its branches, in sections and
  in states, at every count and at orders 1, 2, 3, 4 and 8. A chain that splits off the lowest band
  each time equals it at 2 and 3 bands and costs more beyond: 63 against 43 at ten LR4 bands, 135
  against 95 at LR8.
- Its sum is all-pass: within 2.3e-14 dB from the responses at every layout. As recurrences in
  `float32` it is within 0.00080 dB at LR4 and 0.00093 dB at LR8 over 2 to 10 bands and the four
  layouts; the worst layout is the low one, and over the other three it is 0.00030 and 0.00037 dB.
  In double the recurrence is within 9.7e-13 dB at LR4; LR8's 7.6e-07 dB at the low layout is what
  20,000 frames to settle leave of the start (7.1e-07 dB at ten bands falls to 2.2e-10 with 60,000,
  by the same tree as scipy's filters).
- It must be compensated, and the balanced tree far more than a chain. With no all-pass an LR4
  chain dips 4.51 dB with crossovers an octave apart and 38.79 dB a third of an octave apart (eight
  bands); the balanced tree with none dips 25.21 dB at four LR4 bands an octave apart and 29.29 dB
  at five (the chain: 4.50 and 4.51), and 35.25 dB at four LR8 bands a third of an octave apart.
  These are the deepest of the grid's 4,000 frequencies; a notch's floor is as deep as a grid lands
  on it.

## 3. Band centres

*Which centres does the nominal maker give, what does it refuse, and where do the crossovers fall?*
(`model/run.sh q3_centres`)

The series and its labels are **recalled, not read**: IEC 61260-1:2014's base-10 centres
(1000 times 10^(3n/10) for octaves, 10^(n/10) for third-octaves) and the nominal labels of the R10
series as the standard is remembered to list them. Neither standard's text was to hand.

- `(10, 31.5, 16000)` gives the ten octave centres 31.623 to 15848.932 Hz and `(31, 20, 20000)` the
  31 third-octave centres 19.953 to 19952.623 Hz, in both forms of the rule below.
- The rule is modelled in two forms, for the design to choose between in these words. A
  **tolerance**: an end is found when it is within 1 % of an exact centre of the series, whatever
  number was written. So it takes numbers that are no label ((10, 31.9, 16000), (10, 31.31, 16000),
  (10, 31.5, 15700), (10, 31.5, 16007)) and centres in any decade ((11, 31.5, 31500), (43, 1.25,
  20000)). A **table of labels**: an end is found when it is exactly a label, the 11 octave labels
  16 to 16000 Hz or the 34 third-octave labels 10 to 20000 Hz (the table's range is this model's
  choice); it refuses every one of those six.
- Both refuse, each by name: a count that is no whole number or is below 1; an end that is not a
  finite frequency above 0 (a NaN, an infinity, 0, a negative); ends out of order; an end found in
  neither series (31.25, 30, 32, 15000 Hz); and ends that are not the count apart
  (`(10, 31.5, 8000)`, `(31, 20, 16000)`, `(24, 80, 12000)`). A count of 1 with both ends at one
  centre gives that centre, of the octave series where it is an octave centre; that too is a choice.
- The tolerance is a choice. A label is at most 0.953 % from its centre (16 and 16000 Hz), so 1 %
  clears the furthest label by 0.047 % of the centre; 32 and 64 Hz, sometimes written for the 31.5
  and 63 Hz bands, are 1.193 % and 1.433 % off and are refused at 1 % and found at 2 %, as 31.25 and
  15.625 are. Half a third-octave step is 12.2 %, so no tolerance below that is ambiguous. The
  test with every operation in `float32` finds each label and refuses the same four.
- The log-even maker copies its two ends and spaces the centres between evenly in the logarithm;
  `log_even(10, 31.5, 16000)` differs from the nominal list by -0.388 % to +0.953 %. The ends must
  be copied and not computed: the formula at the last index gives 15999.9971 in `float32` for
  (10, 31.5, 16000) and 20000.002 for (31, 20, 20000). It refuses, each by name, a count that is no
  whole number or is below 2, an end that is not a finite frequency above 0, ends not ascending
  (equal ends among them) and ends whose ratio is not finite.
- The octave list's nine crossovers, the geometric means, are 44.668, 89.125, 177.828, 354.813,
  707.946, 1412.538, 2818.383, 5623.413 and 11220.185 Hz, which are the bands' edges.
- The makers work in hertz and know no rate, and the list carries neither its series (so no band's
  width) nor a rate. A band's edges need the series, a vocoder's a Q, and a design cycles per
  sample: the design must say where the series and the rate enter. At 44.1 kHz no centre or
  crossover of either standard list is past Nyquist, and one band of each (the 16 kHz octave, the
  20 kHz third-octave, upper edge 22387.2 Hz) has its upper edge past it; at 16 kHz four centres
  and four crossovers of the 31 are past it. The makers as modelled never refuse a band for a rate.

## 4. Low corners in float

*How far does a low crossover or a low band-pass drift in `float32`, on state-variable sections and
on direct-form biquads?* (`model/run.sh q4_low_corners`)

- A two-way LR4 at 20 Hz and 48 kHz: the sum is within 0.00061 dB of 0 dB on state-variable
  sections and within 0.1616 dB on transposed direct form II biquads with the cookbook's rows
  rounded to `float32` (the worst of the corner and ten within 2 % of it; 264 times). At 96 kHz,
  0.00145 dB against 0.6288 dB.
- At 100 Hz and 48 kHz, 0.00010 dB against 0.0070 dB.
- A third-octave Butterworth band-pass of order 6 at the 20 Hz centre: within 0.00446 dB of its
  design on sections and 0.6049 dB on biquads at 48 kHz; 0.00792 dB against 2.2781 dB at 96 kHz.
- The reason printed with it: at 20 Hz and 48 kHz a direct form's 1 + a1 + a2 is 6.841224e-06, and
  the rounded row's is 0.19 % off it.

## 5. The band-pass bank

*How is a band designed, what does it pass at its edges and its neighbours, what happens near
Nyquist, what would an RTA read, and can it say a vocoder's bank?* (`model/run.sh q5_bank`)

No class of IEC 61260-1 is claimed and no mask is quoted: the mask was not read.

- Two numbers say a band at any order: `g0 = sqrt(tan(pi f1) tan(pi f2))` and
  `d = (tan(pi f2) - tan(pi f1)) / g0` from its edges, or `g0 = tan(pi fc)` and `d = 1 / Q`. One,
  two or three sections (orders 2, 4, 6) follow from the Butterworth prototype; they match
  `scipy.signal.butter`'s band-pass to 1.3e-10 over every octave and third-octave band at 48 kHz.
  Both edges read -3.0103 dB at every order.
- A third-octave band at 1 kHz reads -7.03, -12.41 and -18.29 dB at the next band's centre below at
  orders 2, 4 and 6, and -12.57, -24.65 and -36.96 dB two bands below.
- Near Nyquist: at 44.1 kHz the 20 kHz third-octave band (upper edge 22387 Hz) and the 16 kHz
  octave band have an edge past Nyquist, which the bank holds at 0.49 of the rate (D3, below). At
  48 kHz the 20 kHz third-octave band's lower
  skirt is short of the analogue filter's by 1.60, 3.83 and 6.12 dB at the 16 kHz centre (orders 2,
  4, 6), and the 16 kHz band's by 0.85, 2.02 and 3.19 dB; at 96 kHz the 20 kHz band's by 0.30, 0.70
  and 1.09 dB.
- An analyzer at 44.1 kHz (D2). Read by its centre, the 20 kHz third-octave band is 477 Hz wide of
  the 4604 its edges ask and reads pink noise 9.64 dB low at order 6, the 16 kHz band 4.45 and the 8
  kHz band 0.78. With its upper edge held at 0.49 of the rate it is 3826 Hz wide and reads 0.51 dB
  low, and the bands below it are the list's. At 48 kHz by their centres the 20 kHz band reads 6.92
  dB low.
- The held band (D3), its upper edge at 0.49 of 44.1 kHz. The 20 kHz third-octave band is 3826 Hz
  wide of 4604, a Q of 5.1233 where the list's is 4.3334, its peak at 20661 Hz, and reads pink noise
  0.75, 0.69 and 0.71 dB under the 1 kHz band's reading at orders 2, 4 and 6. The 16 kHz octave band
  is 10389 Hz wide of 11167, a Q of 1.4988 for 1.4193, its peak at 19620 Hz, and reads 0.61, 0.34 and
  0.27 dB under. How much is the rate's: as the 20 kHz band's centre nears 0.49 of the rate half of it
  is left, and it reads 1.88, 1.93 and 1.96 dB under at 42 kHz, 2.61, 2.71 and 2.74 at 41 and 2.81,
  2.94 and 2.96 at 40.75.
- What an RTA reads: an order-6 third-octave band reads white noise 0.146 to 0.200 dB above the
  power between its own edges at 48 kHz, and pink 0.186 to 0.200 dB; order 2 reads white up to
  1.960 dB high. The analogue figures are +1.961, +0.456 and +0.200 dB at orders 2, 4 and 6.
- A vocoder's bank is the same design: 24 bands at Q 20, log-even from 80 Hz to 12 kHz, one
  section each with k = m1 = 0.050, equal to the cookbook's band-pass of 0 dB peak to 4.1e-11, a
  neighbour's centre at -18.93 dB. The kernel's least k of 0.01 holds a Q up to 100.0 at order 2,
  70.7 at order 4 and 50.0 at order 6; CatTools' vocoder takes a Q up to 200.
- A band from a centre and a Q has its width in tan(pi f), not in hertz: at 48 kHz a Q of 20 is
  fc / width 20.000 at 80 Hz, 26.514 at 9650.92 Hz and 31.422 at 12 kHz, so a vocoder's upper bands
  are narrower in hertz than their Q says. A Limit to state, or the design takes Q in the warped
  domain by name.

## 6. Motion

*What does a crossover's output do when its corner steps, and when g ramps over 48, 480 or 4,800
frames? And a bank's band stepped in Q?* (`model/run.sh q6_motion`)

The sum of a two-way crossover, which is 0 dB at rest before and after. "Step" is the largest
change of a tone's envelope from one frame to the next, against the tone; levels are the
envelope's. The law modelled (g linear frame by frame, a1 and a2 derived from it every frame, k and
the mixes fixed) is, by reading and not by running it, what `svf_kernel.h`'s `svf_ramp_row` and
`svf_derived` do in `float` for a corner that moves.

- A 6 % move at 1 kHz, LR4: a step design jumps the output by -37.7 dB of a tone at the old corner
  and the level dips 0.24 dB, back within 0.1 dB in 27 frames; a ramp of 480 frames holds the jump
  to -69.0 dB and the level within 0.01 dB.
- An octave up at 1 kHz, LR4, tone at the new corner: a step jumps -12.1 dB and the level falls
  4.59 dB; a ramp of 48 frames -28.9 dB and 1.31 dB; 480 frames -47.6 dB and 0.15 dB; 4,800 frames
  -67.4 dB and 0.02 dB. An octave down swells: +3.69 dB at the old corner for a step, +0.26 dB
  over 480 frames.
- LR8 moves further: an octave up at 1 kHz falls 8.93 dB for a step and 0.32 dB over 480 frames;
  an octave down swells 5.70 dB for a step and 0.72 dB over 480 frames.
- The corner tones are not the worst. Over 49 tones three octaves either side, an octave's move at
  1 kHz over 480 frames takes an LR4 to +0.43 dB (at 648 Hz, going down) and -0.22 dB (at 1297 Hz,
  going up), and an LR8 to +1.53 dB (at 707 Hz) and -0.73 dB (at 1297 Hz): a 480-frame ramp holds
  an LR4 within about 0.4 dB and an LR8 within about 1.5 dB for an octave at 1 kHz.
- A ramp counted in frames is shorter against a low corner's own time: an octave up at 100 Hz over
  4,800 frames still moves a tone at the new corner 0.15 dB (LR4), last out of 0.1 dB 2,539 frames
  in. White noise moves far less than a tone: at most 0.021 dB under any ramp of 480 frames at LR4
  and 0.041 dB at LR8.
- A band of the bank stepped from Q 20 to Q 5 at 1 kHz, one section: the tone at the centre jumps
  to +11.96 dB of the new design's level and is within 0.1 dB after 428 frames; noise +5.98 dB,
  190 frames. From Q 5 to Q 20 it starts 11.96 dB low and takes 1,278 frames.
- The law behind it: a section's band output at the centre is the input times Q and its mix 1 / Q
  stands at the output, so the state holds the old Q's level and the tone starts
  20 log10(Q old / Q new) from its new level. Measured against the law: 20 to 5, +11.96 of +12.04
  dB; 200 to 20, +19.97 of +20.00; 100 to 1, +39.46 of +40.00; 200 to 0.5, the vocoder's whole
  range, +50.98 of +52.04. With the same gain at the section's input the centre tone does not move
  at all (+0.00 and -0.00 dB at every pair), and tones off the centre move instead: for 20 to 5 the
  worst overshoot is +5.09 dB (at 500 Hz) with a dip of 11.62 dB, against +11.96 dB with the mix
  at the output. The Limit of "a design that steps" is this law, not the one figure.

## 7. Limits

*Where does a dry path beside the bands null, how far do peaks rise, and what does a constant do?*
(`model/run.sh q7_limits`)

- Dry beside the bands at 50 %: LR4 at 1 kHz nulls at 1000.000 Hz, a notch 1.893 octaves wide at
  -3 dB, -129.2 dB deep on the `float32` recurrence (under -280 dB from the response); LR8 nulls
  twice, at 569.369 and 1752.811 Hz. Order 1 has none (low + high is the input); LR2 falls toward
  one at Nyquist, -21.40 dB at 10 kHz. At 25 % wet the notch is -6.02 dB. With the dry path taken
  through the crossover's own all-pass the mix is flat (0.00000 dB in `float32`).
- An odd order's sign chooses its nulls as well as its cost: order 3 nulls at 1000.000 Hz with the
  high side not inverted and has no null below Nyquist with it inverted (-21.40 dB at 10 kHz, as
  LR2); order 5 nulls at 1000.000 Hz or at 786.580 Hz; order 7 at 648.448 and 1540.388 Hz or at
  667.644 Hz.
- Peaks under squares and noise are measurements, not bounds: over 190 even periods from 8 to
  4,800 frames the bands at unity put a full-scale square up to +12.14 dB above full scale at LR4
  (ten bands, the low third layout; +11.46 dB at four bands an octave apart) and +11.90 dB at LR8
  (three bands, wide), and uniform noise up to +8.11 dB.
- The bound over every input within full scale is the sum's L1 norm, and it grows with the count
  of bands in every layout; it is no property of the family. The largest printed, over four
  layouts and 2 to 10 bands: +20.01 dB (10.01 full scales) at ten LR4 bands and +22.88 dB (13.93
  full scales) at ten LR8 bands, both with octave crossovers. At eight bands: +19.21 and +22.08 dB
  (octave), +18.95 and +21.76 dB (wide). With each band's gain moving on its own within -1 to 1 the
  bound is the sum of the bands' norms: +21.17 dB at ten LR4 bands and +24.23 dB at ten LR8 bands.
- A constant: in `float32` an LR4 at 20 Hz rests 83.5 dB under the constant short of it (the sum
  the same, the high band at rest); at 100 Hz 101.7 dB; double is exact or under -250 dB. This DC
  stall is a Limit for the design to state. A step from 0 to 1 overshoots the sum by +0.47 dB at
  LR4 and +1.34 dB at LR8 (a 100 Hz corner). A 1 kHz tone of peak 0.001 riding on a constant of
  0.5 through an LR4 at 100 Hz in `float32` keeps its gain to 0.00023 dB and its residue rises
  from -142.9 to -82.1 dB of the tone.

## 8. Fixed point, a first look

*How much headroom does each node and each band's port need?* (`model/run.sh q8_headroom`)

The L1 norm of the impulse response from the input to a node, in full scales: the most that node
reaches under any input within full scale. Double arithmetic; the fixed kernel's rounding, its
saturation and the sums of magnitudes its `make()` counts are not modelled. The norms depend on
where the crossovers are and how close together, so every figure is the largest over the corners
or layouts run, and none is a bound over every layout.

- A two-way crossover over corners from 5 Hz to 23 kHz at 48 kHz. A port's norm is largest where
  its corner is furthest from the port's own end: the high port's is 2.961 full scales at LR4 and
  4.070 at LR8 at a 5 Hz corner, and the low port's 2.627 and 3.497 at 23 kHz; the two summed,
  3.694 and 4.832. The states grow toward Nyquist as g does: the largest is 1.325 full scales at
  LR4 and 1.905 at LR8 over corners to 10 kHz, 4.300 and 5.599 at 20 kHz, and 17.301 and 21.878 at
  23 kHz.
- The order of LR8's sections matters to the nodes and not to the ports: Q 0.5412 first keeps the
  largest state at 1.905; both sections of Q 1.3066 first raise it to 3.354 and the largest joint to
  4.640.
- In a tree, over 2 to 10 bands, the largest band port by layout: at LR4 3.58 full scales
  (octave), 3.58 (third), 4.93 (low third) and 3.20 (wide); at LR8 4.86, 5.11, 7.00 and 4.54. The
  largest joint over the four is 5.07 at LR4 and 7.00 at LR8, the largest inner node 5.67 and 7.76,
  the largest state 3.28 and 4.77 (three bands, wide). So the worst layout measured needs 3 bits
  above the sample for a band's port at LR4, and at LR8 its 7.00 stands at the edge of 3. Closer
  crossovers need more: a sixth of an octave apart from 22.4 Hz the port reaches 5.63 at LR4 (3
  bits) and 8.25 at LR8 (4 bits). The bands' sum reaches 10.01 full scales at ten LR4 bands and 13.93 at ten
  LR8 bands, 4 bits.
- Against the fixed kernel's limits, in one unit, the signal's full scale. A state saturates at
  180/256 of its word and a joint at 64/256, the word 256 of the sample's full scales over an int64
  and 64 over an int32: a q15 state holds 45 and a joint 16, a q31 state 180 and a joint 64, and a
  band's port, a q15 or q31 sample, 1. A Q4.27 sample's word is 16 of a signal within 1.0, so for
  that signal a state holds 2880, a joint 1024 and a port 16. The least margin over the two-way
  corners, the section orders and the tree's four layouts: q15 2.1 times at a state (LR8 at 23 kHz)
  and 2.3 times at a joint (ten LR8 bands, low third); q31 8.2 and 9.1 times; Q4.27 131.6 and
  146.2 times.
- The largest band port at unity is over a q15 or q31 sample's full scale in every row (1.42 to 8.25
  full scales in the trees, a sixth of an octave apart the largest, 2.961 and 4.070 two-way): on the
  worst input it saturates. In Q4.27 a signal within 1.0 has four bits at the port, which hold every
  port of a design at rest, 1.94 times over the largest.
- A design that moves (E). Four bands a design two octaves apart, 100 to 2000 Hz and 400 to 8000 Hz,
  leave a port at 3.29 full scales at LR4 and 4.81 at LR8 when one takes the other's place in a step,
  against 2.51 and 3.28 at rest, and at 2.53 and 3.33 over 64 frames. From 2 to 20 kHz down to 30 to
  300 Hz a step makes a port of 13.97 and 24.99 at four bands and 23.31 and 40.49 at ten, past the 16
  of Q4.27 in the last three, with a joint of 35.70 and a state of 6.82; over 64 or 480 frames no port
  passes 6.32 nor a sum 15.73. What was met over these moves, and no bound.

## 9. A bank's band that ramps

*What does a band's output do when its centre or its Q ramps over 64, 480 or 4,800 frames, beside a
step, and is a band part way louder than either end?* (`model/run.sh q9_bank_motion`)

A band of one, two or three sections, whose g, k and mix move linearly, computed from the goal, a1
and a2 derived each frame. Seven moves, 51 tones each. "Jump" is the largest change of a tone's
envelope from a frame to the next, against the tone. `../bank/motion.sh` runs section A on the stage
and finds the same 84 rows.

- The ramp takes the click. A third-octave band at 1 kHz moved a third of an octave up jumps -29.64
  dB in a step at order 2 and -47.97 over 480 frames; an octave up -18.15 and -38.25; to 8 kHz -1.91
  and -25.52. At order 6 the same are -28.95 and -38.92, -17.23 and -29.12, -0.87 and -17.49. A band
  at 100 Hz moves so slowly itself that its step is -49.35 dB and 480 frames give -53.10.
- A Q of 20 taken to 5 at 1 kHz stands a tone at the centre at +11.96 dB in a step at order 2, +9.51
  over 64 frames, +4.23 over 480 and +1.02 over 4,800; at order 6 +11.58, +11.36, +7.55 and +2.16.
  The ramp takes the jump, +9.43 dB to -44.11 over 480 frames, before it takes the level, which waits
  for the sections' memory to fall. Taken from 5 to 20 nothing overshoots at order 2.
- A band that moves passes what lies between, as it must: a tone between the two centres stands up to
  20 dB over the louder of its two rests, more over a slower ramp, and at order 2 no tone comes out
  above +0.29 dB of its input in any move of a centre. At order 6 the most is +1.05 dB, 8 kHz to 1
  kHz over 4,800 frames.
- It is settled, within a hundredth of the tone, a ramp's length and most of the band's own settling
  after the design is set: 242 frames in a step and 629 over 480 for a third of an octave at 1 kHz at
  order 2, 548 and 939 at order 6.
- Part way (B). At order 2 a section's mix is its damping, so words part way are a band of 0 dB peak:
  no row is louder than either end, over 600 pairs drawn. At orders 4 to 8 it is so where the two
  bands have one damping `d`, and not where they differ. By their centres one Q is one `d` (+0.00 dB
  over 200 pairs an order); one centre and
  two Qs reach +3.20, +5.14 and +8.34 dB at orders 4, 6 and 8 over 200 pairs of Q 0.35 to 20, and
  both moved +11.60, +18.15 and +28.21. Q 20 to 5 is +0.01 to +0.06 dB. By their edges two bands of
  one Q have dampings of their own, and it matters where an upper edge is held at 0.49 of the rate:
  +0.00 dB over 400 pairs an order with none held, and +1.61, +1.53 and +3.20 dB over 200 with one or
  both. A pair picked for it, Q 0.353 from 7,986 to 23,218 Hz, reaches +2.76, +2.91 and +5.52 dB, and
  at order 8 one with no edge held, Q 1.618 from 17,329 to 15,172 Hz, +0.35. The two standard lists
  at 44.1 kHz, whose last band is held, are at +0.00 dB between that band and each other.
- With no input nothing grows (C): new words every frame, drawn at random, never raise the energy of
  a band's first section's memory, which a frame changes by 4 g (v0 v1 - k v1^2), v0 = 0, whatever
  the words are; and a cascade's later sections come to rest after it.

## The float figures on the library's kernels

`model/kernel_check.sh` builds `kernel_check.cpp` over `svf_frame`, `svf_derived` and
`biquad_cascade_frame` with g++ and clang++-18 at `-O2`, once with `-ffp-contract=off`, as the
battery is built, and once with `-ffp-contract=fast -mfma`. The crossovers, layouts, tones and fits
are the model's, written again; `out/kernel_check.txt` holds the four builds' text.

- With contraction off the two compilers print the same text, and it stands with the model's
  `float32`: the tree's sum over 2 to 10 bands within 0.00017, 0.00002, 0.00080 and 0.00030 dB at
  LR4 by layout and 0.00037, 0.00004, 0.00093 and 0.00030 dB at LR8 (the model: the same but
  0.00006 for 0.00004); a two-way LR4 at 20 Hz 0.00061 dB on the state-variable kernel against
  0.1616 dB on the biquad kernel (96 kHz: 0.00145 against 0.6288); the DC stall -83.5 dB at a 20 Hz
  LR4 and -101.7 dB at 100 Hz; the dry null -129.2 dB. Where the two differ is a constant of 0.001:
  its stall is the model's within 0.1 dB at four of six rows and 0.6 and 3.0 dB from it at 1 kHz
  (-123.1 for -122.5 at LR8, -138.7 for -135.7 at LR4), a level set by the last bit of g, which
  the C library's tangent and numpy's need not share.
- With multiply and add fused the direct form moves in the third digit and the state-variable
  section in the fifth decimal or not at all: the biquad's 0.1616 dB becomes 0.1618 (g++) and
  0.1605 (clang), 0.6288 becomes 0.6302 and 0.6363, the DC stall at 100 Hz -101.8 dB and the dry
  null -127.8 dB, while 0.00061 and 0.00145 stay and the tree's worsts move by at most 0.00002 dB.
  So the `float32` figures here are with contraction off; a consumer's fused multiply-add moves
  them as this file shows.

## Literature

- S. H. Linkwitz, "Active Crossover Networks for Noncoincident Drivers", J. Audio Eng. Soc. 24(1),
  1976: the family's even orders.
- J. A. D'Appolito, "Active Realization of Multiway All-Pass Crossover Systems", J. Audio Eng. Soc.
  35(4), 1987: the compensated tree.
- A. Simper, "Solving the continuous SVF equations using trapezoidal integration and equivalent
  currents", Cytomic, 2013: the section's frame, cited as `docs/design/svf.md` cites it.
- V. Zavalishin, *The Art of VA Filter Design*, rev. 2.1.2, 2020: the trapezoidal one-pole and the
  band-pass transformation. No chapter is named: the text was not to hand to check one.
- R. Bristow-Johnson, "Cookbook formulae for audio EQ biquad filter coefficients": the biquads'
  rows.
- IEC 61260-1:2014, *Electroacoustics: Octave-band and fractional-octave-band filters, Part 1:
  Specifications*, and IEC 61672-1, *Sound level meters, Part 1: Specifications*: as recalled, not
  read. The base-10 centres and their nominal labels are from memory of the former; nothing here
  rests on the latter's text.

None of the papers was read against its text for this model; the titles and issues are as recalled
and as the repository's own documents cite them.
