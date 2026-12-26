<!-- Copyright 2026 Timothy Place -->

# The audit's programs

Throwaway, as the sketch is. They are what `docs/audits/2026-12-25-multiband-design.md` quotes: each
line it gives as the lead's is in `out/`, under the program and the section it names. They are written
against the sketch as audited, commit `4df664a`.

`./checks.sh` builds and runs these in about a minute and a half, and needs g++, clang++-18, CMake and
Python; with `arm-none-eabi-g++` on `PATH` it writes `stack.txt` too.

| Program | What it shows |
|---|---|
| `moves.cpp` | How loud a crossover whose design changes is: under any input, under tones to Nyquist, by what is done with its memory, over a tone's phases, for a turned knob, in silence, and after a reset |
| `rest.cpp` | A crossover at rest: gains at odd orders, the sum's delay, low corners in `float`, the largest a band, the sum and a state can be, the residue, the numbers of a range, the ramp's floor, the longest path, and what a designer that counts costs |
| `bank.cpp` | The filter bank's ramps between unlike dampings, and in steps between them; its steps from near Nyquist; its makers; and the meter's level in `float` |
| `floor.cpp` | The meter's results by how its input is split, with its floor where the sketch has it and at the hop |
| `holder.cpp` | The holder beside nested `parallel`s, its workspace, what is taken for a crossover, and a band found in a chain of two multibands |
| `refused.cpp` | The errors a refused band prints under each compiler (`refused.txt`) |
| `counts.py` | The sketch's recorded counts read again: a ramp in a chain and bare, and the moving form at rest with the harness in the figure and out of it |

`./longer.sh` is apart, since it takes about half an hour: `mutants` runs three more mutants over the
crossover's battery (`mutants.py`); `rows` counts what the sketch did not (`rows.cmake`, `level.cpp`), one
channel, and a multiband of compressors at a lower threshold; and `inlined` counts the sketch's rows at
`MinSizeRel` with the crossover's section always inlined (`inlined.py`), which the design had not tried.
Its records are `out/mutants.txt`, `out/rows.txt` and `out/inlined.txt`. A tree goes under `AUDIT_BUILD`.
