<!-- Copyright 2026 Timothy Place -->

# The audit's programs

Throwaway, as the sketch is. They are what `docs/audits/2026-12-25-multiband-design.md` quotes: each
line it gives as the lead's is in `out/`, under the program and the section it names. They are written
against the sketch as audited, commit `4df664a`, and are built over what `../as_audited/` keeps of it.

`./checks.sh` builds and runs these in about two minutes, and needs g++, clang++-18, CMake and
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

## The sketch as it was audited

`../as_audited/` holds, each file as it was at `4df664a`, what these programs read, and one header more
(`dry_path.h`):

| In `../as_audited/` | Read by |
|---|---|
| `include/sketch/`, `src/nodes.cpp`, `crossover/crossover_design.cpp`, `bank/filter_bank_design.cpp` | every program of `checks.sh` and every row of `longer.sh` |
| `holder/multiband_support.h`, `holder/holder_support.h` | `holder.cpp`; with `holder/dry_path.h` they are also the headers catedyn's sketch takes from here |
| `bench/`, less its scripts but `apply.sh` | `longer.sh`'s `rows` and `inlined`; of `bench/out/`, the records `counts.py` and `inlined.py` read |
| `crossover/`'s battery, `mutants.py` and `CMakeLists.txt`, and `project/`, the sketch's own `CMakeLists.txt` and `build.sh` | `longer.sh`'s `mutants` |

The two build files are in a directory of their own because the sketch's build takes every directory of
the sketch that holds a `CMakeLists.txt` for a part. The rest of the sketch as audited, its READMEs and
its other records among them, is at that commit: `git show 4df664a:docs/sketches/multiband/README.md`.

The library is not kept. The audit read the sketch over catenae's `main` at `1cad190`; the programs are
built over the checkout they are in, or the one `CATENAE_ROOT` names, such as a worktree at `4df664a`
where a later library no longer builds them. `18ede9ba` is the last commit of the library that
`../as_audited/` builds against: `flush_to_zero_as_stated` left `catenae::detail` after it.
