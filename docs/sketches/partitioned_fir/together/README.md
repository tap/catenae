<!-- Copyright 2026 Timothy Place -->

# The partitioned convolution and the exchange, together

Throwaway evidence for the design issue 131 asks for, as the directory above is: nothing in the
library builds on it, and nothing is copied from it unread. It goes when the design's last pull
request lands.

The two sketches beside it were each written alone: `../second/partitioned_fir_sketch2.h` is the
stage (`sketch2::partitioned_fir<S, In, Out, Hop, Spread, Exchange>`, whose design is a view of a
table the caller holds), and `../exchange/exchange_sketch.h` is what carries such a design from a
control thread to the thread that runs the stage and says when the storage it viewed may be
written again (`sketch::exchange<T>`, with the bookkeeping `sketch::exchange_slots<N>`). This
directory puts them together as a host would, changing neither, over the public surface of the
library alone, and says what does not fit. Its findings are numbered on from the revision's
(52 to 76); "the exchange's finding 5" is one of `../exchange/README.md`'s own.

The rig throughout: `float`, 2 in and 2 out, Hop 256 in callbacks of 64 frames, the stage that
fades (`exchange::fade`), not spread and spread over 192 frames, a state bound for 4 partitions a
path. A slot of table storage is the longest response's, 32,896 bytes; the design is 32 bytes and
the exchange 176 (the header line of `two_threads`).

| File | What it is |
|---|---|
| `together.h` | The rig's sizes and types, the responses (a function of an index, each path from none to four partitions), `design_into()` over the stage's designer, the input and the comparison by bits. |
| `callbacks.h` | The audio thread's callback as a guide's page would show it, for the bare stage and for the stage inside `steady` inside a chain; `TOGETHER_CALLBACK` chooses the guide's form (0), two mistakes (1, 2), the question asked ahead of the run (3) and the take held to a hop's first callback (4). `two_threads` runs these functions and no other form of them. |
| `two_threads.cpp` | A control thread that designs into a free slot and posts, an audio thread that runs the callback and logs the call each design was applied before, and then one thread that makes the run again with no exchange and compares every value's bits; twelve rows (the bare stage and `gain \| steady{stage}`; not spread and spread; 2 and 3 slots; the first design in slot 0 or in no slot). Then the schedule: one thread, the control side's turn before every callback. `TOGETHER_CONTROL 1` puts the first design's table in a slot the bookkeeping believes free. |
| `refused.cpp`, `refused.sh` | Nine ways to reach the stage through a chain, one a compile: the script prints which compile, and the first error of each that does not, under GCC 13 and Clang 18. |
| `in_chain.cpp` | `gain \| steady{stage}` beside a bare twin: designs given through the chain, the settled question asked through the chain after every call, the holder found by its type and by a name; then the same callback over a stage that steps. |
| `lengths.cpp` | Responses of different lengths in slots for the longest; a response longer than the state was bound for, told to the designer both ways; a new binding, and what is heard at it; and three chain cases (`lengths 4`, `5`, `6`) that end in the handler at the audit level. Its `check_failed` is its own and prints the code. |
| `terms.cpp` | The stage's kernel copied with a count of its calls: the terms (one partition's spectrum times one input spectrum) each callback sums, with no exchange, with 2 slots and with 3, the control side's turn at each callback of a hop. |
| `CMakeLists.txt` | Builds them over a build tree that holds `libcatenae.a`, contraction off, the stage's kernel a source of each program so that a sanitizer sees the table read; each of `two_threads`' forms plain and under `-fsanitize=thread`, and `-fsanitize=address,undefined`. |

## Reproducing

From the checkout's root, over the Release build of the library at the `boundary` level in
`build/` (`cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-13`, then
`cmake --build build --target catenae`):

```sh
cmake -S docs/sketches/partitioned_fir/together -B build-together -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 -DTOGETHER_CATENAE_BUILD=$PWD/build
cmake --build build-together -j2

build-together/two_threads 20000 1000                 # designs a row, designs a row of the schedule
TSAN_OPTIONS=halt_on_error=0 build-together/two_threads_tsan 10000 300
build-together/two_threads_san 5000 300

build-together/two_threads_ahead 5000 300             # form 3, and form 4
TSAN_OPTIONS=halt_on_error=0 build-together/two_threads_ahead_tsan 10000 300
build-together/two_threads_gated 5000 300
TSAN_OPTIONS=halt_on_error=0 build-together/two_threads_gated_tsan 10000 300

for m in mistake_1 mistake_2 first_slot; do           # each is to FAIL, and to be reported
    build-together/two_threads_$m 3000 300
    TSAN_OPTIONS=halt_on_error=1 build-together/two_threads_${m}_tsan 2000 0
done

sh docs/sketches/partitioned_fir/together/refused.sh $PWD $PWD/build
build-together/in_chain && build-together/in_chain_san
build-together/lengths && build-together/lengths_san
for n in 4 5 6; do build-together/lengths $n; done
build-together/terms && build-together/terms_gated
```

The same at the `audit` level, over a build tree of the library at that level (`-DCATENAE_CHECKS=audit`;
its generated `catenae/config.h` under `generated/include`), and under Clang:

```sh
cmake -S docs/sketches/partitioned_fir/together -B build-together-audit -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13 -DTOGETHER_SANITIZED=OFF \
      -DTOGETHER_CATENAE_BUILD=/path/to/the/audit/tree
cmake --build build-together-audit -j2 --target two_threads in_chain lengths
build-together-audit/two_threads 5000 300 && build-together-audit/in_chain && build-together-audit/lengths
for n in 4 5 6; do build-together-audit/lengths $n; done      # each prints "check 73 failed"

cmake -S docs/sketches/partitioned_fir/together -B build-together-clang -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=clang++-18 -DCMAKE_C_COMPILER=clang-18 -DTOGETHER_SANITIZED=OFF \
      -DTOGETHER_CATENAE_BUILD=$PWD/build
cmake --build build-together-clang -j2 --target two_threads in_chain lengths terms
```

`grep -c "detail" docs/sketches/partitioned_fir/together/*.h docs/sketches/partitioned_fir/together/*.cpp`
prints 0 for each file.

## Where it was run

Ubuntu 24.04.5 on x86-64 (four cores shared with other work, so no time is quoted), GCC 13.3.0,
Clang 18.1.3, CMake 3.28.3 with Ninja 1.11.1, on 2026-12-23, the checkout at `bec33a0`. Every
program was built with `-Wall -Wextra -Wpedantic -Wconversion -Wshadow` over the sketches' own
headers and no warning. `in_chain`, `lengths` and `terms` print the same lines under GCC and Clang,
and `in_chain_san` and `lengths_san` those lines and no report; `lengths` prints the same lines at
both levels but for the level's name. The thread sanitizer and ASan with UBSan are GCC's: this
machine has no sanitizer runtime for Clang.

The threaded rows' counts differ from run to run, as two threads' do; what is the same every run
is that the replay writes the same bits, and the schedule's rows, which one thread makes.

Not run: any core but the host (the exchange's own sketch ran it on the M4F from an interrupt);
arm64, where the memory orders are weaker than x86-64's; MSVC; the CMSIS-DSP and vDSP back ends;
`double`; a fixed-point format.

## What putting them together found

### A. Two threads, and the same run on one

52. **They fit as written** (`two_threads`; note). Neither header was changed. Over twelve rows
    the control thread designs into a slot `exchange_slots` gave it and posts; the audio thread
    takes, applies with `set_design()`, runs and releases once `settled()`; one thread then sets
    the designs that were applied before the calls they were applied before, with no exchange, and
    every value has the same bits:

    | Program | Designs a row | Rows | Reports | Values that differ |
    |---|---|---|---|---|
    | `two_threads` (GCC, `boundary`) | 20,000 | 12 PASS | | 0 of 17,747,328 to 65,403,392 a row |
    | `two_threads_tsan` | 10,000 | 12 PASS | 0 | 0 of 6,050,304 to 51,200,384 a row |
    | `two_threads_san` | 5,000 | 12 PASS | 0 | 0 of 12,948,864 to 25,601,408 a row |
    | `two_threads` (GCC, `audit`) | 5,000 | 12 PASS | | 0 |
    | `two_threads` (Clang, `boundary`) | 5,000 | 12 PASS | | 0 |

    Each program's last lines are `0 FAIL` and exit status 0. Under the thread sanitizer the
    scaffolding's own atomics are relaxed, so the exchange's two mailboxes are all that orders the
    control thread's write of a table against the audio thread's read of it, and the stage's
    kernel is compiled into the program, so the read is seen.

53. **The counts, with 2 slots and with 3** (`two_threads_tsan 10000 300`, the bare stage, the
    first design in slot 0; note).

    | Row | Posted | Taken | Never taken | Fades run | Applied before the last had settled | No slot free |
    |---|---|---|---|---|---|---|
    | not spread, 2 slots | 10,000 | 10,000 | 0 | 10,000 | 0 | 9,999 times |
    | not spread, 3 slots | 10,000 | 9,841 | 159 | 9,814 | 27 | 7,907 |
    | spread, 2 slots | 10,000 | 10,000 | 0 | 10,000 | 0 | 9,999 |
    | spread, 3 slots | 10,000 | 9,928 | 72 | 6,703 | 3,225 | 6,352 |

    In every row of every run the most callbacks from a design applied to the stage settled is 4,
    Hop / 64: the stage settles when the hop the design was set in is out, whatever was set
    within it. The most callbacks the control thread waited for a slot was 93 to 535 in that run
    and 160 to 4,260 in the plain run of 20,000: that is this machine's scheduler and the
    scaffolding's pace (40 callbacks a design), not the rule. The rule's own figure is the
    schedule's, one thread, the control side given its turn before every callback with a design
    ready (`two_threads 20000 1000`, the same in every rig):

    | Slots | Posted | Taken | Fades run | Applied before the last had settled | No slot free | Most callbacks waited | Callbacks for 1,000 designs |
    |---|---|---|---|---|---|---|---|
    | 2 | 1,000 | 1,000 | 1,000 | 0 | 999 times | 3 | 4,007 |
    | 3 | 1,000 | 1,000 | 500 | 500 | 499 | 2 | 2,007 |

54. **With two slots every design is heard; a third slot buys one callback and spends a design**
    (minor). With 2 slots the control side cannot post until the last design's fade is out, so
    every design posted is taken and has a fade of its own, and a design a hop is the most there
    can be. With 3 it posts a second design while the first fades: the stage fades from the last
    completed hop's design to the newest (the revision's finding 36), so in the schedule 500 of
    1,000 designs applied were never heard alone, and between two threads up to half the designs
    posted were never taken at all (4,946 of 10,000 in one row under the thread sanitizer). Each
    was a whole design's work on the control thread. A control side that wants every design heard
    waits for `released()` whatever the count of slots; what the third slot gives is that the
    newest design is never more than one fade from the output.

55. **The first design's table: slot 0, or the bookkeeping told** (`two_threads_first_slot`;
    minor). `exchange_slots` at rest believes slot 0 holds generation 0, which the stage was made
    with. A host that designs its first response into another slot and does not say so
    (`first_is(slot)`; `first_is_elsewhere()` for a first design with no table) is handed that
    slot as free and writes the table the stage is reading. It compiles, and it is nearly silent:
    of the 8 rows that have a first table, 4 FAIL, each by one hop's values or fewer (`differ 512`,
    `512`, `255`, `512` of 1,933,184 to 5,221,888), and the other 4 PASS; in an earlier run of the
    same program 5 failed. The thread sanitizer reports it at once
    (`two_threads_first_slot_tsan 2000 0`: one report, the kernel's read of the table in
    `first_of<float>` against `from_spec()`'s write of it, exit 66, before any row prints).
    Nothing refuses it. The
    rows with the first design in no slot (`no_response()`, then `first_is_elsewhere()`) pass, and
    there the two-slot rows post one design that is never taken, both slots being free at the
    start.

56. **Under the rule a table is never rewritten under the view the stage holds** (note). The
    revision's serial (its finding 27) is what tells a table rewritten in place and set again from
    the same design. With the exchange's bookkeeping that case does not arise: a slot is handed
    out only once a later generation is released, so the design the stage holds never views it.
    The serial is then what keeps a host with no bookkeeping exact, and costs this rig nothing it
    measures.

### B. The callback

57. **What the audio thread writes** (`callbacks.h`, form 0; note). The bare stage, the lines
    between the callback's entry and its return:

    ```cpp
    designs.take([&](const design& arrived) noexcept { stage.set_design(arrived); });
    const std::size_t written = stage.run(state, workspace, in, out);
    if (stage.settled(state)) {
        designs.release();
    }
    ```

    The stage inside `steady` inside a chain, `held` being `catenae::steady<Stage>`:

    ```cpp
    designs.take([&](const design& arrived) noexcept { catenae::stage<held>(chain).inner().set_design(arrived); });
    const std::size_t written = chain.process(memory, in, out);
    if (catenae::stage<held>(chain).inner().settled(held::inner_state(Chain::stage_state<held>(memory.state)))) {
        designs.release();
    }
    ```

    and the control side, whenever it has a response:

    ```cpp
    const std::size_t slot = slots.acquire(designs);
    if (slot != slots.none) {
        const auto made = design_type::from_spec(spec, table_of(slot), scratch);
        if (made) {
            slots.post(designs, slot, *made);
        }
    }
    ```

58. **Three things in one order, and nothing refuses another order** (`two_threads_mistake_1`,
    `two_threads_mistake_2`; major). The caller must remember to release, to release only once
    the stage has settled, and to ask that after the design is set. Two mistakes were built, each
    a line moved:

    | The callback | What it is | Plain, 3,000 designs a row | One thread (the schedule) | Thread sanitizer |
    |---|---|---|---|---|
    | 1: `take`, `release`, `run` | what a caller of a stage that steps writes | 12 of 12 rows FAIL: 84,583 to 1,074,723 values differ a row | 6 of 6 PASS | a report before any row prints, exit 66 |
    | 2: `settled?`, `take`, `release` if so, `run` | the question asked before the take | 12 of 12 FAIL: 52,626 to 1,081,111 | 6 of 6 PASS | a report before any row prints, exit 66 |

    Both compile with no warning. Both pass on one thread, where the old table is rewritten while
    the stage still fades from it and no program is told (with mistake 1 the schedule posts a
    design every callback, `no slot free 0 times`, 300 designs in 307 callbacks). Each report is
    the designer's write of a table against the kernel's read of it. What is heard is a hop faded
    from a table that is partly another response. Only a test that knows which design ought to
    be heard, or a race detector, sees either; the stage's audit checks and the exchange's cannot,
    since neither object knows the other.

59. **`settled()` is false from `set_design()` itself** (`two_threads_ahead`; minor). The
    revision's finding 37 words it "from the call that sees a design of another view". As built
    it compares the configuration's design with the state's, so it is false the moment the design
    is set, before any call. That is what makes the question sound when asked before the run
    (form 3: `take`, `if settled release`, `run`): 12 rows of 10,000 under the thread sanitizer,
    no report, 0 values differ. It costs the control side one callback: the schedule waits 4
    callbacks at most for a slot with 2 slots where form 0 waits 3, and 3 with 3 slots where form
    0 waits 2. The design should word `settled()` as it is built, since form 3's soundness rests
    on it.

60. **What could refuse the mistakes** (reasoned, not built; minor). A type alone does not: a
    token that `settled()` returns and `release()` takes refuses mistake 1 and not mistake 2,
    whose token was made before the take. An audit check alone does not, finding 58. What leaves
    no order to get wrong is one call that knows both, written once: "release if the stage has
    settled, then take into the stage", which is form 3's order and so sound by finding 59, and
    with a second call after the run nothing but form 0's earlier release is lost. It would also
    take the lambda away: `take()` is given a callable, and `set_design()` is the only thing this
    rig ever passes it. Where such a call lives is a question for the design: the exchange knows
    no stage, and the stage no exchange.

61. **One form serves a stage that steps** (`in_chain`'s last row; note). A stage of
    `exchange::step` has always settled, so the same lines release in the callback that took:
    `designs taken 300 in 300 callbacks; no slot free 0 times; calls not settled after 0; values
    38400, differ from a stage given the same designs with no exchange 0`. A guide's page can show
    one callback for both, and the caller of a stage that steps who later chooses a fade changes
    no line.

62. **A design taken inside a hop piles the spread stage's terms into one callback; holding the
    take to a hop's first callback does not** (`terms`, `terms_gated`; minor). The revision's
    finding 38, through the exchange: every path 4 partitions (12 older terms a hop and 4 of
    partition 0), a design ready at the control side's turn before the callback `phase` callbacks
    into the hop. The most terms one callback sums:

    | Placement | No exchange | Form 0, 2 slots, phase 0, 1, 2, 3 | Form 0, 3 slots | Form 4, 2 or 3 slots, any phase |
    |---|---|---|---|---|
    | not spread | 16 | 32, 32, 32, 32 | 32, 32, 32, 32 | 32 |
    | spread over 192 frames | 4 | 8, 12, 16, 20 | 12, 16, 20, 20 | 8 |
    | spread over the hop | 7 | 14, 14, 14, 23 | 14, 14, 23, 23 | 14 |

    and with 3 slots form 0 sums up to 44 terms a hop where two designs' fades are 32 (the
    control side posts into a running fade). Form 4 takes only when the stage has gathered
    nothing of a hop:

    ```cpp
    if (Stage::frames_needed(state, 1) == Stage::hop) {
        designs.take([&](const design& arrived) noexcept { stage.set_design(arrived); });
    }
    ```

    Then every callback sums at most twice what it sums with no exchange, no design is applied
    before the last has settled (the schedule: 0 where form 0 has 150 of 300), and a design waits
    up to a hop for its take. It passes the rows (`two_threads_gated_tsan 10000 300`: no report,
    12 PASS, 0 differ); with 2 slots the schedule is form 0's (3 callbacks waited, 1,207
    callbacks for 300 designs), and with 3 slots one design in three is never taken (`posted 300,
    taken 200, never taken 100`, 807 callbacks). A control side whose turn comes once a hop, and
    not before the hop's first callback, gets a design through every second hop with 2 slots
    (`terms_gated`: 196 taken in 392 hops) where form 0 gets one through every hop (392). The
    gate's spelling is a contract member used
    for something else, and inside a chain it is asked of `steady`'s inner state; the stage could
    say it has gathered nothing, or begin a new design's sums at the next hop itself, which the
    revision did not build.

### C. In a chain

63. **`steady` refuses the stage when its ports differ** (`refused.sh`, case 6; major). The rig
    was first one input and two outputs, the usual reverb, and did not compile inside `steady`:
    `static assertion failed: catenae: a stage is in place only with one port type, input_group 1
    and max_outputs_for(n) == n`. `steady` declares `is_in_place = true` whatever it holds, and the
    traits hold an in-place stage to one port type. So the stage runs at a steady rate inside a
    chain only where In equals Out; the rig is 2 by 2 for that reason. A mono-to-stereo stage is
    left with its bursts (a hop at a time, for which a callback of 64 frames has no room without
    a FIFO of the host's own), or with a `mix` ahead to make the ports alike (by the stage's
    structure a forward transform an input a hop, so twice the input transforms; not measured).
    The first sketch's
    finding 6 ("`steady{stage}` carries it") was measured on stages whose ports were alike.

64. **No lookup reaches the stage through `steady` by the stage's own type** (`refused.sh`, cases
    0 to 5; major). The sentence the design would write does not compile:

    | Written | GCC 13 and Clang 18 |
    |---|---|
    | `catenae::apply_design<Stage>(chain, design)` | refused: `stage<T>(): this chain has no stage of type T, none named T, and no emit, overlay or tap without a name that holds a T` |
    | `catenae::stage<Stage>(chain)` | refused, the same |
    | `Chain::stage_state<Stage>(state)` | refused, the same |
    | `catenae::apply_design<steady<Stage>>(chain, design)` | refused: `steady<Stage>` has no member named `set_design` |
    | `catenae::stage<steady<Stage>>(chain).settled(...)` | refused: no member named `settled` |
    | `catenae::stage<steady<Stage>>(chain).inner().set_design(design)` and `.inner().settled(steady<Stage>::inner_state(Chain::stage_state<steady<Stage>>(state)))` | compiles |

    So the public surface does let a caller ask a stage inside `steady` whether it has settled,
    and give it a design, in three public names: `stage<steady<T>>(chain).inner()`,
    `Chain::stage_state<steady<T>>(state)` and `steady<T>::inner_state()`. `in_chain` runs it: 57
    designs given through the chain in 400 calls, the stage not settled after 84 of them, the
    chain's answer the bare twin's after every call, and 0 of 50,690 values differ from the bare
    stage's 255 frames later, at both levels. What is missing, exactly: `steady` does not answer
    to the type it holds, as `emit`, `overlay` and `tap` do; it forwards neither `design()` nor
    `set_design()`, so `apply_design` cannot name it either; there is no function of the namespace
    for a stage's state, so in a template the caller writes `Chain::template stage_state<...>`;
    and nothing forwards a question the stage answers from its state. Each is the contract's
    owner's to decide, not this sketch's.

65. **The backing names the stage and the lookup names the holder** (`refused.sh`, cases 7 and 8;
    `in_chain`'s second run; minor). At the chain's reset the ring is bound by the stage's type,
    through `steady`: `chain.reset(memory, catenae::backing<Stage>(ring))`. With a name on the
    holder, `catenae::name<reverb>(steady{stage})`, `catenae::stage<reverb>(chain).inner()` finds
    the stage, and `backing<reverb>(ring)` is refused: `a backing names no stage of this chain
    that takes one: it names the stage by its type or its own name, not a holder's`. So one stage
    is named two ways in one program, by its own type where it is bound and by its holder where it
    is given a design.

66. **What it costs in a chain** (`in_chain`; note). `the chain's configuration 48 bytes, its
    state 16632, its workspace 4624`. The chain's latency is Hop - 1, 255 frames, `steady`'s; the
    stage's fade and its settling are untouched by `steady`, which hands on the callback's 64
    frames, so `settled()` turns true after the same call inside it as outside.

### D. Responses of different lengths

67. **A shorter response in a slot for the longest runs** (`lengths`, section 1; note). Eight
    responses of 0 to 4 partitions a path, each designed into a slot of 32,896 bytes for a state
    bound for 4 and set between calls: each has the bits of a stage that ran it alone from a table
    of its own size over a ring of its own size (`values compared 5632, differ 0`, eight times).
    The tables are 0 to 32,896 bytes of the slot (a response of no taps writes nothing), and the
    rings such stages would bind 4,112 to 16,448 bytes of the bound ring's 16,448.

68. **The designer is asked for a number that belongs to the state's binding** (`lengths 4`;
    minor). A design made for its own longest path and not for the bound runs and has the same
    bits at the `boundary` level (`values 25600, differ from the same response made for the bound
    0`), and at the `audit` level the chain stops the call: `check 73 failed`
    (`check::backing_changed`), since `backing_size()` follows the design (the first sketch's
    finding 10). So the control thread must know what the audio thread's state was bound with and
    write it into every spec, `spec.with_most_partitions(bound)`, though it moves no bit of the
    table; the bare stage is never checked.

69. **A longer response than the binding: refused, or cut with nothing said** (`lengths`, section
    2; `lengths 5`; minor). Told the bound, the designer refuses: `status 2; out_of_range is 2`.
    Told the response's own 6 partitions and a table large enough (49,344 bytes, where a slot is
    32,896), it makes the design, and the bare stage bound for 4 runs it as the response cut to 4
    partitions: `values 25600, differ from the response cut to 4 partitions 0`, at both levels,
    with nothing said. In a chain it is the same at `boundary` and `check 73 failed` at `audit`.

70. **A new binding is a reset, and it is heard** (`lengths`, section 3; major). The host that
    wants the longer response sets its design and resets the state over a ring for it. 64
    resets, each before a hop's first frame, responses that fall 2 dB a partition under noise
    through one pole, dB re the output's power over the 8 hops before:

    | From the last frame before to the first after | RMS | At most |
    |---|---|---|
    | the reset | -0.06 dB | +8.36 dB |
    | the stage's own fade to another response the binding holds | -14.22 dB | -3.89 dB |
    | the output itself, a frame | -14.14 dB | -2.02 dB |

    The fade moves as the signal does; the reset steps by the signal's whole level. After it the
    ring is empty: the output's difference from a stage that always ran the longer response is
    -0.78, -2.77, -4.57, -7.18, -10.97 and -18.01 dB re that stage's hop over the first six hops
    (in the first, nearly the whole of it), no hop of them its bits, and from the seventh on (the new response has 6 partitions, and a
    partition's segment is two hops) every hop of every reset has its bits. The old response's
    tail of what came before, which the reset cuts off, would have been -1.29, -5.07, -8.71 and
    -17.31 dB over four hops. And the reset writes the new ring on the thread that runs the
    stage: 24,672 bytes here, 1,542,000 for two inputs bound for 2 s at 48 kHz at this hop.

71. **A reset inside a hop loses the frames gathered** (`lengths`, section 3; minor). Three
    callbacks into a hop: `6400 frames in, 6144 out; of the 256 with no output, 64 wait for their
    hop and 192, gathered at the reset, are gone`. From then on the bare stage has written 192
    frames fewer than it was given, beyond the hop it is gathering; a host that resets holds the
    reset to a hop's first callback, or accounts for them.

72. **In a chain the reset is the whole chain's** (`lengths`, section 3, and `lengths 6`; minor).
    `gain | steady{stage}` reset with the new ring passes at both levels, and: `the FIFO held 255
    frames of the old response's output, which are not heard; the 255 frames after the reset are
    exact zeros`, with every other stage of the chain at rest again. Going around the chain,
    resetting the stage alone through `steady<Stage>::inner_state()`, is `check 73 failed` at the
    `audit` level at the next call; at `boundary` the program does not run it, since nothing there
    would check it and the chain's records and `steady`'s FIFO would still describe the stage as
    it was.

73. **So the longest response is chosen at the binding, or the host owns the change** (note).
    Three courses, none built here beyond the reset: bind for the longest response the product
    will ever load, and pay its ring from the start (In x most_partitions x (Hop + 1) bins); or
    reset, and mute or fade around it in the host, the control side handing over the new ring
    with the design (the exchange carries any `T` that holds a view, so a struct of the design
    and the ring's span would pass; then both stores follow the slot rule); or run a second stage
    over a second ring beside the first until its ring has filled and cross-fade in the host, at
    twice the work meanwhile. The design should say which it promises.

### E. Housekeeping

74. **The control loop wants a design and the stage's factory makes a stage** (note). The loop
    calls the design's own `from_spec(spec, table, scratch)`, each time with a span of no scratch
    on the library's own engine (`together.h`, `no_scratch()`), and unwraps an `expected`. A stage
    with nothing loaded is a design made from a spec of no responses and no table,
    `spec{}.with_most_partitions(bound)`, which `first_is_elsewhere()` then tells the bookkeeping.

75. **The audio thread's chain is not a constant** (note). `set_design()` through
    `catenae::stage<held>(chain).inner()` writes the chain's configuration, so the chain is the
    audio thread's own object, and no other thread reads it; the guide's other chains are
    constants.

76. **The mistakes are caught by the test this directory has, and by few others** (note). The
    rows fail when the callback is wrong (finding 58) and when the control side is (finding 55),
    so the rig is not one that passes whatever is run; but the plain comparison caught the
    control side's mistake in half its rows, and a test on one thread caught none of the three.
    A battery for the stage with its exchange needs the thread sanitizer's leg.

## What it did not do

It counted no instructions: `terms` counts the kernel's calls, and what an exchange costs a
callback on a core is not measured. It ran on the host alone. It has one format, `float`, one
shape, 2 by 2, and one hop and callback size. The call that would leave no order to get wrong
(finding 60), a token type, and a stage that tells its caller it is at a hop's first frame or
begins a new design's sums there itself (finding 62) are not built. A ring carried through the
exchange with its design, and a second stage cross-faded in the host (finding 73), are not built.
It changed neither sketch's header and no file of the library, and it proposes no wording for a
contract: findings 63 to 65 are what a caller meets, for the contracts' owner.
