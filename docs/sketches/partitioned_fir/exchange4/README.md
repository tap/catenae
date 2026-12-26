<!-- Copyright 2026 Timothy Place -->
# The exchange

Throwaway evidence for the partitioned convolution (`../README.md`): the exchange that carries a
design holding a view from a control thread to an audio thread, and back which tables may be written
again, built by the answers given to the design's audit. It is written as it would land, but for its
namespace. The stage it serves is a fixture here. Nothing in the library builds on it.

## The interface

```cpp
template <typename T>                    // T holds a view, and is trivially copyable
class exchange {                         // an object, all zero at rest, in .bss when static
  public:
    using generation = std::uint64_t;
    constexpr exchange() noexcept;

    // the control thread
    generation post(const T& design) noexcept;
    bool       retired(generation g) noexcept;      // what g's design views may be written again

    // the audio thread, once a callback, between runs; true where a design was set
    template <typename Stage, typename... State>
    bool take_into(Stage& stage, const State&... states) noexcept;

    // neither running
    void reset() noexcept;
};

template <std::size_t N>                 // N >= 2 tables; the control thread's own record
class exchange_slots {                   // all zero: slot 0 holds the stage's first design's table
  public:
    static constexpr std::size_t none = N, elsewhere = N + 1;
    constexpr exchange_slots() noexcept;

    template <typename T> std::size_t writable_slot(exchange<T>& designs) noexcept; // or none
    template <typename T> void post(exchange<T>& designs, std::size_t slot,        // or elsewhere
                                    const T& design) noexcept;
    template <typename T> void reset(exchange<T>& designs, std::size_t slot) noexcept;
};
```

A host's two sides:

```cpp
// control                                              // audio
const std::size_t slot = slots.writable_slot(designs);  designs.take_into(convolver, state);
if (slot != slots.none) {                               convolver.run(state, ws, in, out);
    const auto made = design::from_spec(spec.with_longest_taps(longest), tables[slot]);
    if (made) {
        slots.post(designs, slot, *made);
    }
}
slots.post(designs, slots.elsewhere, silence);          // a design that views no slot
```

Every design posted carries the taps its states' rings are bound for, silence included: over
`../fourth`'s stage in a chain, one that does not is cut with nothing said at the boundary level and
stopped by code 73 at `audit` (`bound4` there).

**The rule.** The storage a design posted as `g` views may be written again only once a later design
has been taken and every state named has settled on it. `take_into()` asks the states, sets a design
that waits, and asks again where one was set. What a stage must have is `settled(state)`: whether
this state reads no other design than the one the stage holds. It is the exchange that asks for it,
not the stage contract.

**Its assumptions.** One thread a side. Every state that runs through the stage is named, runs on
the thread that makes the call, has been reset, and goes on running: one that is named and does not
run, a voice that is parked, may never settle, and then no slot is free again. A host leaves such a
state out of the call and resets it before it runs again (`../together4/`, forms 11 to 15). The
stage named is the one that runs, and nothing else sets its design while the stream runs. With
slots, every post and every reset goes through them: the exchange's own `reset()` starts the
generations again while the slots still hold the old numbers, and no slot is given until as many
designs have been posted again. A table is written only between `writable_slot()` giving its slot
and the post of it. A reset is made while neither side runs, after the states are reset too or have
settled.

## Files

| File | What it is |
|---|---|
| `mailbox.patch` | `catenae/detail/triple_buffer.h` factored out of the mailbox, over `include/`. |
| `exchange4.h` | `exchange<T>` and `exchange_slots<N>`, the count of generations an argument. |
| `fixture4.h` | The stage: it views a table, gathers hops and says when it has settled. |
| `seam4.h` | The checks' way in: the pieces of `take_into()` and the counts each side keeps. |
| `model4.cpp` | Every interleaving of the two sides, breadth first over the real code; 70 s. |
| `threads4.cpp` | Two real threads, 10,000 tables a row, plain and under the thread sanitizer. |
| `served4.cpp` | `catenae::fft_fir` through the exchange between two threads, replayed by bits. |
| `schedule4.cpp` | How fast designs pass, by a schedule on one thread. |
| `facts4.cpp` | Sizes, rest, held designs, a refused slot, a reset, and the count that wraps. |
| `refused.cpp`, `refused.sh` | What does not compile, and its message. |
| `headers.sh` | The headers under the library's warning sets, three standards, both levels. |
| `mutants.py` | One line weakened or moved at a time, and what catches it. |
| `mailbox_code.cpp`, `mailbox_moves.sh` | Whether an instruction of `mailbox<T>` moves. |
| `mailbox_tests.sh` | The library's own tests and scripts over a copy with the patch applied. |
| `count4.cpp`, `count4.py` | Instructions a call, on the host and on a Cortex-M4F. |

## Commands

From the checkout's root, `build/` a Release tree at `boundary` by GCC 13 that has built `catenae`,
`$S` a directory outside the checkout, `$S/lib-m4f` a Release tree of the library for the M4F and
`$S/plugin` as `../README.md` makes it:

```sh
E=docs/sketches/partitioned_fir/exchange4
cmake -S $E -B $S/host -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13      # include/ copied and patched
cmake --build $S/host -j2
$S/host/model4                                 # or a section's number, 1 to 5
$S/host/threads4 && $S/host/threads4_tsan      # 10,000 designs a row
$S/host/served4 && $S/host/served4_tsan
$S/host/schedule4 && $S/host/facts4 && $S/host/facts4_san
$E/refused.sh $S/host/patched/include build/generated/include
$E/headers.sh $S/host/patched/include build/generated/include $S/audit
$E/mailbox_moves.sh $PWD/build/generated/include $S/moves
$E/mailbox_tests.sh $PWD/build $S/mailbox
python3 $E/mutants.py $S/host/patched/include build/generated/include $S/mutants
python3 $E/count4.py host $S/host

cmake -S $E -B $S/m4f -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_M4_FPU=ON \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DEXCHANGE4_BUILD=$S/lib-m4f
cmake --build $S/m4f -j2
python3 $E/count4.py m4f $S/m4f $S/plugin/libinsncount.so
qemu-system-arm -M mps2-an386 -nographic -semihosting -kernel $S/m4f/facts4
```

## The mailbox, factored

`mailbox<T>` holds a `detail::triple_buffer<T>` and forwards to it; its three refusals, the view's
among them, stay its own, and the exchange holds two buffers and refuses the opposite. At -O1, -Os,
-O2 and -O3 the instructions of `mailbox<T>` are the same before and after, by GCC 13 and Clang 18
on the host and by GCC on the M4F, M33 and M55: 428 of a file's by GCC 13 at -O3, 389 on the M4F
(`mailbox_moves.sh`). At -O0 they are more, 1,798 and 2,028 on the host, a forwarding call each.

One thing had to be so for that. The buffer's one `post()` is a template over what it is given, so
that a design and its generation are made in the slot. A factoring with a shared private function
for the exchange of the atomic moved instructions, and is not kept, so its counts are not given.

The library's own `tests/test_mailbox.cpp` passes over the patched tree, its thread test under the
thread sanitizer too, and so do the scripts that read the header (`mailbox_tests.sh`). What no
script sees, and the landing has to change with the header, is prose that names `mailbox.h` as the
home of the placement new and `std::launder`: DEV-013's row in `docs/deviations.md`, CAT-MAILBOX-003
in `requirements/mailbox.sdoc`, and `scripts/check_slots.py`'s own opening text.

## What was found

1. **The rule holds, by the model.** In each row the search closed: every reachable state was
   visited, and in none is a table read after it was written, the newest design lost, or the control
   thread left without a slot for ever. The largest row is 1,791,988 states (fades, two states,
   three slots). `take_into()` is its three pieces in every one of them, and between any two of them
   the control thread may run. Callbacks are of no frame, of one and of more than two hops. What was
   run at each count of slots (sections 1 to 3):

   | Slots | A fresh table a design | Held designs, designs of no slot, resets |
   |---|---|---|
   | 2 | all four rules, one state and two, both starts | the same |
   | 3 | the same | the next hop's rules, the same; the first frame's, one state, one start |
   | 4 | the next hop's rules, one state and two, both starts | not run |

   The two starts are the first design's table in slot 0 and elsewhere.

2. **Between two threads, 10,000 tables a row, no wrong value and no report** in eleven rows: the
   four rules, one state and two out of step, two slots and three, a design held or of no slot
   posted after one table in five or so (`threads4`, `threads4_tsan`).

3. **What is caught.** Of 37 changes, a line each, to the buffer and the exchange, 31 are caught, by
   the model, the facts on one thread or the two threads (`mutants.py`, about ten minutes). Every
   weakening of either exchange of the buffer's atomic is a race under the thread sanitizer. Six
   change no promise, each listed with its reason. Two are orders the exchange does not need: a
   notice is sent only after a design was taken, and that take has ordered all the control thread
   read before, so the notice's post need not acquire nor its take release. The mailbox needs both,
   so the buffer keeps them. The first load of a take may be relaxed, since the exchange after it
   orders. The others cost a call or put themselves right. A seventh, no question after the set, is
   counted among the caught because the model holds `take_into()` to its own pieces and the facts
   ask for a slot at once; it breaks no promise either, and costs a callback (7, below).

4. **The two orders that carry the tables are the buffer's.** The post of a design releases what
   the control thread wrote in the table and its take acquires them; the post of the notice
   releases the audio thread's reads of the old table and its take acquires them before the table
   is written. Neither needs a fence or an atomic of the exchange's own.

5. **Generations are counted in 64 bits here, and that removes a failure.** The slots compare "a
   later design than this table's has settled". In 32 bits compared by the half range the pass over
   2^32 is right (200 designs across it, `facts4`), but a table left alone while 2^31 designs go by
   elsewhere is never given back, or is given while it is read: at four bits the model finds a
   stuck state in 8 steps and a stale one in 13 (section 5). Designs of no slot and held designs
   reach it, a post a slot does not. A generation is an ordinary value in a buffer's slot, so 64
   bits need no 64-bit atomic. They cost up to 6 instructions a call on the M4F and 48 bytes there
   (below). A count to 2^32 with the slots swept every so often would do too, and is a rule
   to state and to test.

6. **`take_into()` is a member, and should be.** As a free function it needs `take()` and
   `retire()` public, and with those a caller can retire without asking, or ask before the
   set and retire after it, both of which tear (`mutants.py`), or take a design and not set it. As a
   member nothing of the audio side is public but the one call. What a free function would give, the
   stage's or the chain's own name for it, a member gives by the `Stage` it is handed: `served4`
   takes a stage in a chain, by `strip.stage<T>()` and `strip.stage_state<T>(state)`.

7. **It asks again after the set, for a stage that steps.** The draft asked before the take alone,
   so the old table of a stage that steps came back a callback late: 1,000 designs through two slots
   in 1,999 callbacks, and in 1,000 asked again (`schedule4`). For a stage that fades it changes
   nothing. It costs a stage that steps the notice in the same call as the set.

8. **The one post through the slots.** A design held and posted again, or one of no slot, goes
   through `slots.post()`, with no `writable_slot()` first. Posted through the exchange itself the
   held design's table is handed out while it is read: stale in 6 steps (section 4). The exchange
   cannot refuse that; the slots' card says it.

9. **What a host must not do**, each seen to go wrong in section 4: name one state of two (stale in
   13 steps, fading); name a copy of the stage, the model's one copy kept from callback to callback
   (a stage that steps, stale in 8; one that fades, never given a table again; `../together4/`'s
   form makes a new copy each callback, and tears either); post past the slots; reset the exchange
   with a fade in progress (stale in 10). The first and the last do no harm to a stage that steps.
   And one this work did: the slots reset after the audio thread had started, in the first
   `served4`, which the thread sanitizer reported. A constructor that takes the first slot would
   leave no reset at the start of a host whose first design views a constant table.

10. **How many designs are heard.** With two slots, once both have been posted, no table's design is
    replaced before it is taken: a table is given only once the one before has settled. At the
    start, with the first design elsewhere, both slots are free and the first of two posts can be
    replaced, as can any design by a held one or one of no slot. With three slots a design may be
    replaced, and how many are is the two threads' timing: it is not a figure of the exchange.

11. **What does not compile**, one message each, by both compilers (`refused.sh`): a constant stage,
    no state, a stage with no `settled(state)`, a `T` that holds no view, a design that holds a view
    in a mailbox, and the audio thread's notice sent by hand, which is private.

## A stage that steps, and `fft_fir`

By the rule that the hop which completes next is the new design's, a stage that steps holds no
design in its state and has settled from the set. The fixture's `steps` answers `true` always, and
sections 1 to 3 and the threads pass. **Were every stage so, the exchange would need nothing of the
stage but `set_design()`:**

```cpp
template <typename Stage> bool take_into(Stage& stage) noexcept;   // take, set, say so
```

No states named, no `settled()`, no notice kept to send later: the mistake of naming too few states
is gone, that of naming a copy of the stage is not, and one notice a design is sent in the call that
set it. What the exchange would still need is the stage itself, for the notice must follow the set.
A stage that fades reads the old table in the hop after the set, so this call would tear it: that is
the change "retire without asking". A form of the call for stages that never fade was not built: one
call that asks a constant `true` costs a stage that steps nothing at run time.

`fft_fir` as it stands is that stage: it reads its configuration's design in the call that completes
a hop, and its state holds none. It lacks only a way to say so, one member:

```cpp
static constexpr bool settled(const state&) noexcept { return true; }
```

Without it `take_into()` does not compile, and the message says what to write. `served4` says it in
an adapter of two members outside the library, and 10,000 designs of `fft_fir_any<float, 2, 33, 64>`
through two slots, each designed into its table while the audio thread runs, give the bits a replay
on one thread gives, with no report under the thread sanitizer. The same member would serve `fir`
and `mix` over a table, whose states hold no view; they were not run.

On a machine with no core to spare `served4` can end FAIL with 0 values differing, seen in some runs
of it here: the two threads then share a core, each wait for a slot costs the control thread a turn
of about 4 ms while the audio thread runs on, and the room the program has for 400,000 callbacks is
full before the last design. The slot is free at the next question each time. It is the program's
pacing and not the exchange's.

## The two rules, as the exchange sees them

`schedule4`: 1,000 designs, the control thread ready before every callback, callbacks until the last
has settled, through two slots.

| Callbacks a hop | steps, next out | fades, next out | steps, first frame | fades, first frame |
|---|---|---|---|---|
| 1 | 1,000 | 1,999 | 1,000 | 1,999 |
| 2 | 1,000 | 2,000 | 1,998 | 3,998 |
| 4 | 1,000 | 4,000 | 3,996 | 7,996 |
| 8 | 1,000 | 8,000 | 7,992 | 15,992 |

- A stage that fades passes one design a hop where a hop is two callbacks or more, against one in
  two by the first frame's rule. Where a callback is a whole hop both pass one in two, the notice
  being sent in the callback after the hop is out; `take_into()` called after the run as well
  makes it one a hop (the rows `twice`: 1,000).
- A stage that steps takes a design a callback, so of 1,000 at four callbacks a hop 250 are heard:
  the others are overtaken before the hop completes, and none is read.
- **Under a stream of designs that no slot waits for, the first frame's rule starves a stage that
  fades and the other does not.** With a new design of no slot ahead of every callback, four
  callbacks a hop, the table before them comes back in 4 callbacks by the rule of the next hop out,
  and not in 1,000 by the first frame's. Once a hop is out, the state has faded to the design the
  stage holds, and the exchange asks before it takes the next.

What the simpler rule was looked at for here, and does not lose: a call of more than two hops, whose
first hop fades and whose others are the new design's; several designs set before a hop completes,
the last the one heard; a design set again, which has settled if the state was at it; a design set
and then the one before it set back, with no hop between, which has settled at once; a reset with
one waiting, which loses that design and leaves the slots right. The test of identity by the view is
safe through a slot written again, because the slot is not given while a state holds the view: the
model looks in every state for one that says it has settled on a view whose table holds another
response than the one it fades from, and finds none. It is not safe where a table is rewritten in
place under one view: no stage can see that, by either rule, and the slots refuse it.

## Sizes

`facts4`, on the host and the M4F. A design's bytes; a mailbox of the same bytes; the exchange; the
exchange with 32-bit generations.

| Design | Host: mailbox | exchange | 32-bit | M4F: mailbox | exchange | 32-bit |
|---|---|---|---|---|---|---|
| 16 | 64 | 160 | 128 | 60 | 160 | 112 |
| 24 | 88 | 184 | 152 | 84 | 184 | 136 |
| 32 | 112 | 208 | 176 | 108 | 208 | 160 |
| 64 | 208 | 304 | 272 | 204 | 304 | 256 |

`exchange_slots<2>` is 24 bytes and `<3>` 32 on both; with 32-bit generations 16 and 24 on the
host, 12 and 16 on the M4F. A static exchange and its slots are all zero and in `.bss` (`nm`).

## Instructions a call

`count4.py`, -O3, the mean of 1,000 calls and the most; a design of 32 bytes.

| Call | Host | Host, 32-bit | M4F | M4F, 32-bit |
|---|---|---|---|---|
| `post()` | 25 | 28 | 30 | 32 |
| `retired()`, a notice waiting | 24, 26 | 26, 28 | 36.3, 38 | 33.3, 35 |
| `retired()`, none | 7, 20 | 9, 22 | 14, 34 | 13, 31 |
| `take_into()`, nothing waits | 8 | 8 | 15 | 12 |
| `take_into()`, a design, steps | 52.3, 58 | 53.3, 59 | 73, 75 | 67, 69 |
| `take_into()`, a design, fades | 38.3, 44 | 38.3, 44 | 55, 57 | 50, 52 |
| `take_into()`, a fade in progress | 11 | 11 | 21 | 18 |
| `take_into()`, a fade just out | 28 | 29 | 46 | 42 |
| `slots<2>::writable_slot()`, a notice waiting | 36.5, 45 | 39, 48 | 48.8, 59 | 44.3, 53 |
| `slots<2>::post()` | 33 | 36 | 44 | 43 |
| `mailbox::post()`, the same bytes | 21 | 21 | 23 | 23 |
| `mailbox::take()`, a value waiting | 27.3, 33 | 27.3, 33 | 35.7, 37 | 35.7, 37 |

A design of 16 bytes and one of 64 differ by the bytes copied alone: `post()` is 29 and 34 on the
M4F. With nothing waiting, and with a fade in progress, `take_into()` is the audio thread's cost at
every callback. These calls are inlined into the counted function, with the fixture's `settled()`
of one compare; a stage's own is the stage's.

## What the plan says that this meets

Three sentences of `PLAN.md`, one question each.

- D19: "Two threads meet only through a junction, a mailbox, or a queue and its frame clock". The
  exchange is a fourth place.
- D44: "A posted value owns everything it refers to." An exchange's does not, and that is its whole
  reason: D44 excepts it, and the mailbox goes on refusing one.
- D44: "A change takes effect at the next call after it is collected". The exchange sets at the call
  that collects, as a mailbox's taker does. When a stage that gathers hops is heard to change is the
  stage's rule, and `fft_fir` already hears one at its next hop out.

## Not done

- The stage of the fourth sketch was not run through it here: `../together4/` does that. `flush`
  was run in neither.
- The thread sanitizer ran on x86-64 alone. The orders are checked by the C++ model that it follows,
  not on a machine that reorders; no arm64 thread ran, and no interrupt.
- Counted on the host and the M4F alone; sizes the same. No MSVC, AppleClang or Hexagon.
- The library's battery was not built over the patch: `test_mailbox.cpp` alone was.
- No constructor that takes the first slot, no form of `take_into()` over an array of states (a
  caller with N states writes a small object whose `settled()` asks them all), and no exchange whose
  slots are inside it, which would hide the generations altogether.
- The model steps through each operation of a buffer whole. The two halves of a take are argued in
  its opening comment, not searched.
