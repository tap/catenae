<!-- Copyright 2026 Timothy Place -->

# The crossover in Q4.27: a model

Throwaway evidence for `docs/design/multiband.md` section 11, which asks for a model the maintainer reads
before CQ's fifth pull request is written. Nothing in the library builds on it, and nothing is copied from it
unread. It goes when the fifth and sixth pull requests have landed. **`reading.md` is what the maintainer
reads**: the facts, the commands that print them and the choices.

## Read this first

**Section 16's stop on the kernel's limits is met as a design is set, and not at rest.** At rest no node of LR4
or LR8, at 2 to 16 bands, passes the fixed kernel's limits, for an input that fills Q4.27 as well as for one
within 1.0. A design set in one step from a rest, from corners crowded at the highest, 0.49 of the rate, to low
ones passes them: a joint in LR4 from 12 bands, 11 coming within 0.2 % of it, and in LR8 from 7 for a signal
within 1.0, and for one that fills Q4.27 both kinds of node from few bands, a joint from 2. Designs set by turns,
each before the last move has died away, add up: at 16 frames or more apart a joint passes from 7 bands of LR4
and 6 of LR8 at the least, and with one every frame it comes to thousands and a state passes with it. A ramp of
480 frames holds, once and by turns, for a signal within 1.0. These are the largest a long search met, and no bound is
proven. A designer sees one design and not the one before it, so it has nothing to refuse. `reading.md` puts the
numbers first and asks what is to be done.

## What is here

| File | What it is |
|---|---|
| `model.py` | The tree in exact Python integers, written from the design's text and `docs/design/svf.md` 10.2 to 10.4 and 10.7, beside the same tree in 160 fraction bits. Standard library only. |
| `kernel.h` | What a stage would hold: the library's `crossover_kernel` transposed over the library's own fixed kernel, `svf_advance`, `svf_sum`, `svf_derived`, `svf_newton` and `svf_ramp_step` of `catenae/detail/svf_kernel.h`; the static loop, the moving form and the band sum. |
| `walk.h` | The same tree as data, at any count of bands and any order at run time, in the kernel's integers or in a floating type, its nodes watched. |
| `numbers.h` | The tails and the residue in closed form, `src/crossover_design.cpp`'s bounds with the kernel's roundings where a `float` frame has its flushes. |
| `kernel.cpp` | `run` runs `model.py`'s scenarios through `kernel.h`; `check` holds `walk.h` to `kernel.h` and to the library's `crossover_kernel<double, ...>`, bit for bit. |
| `rest.cpp` | The most each kind of node reaches at rest, over layouts and climbs. |
| `climb.cpp` | The search for the worst move from one design to another, by a step or over a ramp, made once or by turns, two designs at one spacing or a cycle of up to five: four climbs a kind of node, one from random corners, doubled until a doubling moves nothing by 1 % or the most `measure.sh` gives it. In `float`, for its speed. |
| `lin.py`, `peaks.py` | Those moves worked again in `double` over the words the kernel runs (numpy), with a list of goals beside them; the moves by turns, until they settle; what the frame of a step can come to at all; and the worst inputs played through `model.py`. |
| `witness.py` | Four moves of seven and ten designs that pass where `climb.cpp`'s five do not, met by another search and worked again in `double`. |
| `held.cpp` | Inputs searched for the largest state in the integers themselves, their limits on, as a design is set once and by turns. |
| `room.cpp` | The input's peak that every count of bands holds, at rest, by a step and over a ramp: a longer search at rest than `rest.cpp`'s, the moves that `climb.cpp` ended on worked in `double`, and the worst input of each played through the integers a thousandth under that peak and over it. |
| `floor.cpp` | The error, the sum's flatness, a quiet tone, constants, tails and rest, beside `long double`. |
| `cost.cpp`, `CMakeLists.txt`, `cost.sh` | The stage's instructions, counted by `scripts/icount.py` beside the library's `float` rows. |
| `mutants.py` | `model.py` with one thing changed at a time, to show that the comparison can fail. |
| `out/` | What each command printed, a file a name of `measure.sh`. |

## Reproducing

```sh
./build.sh BIN                 # BIN a scratch directory: the C++ programs, at the audit level (minutes)
./agree.sh BIN                 # the model is the kernel's bits
python3 mutants.py BIN/kernel.lines
./measure.sh BIN               # every file of out/, or the ones named: ./measure.sh BIN climb-step-lr4 step-lr4
PLUGIN=insn_count.so ./cost.sh BIN/cost host m4f
```

A name ending in `-lr12` or `-lr16` is of an order the fifth pull request does not have. They are kept apart
in `out/` and in `reading.md`, for the sixth.

## What the numbers are

- **A peak is of an input of peak 1.0**, and what is printed is the sum of the magnitudes of the weights every
  input has in that node, which some input reaches. The integers' limits, in the same units, are 2,880 for a
  state and 1,024 for a joint where the signal stays within 1.0, and 180 and 64 where it fills Q4.27, 16.0.
  The words are the kernel's; the arithmetic is `double`'s. So for one design, or one move from a design to
  another, the figure is the worst of every input. Over the designs it is **the largest met and no bound**: the
  climbs of `out/climb-*.txt` say how far each was carried and what each of its four came to. `play` puts the
  worst inputs through the integers, and says where a limit holds first.
- **`first` alone is a bound**, and of one frame: what a joint can come to in the frame a design is set, over every
  goal, from one start, by the triangle inequality. The largest joints met at 7 bands and more come one to
  three frames later, so no rule on a start and a goal that this sketch has bounds a step.
- **By turns** designs are set in a cycle, from a rest at the first, until what they reach settles. It always does:
  but for its words' rounding, a section with no input never gains in the sum of its two states' squares, at any
  design, and the tree is a chain of sections; `turn` prints the largest eigenvalue of a cycle, under 1 in every
  row. How high it settles is a search's, in two parts. `climb-turn*` sets two designs at one even spacing, and
  from 10 bands of LR4 and 7 of LR8 is short or a list's alone. `climb-cycle*` climbs the designs, how many there
  are, five at most, and how long each is held, no less than a spacing; it looks at 2,048 frames, and `turn` works
  its moves again to 8,192. It is longest at the counts next to the limits, and hardly past its list at the high
  ones. It gains by jumps, so **a count of bands from which turns pass is one at the least**, and what is under it
  is not shown to hold: `witness` has moves of more designs that pass at fewer. A spacing of 3 frames was climbed for LR8 at 5 and 6 bands alone. `some not settled` says
  that a move tried, between low corners, was still settling after 8,192 frames.
- **The joint** is what a section hands on, before its limit; **the state**, the larger of a section's two.
- **The room of a shape** (`room-*`) is a limit over a figure: the input's peak that keeps a band and the sum within 16.0,
  what a section hands on within 1,024 and a state within 2,880. For orders 12 and 16, at the counts a design of 512
  bytes holds, 16 and 14. At rest the port comes first: an input within 0.86 of 1.0 at LR12 and 0.78 at LR16 was not
  met to pass a band's at any count, nor one within 0.60 and 0.56 the sum's 16.0. Within 1.0 a band passes from 12
  bands and 9, and the sum from 7 and 6; the kernel's first limit is a state's, for an input of 12.2 and 9.1.
  The worst corners are in two crowds, one at the lowest and one high, which `rest.cpp` did not list: its largest band at
  LR12 is 17.68 and this one's 18.50. So for LR4 and LR8 too: 9.95 and 14.73 at 16 bands (`room-lr4`, `room-lr8`). From a
  thousandth under each peak to a thousandth over it the integers go from holding none of that kind to holding one.
- **As a design is set** at those orders (`room-step-*`, `room-ramp-*`), one step from the top passes a port at every
  count, for an input of 0.057 at two bands of LR12 and 0.043 of LR16, and within 1.0 a joint's limit from 5 bands and
  4. Over 480 frames within 1.0 the kernel holds nothing, and a port holds to 4 bands of LR12 and 3 of LR16. Over 1,920
  frames a band at 16 bands of LR12 still comes to 37.7, where 480 frames meet 436 (`room-long-*`). These are the largest
  met and no bound, and over 1,920 frames they are short: the moves there are the ones climbed over 480. Another of 7
  bands of LR12 brings band 4 to 16.20, past its port, where `room-long-lr12` has 13.33: from {2105968398, 2106096570,
  2106146086, 2106579642, 2106627932, 2106747617} to {21083, 21084, 21085, 21087, 51643114, 51643688}, played by
  `room moves` from a file of that one move. A climb works a joint and no band, and a few frames after the ramp, so at
  480 frames too a band can be louder than its moves say: 12 bands of LR4 reach 16.26, 20 frames after the ramp, where
  `ramp-lr4` has 15.9. From 0.4167 of the rate no step within 1.0 was met to pass a joint's limit (`climb-caps-lr12`,
  `climb-caps-lr16`).
- **The error over its own words** is what the integers lose, and **over the exact corners** what the words
  lose too, against the same tree in `long double` with the tangents of the same `float` corners.
- `cost` is of this sketch's stage, called bare, against the library's `float` row in a chain of one.

## What it does not show

- No Hexagon count: there is no toolchain for it here. An instruction count is no count of cycles.
- The designer. The stage's numbers are computed by `numbers.h` in `float`, not by a compiled designer, and no
  designer's cost was counted.
- Orders other than 4, 8, 12 and 16, and q15 and q31 in integers: what `reading.md` says of those two formats
  is these peaks against their kernels' limits.
- The exact bits where the design is silent. Two places were settled here: a band's sample is its joint rounded
  once more, where `svf` rounds its output once from the exact sum, so a band's sample can differ from that by
  one last bit where the exact sum stands within 2^-25 of a last bit of a tie; and the high-pass's and
  all-pass's nodes are `svf_sum`s, rounded and held to the joint's limit, since their plain difference can leave
  int64 past the limits.
