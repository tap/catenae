<!-- Copyright 2026 Timothy Place -->

# The fixed-point multitap's sketch

Throwaway evidence for `docs/design/taps.md` section 5 (H17: a model comes before the multitap in
q15, q31 and Q4.27), as `docs/sketches/feedback_delay_fixed/` and `docs/sketches/delay_line_fixed/`
were for their stages: nothing in the library builds on it, and nothing is copied from it unread. It
goes when CH's fourth pull request lands.

It is two programs written apart and then brought together. `model.py` is the stage in exact Python
integers, written from the text: `taps.md` sections 4.2 to 4.4 and 5, CAT-DELAY-LINE-024, 025, 027
and 028 for a tap at rest, CAT-FEEDBACK-DELAY-027 and 031 with `docs/design/feedback_delay.md` 8.2.5
for a tap's glide. `compose` is the float stage, `include/catenae/multitap.h`, transposed over the
library's own pieces: `line<S, Ch>::read` over `delay_weights`, `detail::glide_for`,
`detail::glide_step_fixed` and `detail::glide_speed_at`. Neither author read the other's source.
They meet through a scenario format and through the cases of the model's search, and `agree.py`
compares them wherever they overlap. Three reviewers then read the whole of it, and it was revised
by what they found: the last section lists each finding and what was done.

This record stands at commit `cdc5837`, where it was measured: there the library's fixed step is as
"Read this first" says, `held_step.patch` applies, and `measure.sh` and `keys.sh` write `out/`. The
commit after it puts the held step in the library (the patch's `both` variant, H19 and H20), so on a
later tree the patch does not apply, the policy this record calls the library's is the held step,
and the overflow it reports at `glide.h:204:26` is gone.

## Read this first

Section 5 says a gliding tap is `feedback_delay`'s point bit for bit and calls the step saturating.
Three things the sketch and its review found stand against reading that plainly, and they come
before everything else.

**1. The held step changes what the shipped `feedback_delay` does in fixed point.** The library's
fixed step is not saturating: it leaves int64, a signed overflow on the audio path, for designs its
designer accepts. In the library's own `feedback_delay` a chain of 11 designs over 761 frames on a
line of 20,000 frames does it, and the sanitizer stops the stage at `glide.h:204:26`. A step that
holds the point cannot be the same bits there, since there are no bits to be the same as: with
`held_step.patch` applied the stage's read point parts from the point a build with `-fwrapv`
computes 770 frames into that chain, and on 2,858 frames of the scenario's 24,835
(`out/agreement.txt`, part 7). Wherever the library's step stays inside int64, no bit of `feedback_delay` moves: its battery
passes over the patch, and the patched stage, the unpatched one and a tap agree state by state. So
"no bit of `feedback_delay` moves" is true only as "the same bits wherever the step was defined",
and the hold is a fix to a shipped stage, with a requirement and a test of its own, not a
refactoring. That is the first question.

**2. It moves the ratchet's rows past its tolerance, up on some keys and down on others.** An
earlier draft counted the held step at `-O2` and said the rows "may pass 3 %". In the ratchet's own
build, `-O3 -DNDEBUG`, its two rows that glide in fixed point pass 3 % on this host with every
variant of the patch (`out/cost.txt`): `feedback_delay_glide_q31` by 4.75 % with the patch (3.87 %
with the error spelled as a clamp, 7.97 % with the speed held too, 6.67 % with both),
`feedback_delay_glide_q15` by 5.29 % (3.62 %, 8.41 %, 6.76 %). On the four Cortex-M keys the same
two rows fall by 8.37 to 13.22 % with the patch and rise by 4.25 to 5.85 % with the clamp; on
Hexagon they rise by 1.67 to 5.70 % (`out/keys.txt`). Every checksum is HEAD's. The direction is
the compiler's choice and not the arithmetic's, and a pull request that holds the step records the
rows again on every key where they pass 3 % either way.

**3. Below the word's middle the held error is not the true error.** The held step takes the error
`position - goal` held to int64; the true difference needs 65 bits where the point is more than
2^31 frames under its goal, and the float stage's step carries it whole. From the word's least to a
goal of 2^31 - 3 frames the fixed tap is pulled by half of what `double`'s is and comes within 1 %
of its jump 15.9 to 16.9 % later (`out/model_corner.txt`). It is reached only where the point has
run under 0 frames, as the corner of `taps.md` 4.4 does. That is the seventh question.

What stands, as section 5 and section 11's stop ask:

- **The two orders are the same, bit for bit**, in both programs, on every scenario, value and
  state.
- **A tap at rest is `delay_line`'s read, bit for bit**, against the library's own stage.
- **A gliding tap is `feedback_delay`'s point, bit for bit, wherever the library's step is
  defined**, against the library's own stage with either step; and with the patch applied it is the
  patched stage's on every frame compared, the chains above included.

What that parity rests on has an edge. The library's fixed stages are compared with one tap, a new
time in every design and a longest time of at most 8,388,607 frames. Three things the multitap
adds are past it, and rest on the two programs' agreement and on `double` within the floors below,
not on a library stage: a tap left gliding while other taps are retimed and a design that keeps its
time (H10) with the rescale of H11 beside it; lines of 2^23 to 2^31 frames; and reads under
`feedback_delay`'s least time. The library's battery for the fixed multitap should be written again
from the requirements with cases for each, on input that is not zeros.

| File | What it is |
|---|---|
| `model.py` | The model, a mode a number: `run` (the scenarios), `orders`, `steps`, `coverage`, `state`, `designer`, `floor-rest`, `floor-glide`, `corner`, `search`; and what it writes for the other programs: `scenarios`, `fuzz`, `cases`, `replay`, `double-rows`, `rest-cases`. Standard library only (`designer` checks one constant with mpmath where it is installed). |
| `scenarios.txt` | `model.py scenarios`: 336 scenarios of 86 bases, each base in both orders and with both steps. |
| `undefined.txt` | `model.py scenarios undefined`: the 12 scenarios whose library step leaves int64, with that step. |
| `kernel.h` | The composition's arithmetic: `multitap.h`'s `take_design`, its hold and its two orders, over the library's fixed read and fixed glide. |
| `held_step.h` | The two steps as policies: the library's, and the held one. |
| `compose.cpp` | `compose`: `run` (the scenarios), `stages` (a tap against `delay_line` and `feedback_delay`, and the two orders), `sizes`, `search`, `worst` (an adversary), `replay` (the model's search), `feedback` (a scenario through the library's own `feedback_delay`). |
| `library.cpp` | `library`: the library's own `multitap<double>` and `delay_line` beside the model's transcriptions of them (`double`, `rest`). |
| `smoke.txt` | The composition's own 14 scenarios. |
| `held_step.patch`, `held_tree.sh` | The held step as a change to the library, and `feedback_delay`'s battery and the multitap's over a tree with it applied. |
| `cost.cpp`, `cost.sh` | What the held step costs `feedback_delay` gliding, in instructions, by callgrind, in the ratchet's build: the ratchet's own two rows and two workloads of the sketch's. |
| `build.sh` | Builds `compose` five ways (`-O2`; the undefined-behaviour sanitizer; `-O2 -fwrapv`; `-O2` with the speed held too; the sanitizer over the patched headers), `library`, the cost programs and the ratchet's rows. |
| `keys.sh`, `keys.py` | What the held step costs `feedback_delay` on the ratchet's five QEMU keys: the stage's fifteen ratchet rows in HEAD's tree and each variant's, counted by `scripts/icount.py`, and their table. Not a step of `measure.sh`: it wants the keys' toolchains. |
| `agree.py` | The model against the composition: scenarios, drawn scenarios, the search case by case, the sizes, the library's own stage beside a tap with and without the patch, and the library's `double` and `delay_line` beside the model's. |
| `measure.sh` | Everything, in one run, into `out/`. |
| `out/` | Each output as recorded; every number below is in one of them. |

## Reproducing

From the repository's root, with the library built at the boundary level in `build-merge`
(`CATENAE_BUILD` names another build tree), g++ 13, Python 3, valgrind and git. `BIN` is any scratch
directory; nothing but `out/` is written inside the repository, and two processes run at a time at
most.

```sh
docs/sketches/multitap_fixed/measure.sh BIN                 # every step: about two hours
docs/sketches/multitap_fixed/measure.sh BIN build agree     # or steps by name
```

Its steps are `build`, `agree`, `held`, `model`, `stages`, `worst`, `cost` and `search`. Every draw
is seeded and no output holds a time or a path of the machine, so a second run should write the
same files. The sketch as it stood before its review was run twice from scratch and did, but for
one line that names the tree; the outputs recorded here are of one run, its first three steps in
one sitting and the rest in another. The search is most of the time: each of its runs glides to
rest. One command at a time:

```sh
cd docs/sketches/multitap_fixed
./build.sh BIN
python3 model.py run scenarios.txt
BIN/compose run scenarios.txt                  # the same lines
python3 model.py run FILE --dump NAME          # every output value; --trace NAME, every state
BIN/compose run FILE --dump NAME               # and --trace NAME, the same rows
python3 agree.py BIN out
python3 model.py MODE                          # orders, steps, coverage, state, designer,
                                               # floor-rest, floor-glide, corner, search
BIN/compose stages; BIN/compose sizes
BIN/compose search RANGE STEP 3000             # RANGE multitap or feedback, STEP library or held
BIN/compose worst RANGE STEP 200 20000
BIN/library double; BIN/library rest FILE      # FILE from python3 model.py rest-cases FILE
./held_tree.sh OUT [clamped|speed|both]
./cost.sh BIN
./keys.sh BIN PLUGIN [KEY ...]                 # after measure.sh's held step; then python3 keys.py
```

## The scenario format

Plain text, one directive a line, tokens separated by one space, `#` lines comments.

```
scenario <name>
format <q31|q15|q4_27>
read <truncated|linear|hermite>
step <library|held>
order <frames|chunks>
taps <T>
chunk <C>
longest <L>
input <seed>
call <n> <glide_frames> <whole_0> <fraction_0> ... <whole_T-1> <fraction_T-1>
end
```

One channel. The line is `line_frames_for<Read>(L + C - 1)` frames, zeroed at the reset. Each call
takes up a design by the stage's own rule (only a tap whose held time is new takes it up, gliding to
it or, at a glide of 0, jumping) and then runs n frames; the first call's design is the one the
stage is made and reset with. A fraction counts 2^-32 frames. `frames` runs a frame at a time;
`chunks` writes at most C frames and then reads them tap by tap. Input sample i is drawn from
state_0 = seed, state_(i+1) = (state_i 1664525 + 1013904223) mod 2^32: the int32 of state_(i+1) in
q31 and Q4.27, the int16 of its top 16 bits in q15. The output is T values a frame. A scenario's
digest is FNV-1a 64 over each output value as the 4 little-endian bytes of its int32, q15
sign-extended; `run FILE` prints `<name> <digest>` a line. `--trace NAME` prints a row for each
frame and tap, `frame tap position speed gliding sigma frames fraction`: the tap after the frame and
the read the frame took, held to the line; `--states` prints one digest of those rows a scenario.

A call whose time is past the scenario's longest is a design made for a longer line, which the stage
holds to the line it has. A scenario whose longest time is past 2^22 frames is run by the model with
no ring, each read over the whole input and the frames before it zero; the composition runs it over
pages of the system's that are zero until written.

A base that glides first runs enough frames at rest to fill its line, so that a gliding read is of
input and not of the reset's zeros. `model.py coverage` (`out/model_coverage.txt`) counts, for every
base, the gliding tap-frames whose value is not 0, and fails where a base glides and reads none:
of the 86 bases every one that glides reads input while it does. A glide is started at every sigma
from -4 to 20; 29 bases take a speed to a narrower scale in the middle of a glide and 41 to a wider
one, each followed by a gliding read that is not 0; and no read and sigma has gliding frames and
none of input.

## The two steps

Section 5 calls the fixed-point step saturating. The library's is not, and every piece of the
sketch names which step it runs.

- **`library`** is `detail::glide_step_fixed` as the library has it, with the error `position -
  goal` as `feedback_delay` computes it. The point moves by `position + size` or `position - size`
  in the int64 with no hold. Where either leaves int64 the behaviour is undefined in C++; the model
  counts it and goes on with the two's complement word, which a build with `-fwrapv` computes too.
- **`held`** is the same step with two holds: the point moves by `detail::glide_moved`, as the float
  step's does, so it is held to its word, [-2^31, 2^31) frames; and the error is held to int64. A
  goal is a time and must not be negative, which is the held error's precondition (it forms the
  word's least plus the goal): the difference then leaves the word only downward, where it is taken
  as the word's least. The float step does not hold its error, so there the two laws differ (the
  third point above).

The step's other sums, 2 v + a e and the new speed, are not held by `held`. Whether they should be
is the second question below; `compose_bounded` is `held` with the new speed held to 2^61 as well.

## What it measures

### The two orders (section 11's stop)

**The stop does not arise: a tap read a chunk at a time is the tap read frame by frame, bit for
bit, in both programs.**

- `model.py orders` (`out/model_orders.txt`): 168 pairs (a base and a step), 2,176,192
  values a side: 0 pairs differ between the two orders, and 0 differ from the same reads with no
  ring. The check bites: on a line one frame shorter, 12 of the 168 differ a chunk at a time and 0
  frame by frame.
- `agree.py` (`out/agreement.txt`): of `compose`'s own 168 pairs of orders 0 differ, in each of its
  four builds; of the 4,788 pairs among the drawn scenarios 0 differ, in the model and in `compose`.
- `compose stages`, its part 4 (`out/compose_stages.txt`): 1 to 8 taps, some retimed and some kept
  by each design, every output value and after every call every tap's state compared. Over 27 rows
  (three formats by three reads; 300 cases a row on lines of 300 to 60,000 frames with each step,
  and 100 cases a row at the multitap's longest time with the held step) 0 values and 0 states
  differ.

The states agree too, not the outputs alone: `agree.py` compares every tap's point, speed, flag,
sigma and read on every frame of every scenario between the two programs, and 0 scenarios differ.

### A tap's state and the design, in bytes

`model.py state` from the layout and `compose sizes` from `sizeof` (`out/model_state.txt`,
`out/compose_sizes.txt`; `agree.py` compares the two: 0 of 10 differ).

| | Truncated | Linear | Hermite |
|---|---:|---:|---:|
| A tap's state in q15, q31 and Q4.27 | 56 | 56 | 64 |
| in `float` (`multitap.h`) | 48 | 48 | 56 |
| in `double` | 72 | 80 | 96 |
| Eight taps of one channel, the line and the count gliding, fixed | 472 | 472 | 536 |

A fixed tap is the point, the goal and the speed, 8 bytes each; the glide's word, 12 (the mantissa,
the shift and sigma); the flag, 4; and the read it rests at, 12, 16 or 24. Eight Hermite taps and
the line are 472 bytes in `float` and 792 in `double`.

| Taps | 8 | 16 | 61 | 62 |
|---|---:|---:|---:|---:|
| A fixed design | 84 | 148 | 508 | 516 |

61 taps are the most a fixed design holds in 512 bytes, as section 4.2 says.

### A tap at rest against `double`

`model.py floor-rest` (`out/model_floor_rest.txt`): the largest error in the last bit against the
same read in `double` on the same integer input, noise to 0.89 of the format's one, 4,000 frames a
fraction and seed, three seeds. A tap at rest is `delay_line`'s read, so this is the quantity
CAT-DELAY-LINE-027 states, measured on the model's own noise and not on the battery's input: the
battery that pins the requirement measures 0.500, 4.275 and 0.681 at its seven fractions.

| | q15 | q31 | Q4.27 | CAT-DELAY-LINE-027 states |
|---|---:|---:|---:|---|
| Truncated | 0 | 0 | 0 | a copy |
| Linear, the requirement's seven fractions | 0.5000 | 2.2541 | 0.5878 | |
| Linear, 200 drawn fractions | 0.5000 | 2.2567 | 0.6053 | |
| Hermite, the seven fractions | 0.5000 | 4.1054 | 0.7079 | 0.5001, 6 and 1 |
| Hermite, 200 drawn fractions | 0.5000 | 5.9456 | 0.8050 | |
| Hermite, the bound over 200,211 fractions for any input to 0.89 | 0.500107 | 7.512571 | 0.938286 | |
| Hermite, what an input found reaches, against `double` | 0.500105 | 7.512571 | 0.938282 | |

The bound is the weights' distances from the exact ones, summed (3.9396 of Q1.30's last bit at a
fraction of 45291376 / 2^32, the largest one weight's 1.9698), times the peak, and the half bit of
the read's one rounding. It is not passed, and it is approached: at that fraction, four frames each
within 127 of the peak and signed as the distances or against them, the best of 250,000 draws a
sign, read within 0.000005 of the last bit of the bound in each format, inside the word. So the
requirement's 6 holds for noise at its seven fractions and is not a bound over fractions and
inputs: an input reads 7.51 from `double` in q31, and 0.500105 in q15, past its 0.5001. The
library's own `delay_line`, in fixed point and in `double`, reads the same from those three inputs
and from the noise at the seven fractions (`library rest`, `out/agreement.txt` part 8: 0 of 183
cases differ). That is the fifth question.

### A gliding tap against `double`

`model.py floor-glide` (`out/model_floor_glide.txt`), the held step beside the float stage's glide
in `double`. The `double` column is the model's transcription of the library's `double` designer
and step; `library double` runs the rows through the library's own `multitap<double>`, and through
its designer and step with no stage where no host holds the line, and `agree.py` compares them:
0 of 31 rows differ (`out/agreement.txt`, part 8).

| `glide_frames` | sigma | Jump, frames | 1 % on step, fixed and `double` | Ends on, fixed and `double` | Sooner | Largest distance, frames |
|--:|--:|---|--:|--:|--:|--:|
| 1 | -4 | 900 to 100 | 2, 2 | 5, 5 | 0.00 % | 7.870e-08 |
| 16 | 0 | 2000 to 3000 | 17, 17 | 59, 59 | 0.00 % | 1.090e-07 |
| 480 | 4 | 3000 to 2000 | 481, 481 | 1,734, 1,734 | 0.00 % | 5.262e-08 |
| 4800 | 8 | 4800 to 9600 | 4,801, 4,801 | 18,399, 18,404 | 0.03 % | 9.583e-07 |
| 48000 | 11 | 4800 to 9600 | 48,001, 48,001 | 176,556, 177,412 | 0.48 % | 1.351e-06 |
| 2^20 | 16 | 1000 to 2000 | 1,048,576, 1,048,576 | 3,166,655, 3,188,697 | 0.69 % | 6.594e-06 |
| 1 | -4 | 1 to 2,000,000,000 | 2, 2 | 7, 7 | 0.00 % | 1.956e-01 |
| 4800 | 8 | 2,000,000,000 to 1 | 4,801, 4,801 | 28,051, 28,055 | 0.01 % | 2.041e-02 |

Sixteen rows in all. The steps are counted from 0, as `feedback_delay.md` 8.2.5 counts them; the
battery that pins CAT-FEEDBACK-DELAY-035 counts from 1, one more. None overshoots. For glides of 1
to 4,800 frames over jumps of 100 to 4,800 the fixed glide passes 1 % on `double`'s step, ends on
`double`'s step or 0.03 % sooner, and its point stays within 9.604e-07 frames of `double`'s, which
is what CAT-FEEDBACK-DELAY-035 states. These are `feedback_delay.md` 8.2.5's rows where the two
tables share a row.

**Past that range the point's distance from `double` grows with the jump.** The glide's word is a
mantissa of 32 bits, so the two glides' shapes differ by about 2^-32 of the jump. The same output's
second table, the largest distance over a glide from 1 frame to 1 + the jump:

| `glide_frames` | sigma | Jump 4,800 | 48,000 | 1,000,000 | 8,388,606 | 100,000,000 | 2^31 - 4 | Of the jump times 2^-32 |
|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| 1 | -4 | 4.685e-07 | 4.694e-06 | 9.780e-05 | 8.204e-04 | 9.780e-03 | 0.2100 | 0.4201 |
| 20 | 0 | 2.189e-08 | 2.256e-07 | 4.724e-06 | 3.963e-05 | 4.725e-04 | 0.01015 | 0.0203 |
| 480 | 4 | 2.533e-07 | 2.515e-06 | 5.238e-05 | 4.394e-04 | 5.238e-03 | 0.1125 | 0.2250 |
| 4800 | 8 | 9.583e-07 | 9.583e-07 | 1.020e-05 | 8.561e-05 | 1.020e-03 | 0.02192 | 0.0438 |
| 48000 | 11 | 1.351e-06 | 1.344e-06 | 9.336e-06 | 7.839e-05 | 9.345e-04 | 0.02007 | 0.0401 |

Where the distance is under 2e-6 frames it is about the glide's end, 2^-20 frames, which one glide
has reached and the other has not, at most 1.364e-06 frames; past that it is at most 0.4201 of the
jump times 2^-32, which is 0.21 frames at the multitap's longest jump and 8.2e-04 at
`feedback_delay`'s longest. The requirement's 2e-6 frames is first passed, among these, at a jump of
48,000 frames. What the fixed multitap states there is the sixth question.

The output while it glides, in the last bit, against two references:

| Format, read | Against `double`'s tap at its own point | Against the `double` read at the fixed tap's point |
|---|--:|--:|
| q15, linear and Hermite | 0.501 | 0.500 |
| q31, linear | 1,840.777 | 2.165 |
| q31, Hermite | 843.457 | 4.334 |
| Q4.27, linear | 115.049 | 0.596 |
| Q4.27, Hermite | 52.716 | 0.715 |

Each is the largest of three glides (20, 480 and 4,800 frames) on noise to 0.89 of the format's
one. The second column is the read's own floor at a moving fraction, and is what a test of the
fixed arithmetic against a model at the same point would see. The first is what a listener's
comparison with the `double` stage sees: the two points' distance, up to 9.6e-07 frames here, times
the input's slope, which on full-scale noise in q31 is hundreds to thousands of last bits. A
truncated read is 0 or a whole difference of two samples in the first column (29,309 of the last
bit in q15), where one point has crossed a frame and the other has not. A requirement against
`double` would be written on the second, with the points' distance stated beside it; the sixth
question asks.

### The corner across sigmas

`model.py corner` (`out/model_corner.txt`): `taps.md` 4.4's corner, a tap gliding from one time to
another and then given a third with a new `glide_frames` some frames in, the held step beside
`double`. The `double` column is `double`'s, the model's transcription, which `library double` checks
against the library's own `multitap<double>` to the frame; `taps.md` 4.4's table is `double`'s too
(CAT-MULTITAP-016). The fixed point reaches the same points and spends the same frames at its
least time, and rests sooner.

| From, to, then (frames) | `glide_frames`, then | sigma | Frames in | The point reaches, fixed and `double` | At its least time for, fixed and `double` | Rests after, fixed and `double` | Sooner |
|---|---|---|--:|--:|--:|--:|--:|
| 9,000, 3,000, 3,001 | 1,000, then 48,000 | 5 to 11 | 142 | -32,605.6, -32,605.6 | 36,673, 36,673 | 199,188, 200,030 | 0.42 % |
| 9,000, 3,000, 3,001 | 480, then 4,800 | 4 to 8 | 72 | -2,052.8, -2,052.8 | 1,520, 1,520 | 19,343, 19,348 | 0.03 % |
| 9,000, 3,000, 3,001 | 4,800, then 480,000 | 8 to 14 | 723 | -74,969.2, -74,969.2 | 437,093, 437,093 | 1,893,809, 1,919,051 | 1.32 % |
| 9,000, 3,000, 3,001 | 4,800, then 5,000 | 8 to 8 | 723 | 3,001.0, 3,001.0 | 0, 0 | 18,550, 18,559 | 0.05 % |
| 9,000, 3,000, 3,001 | 48,000, then 1,000 | 11 to 5 | 7,230 | 3,001.0, 3,001.0 | 0, 0 | 3,841, 3,841 | 0.00 % |
| 9,000, 3,000, 3,001 | 480,000, then 4,800 | 14 to 8 | 72,300 | 3,001.0, 3,001.0 | 0, 0 | 18,333, 18,338 | 0.03 % |
| 9,000, 3,000, 3,001 | 3, then 480 | -3 to 4 | 1 | -120,942.1, -120,942.1 | 478, 478 | 2,170, 2,170 | 0.00 % |
| 9,000, 3,000, 3,001 | 16, then 20,000 | 0 to 10 | 3 | -997,530.5, -997,530.5 | 27,135, 27,135 | 94,919, 95,154 | 0.25 % |
| 100, 48,100, 48,000 | 1, then 2^20 | -4 to 16 | 1 | 476,046,615.0, 2,147,483,648.0 | 0, 0 | 5,468,697, 5,746,115 | 4.83 % |
| 100, 48,100, 1,048,576 | 1, then 2^20 | -4 to 16 | 1 | 476,311,163.2, 2,147,483,648.0 | 0, 0 | 5,468,569, 5,746,071 | 4.83 % |
| 100, 48,100, 100,000 | 1, then 131,072 | -4 to 13 | 1 | 347,787,204.5, 347,787,204.6 | 0, 0 | 715,884, 718,512 | 0.37 % |

Fifteen rows in all. The first eight are the corner downward; the last three run upward from 100
frames, and the first of them is `taps.md` 4.4's own case of the point's word (a jump of 48,000 at
a glide of 1 and, a frame later, 48,000 at a glide of 2^20: 5,746,115 frames to rest in `double`,
the point held at the word's end). Where the sigma narrows, or stays, the fixed tap rests on
`double`'s frame or within 0.05 % of it. Where it widens the rest comes sooner: within E27's 0.7 %
in every row but three. At 4,800 then 480,000 it is 1.32 % sooner. In the design's case the speed,
past 2^(29 - 16) frames a frame, is held to 2^61 where the wider design is taken up, so the fixed
point turns at 476,046,615 frames where `double`'s runs to the word's end and is held there, and the
fixed tap rests 4.83 % sooner. That is the fourth question.

**The word's low end.** The same output's second table: a point at the word's least, or at -2^30
frames, and no speed, gliding to 2^31 - 3 frames, the held step with its error held to int64 and
with it carried whole, each beside `double`.

| The point starts at | `glide_frames` | The error | Within 1 % on frame, fixed and `double` | Later | First speed, of `double`'s | Largest distance of the two points, of the jump |
|---|--:|---|--:|--:|--:|--:|
| -2^31 frames | 64 | held | 76, 65 | 16.92 % | 0.5000 | 23.46 % |
| | 4,800 | held | 5,566, 4,801 | 15.93 % | 0.5000 | 21.91 % |
| | 48,000 | held | 55,636, 48,001 | 15.91 % | 0.5000 | 21.90 % |
| | each | whole | on `double`'s frame | 0.00 % | 1.0000 | 0.00 % |
| -2^30 frames | 64 | held | 70, 65 | 7.69 % | 0.6667 | 11.43 % |
| | 4,800 | held | 5,094, 4,801 | 6.10 % | 0.6667 | 10.20 % |
| | 48,000 | held | 50,922, 48,001 | 6.09 % | 0.6667 | 10.19 % |
| 0 frames | each | held or whole | on `double`'s frame | 0.00 % | 1.0000 | 0.00 % |

With the error carried whole, 65 bits, 2 v + a e stayed inside int64 in these rows, its largest
0.7882 of 2^63: nine rows, not a bound.

### The composition against each stage

`compose stages` (`out/compose_stages.txt`; its exit status is 0 only if nothing differs).

- **At rest, against `delay_line`.** Nine rows, three formats by three reads, 2,400 cases a row:
  1 to 4 taps of one line, a longest time of 1 to 60,000 frames, in both orders. 71,295,972 to
  76,570,392 values a row, 47,771,236 to 50,679,944 of them past their tap's time: 0 differ. The
  control, each tap one frame off its delay line's time, differs in 2,149,450 to 2,480,527 of
  2,912,112 to 3,101,423 values. Eight taps in the stage's shape against eight delay lines, at
  chunks of 64 and 7: 0 of 960,000 values a row.
- **Gliding, against `feedback_delay`** at no feedback and a mix of all repeats, 300 cases a row
  and 1,658,367 to 1,711,392 frames a row, a frame a call and in calls of 1 to 300 frames, frame by
  frame and tap by tap at chunks of 64 and 7; 699,815 to 767,187 of a row's frames glide where a
  frame is a call. The read point, the goal, the speed and the flag differ on 0 frames or calls, and
  every compared output is the stage's, with the library's step and with the held one, whose rows
  are the same in every column. The outputs are compared where the tap's read is at or above that
  stage's own least time.
- **Not bit for bit, by construction:** a time under `feedback_delay`'s least; a fraction at the
  longest time, which the multitap's designer refuses; a design that keeps a tap's time and brings a
  new glide, which a tap ignores (H10) and `feedback_delay` takes up (9,000 to 1,000 frames at a
  glide of 480 and, 72 frames in, the same time at a glide of 4,800: 5,999 points of 6,000 differ);
  and a jump, which leaves a tap's words where `feedback_delay` takes the design's. A time is the
  read's: a truncated read's fraction is dropped, so two designs that differ in it alone keep the
  time.

`agree.py`'s part 7 runs the library's own `feedback_delay` beside one tap on the scenarios
themselves, a frame a call: wherever the library's step stays inside int64 the state differs in 0
scenarios, under the sanitizer too (4 scenarios of `scenarios.txt` and 48 drawn
ones, 118,106 frames). With `held_step.patch` applied to the stage and the
held step in the tap, under the sanitizer: 0 differ and no report (27 scenarios, 83,888 frames), the three chains
among them, 24,835 or 24,836 frames each.

### The read point's word

**The library's step leaves int64, at the multitap's longest time under designs drawn at random,
and inside `feedback_delay`'s own range under a chain of designs of rising sigma.** The second is
in the library's `feedback_delay` in fixed point today.

*Drawn designs.* `model.py search 3000 20000 all` (`out/model_search.txt`) draws 3,000 cases a
range, a tap at rest and four designs, and `agree.py` replays the same cases through `compose`
(part 5 of `out/agreement.txt`): the two print the same line for every case, in every build.

| Range | Step | Cases | What happens |
|---|---|--:|---|
| The multitap's, times to 2^31 - 3 | library | 3,000 | 58 leave int64: the point first in 45, the error first in 13. The first is case 9, the point, in its fourth design, frame 4,467, where the sanitizer's build stops at `glide.h:204:26` |
| | held | 3,000 | the point held in 45 and the error in 13; 2 v + a e and the speed leave int64 in 0; the sanitizer silent |
| `feedback_delay`'s, times to 8,388,607 | library | 3,000 | 0 leave int64; the sanitizer silent |
| | held | 3,000 | nothing held; the same lines as the library's step |

`compose search RANGE STEP 3000` (`out/compose_search.txt`) is the composition's own search, other
draws, each run glided to rest.

| Range | Step | Steps | What happens |
|---|---|--:|---|
| The multitap's | library | 64,964,502,745 | the move leaves int64 in 16 runs (first in run 3) and `position - goal` in 11 (first in run 270); 27 runs stopped. The sanitizer's build stops in run 3 at `glide.h:204:26` |
| | held | 65,741,562,810 | the move held on 84,494,481 frames in 16 runs, the error on 14,030,039 in 11; 2 v, 2 v + w and v - a (2 v + w) leave int64 on 0 frames; the largest \|2 v + w\| 0.9035 of 2^63; \|v\| past 2^61 on 0 frames. The sanitizer's build: exit status 0 |
| `feedback_delay`'s | library and held | 55,199,076,003 | nothing leaves int64; the point from -861,814,972.165 to 916,829,314.251 frames; the two steps print the same; the sanitizer's build: exit status 0 with each |

*A chain of designs.* Drawn retimes at 8,388,607 frames never leave the word. `compose worst`, an
adversary that may take a new design on every frame (`out/compose_worst.txt`), does not find a way
out there either, but it looks only 200 frames deep, and the shortest chain known there takes 761:
its silence inside `feedback_delay`'s range is not evidence (223,300,071 steps, the point from
-1,276,766,406.032 to 1,285,155,014.032 frames). The model's directed search finds the way out
(`model.py search`, "Directed"): a design of a wider sigma taken up in the middle of a glide keeps a
speed of up to 2^(29 - sigma) frames a frame while its pull is weaker, so each wider glide coasts
further than the last.

| Longest time | Designs | The point leaves int64 on frame |
|---|--:|--:|
| 20,000 frames | 11, over 761 frames | 761 |
| 480 frames | 13, over 1,173 frames | 1,173 |
| 8,388,607 frames, `feedback_delay`'s longest | 5, over 1,466 frames | 1,466 |
| 2^31 - 3, the multitap's, the rule's chain | 2 | 1,492 |
| 2^31 - 3, the adversary's: two designs on consecutive frames | 2 | 3 |

The rows are one rule's chains and not the shortest there are; the last is the shortest `compose
worst` found at the multitap's range (at rest at 1,073,741,822 frames; to 2,147,483,644 at a glide
of 3 for one frame; then to 2,147,483,645 at a glide of 8), run again by the model.

The first, on a line of 20,000 frames: at rest at 1 frame; to 20,000 at a glide of 1 for 1 frame; to
1 at 2,047 for 308; to 20,000 at 1 for 1; to 1 at 2,047 for 309; to 20,000 at 1 for 1; to 1 at 127
for 7; to 20,000 at 255 for 11; to 1 at 511 for 20; to 20,000 at 1,023 for 36; to 1 at 2,047 for 66;
to 20,000 at 4,095. Every design is one the designer accepts. `undefined.txt` holds it as scenarios
(`runaway_`, and `fdrunaway_` at times `feedback_delay`'s designer accepts with a Hermite read),
each after enough frames at rest to fill its line, and `agree.py` runs them (parts 3 and 7 of
`out/agreement.txt`):

- `compose_ubsan` stops each of the 12 at a signed overflow: 10 at `glide.h:204:26`, the move, and
  the two `longest_down` ones at `position - goal`.
- The build with `-fwrapv` prints the model's two's complement digests and states: 0 of 12 differ.
- **The library's own stage.** `compose feedback` runs `catenae::feedback_delay` at a chunk of 1
  beside a tap. With `-fwrapv` its read point is the tap's with the library's step on every frame
  of each of the three chains it can run, 3,596 of each scenario's 24,835 or 24,836 frames gliding
  (the rest fill the line at rest before the chain). Under the
  sanitizer, the tap with the held step so that only the stage can overflow, the stage stops at
  `glide.h:204:26` in each of the three. With the held step the tap parts from the unpatched stage
  770 frames into the chain, and on 2,858 frames.
- **The patched stage.** `compose_ubsan_held` is the sanitizer's build over the headers with
  `held_step.patch` applied. On each of the three chains the patched `feedback_delay` runs to the
  end with no report, 3,618 of the chain's frames gliding, and its read point is the held tap's on
  every frame: 0 differ.

*Held against library.* Wherever the library's step stays inside int64 the two are the same bit for
bit: `model.py steps` (`out/model_steps.txt`), of 86 bases 82 are the same bit for bit and 0
differ with the library's step inside int64; 164 pairs of steps in `scenarios.txt`
and 4,776 among the drawn scenarios, 0 differing in either program; every row of `compose stages`;
and the 3,000 cases at `feedback_delay`'s range. The other 4 bases are where the library's step
leaves int64, 2 of them with a longest time inside `feedback_delay`'s 8,388,607 frames. So inside
that range the two are not the same everywhere: they part exactly where the library's is undefined.

*The step's other sums.* With the held step 2 v + a e and the new speed left int64 on 0 frames:
over the model's 2 by 3,000 cases, its directed chains, its adversary's 25 rows and its beam; and
over `compose search` and `compose worst` (at the multitap's range 226,106,080 steps 200 frames
deep, the error held on 50,542,725 and the move on 16,381,081). The largest \|2 v + a e\| is 0.9149
of 2^63, a speed held at 2^61 with the error at the word's end on its side. No speed is past 2^61
anywhere: `compose search` and `compose worst` count them exactly, 0 frames and 0 states, and the
model counts 0 new speeds past it.

The two holds alone do not make the step total; that needs the speed to stay small, and that is
shown only in part. `model.py designer` (`out/model_designer.txt`) prints, by sigma, the speed from
which 2 v + a e first leaves int64 under an error at the word's end, and the largest speed one step
gives from 2^61:

| `glide_frames` | sigma | One step from 2^61 gives at most, of 2^61 | 2 v + a e leaves int64 from, of 2^61 |
|--:|--:|--:|--:|
| 1 | -4 | 1.2467 | 1.8752 |
| 2 | -3 | 1.3921 | 1.7590 |
| 4 | -2 | 1.2753 | 1.5951 |
| 5 | -2 | 1.0099 | 1.6325 |
| 6 | -2 | 0.7864 | 1.6654 |
| 16 | 0 | 0.7821 | 1.3208 |
| 4,096 | 8 | 0.9994 | 1.1709 |
| 2^24 | 20 | 1.0000 | 1.1702 |

A design taken up leaves a speed at most 2^61 (a wider sigma holds it there, a narrower halves it or
more), so the step after any design is inside int64, at every length. From 6 frames on, one step
from 2^61 or under gives 2^61 or under again, so the speed never grows past it: a bound. For glides
of 1 to 5 frames one step can carry the speed past 2^61, to 1.39 times it at most, still under the
threshold; that a second such step cannot follow is an argument (`held_step.h`) and these searches,
not a proof, and nothing here checks it by machine.

### The held step in the library

`held_step.patch` is the held step as a change to `detail/glide.h` and `feedback_delay.h`; it
applies to HEAD (`git apply --check`, exit status 0). `held_tree.sh` (`out/held_tree.txt`) builds
`feedback_delay`'s battery and the multitap's over a tree with it applied, Release at the boundary
level with GCC 13, no warning:

| The tree | `catenae_tests_feedback_delay` | `catenae_tests_multitap` |
|---|---|---|
| the patch | 84 of 84 passed, 34 of them its fixed-point suites | 20 of 20 |
| the patch, the error spelled as a clamp (`clamped`) | 84 of 84 | 20 of 20 |
| the patch, the new speed held to 2^61 too (`speed`) | 84 of 84 | 20 of 20 |
| the patch with both (`both`) | 84 of 84 | 20 of 20 |

The fixed-point suites compare the stage bit for bit against its model, so no bit of
`feedback_delay` moves where its battery looks. The battery has no case where the library's step
leaves int64; there the patch changes the stage (the first point of this page).

`cost.sh` (`out/cost.txt`): callgrind's instructions on this host, x86-64, every program built
with the ratchet's flags, `-O3 -DNDEBUG`. Every build prints HEAD's checksum on every row.

The ratchet's own rows, `bench/icount/feedback_delay_main.cpp` at kinds 9 and 13, counted as
`scripts/icount.py --target host` counts them (inside `catenae_host_counted`, glibc's dispatch
pinned), 64,000 stereo frames of a Hermite read, the designer and the reset inside the count:

| Row | HEAD | The patch | `clamped` | `speed` | `both` |
|---|--:|--:|--:|--:|--:|
| `feedback_delay_glide_q31` | 29,741,051 | +4.75 %, +22.09 a frame | +3.87 %, +17.98 | +7.97 %, +37.02 | +6.67 %, +30.98 |
| `feedback_delay_glide_q15` | 26,608,566 | +5.29 %, +22.00 | +3.62 %, +15.06 | +8.41 %, +34.98 | +6.76 %, +28.09 |

`bench/baselines.json`'s host figures for the two rows are 29,598,982 and 26,417,340, the CI
runner's compiler and C library; HEAD counts 0.48 % and 0.72 % above them here, inside the gate. So
on the host both rows pass the ratchet's 3 % with every variant, and a pull request that holds the
step records them again.

`keys.sh` (`out/keys/`, and `keys.py`'s table of them, `out/keys.txt`): the stage's fifteen ratchet
rows on the five QEMU keys, built as the ratchet builds them and counted by `scripts/icount.py
--report-only`, in HEAD's tree and in the four trees `held_tree.sh` makes, with this machine's
arm-none-eabi-gcc 13.2.1 and Hexagon's clang 22.1.8, which are not CI's builds of them: HEAD's
counts here are within 2.86 % of `bench/baselines.json`'s on every row but the two `callmax_` ones,
which are counted here as whole runs and not as their worst call. The two rows that glide in fixed
point, each variant's change from HEAD (Hexagon's are packets):

| Key | Row | The patch | `clamped` | `speed` | `both` |
|---|---|--:|--:|--:|--:|
| `m4-softfp` | `feedback_delay_glide_q31` | -11.05 % | +4.25 % | -9.56 % | -9.96 % |
| | `feedback_delay_glide_q15` | -13.22 % | +5.85 % | -11.33 % | -12.11 % |
| `m4f` | `feedback_delay_glide_q31` | -9.63 % | +4.88 % | -8.14 % | -9.09 % |
| | `feedback_delay_glide_q15` | -12.64 % | +5.65 % | -10.45 % | -11.39 % |
| `m33` | `feedback_delay_glide_q31` | -8.41 % | +5.55 % | -6.92 % | -7.85 % |
| | `feedback_delay_glide_q15` | -11.98 % | +5.31 % | -10.28 % | -11.83 % |
| `m55` | `feedback_delay_glide_q31` | -8.37 % | +5.48 % | -7.30 % | -7.72 % |
| | `feedback_delay_glide_q15` | -11.50 % | +5.66 % | -9.66 % | -10.75 % |
| `hexagon` | `feedback_delay_glide_q31` | +3.33 % | +1.67 % | +4.44 % | +3.33 % |
| | `feedback_delay_glide_q15` | +3.18 % | +2.53 % | +5.70 % | +3.79 % |

Every checksum is HEAD's, and no `float` row, no `callmax_` row and no control row moves by an
instruction. On the four Cortex-M keys the patch, `speed` and `both` count 51 to 84 instructions a
frame fewer than HEAD and `clamped` 31 to 41 more: GCC lays the whole frame out again when the step
changes, which the three fixed-point rows that never glide show too (`feedback_delay_hermite_q15`,
`_hermite_q31` and `_ramp_q31` move by -3.07 to +2.26 % there, the step not run at all; one of them
passes 3 %, `m4-softfp`'s `feedback_delay_hermite_q31` at -3.07 %). So the held step's cost is not
a property of its arithmetic that the keys agree on: it is 22 instructions a frame dearer on the
host, 3 to 9 packets dearer on Hexagon, and cheaper on every Cortex-M key in three of its four
spellings. The rows are recorded again either way.

The sketch's own workloads, one channel, 128,000 gliding frames each, instructions a frame over
HEAD's: `long` is a glide of 48,000 frames (sigma 11); `short` a glide of 7 frames (sigma -2, the
step's other branch), a design taken up every 8 frames.

| Workload | The patch | `clamped` | `speed` | `both` |
|---|--:|--:|--:|--:|
| `long`, nine rows | +7.08 to +16.03, 2.47 to 8.93 % | +4.08 to +8.03, 1.29 to 4.84 % | -11.81 to +23.22, -3.73 to 15.59 % | +9.12 to +14.02, 2.88 to 8.87 % |
| `short`, nine rows | +7.38 to +13.62, 2.44 to 8.08 % | +4.38 to +8.37, 1.32 to 4.97 % | -5.62 to +25.53, -1.70 to 14.67 % | +9.50 to +14.87, 2.86 to 8.53 % |

HEAD's frame is 148.92 to 316.89 instructions in `long` and 168.61 to 331.69 in `short`; the
output has every row, with the move and the error each alone.

One channel's counts move differently from the stereo rows' (the speed's hold is cheaper than HEAD
in three Hermite rows and dearer in the ratchet's): the compiler's choices, not the arithmetic's.
The ratchet's rows are the ones that gate.

## Where the two programs differed

Bringing the two together found no scenario on which they print different values, and none on which
a tap's state differs on any frame: the 336 scenarios of `scenarios.txt`, the composition's 14, the
12 undefined ones under `-fwrapv`, and 9,576 drawn ones (`out/agreement.txt`). What did differ was
around the arithmetic, and each is a place where it would have been easy to be wrong and not see it.

1. **A speed taken up at an equal sigma.** The composition called `detail::glide_speed_at` for
   every tap that takes a design, and the model only where the design's sigma is not the tap's, as
   `feedback_delay.h`'s `take_design` does. At an equal sigma the call still holds a speed past
   2^61, so the two texts were different functions. No scenario shows it, because no run has a speed
   past 2^61 (above). The composition now does as `feedback_delay` does. Cause: section 5 says
   "shifted by the difference of the two sigmas", and a function named for a rescale also clamps.
2. **The held step's other sums.** The model saturates 2 v + a e and the new speed at int64 where
   they would leave it, and counts it; the composition does not hold them, and argues they cannot
   leave. Three texts of "held" now exist (`compose_bounded` holds the speed to 2^61) and they print
   the same digests and states on everything run, because none of the three holds is ever reached.
   Which the library should have is the second question.
3. **What the read point does inside `feedback_delay`'s range.** The composition's header and its
   patch said the library's step cannot leave int64 inside 8,388,607 frames, from a search of drawn
   designs and an adversary that found nothing. The model's chain leaves it on a line of 20,000
   frames. Run through the composition and through the library's stage under the sanitizer, the
   model is right, and the two comments are corrected. Cause: a drawn search and a greedy adversary
   do not find a chain of eleven designs whose sigmas must rise in step.
4. **The two searches could not be compared.** Each drew its own runs (58 of 3,000 against 27 of
   3,000), so agreement was by resemblance. The model now writes its cases and both replay them: the
   same line for every case.
5. **The traces could not be compared.** The model printed a tap as it stood before a frame, three
   numbers; the composition printed it after, with its sigma and its read. Both now print the
   composition's row, and a digest of all rows, which is how the states were compared.
6. **A time the designer refuses.** For a time past the scenario's longest the model makes the
   design for a longer line and the stage holds it; the composition holds it with a warning. The
   values are the same. For a time under the read's least the model stops and the composition
   holds; no scenario has one.
7. **From which glide length the speed is bounded.** The model's search said 8 frames, the
   composition's header 6. By the bound both state it is 6, and the model now prints the factor
   (`model.py designer`).
8. **Which designs keep a time, under a truncated read.** Found in the revision after the review,
   when the drawn scenarios changed: `compose feedback` skips a scenario with a design that keeps
   the time and brings a new glide (H10's difference, by construction), and compared the times as
   written. A truncated read drops the fraction, so two designs that differ in it alone keep the
   time; one drawn scenario has them (`fuzz0403_q31_truncated`, seed 3), and the stage, which takes
   the new glide up, parted from the tap, which ignores it, on 252 of 931 frames. The rule now
   compares the read's times. It is H10's difference and no other.

## What the sketch settles from the library where section 5 is silent

Each is read from `detail/glide.h`, `line.h`, `multitap.h` or `feedback_delay.h`, and each is the
maintainer's to overturn.

1. Under a sigma below 0 the speed's magnitude is held under 2^31 frames a frame before it moves
   the point.
2. a e is one product rounded once, half up, at the speed's scale.
3. A glide ends on the error and the speed as they stood before the step, both strictly under 2^-20
   frames.
4. Hermite's weights are oldest frame first, and the largest in magnitude, which takes the sum's
   correction, is the first of equals.
5. A speed is taken to a new scale only where the sigma differs (the first difference above).
6. A tap that jumps keeps the words it had, and a tap that has never glided has sigma 0. Nothing
   reads either until the tap's next glide, which sets them.
7. A truncated read's fraction is dropped by the designer, and a time is new by its held frames and
   fraction.

## What the maintainer is asked

**1. Where the step is held, and as what.** The library's fixed step leaves int64 for designs the
designers accept: in 58 of 3,000 drawn cases at the multitap's longest time, and in `feedback_delay`
itself by a chain of 11 designs over 761 frames on a line of 20,000 frames, where the sanitizer
stops the library's stage at `glide.h:204:26`. Holding it changes what that shipped stage does on
those states, and only on those: with the patch the stage runs the chains with no report and its
point is the held tap's on every frame; without it a build that wraps reads from another point on
2,858 of a scenario's 24,835 frames.

- Hold the shared `detail::glide_step_fixed`, for both stages, in a pull request of its own before
  the multitap's fixed point, as a fix to `feedback_delay` and as H12's was for `float`
  (recommended): with a fixed-point row for CAT-FEEDBACK-DELAY-008 saying the point is held at its
  word's ends, and a test that runs such a chain under the sanitizers' leg against a model that
  holds. `feedback_delay`'s battery passes over it, 84 of 84, and no bit moves where its step is
  defined. In the ratchet's build it moves the two gliding rows past the 3 % gate on every key
  counted, up by 4.75 % and 5.29 % on the host and by 3.18 % and 3.33 % on Hexagon, down by 8.37
  to 13.22 % on the four Cortex-M keys, so they are recorded again with this reason from that pull
  request's Bench run.
- Or give the multitap a held step of its own and leave `feedback_delay`'s. No row of
  `feedback_delay`'s moves; its overflow stays, to be dealt with apart; and a gliding tap is then
  `feedback_delay`'s bit for bit only where that stage's step is defined, which is all the parity
  the sketch found in either case.

H13 rules out a shorter longest time for the multitap, and it would not help: the chain leaves the
word at 480 frames.

**2. How much the step holds.** The point and the error must be held. The step's other sums, 2 v +
a e and the new speed, left int64 on 0 frames of everything run; that they cannot is a bound from
6 frames on and an argument for glides of 1 to 5 frames.

- Hold the new speed to 2^61 as well, as a design taken up holds it, with the error spelled as a
  clamp (`both`; recommended). Then every step starts from a speed of at most 2^61 and an error
  inside the word, and no sum of the step can leave int64 at any glide length: total by
  construction, with nothing to prove. No run reaches the hold, so no bit moves: `compose_bounded`
  prints the digests and states the others print, and the battery passes. On the host's ratchet
  rows it is 6.67 % and 6.76 % over HEAD, against 3.87 % and 3.62 % for the point and the error
  alone spelled the same way: about 13 instructions a frame, 2.8 to 3.1 % more. On the four
  Cortex-M keys it is 7.72 to 12.11 % under HEAD where the point and the error alone, spelled the
  same way, are 4.25 to 5.85 % over; on Hexagon 3.33 % and 3.79 % over, against 1.67 % and 2.53 %.
- Or hold the point and the error alone (`clamped`: 3.87 % and 3.62 %), with the bound written down
  as a proof for glides of 1 to 5 frames in the design, an audit-level check of the speed against
  the threshold in the step, and a test that drives the corner states (a speed of 2^61 at sigma -4
  to -2, the error at the word's end) under the sanitizers' leg. The card would state it as a
  Limit until the proof is written.

Either way the patch's `glide_error` wants its precondition checked at the audit level (a goal that
is not negative), which the sketch's patch states in its comment and does not check.

**3. A probe set and a link gate for the fixed part.** `feedback_delay`'s fixed point added a probe
set, `feedback_delay_fixed`, with `link_gate.FeedbackDelayFixedImageHasNoSoftwareDouble`;
`delay_line`'s added ratchet rows and no probe. Nothing is measured for either choice: the sketch's
multitap is built on the host alone.

- A probe set `multitap_fixed` and its link gate (recommended): the multitap's fixed designer works
  in integers alone, the same promise `feedback_delay`'s makes, and a link gate is what holds it.
- Or ratchet rows alone, as `delay_line`'s, the `float` probe's ceilings standing for the stage.

**4. The corner in fixed point.** E27 states that a fixed glide ends up to 0.7 % sooner than
`double`'s, and a single glide does (0.69 % at 2^20 frames). A glide given a longer length in the
middle rests 1.32 % sooner at 4,800 then 480,000 frames, and in the design's own case of the
point's word (100 to 48,100 frames at a glide of 1, then 48,000 at 2^20) the speed is held to 2^61
where the design is taken up, so the point turns at 476,046,615 frames where `double`'s reaches the
word's end, and the tap rests after 5,468,697 frames where `double`'s takes 5,746,115, 4.83 %
sooner.

- A Limit of the multitap's own for the corner in fixed point, with these rows and a test that pins
  them (recommended). The corner is already the card's in `float` and `double` (section 4.4).
- Or the `double` corner's Limit alone, with fixed point said to follow `double` "within E27's
  bound", which these rows pass.

The same arithmetic is `feedback_delay`'s, whose requirement states the bound for glides from rest.

**5. The floor at rest.** A tap at rest is `delay_line`'s read bit for bit, and CAT-DELAY-LINE-027
states 0.5001, 6 and 1 of the last bit for q15, q31 and Q4.27. With noise at that requirement's
seven fractions the model measures 0.5000, 4.1054 and 0.7079; over other fractions a Hermite read
in q31 reaches 5.9456 with noise; and an input found for it, four frames just under the peak at one
fraction, reads 0.500105, 7.512571 and 0.938282 from `double`, through the library's own
`delay_line` too, against bounds of 0.500107, 7.512571 and 0.938286.

- The multitap states no floor of its own at rest: it pins that a tap at rest is `delay_line`'s read
  bit for bit, and `delay_line`'s requirement is looked at apart, since its q15 and q31 figures are
  passed by an input (recommended).
- Or the multitap states a bound over any fraction and input, which by this table is 0.5002, 7.52
  and 0.94 of the last bit.

**6. A gliding tap's distance from `double`.** CAT-FEEDBACK-DELAY-035 states the point within 2e-6
frames of `double`'s, measured over jumps of 100 to 4,800 frames. The distance grows with the jump,
at most 0.4201 of the jump times 2^-32 over what was measured: 8.2e-04 frames at a jump of
8,388,606 and 0.21 frames at the multitap's longest. And the output's error against the `double`
stage is that distance times the input's slope (1,840.777 of the last bit in q31 on full-scale
noise at a distance under 1e-6 frames), while against the `double` read at the fixed tap's own
point it is the read's floor (2.165 linear and 4.334 Hermite in q31).

- State the point's distance as a function of the jump, the larger of 2e-6 frames and half the jump
  times 2^-32, pinned over jumps to the longest; and the output's floor against the read at the
  fixed tap's point, as the fixed model's test sees it (recommended).
- Or state the 2e-6 frames inside CAT-FEEDBACK-DELAY-035's jumps alone and say nothing past them.

**7. The held error at the word's low end.** Where the point is more than 2^31 frames under its
goal, the held error is 2^31 frames and the true one is more, up to 2^32. From the word's least to
2^31 - 3 frames the fixed tap starts at half of `double`'s speed, is within 1 % of the jump 15.9 to
16.9 % later, and is up to 23.5 % of the jump from `double`'s point on the way; from -2^30 frames,
6.1 to 7.7 % later. A point is under 0 frames only in the corner of section 4.4.

- State it as a Limit beside the corner's, pinned by a test from the word's least (recommended):
  the hold is two compares, and the states are the corner's own.
- Or carry the error in 65 bits through the product, which the step already forms wide, so the law
  is `double`'s: in the nine rows measured 2 v + a e then reached 0.7882 of 2^63 and stayed inside
  int64, which is not a bound, and its cost is not counted.

## What the sketch has not done

- The fixed multitap is not counted on any key, in either order, so H15's choice of an order by
  read is not made for fixed point; section 9's item 13 leaves that to the pull request's count.
  The held step is counted on the host and the five QEMU keys with this machine's toolchains, not
  CI's: the baselines come from the Bench run of the pull request that holds it.
- The held tree is built Release at the boundary level with GCC 13 alone: no audit level, no Clang,
  no key.
- The model's floors are against `double` in Python, its own transcription of the library's `double`
  weights and glide. `library.cpp` checks the transcription against the library's own stages on the
  rows of the glide's and the corner's tables and on 183 inputs at rest; the tables' other numbers
  (the jump table, the output's error while gliding, the word's low end) are the transcription's
  alone.
- The parity with the library's fixed stages is with one tap, a new time in every design and at
  most 8,388,607 frames. Taps left gliding while others are retimed, lines past 2^23 frames and
  reads under `feedback_delay`'s least time rest on the two programs' agreement and on `double`.
- More than one channel: every scenario is one channel in, and the kernel's channels are the
  line's.
- That a speed never passes the threshold is not proved for glides of 1 to 5 frames, and the
  argument for it is not checked by machine.
- With the error carried whole, no bound on 2 v + a e is shown, and nothing is counted.

## What the review found

Three reviewers read the sketch as it stood (lenses: the arithmetic, the measurements, the held
step) and reported 19 findings. Each was checked again here before anything was changed; all 19
hold. None shows the two orders differing, or a tap that is not `delay_line`'s read or
`feedback_delay`'s point where that stage's step is defined. Finding 16 shows that the held step
changes `feedback_delay` where its step is undefined, and is the first point of this page.

| | Finding | What was done |
|--:|---|---|
| 1 | Fourteen of the 67 named bases read only the reset's zeros where they glide, all four `h11_narrow` among them (arithmetic, minor) | Confirmed: ten bases read no value but 0 and four more only at rest. Every base that glides now fills its line first; `model.py coverage` counts the gliding tap-frames whose value is not 0, by base and by read and sigma, and fails a base that glides and reads none. Both programs still agree on every value and state. |
| 2 | The point's distance from `double` grows with the jump; only the short jumps' 9.6e-07 frames was quoted (arithmetic, minor) | Confirmed. `floor-glide` prints the distance by jump to 2^31 - 4 frames; the table and the constant are above, with the sixth question. |
| 3 | What is pinned against the library's fixed stages stops at one tap, a new time in every design and 8,388,607 frames (arithmetic, note) | Confirmed, and said at the head of this page and under what the sketch has not done. No library stage can be put beside the three cases; the battery is to be written again from the requirements. |
| 4 | No scenario glided at sigma 20, and the named file started none at 11, 13 to 17 or 19 (arithmetic, note) | Confirmed. The named bases now start a glide at every sigma from -4 to 20, three bases retime a glide of 2^24 frames in the middle to and from a short one, and the drawn scenarios draw 2^24 one time in four. This found the eighth difference above. |
| 5 | The corner's `double` column was called the design's `float` table (measurements, minor) | Confirmed; it is `double`'s, and says so here and in `model.py corner`. |
| 6 | The corner table's last two rows were another scenario, and not `taps.md` 4.4's case of the point's word (measurements, minor) | Confirmed. Every row carries its own times, and the design's case is a row: 5,468,697 frames against 5,746,115. |
| 7 | "It is reached" was not what the output showed; inputs come near the bound, past the stated floor in q15 (measurements, minor) | Confirmed. `floor-rest` searches for an input and prints what it reaches: within 0.000005 of the last bit of the bound in each format. `library rest` reads the three inputs through the library's `delay_line`. |
| 8 | The patched library stage was never run on the chains that break the unpatched one (measurements, minor) | Confirmed. `build.sh` builds the sanitizer's `compose` over the patched headers and `agree.py` runs it on the chains and on every scenario with the held step: no report, 0 frames differ. |
| 9 | The glide's distance past `feedback_delay`'s range was printed and not quoted, and no question asked what the multitap states there (measurements, minor) | Confirmed; the two rows are in the table above and the sixth question asks. |
| 10 | The `double` reference is the model's own text, called "the library's own"; nothing checked it against the library (measurements, note) | Confirmed. Reworded, and `library double` runs the rows through the library's `multitap<double>`: 0 of 31 differ. |
| 11 | "`delay_line`'s numbers measured again" are measured on another input, and the frame counts differ by one from the battery's (measurements, note) | Confirmed. The text says whose noise it is, quotes the battery's 0.500, 4.275 and 0.681, and says the steps are counted from 0. |
| 12 | Only the favourable column of the gliding output's error was quoted (measurements, note) | Confirmed; both columns are above, with which one a requirement would be written against. |
| 13 | The adversary is 200 frames deep, so its silence inside `feedback_delay`'s range is not evidence, and its own shortest way out at the multitap's range is shorter than the table's (measurements, note) | Confirmed. The depth stands beside its counts, and its two-design chain is a row of the table, run by the model: frame 3. |
| 14 | What the questions ask is measured on one host; the 3 % gate they turn on was not (measurements, note) | Confirmed. The ratchet's two rows are counted on the host in the ratchet's build; `keys.sh` counts the stage's fifteen rows on the five QEMU keys in HEAD's tree and the four variants': the two gliding rows pass 3 % on every key with the patch, down on the Cortex-M keys and up on the host and Hexagon. |
| 15 | The cost was counted at `-O2`; in the ratchet's build the patch passes the 3 % gate on both gliding rows on the host, at about twice what was quoted (held step, major) | Confirmed to the instruction: 29,741,051 and 26,608,566 for HEAD, and each variant's count as the reviewer's. `cost.sh` counts the ratchet's rows and its own workloads at `-O3 -DNDEBUG`, with a short glide (sigma -2) beside the long one. It is the second point of this page. |
| 16 | The held step changes the shipped `feedback_delay`'s output on reachable states, all of them states where the library's step is undefined (held step, major) | Confirmed, and put first. The patch's text and the first question say "the same bits wherever the step was defined"; the question asks for a requirement and a test of its own. |
| 17 | The held error is not the float step's law at the bottom of the word (held step, minor) | Confirmed. `model.py corner` measures it from the word's least and from -2^30 frames, with the error held and carried whole; the seventh question asks. The text no longer says the error is held as the float step's is. |
| 18 | The two holds alone do not make the step total; the bound on the speed is not proved for glides of 1 to 5 frames (held step, minor) | Confirmed. `model.py designer` prints the thresholds and the one-step growth by sigma; the second question recommends holding the speed, and says what the other choice owes. |
| 19 | `glide_error`'s precondition, a goal that is not negative, is unguarded (held step, note) | Confirmed. Stated in the patch's comment and in `held_step.h`; the library's change should check it at the audit level, which the second question says. |
