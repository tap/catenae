<!-- Copyright 2026 Timothy Place -->

# The lead's checks of the audit of the partitioned FIR's design

Throwaway evidence, as every directory beside it is. These are the programs the audit's lead wrote
to run again what stands behind the findings that five reviewers made of
`docs/design/partitioned_fir.md` on 2026-12-23. They are written new, from the document's words:
none is a reviewer's program, and the one file of the author's that any of them runs unchanged is
named where it is used. The audit's record quotes their lines as "lead (name):", the name a file
of `out/`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --target catenae -j2
docs/sketches/partitioned_fir/audit/checks.sh /tmp/pfir-lead      # from the checkout's root
```

`checks.sh` holds every command in full, builds into the directory it is given and writes `out/`,
or the directory given second. It is run from the checkout's root. It needs `g++-13`,
`clang++-18`, `valgrind`, `python3`, `nm`, `objdump` and `taskset`, runs one compiler at a time
and takes about three and a half minutes on the host the record was made on (x86-64 Linux, 4
shared cores). The library is the checkout's Release build at the `boundary` level, at `e4824f3`;
the sketches are those beside this directory, and the design the draft they were written for.

Every file of `out/` is the same from one run to the next but `threads.txt`: its counts of designs
never taken follow the two threads' timing, so the lines the record quotes from it are those of
the run that wrote `out/`, and a run into `out/` writes others. What the record draws from them
(18 PASS in every run, no design lost with two slots and the first design in slot 0, tens to
hundreds lost with three and about half on one core) held in every run made.

## What is here

| File | What it is |
|---|---|
| `lead.h` | Noise, decaying taps, a design made by the own-type designer, the direct sum in long double, a compare by bits |
| `lead_kernel.cpp` | The kernel's three functions written again from sections 3.2 and 7.2, counting each term and each fade; `lead` links it in place of the second sketch's |
| `lead_handler.cpp` | A `check_failed` that prints the code and stops |
| `lead.cpp` | Eight sections on one thread over the third sketch's stage and exchange (`third/partitioned_fir_sketch3.h`, `third/exchange_sketch3.h`): `lead NAME` |
| `lead_contract.cpp` | The own-type designer's tables, built at two contraction settings |
| `lead_fade.cpp` | Section 7.2's law, three ways, against the second sketch's own kernel |
| `lead_count.cpp`, `lead_count.py` | Workloads counted a call at a time under callgrind, over the third sketch's stage and the second sketch's own kernel, built as the sketches' counted workloads are |
| `lead_cases.cpp` | Seven things a host can write about the spec and the view, one a build |
| `lead_rom_gen.py`, `lead_rom.cpp` | A constant design over a long table in ROM, at the compilers' default limits |
| `lead_plan.cpp` | What a designer's object references of the transform, by how it reaches its plan |
| `checks.sh` | Builds and runs them all |
| `out/` | Each section's output, from the last run of 2026-12-23 |

## What each section prints

**`out/states.txt`** (`lead states`). Section 7.4's callback, `take_into(stage, state)` and then
the run, on one thread with the control side's turn before each callback and two slots, where the
stage steps and where it fades. Each row finds the first callback before which the helper hands
out a slot, says which state still views that slot's table, writes values that are not numbers
there and counts the values of the next three callbacks that are not numbers. The first two rows
are the callback as written, and sound. The next eight are four things a host can write that
compile clean: the call on a copy of the stage; one configuration over two states 24 frames apart
with the call asked of one; a `take()` of the caller's own that looks and does not set; and the
first design set directly beside the call. Each reads the table handed out. The last two are no
mistake: the same two states with the call written out over both from the exchange's own
`release()` and `take()`, the release made only when both have settled. It is sound.

**`out/repost.txt`** (`lead repost`). A design the host holds, whose table is slot 0, posted again
while the stage runs another: by the exchange's own `post()`, after which `acquire()` gives the
table the stage reads, and by the helper's `post(exchange, slot, design)`, after which it does not.

**`out/v10.txt`** (`lead v10`). What V10's compare would compare: `most_partitions` of three specs
written by `with_response()` alone, the same three with the bound written into each spec as the
design's section 4.5 has it, and the default spec beside a design of one partition, with each
design's `backing_size()`; a design of fewer partitions whose spec leaves the bound out, on a
state bound for more, which the compare refuses and which is exact; and a configuration for
another bound assigned over a bound stage, which passes no `set_design()` and is cut.

**`out/tail.txt`** (`lead tail`). The last frame that is not zero after an input's last, across a
step and a fade to a longer, a shorter and an absent response, with the design set at the input's
last frame and 197 frames into the zeros after it, against section 3.5's two tails.

**`out/zero.txt`** (`lead zero`). Section 8's composition, `mix | parallel<fir, steady{stage},
by_caller> | mix`, with both arms' designs set between two calls 37 frames into a hop: the frames
whose sum is neither whole response's, by the direct sum in long double.

**`out/sizes.txt`** (`lead sizes`). `sizeof` the configuration with no serial up to the matrix
that passes 512 bytes; `fft_accepts_constant` at hops of D60's set and past it, and in q31; section
8's `parallel` in `double`; the spec's bytes and its `holds_view`; the state's bytes for a stage
that steps and one that fades, spread and not; and the design's bytes beside a mirror of its
members with a generation of 32 bits after them.

**`out/steady.txt`** (`lead steady`). `steady{stage}` over a 1 by 2 stage, run bare, against the
bare stage by bits, with `steady`'s `is_in_place`.

**`out/align.txt`** (`lead align`). The terms a callback sums and what the completing callback
sums, by how far into a hop the callbacks begin, counted in `lead_kernel.cpp`: Hop 512, `Spread`
448, callbacks of 64 begun 0, 16, 32, 48 and 63 frames into a hop, one path and true stereo, a
step with no design set and a fade with a design before every hop; and callbacks of 48 frames,
which do not divide the hop.

**`out/count.txt`** (`lead_count.py rows`). The same in instructions on the host: the worst
callback at each alignment over the aligned one with no design set and over the hop of the stage
that does not spread, at 0.5 s and at 2 s; callbacks of 48 frames; callbacks of 480 frames, at
three values of `Spread` and not spread; Hop 480 in callbacks of 64 frames, the worst callback of each kind (one
that completes no hop, one that completes a hop on its last frame, one that completes a hop
inside it); and one `from_spec()` of 1 to 188 partitions over a hop of the stage that runs its
design.

**`out/fade.txt`** (`lead_fade`). At hops of 64, 256, 480 and 960: the weights `(n + 1) / Hop`
that are not exact and those that differ from `(n + 1)(1 / Hop)`; the second sketch's kernel
against three readings of the law, by bits; and the signs a fade writes between two outputs that
are each a zero of negative sign.

**`out/cases.txt`** (`lead_cases.cpp`). Whether each of seven cases compiles, the warnings of the
first under both compilers, and the address sanitizer's report when the first runs.

**`out/rom.txt`** (`lead_rom.cpp`, `-fsyntax-only`). Whether a constant design over 96,444 and
578,664 bins is a constant under `g++-13` and `clang++-18` at their default limits, with the
check's comparisons in line and through the library's `fir_finite` and `fir_same`.

**`out/plan.txt`** (`lead_plan.cpp`). The members of `fft_plan<float>` an object references when
it transforms through the hop's constant plan and through a plan of a length known when it runs.

**`out/contract.txt`** (`lead_contract.cpp`). The tables the own-type designer writes at three
hops in `float` and two in `double`, as hashes of their bytes, from a build with `-mfma` at
`-ffp-contract=fast` and one at `-ffp-contract=off`, with the fused instructions each image holds.

**`out/threads.txt`**. The third sketch's own `two_threads3 10000 1000`, built here from its
sources: a first run for the rows' names, then three runs and one held to one core, the designs
never taken in each of its first ten rows.

**`out/library.txt`**. The lines of the checkout that the findings on the plan and the contracts
cite, and the lines of the design the record's choices rest on, by `grep`.

## What these do not do

Everything is on the host, with GCC 13 (Clang 18 where a section names it), at the `boundary`
level. No count is of a Cortex-M core; no section runs two threads but the author's own program,
so the call over two states is sound on one thread and untried between two; no model of the
protocol is here. The audit's record lists what the lead did not run again.
