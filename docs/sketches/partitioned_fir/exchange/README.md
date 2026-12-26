<!-- Copyright 2026 Timothy Place -->

# The exchange sketch

Throwaway evidence for the design issue 131 asks for, beside the partitioned convolution's own
sketch one directory up: nothing in the library builds on it, and nothing is copied from it unread.
It goes when the design's last pull request lands.

`PLAN.md` 6.3 words an acknowledgement in prose: a design that holds a view cannot go through a
mailbox, so the control thread posts the new table's identity, the audio thread posts back the
generation it now runs, and the control thread reuses a table's storage only after seeing a later
generation acknowledged. No code implements it. This sketch writes it as a type,
`sketch::exchange<T>`, over two `catenae::mailbox` objects and the public surface alone (at
`bec33a0`), finds out what the type has to be, and shows each answer by a program: every
interleaving of the two sides on one thread, two real threads plain and under the thread sanitizer,
and a timer interrupt against a main loop on three Cortex-M cores under QEMU. Each program prints
`PASS` and `FAIL` lines and returns its count of `FAIL`s. The numbers are counts, bytes and
instructions; no time is printed or quoted.

| File | What it is |
|---|---|
| `exchange_sketch.h` | `sketch::exchange<T>`: `post()`, `posted()`, `released()` and `retired(g)` for the control thread, `take(apply)`, `taken()` and `release()` for the audio thread, `reset()` for neither running. `sketch::exchange_slots<N>`, the control thread's bookkeeping for N slots of storage (`acquire()`, `post()`, `first_is()`, `first_is_elsewhere()`). `sketch::generation_after(a, b)`, the comparison through the wrap. `EXCHANGE_SKETCH_MUTANT` breaks the rule or the type in one place (1, 2, 3, 5, 6, 7; the header lists them). Public surface alone: `catenae/mailbox.h`, `namespace.h`, `table_view.h`. |
| `exchange_reporting.h` | What the type could be if written for the purpose and not over two public mailboxes: `sketch::reporting_mailbox<T>`, the text of `catenae/mailbox.h` with its post returning whether the value it replaced was never taken and making the value in its slot; `sketch::reporting_exchange<T>`, one such triple buffer and one atomic word for the acknowledgement; `sketch::reporting_slots<N>`, the bookkeeping that frees a replaced design's slot at once, with the guard that needs. Not over the public surface, by intent: it is the changed copy the findings argue for. |
| `exchange_model.cpp` | Every interleaving, on one thread. Section 1 holds the model to the two headers call for call; section 2 explores the sketch as it is with 2 and 3 slots; section 3 runs each mutant to its shortest counterexample; section 4 explores the post that reports. One mailbox operation is one step (its header says what that leaves out). Built with `EXCHANGE_SKETCH_MUTANT` set it runs section 1 alone, the header's mutant against the model's. |
| `exchange_threads.cpp` | Two real threads: a control thread that writes a table of 3,000 words into a free slot and posts a view of it, an audio thread that takes, reads every word of every table it holds, fades over 1 to 4 passes reading both, releases and reads on. Arguments: takes from generation 0, takes from generation 2^32 - 1000. With 2 and 3 slots; built plain and under the thread sanitizer, with each of mutants 1, 2, 3, 4 and 6, and (`EXCHANGE_REPORTING`) over `exchange_reporting.h` with 3 and 4 slots. |
| `exchange_interrupt.cpp` | The Cortex-M image: SysTick's handler one side and the main loop the other, each way round, with 2 and 3 slots, 3,000 designs a run, judged by the summary it prints under QEMU. Prints the type's bytes on the target. |
| `exchange_count.cpp`, `exchange_count.py` | The instructions one call of each operation executes on a core: one image an operation and a design's size, between the ratchet's two markers (`tools/probe/call_marker.h`), counted by the ratchet's QEMU plugin (`tools/qemu_insn_plugin/insn_count.c`); the script runs the 48 images and prints the table. |
| `exchange_sizes.cpp` | Bytes for a design of 16, 64 and 256 bytes beside a mailbox of the same bytes; that a static exchange is constant-initialized (`CATENAE_CONSTINIT`), that all zero is at rest, and that a design which views no slot, once taken and released, leaves every slot free. |
| `exchange_warnings.cpp` | The two headers with every member instantiated, for a compile under the library's warning sets at C++17, 20 and 23. Nothing links it. |
| `CMakeLists.txt` | Builds the programs over a checkout (`EXCHANGE_CATENAE_ROOT`, by default this one) and a build tree of it that holds the generated `catenae/config.h` (`-DEXCHANGE_CATENAE_BUILD=`). Headers alone: nothing of the library is compiled or linked. Cross-compiling, it builds the interrupt and count images instead. |

## Reproducing

From the checkout's root, with a build tree of the library at `build` (any tree that holds
`generated/include/catenae/config.h`; an `audit` tree gives the `audit` level).

```sh
cmake -S docs/sketches/partitioned_fir/exchange -B build-exchange -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 -DEXCHANGE_CATENAE_BUILD=$PWD/build
cmake --build build-exchange -j2

(ulimit -v 4000000; build-exchange/exchange_model)                    # every interleaving
for m in 1 2 3 5 6 7; do build-exchange/exchange_model_mutant_$m; done    # the header's mutants are the model's

build-exchange/exchange_threads 1000000 100000                       # two threads
build-exchange/exchange_threads_tsan 100000 20000                    # and under the thread sanitizer
build-exchange/exchange_threads_reporting 1000000 100000             # exchange_reporting.h, 3 and 4 slots
build-exchange/exchange_threads_tsan_reporting 100000 20000
for m in 1 2 3 4 6; do build-exchange/exchange_threads_mutant_$m 20000 5000; done
for m in 1 2 3 4 6; do TSAN_OPTIONS=halt_on_error=1 build-exchange/exchange_threads_tsan_mutant_$m 20000 5000; done

build-exchange/exchange_sizes
nm -C build-exchange/exchange_sizes | grep g_static                  # b or B: .bss
```

The headers under the library's warning sets, each standard, each compiler:

```sh
for std in 17 20 23; do
  g++-13 -std=c++$std -fno-exceptions -fno-rtti $(grep -v '^#' tools/warnings/gcc.txt) -Iinclude \
      -Ibuild/generated/include -c docs/sketches/partitioned_fir/exchange/exchange_warnings.cpp -o /dev/null
  clang++-18 -std=c++$std -fno-exceptions -fno-rtti $(grep -v '^#' tools/warnings/clang.txt) -Iinclude \
      -Ibuild/generated/include -c docs/sketches/partitioned_fir/exchange/exchange_warnings.cpp -o /dev/null
done
```

The boards, with `gcc-arm-none-eabi` and `qemu-system-arm` (the M4F; the M33 and the M55 with
`arm-cortex-m33-mps2.cmake` and `mps2-an505`, `arm-cortex-m55-mps3.cmake` and `mps3-an547`, and no
`CATENAE_M4_FPU`):

```sh
cmake -S docs/sketches/partitioned_fir/exchange -B build-exchange-m4f -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON \
      -DEXCHANGE_CATENAE_BUILD=$PWD/build
cmake --build build-exchange-m4f -j2 --target exchange_interrupt exchange_interrupt_mutant_1 exchange_interrupt_mutant_2
qemu-system-arm -M mps2-an386 -nographic -semihosting -kernel build-exchange-m4f/exchange_interrupt
```

The counts, in a Release tree as the ratchet's are, with the ratchet's plugin built
(`../README.md` says how):

```sh
cmake -S docs/sketches/partitioned_fir/exchange -B build-exchange-m4f-release -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON \
      -DEXCHANGE_CATENAE_BUILD=$PWD/build
cmake --build build-exchange-m4f-release -j2
python3 docs/sketches/partitioned_fir/exchange/exchange_count.py mps2-an386 build-exchange-m4f-release \
      /path/to/libinsncount.so
```

## Where it was run

Ubuntu 24.04.5 on x86-64, four cores shared with other work (so no time is quoted, and the
threads' counts differ from run to run), GCC 13.3.0, Clang 18.1.3, CMake 3.28.3 with Ninja, on
2026-12-23. `exchange_model` printed the same lines in three trees (GCC at `boundary`, GCC at
`audit`, Clang at `boundary`), 25 `PASS` and `0 FAIL`; `exchange_sizes` the same lines in the
three; `exchange_threads` and its reporting build `0 FAIL` in each, and no sanitizer report in the
GCC sanitizer builds. `exchange_warnings.cpp` compiled with no warning under both warning sets at
the three standards. No file of the sketch names `catenae::detail` or includes a header of
`catenae/detail/`.

The boards: `arm-none-eabi-gcc` 13.2.1 20231009 and QEMU 8.2.2 (Debian 1:8.2.2+ds-0ubuntu1.20),
`mps2-an386` (the M4F), `mps2-an505` (the M33) and `mps3-an547` (the M55), the interrupt images at
MinSizeRel and the counted ones at `-O3`. QEMU runs one core and its timer follows the host's
clock, so an interrupt image's counts differ from run to run too.

Not run: Clang's thread sanitizer (this machine has no `libclang_rt.tsan` for it); real hardware
with a weaker memory order than x86-64's (the arm64 legs); Hexagon and the soft-float M4; MSVC;
2^32 posts in a row (the wrap is reached from a generation set just short of it, finding 4); the
counts on the M33 and the M55.

## What the sketch found

Lines quoted are the programs' own, from the trees above. A threads or interrupt line is one run's.

1. **The rule holds as `PLAN.md` words it, with two slots, and the comparison must be strict.**
   `exchange_model`, section 2: with 2 slots and with 3, a stage that steps, one whose `apply()`
   reads the table it held, one that fades and one that fades and settles before it takes, the
   first table in slot 0 or in no slot, 32 rows, `stale never` and `can post always` in each. With
   generations modulo 2^4 the search closes (97 to 2,917 states), so every reachable state of the
   model was seen, through the wrap; modulo 2^32 it stops at 22 steps (1,668,450 interleavings of
   22 steps with 3 slots and the first table elsewhere). Storage reused once `released() >= g` is
   read after 2 steps: the control side writes slot 0, which generation 0 still views.
   Two threads: `2 slots ... takes 1000000 posts 1000001 ... tables read 8077101 torn 0`,
   `3 slots ... takes 1000000 posts 1518363 never taken 518363 ... tables read 7815365 torn 0`,
   and under the sanitizer 100,000 takes each with no report. Each board, each way round, 3,000
   designs with 2 slots and with 3: `0 FAIL`.

2. **`release()` is its own call, after the stage has settled, and the acknowledgement follows
   `apply()`.** Folded into `take()` (mutant 2) under a stage that fades, the table it fades from
   is written under it after 8 steps. Under a stage that steps the fold is sound in every
   reachable state (97, modulo 2^4). Posted before the design is applied (mutant 3), an `apply()`
   that reads the table the stage held reads it written after 7 steps; with a stage that steps and
   an `apply()` that reads no table it is sound (145 states, closed). So one type serves both
   kinds of stage only with the two calls apart: a stage that steps calls `take()` and then
   `release()` in the same callback; a stage that fades calls `release()` once its fade is done.
   `release()` posts nothing where it has nothing new to say (3 instructions on the M4F), so it
   may be called every callback. After a stage's own reset in mid-fade the audio side calls
   `release()`: it reads the old table no more.

3. **A caller must never compare generations itself: `released() > g` read as a plain comparison
   fails at the wrap.** Mutant 6, modulo 2^3: a stale read after 48 steps (generation 0 is posted
   again from slot 0 with 7 released, and `7 > 0` calls slot 0 free), and on the way a control
   side that can never post. Two threads, from generation 2^32 - 1000: `2 slots ... takes 1001
   posts 1015 ... torn 10 ... disorder 1 STALLED`, and with 3 slots 5,000 takes with 19 tables
   torn; from generation 0 the same build passes, so a battery that never reaches the wrap sees
   nothing. The sketch's answer: generations are serial numbers modulo 2^32, compared by
   `generation_after()`, and the type answers the question itself, `retired(g)`, as the helper
   does. The comparison is right while two generations are less than 2^31 posts apart. With the
   helper every post takes a slot, so the control side is never more than N posts ahead and the
   window is never reached; a post that is not held to slots needs a guard (finding 6).

4. **The wrap needs a seam in the type or its battery cannot reach it.** `reset_at(first)` sets
   the generation the stage holds at rest; section 1 runs every sequence of 9 calls from
   generation 2^32 - 2 against the model, and the threads cross 2^32 from 2^32 - 1000. Without
   such a seam the wrap is 2^32 posts away. The library can keep it out of the public type (a
   test-support friend), but it has to exist.

5. **Two slots are enough never to be held up for good; "held up" is `acquire()` answering `none`
   until the audio thread has run a take and a release.** Neither side ever waits. With N slots and
   the first table in one of them the control side posts N - 1 times with the audio side not
   running, and N times where the first table is in no slot (`alone 0..1` and `0..2` with 2 slots,
   `0..2` and `0..3` with 3; no other count was explored here); the shortest way to a held up
   control side is 2 steps with 2 slots (write slot 1, post) and 4 with 3. With 2 slots the two
   sides alternate strictly: of the steps that change the state there is 1 interleaving of 22, and
   two threads print `posts 1000001 never taken 1`: no design is ever superseded, because none can
   be posted until the last is released. With 3 slots a newer design can supersede one not yet
   taken (518,363 of 1,518,363 posts in the run above). In every state, once the audio side has
   taken, settled and released, the control side has a slot (`can post always`). Two slots suit a
   host that loads one response at a time and can wait a callback or a fade; three let a second
   load start before the first is acknowledged. While the stream is stopped the audio side does not
   run, so the control side is held up after those posts until it runs (or the exchange is reset,
   finding 9).

6. **A second post before the first is taken leaves the first's storage held until a later
   generation is released, because the public mailbox's post says nothing.** The first design is
   never read, yet the control side cannot know. The triple buffer does know: its exchange of
   the middle word returns the "fresh" bit of what it replaced. `exchange_reporting.h` returns
   that bit, and its bookkeeping frees the replaced design's slot at once. Section 4 (modulo 2^4,
   closed): with 3 slots and a stage that steps the control side is then never held up between
   two callbacks (`between 0` of 13,825 states); a stage that fades and settles before it takes
   needs 4 (`between 0` of 268,417; 480 with 3); a stage that takes while it fades is still held
   up with 4 (7,680), and 5 were not explored. Two threads over the real code:
   `4 slots ... takes 1000000 posts 15945358 never taken 14945358 no free slot 0 ... torn 0`,
   and `no free slot 0` with 4 slots in every run made, under the sanitizer too, with no report.
   It costs a guard. The control side can now run any number of generations ahead of the audio
   side, and half the range ahead the comparison frees a slot still posted: without the guard
   section 4 finds the stale read in 22 steps with 3 slots (nine posts, the audio side not
   running, modulo 2^4). With no slot free while the last post is 2^31 - 1 generations past the
   release, every row closes with `stale never`. Section 1 holds that model to
   `reporting_exchange` and `reporting_slots` call for call (51,585,946 comparisons a row, 0
   differ), to a post that replaces a design never taken; nine calls do not reach the guard, which
   the model alone shows. This is a change to the mailbox's contract or a second core beside it:
   the maintainer's to choose, not the sketch's to make.

7. **`released()` as one number is enough; the per-generation question is `retired(g)`, and it is
   the one the type should answer.** A report of each generation's fate would tell the control
   side nothing the rule uses: storage is free when a later generation is released, whatever
   became of its own. What a caller wants to ask is "may I write this again", and asking it of
   the type keeps the comparison in one place (finding 3).

8. **An object, as a mailbox is, and all zero is at rest.** `exchange_sizes`:
   `PASS  a static exchange is constant-initialized and trivially destructible, and all zero is
   at rest: generation 0, nothing posted, slot 0 held`, and `nm` shows `b g_static_exchange` and
   `B g_static_slots`. All zero means: the stage's own design is generation 0, nothing is posted,
   nothing waits to be taken, 0 is released. The helper's zero is the safe one: slot 0 holds
   generation 0 and the others are free (slot 0's bit is stored inverted); a control side whose
   first table is in no slot says so (`first_is_elsewhere()`). The other form the library has, an
   empty configuration and a state of plain words (`queue`, `frame_clock`), cannot be written
   outside the library: the atomic operations on a plain word are `catenae::detail` names in the
   public `catenae/compiler.h`. The library can write either. The object matches the mailbox the
   type stands beside and has no reset to forget; the state form matches the newer `queue` and
   would let a C ABI hold it in a state struct. The sketch built the object.

9. **`reset()` is for neither side running, and it renames what the stage holds as generation 0.**
   It empties both directions and zeroes the four words; the control side then tells the helper
   which slot holds the stage's design (`first_is(slot)`), or that none does. It is rarely needed:
   generations run on across a stream's stop and start, and nothing is gained by starting them
   again. Its use is a host that sets the stage's design directly while the stream is stopped.
   Called while either side runs it is a race, as a mailbox's is; the type cannot check that.

10. **Bytes.** `exchange_sizes`, x86-64, and the interrupt image on the boards:

    | Design | Mailbox of the same bytes | `exchange` (two mailboxes) | `reporting_exchange` | on the boards: `exchange`, `reporting_exchange` |
    |---|---|---|---|---|
    | 16 | 60 | 128 | 104 | 112, 88 |
    | 64 | 204 | 272 | 248 | 256, 232 |
    | 256 | 780 | 848 | 824 | 832, 808 |

    Three copies of the design, and past them 80 bytes over two mailboxes or 56 written for the
    purpose (64 and 40 on the boards). `exchange_slots<2>` is 12 bytes, `<3>` 16, `<4>` 20;
    `reporting_slots<3>` 20, `<4>` 24. The table's storage is the caller's and is not counted.
    Each side's two words sit beside the other's in one object, as a mailbox's do.

11. **Instructions on the M4F** (`exchange_count.py`, the mean of 1,000 calls and the most):

    | Call | 16 bytes | 64 bytes | 256 bytes |
    |---|---|---|---|
    | `post()` | 32.0, 32 | 91.0, 91 | 339.0, 339 |
    | `released()`, an acknowledgement waiting | 28.3, 30 | 28.3, 30 | 28.3, 30 |
    | `released()`, none | 6.0, 6 | 6.0, 6 | 6.0, 6 |
    | `take()`, a design waiting | 29.0, 31 | 36.0, 38 | 180.0, 182 |
    | `take()`, none | 4.0, 4 | 4.0, 4 | 4.0, 4 |
    | `release()`, a generation to say | 25.0, 25 | 25.0, 25 | 25.0, 25 |
    | `release()`, nothing to say | 3.0, 3 | 3.0, 3 | 3.0, 3 |
    | `exchange_slots<3>::acquire()` | 54.8, 57 | 54.8, 57 | 54.8, 57 |
    | `exchange_slots<3>::post()` | 54.0, 54 | 107.0, 107 | 354.0, 354 |
    | `mailbox::post()` of the same bytes | 23.5, 24 | 30.5, 31 | 174.5, 175 |
    | `mailbox::take()` of them | 25.7, 27 | 32.7, 34 | 176.7, 178 |
    | `reporting_exchange::post()` | 32.0, 32 | 40.0, 40 | 184.0, 184 |
    | `reporting_exchange::released()` | 4.0, 4 | 4.0, 4 | 4.0, 4 |
    | `reporting_exchange::take()`, a design waiting | 29.0, 31 | 36.0, 38 | 180.0, 182 |
    | `reporting_exchange::release()`, a generation to say | 7.0, 7 | 7.0, 7 | 7.0, 7 |

    Over two mailboxes a post copies the design twice, into the wrapper and then into the slot
    (339 against a mailbox's 174.5 at 256 bytes); made in its slot it is copied once (184). The
    acknowledgement as one atomic word is 4 and 7 instructions where a second mailbox is 28.3 and
    25. Every call is a bounded count with no loop that waits.

12. **Either side may be an interrupt handler.** No call waits, retries or masks an interrupt.
    The image runs SysTick's handler as the control side under a main loop that reads tables, and
    as the audio side under a main loop that writes and posts them, with 2 slots and 3, on the
    M4F, the M33 and the M55: 12 runs of 3,000 designs, no table torn (`0 FAIL` each board).
    With the interrupt the audio side and 3 slots, half the posts are superseded
    (`audio 3 ... takes 3000 posts 6000 never taken 3000`).

13. **Offer the helper with the type.** The rule lives in the bookkeeping, not in the exchange:
    of the seven breaks, four are mistakes in code a caller would otherwise write (the comparison
    one off, a slot recorded against the wrong generation, generations compared as plain numbers,
    the scan one slot short), and each is a stale read or a control side that never posts. It is
    16 bytes for 3 slots and the control thread's alone, so a class of its own beside the type,
    which the audio side's code never names. A design that views no slot (a constant, to unload
    a response) is posted through the exchange itself and recorded nowhere; once taken and
    released it leaves every slot free (`exchange_sizes`' second `PASS`).

14. **The wrapper is the limit CAT-MAILBOX-005 names, used on purpose; the library would not
    need it.** The sketch carries `{T, generation}` in a struct for which `holds_view` is false,
    which is exactly a value that refers to storage without saying so. A library type would share
    the triple buffer with the mailbox, without the mailbox's assertion, and would itself assert
    the opposite, as the sketch does: `exchange<T>` takes only a `T` that holds a view, so each
    design has one way across and the compiler names it. The acknowledgement would be one word
    (findings 10 and 11).

15. **`take()` sets `taken()` before it calls `apply()`, so the stage can read the generation
    there.** The first sketch latches a design by its table's address (its finding 5), and an
    address is not an identity once storage is reused, which is what this type exists to allow.
    The generation is one. Whether the stage's design carries it, or the stage counts its own
    changes, is the design's to say; the exchange can supply it either way.

16. **One mailbox both ways does not work, and only a liveness check sees one form of it.**
    Untagged (mutant 4), the control side's `released()` takes its own post: a stale read after 5
    steps. With each side dropping what is not for it, nothing stale is read, and the control side
    can never post again after its first: each side takes its own post back and drops it, the
    control side's `released()` its design (two threads: `takes 0 posts 1 ... STALLED`, with no
    sanitizer report) and the audio side's next `take()` its acknowledgement (the model's path).
    The thread sanitizer reports mutants 1, 2 and 3 as a race between the control thread's write of
    a table and the audio thread's read of it, and mutant 6 once the generations wrap; it has
    nothing to say about mutant 4. Mutants 5 and 7 were run in the model alone. A battery for the
    library type needs the pattern check, the sanitizer and a check that the control side posts
    again.

17. **A real-thread test can miss a break the model finds at once.** On the M4F with the
    interrupt the control side, mutant 2 printed `FAIL` for one of the two slot counts and `PASS`
    for the other in each of three runs made, not the same one each time (3 tables torn of
    330,194 read in one; none in the other). With the interrupt the audio side it was caught every
    time (4,457 torn of 17,917). The model's counterexample is 8 steps.

18. **The model's grain is one mailbox operation, and that is what it does not show.** What
    happens inside a post or a take, and the memory orders, are the mailbox's own battery's and
    the sanitizer's; the threads ran on x86-64 alone, and a board under QEMU is one core. Section
    1 is what ties the model to the code: every sequence of 9 calls (1,953,125 a row, 12 rows, 0
    comparisons differ), each of the model's six mutants told from the sketch as it is, and each
    of the header's six mutants equal to the model's, call for call.
