<!-- Copyright 2026 Timothy Place -->

# The filter bank and the band meter in fixed point: a model

Throwaway evidence for `docs/design/multiband.md` sections 8.5, 9 and 15, which ask for a model the maintainer reads
before CQ's ninth pull request is written. Nothing in the library builds on it, and nothing is copied from it unread. It
goes when the ninth pull request has landed. **`reading.md` is what the maintainer reads.** Everything measured is as
of the seventh and eighth pull requests, whose `float` stages are what the integers stand beside.

## What is here

| File | What it is |
|---|---|
| `model.py` | The bank, static and moving, the meter, and the direct form below, in exact Python integers, for q15, q31 and Q4.27, written from `docs/design/svf.md` 10.2 to 10.4, 10.7 and 10.11 and the design's text. Standard library only. |
| `bank.h` | What the stages would hold: the bank's two forms and the meter over the library's own fixed kernel, `svf_advance`, `svf_sum`, `svf_derived` and `svf_ramp_step` of `catenae/detail/svf_kernel.h`; and `direct`, a cheaper form of the same band in Q4.27 alone: a difference equation over 32-bit joints, what each rounding leaves fed back. |
| `design.h` | A band's sections in any floating type, their words and the direct form's: the mathematics of `src/filter_bank_design.cpp` written again. |
| `kernel.cpp` | `run` runs `model.py`'s scenarios through `bank.h`; `check` holds a band to `svf_frame`, a ramping frame to the static form of its words, a split to the whole and `design.h` in `float` to the library's designer. |
| `mutants.py` | `model.py` with one thing changed at a time, to show that the comparison can fail. |
| `peaks.cpp`, `moves.sh` | How large each node gets: at rest, over a step or a ramp, by turns, and over a far move made by section 10.3's rules, each by a band's edges and by its centre; and the direct form's over a step. |
| `floor.cpp` | Error, quiet tones, square waves, silence, the residue, a step past the limits, and the meter, beside `long double` and `float`, the direct form among them. |
| `cost.cpp`, `CMakeLists.txt`, `cost.sh`, `per_frame.awk` | Instructions, counted by `scripts/icount.py` beside the library's `float` rows: the sketch's stages, and the library's `float` ones after a `convert`. |
| `out/` | What each command printed, a file a name of `measure.sh`. |

## Reproducing

```sh
./build.sh BIN                              # BIN a scratch directory: the programs, over the library at the audit level
PLUGIN=insn_count.so ./measure.sh BIN       # every file of out/; about two hours, moves-* most of it
./measure.sh BIN agree mutants              # or the ones named
```

`cost` alone needs the Arm toolchain, `qemu-system-arm` and `PLUGIN`, `tools/qemu_insn_plugin/insn_count.c` built as
`.github/workflows/bench.yml` builds it.

## What the numbers are

- **A peak is for an input of peak 1.0**, and is the sum of the magnitudes of the weights every input has in that node,
  which some input reaches: the worst input for one design or one move, in `double`. The kernel's limits in the same
  units are 2,880 for a state, 1,024 for a joint and 16 for the port in Q4.27; 180, 64 and 1 in q31, or in Q4.27 for an
  input that fills it; and 45, 16 and 1 in q15. A *joint* is what a section hands the next, `m1 v1`, and the *port* the
  band.
- **Over designs and moves it is the largest a search met, and no bound**: 400 tries and three climbs a node, whose
  ends are printed. At Q 0.35 to 20 they differ up to threefold, by turns every frame tenfold, and over every centre and
  Q up to a hundredfold, so those rows are far from settled; over one Q they mostly agree.
- **By turns** two designs alternate without rest between, at five spacings: 1, 6, 32, 100 and 480 frames. Others were
  not run. A node is looked at within the spacing alone, so a ramp of 480 frames by turns can print less than one from
  rest.
- A move from rest is looked at on a grid of frames that is refined about the largest; a far move by the rules, at a
  third, two thirds and the end of each of its sixteen ramps, and after the last.
- `forward` holds the transposed filters behind the peaks to the filters themselves, both forms.
- **`step`'s last frame** is at two thresholds, 1e-4 and 1e-6 of 1.0. The svf's band is told by the same band with no
  limits; the direct form's memory is another, so it is told by a band that never moved, and the two are not compared.
- **The error over its own words** is what the integers lose, `a1` and `a2` among them; **over the exact filter**, what
  the designer's `float` and the words' rounding lose too.
- In `rest`, a design the words do not hold may be one `float`'s designer refuses too; `words` counts the two apart. By the
  centre it finds three more refused for a corner, under either split.
- `out/` holds what the commands print, less blanks at a line's end.
- `cost` counts the sketch's stage called bare, against the library's `float` row in a chain of one. `convert` rows are
  chains.

## What was changed while it was made

- The first scenarios did not catch a state held at 181/256 of its word. `rings`, a square wave at the first section's
  corner, was added for it, and every change is now caught.
- `step` first counted frames off the unlimited band by over 1.5 of the last bit, then by over 1e-6, and both counted
  the rounding of a band far above full scale. It counts those off by over 1e-4, and by over 1e-6 beside them.
- `design.h` first had a wrong angle at three sections, which `check` showed.
- The direct form's `c1` first lacked a term, and the band was unstable. Its `z` was first 2 at every centre, which held
  more in silence than the rounded `2 cos w` does. Its sum was first held to 32 bits by a 64-bit comparison, which the M4F
  counted dearer than the high word's; no bit moved.
- The moves were first searched by the centre alone, at four spacings and with no frame refined, and the rules at the
  end of each ramp alone. Two readers of the first reading found larger moves, which the present search meets.
- The rules were then searched to 0.489 as one range, and the climbs ended at the lowest centres, under a third of what
  a move from the highest comes to. The centres above 20 kHz are a search of their own now, and an unsettled one: a
  reader's own search met more than `moves-rule` prints.

## What the ninth pull request settles as the crossover did

Not choices, since the crossover's fixed point answers each; named so that none is met unawares.

- The spec is in `float`, the designer works in `float` and the words are rounded from it, `a1` and `a2` derived from the
  words in integers (`words_of` in `design.h`).
- A time constant is a `float` count of frames, and its longest stays 2^20: the coefficient, in Q0.32, is there within
  2e-5 of the one asked (`meter`).
- The latency is scanned and the tail stated as the crossover's fixed designer does, from the kernel's limits to a
  1,024th of the last bit.
- A meter of q15 or q31 input takes Q4.27's `band_meter_design`, bank and all, if choice 2 is (a).
- Section 16's stop, a moving bank at rest within 3 % of the static one, is worded in a chain, and `cost` counts it
  called bare. The pull request counts it in a chain.

## Requirements that change

| Requirement | Why |
|---|---|
| CAT-FILTER-BANK-DESIGN-010, 011 | A band whose words do not hold it is refused, some above a Q of 1/16 (`words`) |
| CAT-FILTER-BANK-DESIGN-022 | Which formats do not compile, and what the message names |
| CAT-FILTER-BANK's limits | A move that passes the port, a state or a joint |
| CAT-BAND-METER-001, 002 | The formats, and whose bits a q15 or q31 meter's bands are |
| CAT-BAND-METER-003, 017 | No subnormal and no dead band |
| CAT-BAND-METER-005, 008, 010 | The time constant's type and range, and `decibels()` of an integer |
| CAT-BAND-METER-018 | No input is not finite; a band held at its port reads low instead |
| CAT-FILTER-BANK-004, only if the direct form is taken | A band is `svf`'s bits |

## What it does not show

- No Hexagon count: there is no toolchain for it here. An instruction count is no count of cycles.
- No fixed-point designer was written, so its cost was not counted, nor a latency, nor a closed form for the residue;
  `bound` adds up the kernel's roundings by running each design's responses. The tails are `floor.cpp`'s own.
- `rounded`, a level whose step is rounded and not carried, stops short of a steady square (`meter`) and costs all but the
  same (`cost`), so `reading.md` does not offer it.
- The direct form was not tried in a ramp, nor with a port of q15 or q31, and no bound of what it holds in silence
  was made: `direct` runs it. Its words are derived in `float` or `double`, not in integers.
- The kernel ran under GCC's undefined behaviour sanitizer and under Clang 18 with the same digests, and `floor direct`
  and `floor loud` under GCC's; Clang's sanitizer did not link.
