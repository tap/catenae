# steady: its ports, the type it holds, and the backing under a name

Copyright 2026 Timothy Place

Throwaway evidence for the maintainer's three answers of 2026-12-24, one change ahead of the
partitioned convolution. Nothing here is library code, and nothing is copied from it unread.

- **R4**: `steady<Config>` is in place only where `Config` has one port type.
- **R5**: `steady` answers to the type it holds and takes its design.
- **R6**: a holder's name binds the backing of what it holds.

It was read by five reviewers, in two rounds, and revised after each on 2026-12-25
(`docs/audits/2026-12-25-steady-design.md`). `F` and a number below is a finding of that record.

| File | What it is |
|---|---|
| `steady.patch` | the change, over `chain.h`, `stage_traits.h`, `named.h` and `steady.h` alone |
| `host_check.cpp` | each new behaviour, 44 facts |
| `refusals/`, `refusals.sh` | 62 cases that name, bind or hold, by either compiler; 37 to 62 are the reviewers' |
| `refusals_before.txt`, `refusals_after.txt` | what they print, without the patch and with it |
| `host_writes.cpp` | what a host writes, today's form and the changed one, to one checksum |
| `harness_two_names.cpp` | where the library's own test harness has to follow |
| `harness.patch` | the harness that follows, over a patched copy |
| `held_name.patch` | question 1 of the note, over a patched copy: `steady` answers to the held stage's name |
| `backing_lookup.patch` | question 3: R12 covers a backing |
| `design_alone.patch` | question 4: a holder's `design()` where only the constructor is missing |
| `battery.sh` | the library's own battery over a patched copy, every hosted image or those of `IMAGES` |
| `weigh.cpp`, `compare.sh` | types and bytes, and the machine code of what has a `steady` already |
| `mutate.py` | sixteen mistakes in the patch, and what catches each |

## The commands

Run from this directory. `DIR` is an empty scratch directory. `GTEST` is a checkout of GoogleTest
at the commit the library pins; leave out what names it and CMake fetches it.

```sh
git -C ../../.. archive --prefix=before/ HEAD | tar -x -C DIR            # the library as it is
git -C ../../.. archive --prefix=after/ HEAD | tar -x -C DIR
patch -p1 -d DIR/after < steady.patch                                    # and patched

cmake -S . -B DIR/b_sketch -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_SOURCE=DIR/after \
    -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=GTEST               # and -DCATENAE_CHECKS=audit
cmake --build DIR/b_sketch -j2 && DIR/b_sketch/host_check

INC=DIR/b_sketch/catenae/generated/include
./refusals.sh DIR/before $INC g++-13 | diff - refusals_before.txt        # and clang++-18
./refusals.sh DIR/after $INC g++-13 | diff - refusals_after.txt

for q in held_name backing_lookup design_alone; do                       # questions 1, 3 and 4
    cp -r DIR/after DIR/$q && patch -p1 -d DIR/$q < $q.patch
    ./refusals.sh DIR/$q $INC g++-13 | diff refusals_after.txt -
done
cp -r DIR/held_name DIR/both && patch -p1 -d DIR/both < backing_lookup.patch
./refusals.sh DIR/both $INC g++-13 | diff refusals_after.txt -           # 1 and 3 together

HANDLER=DIR/b_sketch/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o
for form in "before " "after -DSTEADY_AFTER"; do
    set -- $form
    g++-13 -std=c++17 -O1 $2 -I DIR/$1/include -I $INC -I DIR/$1/examples host_writes.cpp $HANDLER \
        DIR/b_sketch/catenae/libcatenae.a -o DIR/host_writes && DIR/host_writes
done

DIR/b_sketch/harness_two_names                                           # the harness fails
cp -r DIR/after DIR/harness && patch -p1 -d DIR/harness < harness.patch
g++-13 -std=c++17 -O1 -I DIR/harness/include -I $INC -I DIR/harness/tests/fixtures \
    -I DIR/harness/tests/support -I GTEST/googletest/include harness_two_names.cpp $HANDLER \
    DIR/b_sketch/catenae/libcatenae.a DIR/b_sketch/lib/libgtest.a -o DIR/h2 && DIR/h2   # and passes

./battery.sh DIR GTEST

for t in before after; do
    cmake -S DIR/$t -B DIR/b_$t -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_BENCH=ON \
        -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=GTEST
    g++-13 -std=c++17 -I DIR/$t/include -I $INC -I DIR/$t/tests/fixtures weigh.cpp \
        DIR/b_sketch/catenae/libcatenae.a -o DIR/weigh_$t && DIR/weigh_$t > DIR/weigh_$t.txt
done
diff DIR/weigh_before.txt DIR/weigh_after.txt
./compare.sh DIR DIR/b_before DIR/b_after TARGET...                      # the targets are below
python3 ../../../scripts/icount.py --key host --build-dir DIR/b_after --report-only \
    --prefix catenae_icount_stft --record DIR/stft.json     # and over b_before; fft_fir, denoise,
                                                            # multitap, feedback_delay

python3 mutate.py DIR/after $INC GTEST/googletest/include DIR/mutants \
    DIR/b_sketch/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o \
    DIR/b_sketch/catenae/libcatenae.a DIR/b_sketch/lib/libgtest.a
```

`compare.sh` was given every example, the C ABI and every ratchet row, probe, stack and layout
image, 489 targets on the host. For the M55 it was given every example, row, probe, stack and layout
image, 485 targets, over two builds with
`-DCMAKE_TOOLCHAIN_FILE=DIR/$t/cmake/arm-cortex-m55-mps3.cmake`, `-DCMAKE_BUILD_TYPE=MinSizeRel`,
`-DCATENAE_BUILD_TESTS=OFF`, `-DCATENAE_BUILD_BENCH=ON` and `OBJDUMP=arm-none-eabi-objdump`. They
are the names `ninja -C DIR/b_before -t targets all` gives that begin `catenae_example_`,
`catenae_icount_`, `catenae_probe_`, `catenae_stack_` and `catenae_layout_`, and `catenae_c`.

## What there is today

**Ports that differ.** `steady` says `is_in_place = true` for every configuration, and the traits
let a stage be in place only with one port type. So a chain that holds a steady region of one
channel to two does not compile, and the message speaks of a mistake the reader did not make:
"a stage is in place only with one port type, input_group 1 and max_outputs_for(n) == n" (cases 01
and 03). Nothing else is wrong. Its FIFO holds frames of the output's port already, and the same
steady run by hand, outside a chain, compiles (case 02).

**The type it holds.** `stage<Config>()`, `stage_state`, `apply_design` and `latency_before` find no
stage (04). A control or a key that names `Config` reaches it already, since a steady publishes its
configuration's own entries, and so does `latency_before<Config>()` where `Config` has one.

**A name.** `backing<Name>` is refused over a holder (20), while the inner type binds. Two named
steadys of one stage type cannot be reset at all: the names find nothing (21) and the type finds
two (22). The way out is to name the stage inside each steady; a host that wants the steady by a
name too gives two names for one thing (F15).

## What the patch does

- `is_in_place` is whether the two port types are one. `run` does not change.
- `steady` derives from `held_design`, the base `emit`, `overlay` and `tap` have, and specialises
  `holds_a`. `design_type`, the constructor from a design, `design()` and `set_design()` are there
  whole or not at all. Its empty base is a type for each configuration: with one for all, a steady
  of a steady grows.
- `stage<Config>()` is the steady, as it is the `emit` for a generator's type. So
  `stage_state<Config>()` is the steady's state, FIFO included, and `.inner` is still written for
  the configuration's part. Only the design is reached without it.
- `named` puts its holder's published backings under the name (`detail::backing_under`). Over a
  holder with a backing it derives from it through a base with a trusted reset that hands a view
  that names the holder on as the held stage's, and over a chain with the chain's own `reset` too,
  so a named chain is reset by its own name (37; F2). The holder's member `backings` is the list
  with the name (61; F24), and what counts as a chain is what derives from one, not what `is_chain`
  says of (62; F25). The stage's own type or name still binds. A name over a holder of two backings
  binds neither, and is refused (23, 38).
- `apply_design` has a message of its own where the stage found takes no such design (15, 40; F1).

Two steadys of one stage type, each named, are then reset by their names (21).

## What was seen

On 2026-12-25, over the library at `1cad1908`, with GCC 13.3.0 and Clang 18 on x86-64 Linux:

- `host_check`: 44 facts, 0 failed, at both check levels under GCC, and at C++17, 20 and 23 under
  both compilers.
- `refusals.sh`: the two records, the same text under both compilers. With each optional patch the
  cases that differ from `refusals_after.txt` are, by `held_name.patch`, 14, 17, 34, 41, 42, 50 and
  51; by `backing_lookup.patch`, 41, 42, 57 and 58; by `design_alone.patch`, 40; and by the first
  two together, those of both, with 51 refused.
- `host_writes`: both forms print "latency before the filter 7, checksum c0ad2261".
- `harness_two_names`: the library's harness reports a wrong output in all four shapes and the reset
  by the two names is right. With `harness.patch` all five are.
- `battery.sh`: 27 images, 2,015 tests, all passed; 307 of 311 compile-fail and link cases, the
  other four named below.
- `weigh.cpp`: one type moves, a named holder's `backings`, and no size.
- `compare.sh`: 546 of 546 objects the same on the host, 517 of 517 for the M55. `icount.py`'s 32
  rows count the same, their checksums with them.
- `mutate.py`: sixteen mistakes, sixteen caught.

## What compiles on main and would not

- `stage<T>()`, `stage_state<T>()`, `apply_design<T>()` and `latency_before<T>()` where one member
  is a `T`, or is named `T`, and a steady with no name holds a `T` (05 to 09). It is the rule
  `emit`, `overlay` and `tap` have; the remedy is a name on the steady. `latency_before<T>()` is
  refused for the same clash inside a chain that a member holds (53; F23).
- A reset by `backing<X>` where `X` names one stage and a holder over another, or a holder of two
  that has `X` inside (25, 26). The remedy is another name.

## One name, two stages

A backing is matched against its list alone. So one name on two things can be one stage to a reset
and another to a call or a lookup: 43 and 41 with the patch, 44, 50 and 42 on `main` already (F5,
F11). `held_name.patch` alone refuses 41, 42 and 50, and with `backing_lookup.patch` 51, 57 and 58
too. Nothing here
refuses 43 or 44, a backing and a control.

## What the real change has to touch

- Four compile-fail cases. `backing_names_holder` expects the refusal R6 takes away: its case
  becomes its control, and a name over a holder of two its case. `backing_names_stage_twice`,
  `held_type_holder_beside_a_controlled_stage` and `held_type_design_of_a_generator_without_one`
  pin words the patch changes.
- `tests/support/catenae_test/harness.h`: its driver gives each backing by `Es::stage_type`. Two
  named steadys of one stage type, which a caller can now reset, then get one storage between them,
  and the harness reports a wrong output that is its own (`harness_two_names`: the harness fails, a
  caller's reset by the two names does not). With `harness.patch` it gives each by a name that finds
  it alone, and passes; so do `catenae_tests_control`, `catenae_tests_multitap` and
  `catenae_tests_delay_line`, 232 tests, built from that copy.
- `named.h`'s card and the comments of `chain.h`, `stage_traits.h` and `steady.h`: in the patch.
- The requirements, the pages and `PLAN.md`'s rows, each with its new words:
  `docs/design/steady.md` section 7.

## Left to the maintainer

`docs/design/steady.md` section 9: whether `steady` answers to the held stage's name
(`held_name.patch`: 14 and 51 compile, 34, 42 and 50 are refused where they compile today); whether
`control<Name>` over a named holder drives the control inside (19, not built); whether R12 covers a
backing (`backing_lookup.patch`: 41, 42, 57 and 58 refused); and whether a holder has a `design()`
where only the constructor from one is missing (`design_alone.patch`: 40 compiles).
