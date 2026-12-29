<!-- Copyright 2026 Timothy Place -->

# The crossover in Q4.27: a model

Throwaway evidence for `docs/design/multiband.md` section 11, which asks for a model the maintainer reads
before CQ's fifth pull request is written. Nothing in the library builds on it, and nothing is copied from it
unread. It goes when the fifth and sixth pull requests have landed. **`reading.md` is what the maintainer
reads**: the facts, the commands that print them and the choices.

## Read this first

**Section 16's stop on the kernel's limits is met as a design is set, and not at rest.** At rest no node of
LR4 or LR8, at 2 to 16 bands, passes the fixed kernel's limits, for an input that fills Q4.27 as well as for
one within 1.0. A design set in one step from corners crowded at the highest, 0.49 of the rate, to low ones
passes them: a joint in LR4 from 12 bands and in LR8 from 7 for a signal within 1.0, and for one that fills
Q4.27 both kinds of node from few bands, a joint from 2. A designer sees one design and not the one before it,
so it has nothing to refuse. `reading.md` puts the numbers first and asks what is to be done.

## What is here

| File | What it is |
|---|---|
| `model.py` | The tree in exact Python integers, written from the design's text and `docs/design/svf.md` 10.2 to 10.4 and 10.7, beside the same tree in 160 fraction bits. Standard library only. |
| `kernel.h` | What a stage would hold: the library's `crossover_kernel` transposed over the library's own fixed kernel, `svf_advance`, `svf_sum`, `svf_derived`, `svf_newton` and `svf_ramp_step` of `catenae/detail/svf_kernel.h`; the static loop, the moving form and the band sum. |
| `walk.h` | The same tree as data, at any count of bands and any order at run time, in the kernel's integers or in a floating type, its nodes watched. |
| `numbers.h` | The tails and the residue in closed form, `src/crossover_design.cpp`'s bounds with the kernel's roundings where a `float` frame has its flushes. |
| `kernel.cpp` | `run` runs `model.py`'s scenarios through `kernel.h`; `check` holds `walk.h` to `kernel.h` and to the library's `crossover_kernel<double, ...>`, bit for bit. |
| `rest.cpp` | The most each kind of node reaches at rest, over layouts and climbs. |
| `lin.py`, `peaks.py` | The same as a design is set, in a ramp and by turns, over the words the kernel runs (numpy), and the worst inputs played through `model.py`. |
| `floor.cpp` | The error, the sum's flatness, a quiet tone, constants, tails and rest, beside `long double`. |
| `cost.cpp`, `CMakeLists.txt`, `cost.sh` | The stage's instructions, counted by `scripts/icount.py` beside the library's `float` rows. |
| `mutants.py` | `model.py` with one thing changed at a time, to show that the comparison can fail. |
| `out/` | What each command printed, a file a name of `measure.sh`. |

## Reproducing

```sh
./build.sh BIN                 # BIN a scratch directory: kernel, rest and floor, at the audit level (minutes)
./agree.sh BIN                 # the model is the kernel's bits
python3 mutants.py BIN/kernel.lines
./measure.sh BIN               # every file of out/, or the ones named: ./measure.sh BIN step-lr4 error
PLUGIN=insn_count.so ./cost.sh BIN/cost host m4f
```

A name ending in `-lr12` or `-lr16` is of an order the fifth pull request does not have. They are kept apart
in `out/` and in `reading.md`, for the sixth.

## What the numbers are

- **A peak is of an input of peak 1.0**, and what is printed is the sum of the magnitudes of the weights every
  input has in that node, which some input reaches. The integers' limits, in the same units, are 2,880 for a
  state and 1,024 for a joint where the signal stays within 1.0, and 180 and 64 where it fills Q4.27, 16.0.
  The words are the kernel's; the arithmetic is `double`'s. What was met over layouts and climbs is no bound
  over every layout. `play` puts the worst inputs through the integers, so the figures are also reached there.
- **The joint** is what a section hands on, before its limit; **the state**, the larger of a section's two.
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
  once more, where `svf` rounds its output once from the exact sum, so the two orders of rounding can differ by
  under 2^-24 of the sample's last bit; and the high-pass's and all-pass's nodes are `svf_sum`s, rounded and
  held to the joint's limit, since their plain difference can leave int64 past the limits.
