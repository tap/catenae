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
compares them wherever they overlap.

| File | What it is |
|---|---|
| `model.py` | The model, a mode a number: `run` (the scenarios), `orders`, `steps`, `coverage`, `state`, `designer`, `floor-rest`, `floor-glide`, `corner`, `search`; and what it writes for the composition: `scenarios`, `fuzz`, `cases`, `replay`. Standard library only (`designer` checks one constant with mpmath where it is installed). |
| `scenarios.txt` | `model.py scenarios`: 260 scenarios of 67 bases, each base in both orders and with both steps. |
| `undefined.txt` | `model.py scenarios undefined`: the 12 scenarios whose library step leaves int64, with that step. |
| `kernel.h` | The composition's arithmetic: `multitap.h`'s `take_design`, its hold and its two orders, over the library's fixed read and fixed glide. |
| `held_step.h` | The two steps as policies: the library's, and the held one. |
| `compose.cpp` | `compose`: `run` (the scenarios), `stages` (a tap against `delay_line` and `feedback_delay`, and the two orders), `sizes`, `search`, `worst` (an adversary), `replay` (the model's search), `feedback` (a scenario through the library's own `feedback_delay`). |
| `smoke.txt` | The composition's own 14 scenarios. |
| `held_step.patch`, `held_tree.sh` | The held step as a change to the library, and `feedback_delay`'s battery and the multitap's over a tree with it applied. |
| `cost.cpp`, `cost.sh` | What the held step costs `feedback_delay` gliding, in instructions, by callgrind. |
| `build.sh` | Builds `compose` four ways (`-O2`; the undefined-behaviour sanitizer; `-O2 -fwrapv`; `-O2` with the speed held too) and the cost programs. |
| `agree.py` | The model against the composition: scenarios, drawn scenarios, the search case by case, the sizes, and the library's own stage beside a tap. |
| `measure.sh` | Everything, in one run, into `out/`. |
| `out/` | Each output as recorded; every number below is in one of them. |

## Reproducing

From the repository's root, with the library built at the boundary level in `build-merge`
(`CATENAE_BUILD` names another build tree), g++ 13, Python 3, valgrind and git. `BIN` is any scratch
directory; nothing but `out/` is written inside the repository, and two processes run at a time at
most.

```sh
docs/sketches/multitap_fixed/measure.sh BIN                 # every step: about an hour and a half
docs/sketches/multitap_fixed/measure.sh BIN build agree     # or steps by name
```

Its steps are `build`, `agree`, `held`, `model`, `stages`, `worst`, `cost` and `search`. Every draw
is seeded and no output holds a time or a path of the machine, so a second run writes the same
files. The search is most of the time: each of its runs glides to rest. One command at a time:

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
./held_tree.sh OUT [clamped|speed|both]
./cost.sh BIN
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

## The two steps

Section 5 calls the fixed-point step saturating. The library's is not, and every piece of the
sketch names which step it runs.

- **`library`** is `detail::glide_step_fixed` as the library has it, with the error `position -
  goal` as `feedback_delay` computes it. The point moves by `position + size` or `position - size`
  in the int64 with no hold. Where either leaves int64 the behaviour is undefined in C++; the model
  counts it and goes on with the two's complement word, which a build with `-fwrapv` computes too.
- **`held`** is the same step with two holds: the point moves by `detail::glide_moved`, as the float
  step's does, so it is held to its word, [-2^31, 2^31) frames; and the error is held to int64 (a
  goal is a time and never negative, so it leaves only downward, where it is the word's least).

The step's other sums, 2 v + a e and the new speed, are not held by `held`. Whether they should be
is the second question below; `compose_bounded` is `held` with the new speed held to 2^61 as well.

## What it measures

### The two orders (section 11's stop)

**The stop does not arise: a tap read a chunk at a time is the tap read frame by frame, bit for
bit, in both programs.**

- `model.py orders` (`out/model_orders.txt`): 130 pairs of scenarios, 681,392 values a side: 0 pairs
  differ between the two orders, and 0 differ from the same reads over the whole input with no ring.
  The check bites: on a line one frame shorter than `line_frames_for(L + C - 1)`, 12 of the 130
  differ a chunk at a time and 0 frame by frame.
- `agree.py` (`out/agreement.txt`): of `compose`'s own 130 pairs of orders 0 differ, in each of its
  four builds; of the 4,782 pairs among the drawn scenarios 0 differ, in the model and in `compose`.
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
fraction and seed, three seeds. A tap at rest is `delay_line`'s read, so these are `delay_line`'s
numbers measured again.

| | q15 | q31 | Q4.27 | CAT-DELAY-LINE-027 states |
|---|---:|---:|---:|---|
| Truncated | 0 | 0 | 0 | a copy |
| Linear, the requirement's seven fractions | 0.5000 | 2.2541 | 0.5878 | |
| Linear, 200 drawn fractions | 0.5000 | 2.2567 | 0.6053 | |
| Hermite, the seven fractions | 0.5000 | 4.1054 | 0.7079 | 0.5001, 6 and 1 |
| Hermite, 200 drawn fractions | 0.5000 | 5.9456 | 0.8050 | |
| Hermite, the bound over 200,211 fractions for any input to 0.89 | 0.500107 | 7.5126 | 0.9383 | |

The bound is the weights' distances from the exact ones, summed (3.9396 of Q1.30's last bit at a
fraction of 45291376 / 2^32, the largest one weight's 1.9698), times the peak, and the half bit of
the read's one rounding. It is reached: at that fraction, four frames of 0.89 of full scale signed
as the distances read 6.9330 of the last bit from `double` in q31, inside the word. So the
requirement's 6 holds for noise at its seven fractions and is not a bound over fractions, and q15's
bound, 0.500107, is past its 0.5001. That is the fifth question.

### A gliding tap against `double`

`model.py floor-glide` (`out/model_floor_glide.txt`), the held step beside the float stage's glide
in `double` (the library's own `double` designer and step).

| `glide_frames` | sigma | Jump, frames | 1 % on frame, fixed and `double` | Ends on, fixed and `double` | Sooner | Largest distance, frames |
|--:|--:|---|--:|--:|--:|--:|
| 1 | -4 | 900 to 100 | 2, 2 | 5, 5 | 0.00 % | 7.870e-08 |
| 16 | 0 | 2000 to 3000 | 17, 17 | 59, 59 | 0.00 % | 1.090e-07 |
| 480 | 4 | 3000 to 2000 | 481, 481 | 1,734, 1,734 | 0.00 % | 5.262e-08 |
| 4800 | 8 | 4800 to 9600 | 4,801, 4,801 | 18,399, 18,404 | 0.03 % | 9.583e-07 |
| 48000 | 11 | 4800 to 9600 | 48,001, 48,001 | 176,556, 177,412 | 0.48 % | 1.351e-06 |
| 2^20 | 16 | 1000 to 2000 | 1,048,576, 1,048,576 | 3,166,655, 3,188,697 | 0.69 % | 6.594e-06 |

Sixteen rows in all, from 1 frame to 2^20 and across the word (1 to 2,000,000,000 frames): none
overshoots, and for glides of 1 to 4,800 frames over jumps of 100 to 4,800 the fixed glide passes
1 % on `double`'s frame, ends on `double`'s frame or 0.03 % sooner, and its point stays within
9.604e-07 frames of `double`'s, which is what CAT-FEEDBACK-DELAY-035 states. These are
`feedback_delay.md` 8.2.5's rows where the two tables share a row.

The output while it glides, against the `double` read at the fixed tap's own point, in the last bit:
at most 0.500 in q15, 2.165 (linear) and 4.334 (Hermite) in q31, and 0.596 and 0.715 in Q4.27,
which is the read's floor at a moving fraction. Against the `double` tap at its own point the
difference is the two points' distance times the input's slope, and a truncated read then differs
by a whole frame's difference where one point has crossed a frame and the other has not.

### The corner across sigmas

`model.py corner` (`out/model_corner.txt`): `taps.md` 4.4's corner, a tap from 9,000 to 3,000 frames
and then given 3,001 with a new `glide_frames` some frames in, the held step beside `double`. The
`double` column is the design's `float` table to the frame; the fixed point reaches the same points
and spends the same frames at its least time, and rests sooner.

| `glide_frames`, then | sigma | Frames in | The point reaches, fixed and `double` | At its least time for, fixed and `double` | Rests after, fixed and `double` | Sooner |
|---|---|--:|--:|--:|--:|--:|
| 1,000, then 48,000 | 5 to 11 | 142 | -32,605.6, -32,605.6 | 36,673, 36,673 | 199,188, 200,030 | 0.42 % |
| 480, then 4,800 | 4 to 8 | 72 | -2,052.8, -2,052.8 | 1,520, 1,520 | 19,343, 19,348 | 0.03 % |
| 4,800, then 480,000 | 8 to 14 | 723 | -74,969.2, -74,969.2 | 437,093, 437,093 | 1,893,809, 1,919,051 | 1.32 % |
| 4,800, then 5,000 | 8 to 8 | 723 | 3,001.0, 3,001.0 | 0, 0 | 18,550, 18,559 | 0.05 % |
| 48,000, then 1,000 | 11 to 5 | 7,230 | 3,001.0, 3,001.0 | 0, 0 | 3,841, 3,841 | 0.00 % |
| 480,000, then 4,800 | 14 to 8 | 72,300 | 3,001.0, 3,001.0 | 0, 0 | 18,333, 18,338 | 0.03 % |
| 3, then 480 | -3 to 4 | 1 | -120,942.1, -120,942.1 | 478, 478 | 2,170, 2,170 | 0.00 % |
| 16, then 20,000 | 0 to 10 | 3 | -997,530.5, -997,530.5 | 27,135, 27,135 | 94,919, 95,154 | 0.25 % |
| 1, then 2^20 | -4 to 16 | 1 | 476,311,163.2, 2,147,483,648.0 | 0, 0 | 5,468,569, 5,746,071 | 4.83 % |
| 1, then 131,072 | -4 to 13 | 1 | 347,787,204.5, 347,787,204.6 | 0, 0 | 715,884, 718,512 | 0.37 % |

Fourteen rows in all. Where the sigma narrows, or stays, the fixed tap rests on `double`'s frame or
within 0.05 % of it. Where it widens the rest comes sooner: within E27's 0.7 % in every row but two.
At 4,800 then 480,000 it is 1.32 % sooner. At 1 then 2^20 the speed, past 2^(29 - 16) frames a
frame, is held to 2^61 where the wider design is taken up, so the fixed point turns at 476,311,163
frames where `double`'s runs to the word's end and is held there, and the fixed tap rests 4.83 %
sooner. That is the fourth question.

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
  and a jump, which leaves a tap's words where `feedback_delay` takes the design's.

`agree.py`'s part 7 runs the library's own `feedback_delay` beside one tap on the scenarios
themselves, a frame a call: wherever the library's step stays inside int64 the state differs in 0
scenarios, under the sanitizer too.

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

*A chain of designs.* Drawn retimes at 8,388,607 frames never leave the word, and `compose worst`,
an adversary that may take a new design on every frame (`out/compose_worst.txt`), does not find a
way out there either: 223,300,071 steps, the point from -1,276,766,406.032 to 1,285,155,014.032
frames. The model's directed search does (`model.py search`, "Directed"): a design of a wider sigma
taken up in the middle of a glide keeps a speed of up to 2^(29 - sigma) frames a frame while its
pull is weaker, so each wider glide coasts further than the last.

| Longest time | Designs | The point leaves int64 on frame |
|---|--:|--:|
| 20,000 frames | 11, over 761 frames | 761 |
| 480 frames | 13, over 1,173 frames | 1,173 |
| 8,388,607 frames, `feedback_delay`'s longest | 5, over 1,466 frames | 1,466 |
| 2^31 - 3, the multitap's | 2 | 1,492 |

The first, on a line of 20,000 frames: at rest at 1 frame; to 20,000 at a glide of 1 for 1 frame; to
1 at 2,047 for 308; to 20,000 at 1 for 1; to 1 at 2,047 for 309; to 20,000 at 1 for 1; to 1 at 127
for 7; to 20,000 at 255 for 11; to 1 at 511 for 20; to 20,000 at 1,023 for 36; to 1 at 2,047 for 66;
to 20,000 at 4,095. Every design is one the designer accepts. `undefined.txt` holds it as scenarios
(`runaway_`, and `fdrunaway_` at times `feedback_delay`'s designer accepts with a Hermite read),
and `agree.py` runs them (parts 3 and 7 of `out/agreement.txt`):

- `compose_ubsan` stops each of the 12 at a signed overflow: 10 at `glide.h:204:26`, the move, and
  the two `longest_down` ones at `position - goal`.
- The build with `-fwrapv` prints the model's two's complement digests and states: 0 of 12 differ.
- **The library's own stage.** `compose feedback` runs `catenae::feedback_delay` at a chunk of 1
  beside a tap. With `-fwrapv` its read point is the tap's with the library's step on all 4,770
  frames of each of the three chains it can run, 3,596 of them gliding. Under the sanitizer, the
  tap with the held step so that only the stage can overflow, the stage stops at `glide.h:204:26`
  in each of the three. With the held step the tap parts from the stage on frame 770, and for 2,858
  frames.

*Held against library.* Wherever the library's step stays inside int64 the two are the same bit for
bit: `model.py steps` (`out/model_steps.txt`), 63 of 67 bases the same and 0 differing with the
library's step inside int64; 126 pairs of steps in `scenarios.txt` and 4,764 among the drawn
scenarios, 0 differing in either program; every row of `compose stages`; and the 3,000 cases at
`feedback_delay`'s range. The other 4 bases are where the library's step leaves int64, 2 of them
with a longest time inside `feedback_delay`'s 8,388,607 frames. So inside that range the two are
not the same everywhere: they part exactly where the library's is undefined.

*The step's other sums.* With the held step 2 v + a e and the new speed left int64 on 0 frames:
over the model's 2 by 3,000 cases, its directed chains, its adversary's 25 rows and its beam; and
over `compose search` and `compose worst` (at the multitap's range 226,106,080 steps, the error held
on 50,542,725 and the move on 16,381,081). The largest \|2 v + a e\| is 0.9149 of 2^63, a speed
held at 2^61 with the error at the word's end on its side. No speed is past 2^61 anywhere:
`compose search` and `compose worst` count them exactly, 0 frames and 0 states, and the model counts
0 new speeds past it.

That \|v\| stays at most 2^61 is a bound where every glide is of 6 frames or more. One step from
2^61 under an error of the whole word gives at most (\|1 - 2a\| + 4 a^2 2^sigma) 2^61, and
`model.py designer` (`out/model_designer.txt`) prints that factor: 1.2467, 1.3921, 1.1778, 1.2753
and 1.0099 at 1 to 5 frames, 0.7864 at 6, and under 1 at every length from there on. For glides of
1 to 5 frames it is an argument (`held_step.h`) and these searches, not a proof.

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
`feedback_delay` moves where its battery looks.

`cost.sh` (`out/cost.txt`): callgrind's instructions inside 128,000 gliding frames of
`feedback_delay` on this host, x86-64. Every build prints HEAD's checksum on every row.

| | HEAD, a frame | The patch | `clamped` | `speed` | `both` |
|---|--:|--:|--:|--:|--:|
| q15, truncated | 153.14 | +10.03, 6.55 % | +6.00, 3.92 % | +16.03, 10.47 % | +12.00, 7.84 % |
| q15, linear | 179.04 | +9.94, 5.55 % | +7.00, 3.91 % | +15.94, 8.90 % | +13.00, 7.26 % |
| q15, Hermite | 317.80 | +6.91, 2.17 % | +5.94, 1.87 % | +12.91, 4.06 % | +11.94, 3.76 % |
| q31 and Q4.27, truncated | 181.85 | +10.03, 5.52 % | +6.00, 3.30 % | +16.03, 8.82 % | +12.00, 6.60 % |
| q31 and Q4.27, linear | 208.73 | +11.09, 5.32 % | +7.03, 3.37 % | +17.09, 8.19 % | +13.03, 6.24 % |
| q31 and Q4.27, Hermite | 349.66 | +9.03, 2.58 % | +1.88, 0.54 % | +15.03, 4.30 % | +11.94, 3.41 % |

Of the patch's two holds alone, the move adds -1.12 to +4.03 instructions a frame and the error
+3.91 to +7.16. These are one host's counts of one workload. The ratchet's rows that glide on every
frame, `feedback_delay_glide_q31` and `feedback_delay_glide_q15`, gate at 3 %, and they are not
counted here on any key.

## Where the two programs differed

Bringing the two together found no scenario on which they print different values, and none on which
a tap's state differs on any frame: the 260 scenarios of `scenarios.txt`, the composition's 14, the
12 undefined ones under `-fwrapv`, and 9,564 drawn ones (`out/agreement.txt`). What did differ was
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

**1. Where the step is held.** The library's fixed step leaves int64 for designs the designers
accept: in 58 of 3,000 drawn cases at the multitap's longest time, and in `feedback_delay` itself by
a chain of 11 designs over 761 frames on a line of 20,000 frames, where the sanitizer stops the
library's stage at `glide.h:204:26`.

- Hold the shared `detail::glide_step_fixed`, for both stages, in a pull request of its own before
  the multitap's fixed point, as H12's was for `float` (recommended). `feedback_delay`'s battery
  passes over it, 84 of 84, and no bit moves where its step is defined. It costs `feedback_delay`
  6.91 to 11.09 instructions a gliding frame on this host, 2.17 to 6.55 %, so its two ratchet rows
  that glide may pass 3 % on a key and be recorded again with this reason; they are not counted on
  the keys here.
- Or give the multitap a held step of its own and leave `feedback_delay`'s. No row of
  `feedback_delay`'s moves; its overflow stays, to be dealt with apart; and a gliding tap is then
  `feedback_delay`'s bit for bit only where that stage's step is defined, which is all the parity
  the sketch found in either case.

H13 rules out a shorter longest time for the multitap, and it would not help: the chain leaves the
word at 480 frames.

**2. How much the step holds.** The point and the error must be held. The step's other sums, 2 v +
a e and the new speed, left int64 on 0 frames of everything run.

- Hold the new speed to 2^61 as well, as a design taken up holds it (recommended). Then every step
  starts from a speed of at most 2^61 and an error inside the word, and no sum of the step can leave
  int64 at any glide length: a proof. No run reaches the hold, so no bit moves: `compose_bounded`
  prints the digests and states the others print, and the battery passes. It costs 12.91 to 17.09
  instructions a gliding frame over HEAD, 4.06 to 10.47 %; with the error spelled as a clamp, 11.94
  to 13.03, 3.41 to 7.84 %.
- Or hold the point and the error alone, 6.91 to 11.09 instructions, 2.17 to 6.55 %; as a clamp,
  1.88 to 7.03, 0.54 to 3.92 %. That the other sums stay inside int64 is then a bound where every
  glide is of 6 frames or more and, for 1 to 5 frames, an argument and searches that found 0: in
  65,741,562,810 steps drawn at the multitap's range and 226,106,080 under an adversary. The card
  would state it as a Limit.

**3. A probe set and a link gate for the fixed part.** `feedback_delay`'s fixed point added a probe
set, `feedback_delay_fixed`, with `link_gate.FeedbackDelayFixedImageHasNoSoftwareDouble`;
`delay_line`'s added ratchet rows and no probe. Nothing is measured for either choice: the sketch
is built on the host alone.

- A probe set `multitap_fixed` and its link gate (recommended): the multitap's fixed designer works
  in integers alone, the same promise `feedback_delay`'s makes, and a link gate is what holds it.
- Or ratchet rows alone, as `delay_line`'s, the `float` probe's ceilings standing for the stage.

**4. The corner in fixed point.** E27 states that a fixed glide ends up to 0.7 % sooner than
`double`'s, and a single glide does (0.69 % at 2^20 frames). A glide given a longer length in the
middle rests 1.32 % sooner at 4,800 then 480,000 frames, and at 1 then 2^20 the speed is held to
2^61 where the design is taken up, so the point turns at 476,311,163 frames where `double`'s
reaches the word's end, and the tap rests 4.83 % sooner.

- A Limit of the multitap's own for the corner in fixed point, with these rows and a test that pins
  them (recommended). The corner is already the card's in `float` (section 4.4).
- Or the float corner's Limit alone, with fixed point said to follow `double` "within E27's bound",
  which these two rows pass.

The same arithmetic is `feedback_delay`'s, whose requirement states the bound for glides from rest.

**5. The floor at rest.** A tap at rest is `delay_line`'s read bit for bit, and CAT-DELAY-LINE-027
states 0.5001, 6 and 1 of the last bit for q15, q31 and Q4.27. With noise at that requirement's
seven fractions the model measures 0.5000, 4.1054 and 0.7079; over other fractions a Hermite read
in q31 reaches 5.9456 with noise and 6.9330 on a constructed input, its bound 7.5126, and q15's
bound is 0.500107.

- The multitap states no floor of its own at rest: it pins that a tap at rest is `delay_line`'s read
  bit for bit, and `delay_line`'s requirement is looked at apart (recommended).
- Or the multitap states a bound over any fraction, which by this table is past 0.5001 in q15 and
  past 6 in q31.

## What the sketch has not done

- Nothing is counted on the ratchet's keys: not the fixed multitap in either order, so H15's choice
  of an order by read is not made for fixed point, and not the held step on the Cortex-M keys or
  Hexagon.
- The held tree is built Release at the boundary level with GCC 13 alone: no audit level, no Clang,
  no key.
- The model's floors are against `double` in Python, its own transcription of the library's `double`
  weights and glide; the fixed arithmetic they are measured on is the arithmetic the two programs
  agree on.
- More than one channel: every scenario is one channel in, and the kernel's channels are the
  line's.
- That a speed never passes 2^61 is not proved for glides of 1 to 5 frames.
