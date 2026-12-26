<!-- Copyright 2026 Timothy Place -->
# The stage and the exchange, together

Throwaway evidence for the partitioned convolution (`../README.md`): the stage of `../fourth`, in
partitions of three hops, served by the exchange of `../exchange4`, as a host would have the two.
Nothing in the library builds on it, and neither sketch's code was changed for it. It was made to
settle when a new design is taken up: by **the hop that completes next** (`take_up::next_hop`,
as `fft_fir` does), or by **the hop whose first frame arrives next** (`take_up::first_frame`, as the
draft has it). A hop is `Hop` frames; all of a hop's work is in the call that completes it.

**What was found.** The measurements favour the hop that completes next. That rule gives a stage
that fades one design a hop through two slots, where the other gives one in two hops; it frees a
stepping stage's old table at the set; a design is heard up to a hop sooner; and a stage that steps
cannot be torn by a design retired too soon. What it loses is in "What the simpler rule loses":
most of all that it holds only while a hop is summed in one call, and that a mistake in a caller's
callback stays hidden until the stage is made to fade.

## Files

| File | What it is |
|---|---|
| `together4.h` | The two sides, what runs (bare, in `steady` in a chain, two states), the replay. |
| `two_threads4.cpp` | A control thread and an audio thread, 10,000 designs a row, 24 rows. |
| `turns4.cpp` | How fast designs pass and how soon one is heard, on one thread. |
| `mistakes4.cpp`, `mistakes4.py` | Fifteen forms a caller can write, and what catches each. |
| `refused.cpp`, `refused.sh` | Six forms that do not compile, and their messages. |
| `page4.cpp` | The two sides as the guide's page would show them, compiled and run. |
| `take4.cpp`, `take4.py` | Instructions of the audio thread's one call over the real stage. |

The replay is the run again on one thread with no exchange, each design in a table of its own, set
before the call it was set before. Every value is compared by its bits. A table is filled with NaN
before it is designed into, so a table read too soon is seen where it is heard.

## Commands

From the checkout's root, `build/` a Release tree at `boundary` by GCC 13 that has built `catenae`,
`$S` a directory outside the checkout, `$S/lib-m4f` a Release tree of the library for the M4F,
`$S/lib-audit` one at `-DCATENAE_CHECKS=audit`, and `$S/plugin` as `../README.md` makes it:

```sh
T=docs/sketches/partitioned_fir/together4
cmake -S $T -B $S/host -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13    # include/ copied and patched
cmake --build $S/host -j2
cmake --build $S/host -j2 --target two_threads4_tsan mistakes4_tsan page4_tsan \
      turns4_san mistakes4_san
$S/host/two_threads4                                   # 22 s
for n in $(seq 24); do $S/host/two_threads4_tsan 10000 $n; done    # 20 to 60 s a row
$S/host/turns4 && $S/host/turns4_san
python3 $T/mistakes4.py $S/host                        # seven minutes
$T/refused.sh $S/host/patched/include build/generated/include
$S/host/page4 && $S/host/page4_tsan
python3 $T/take4.py host $S/host

cmake -S $T -B $S/audit -G Ninja -DCMAKE_BUILD_TYPE=Release -DTOGETHER4_BUILD=$S/lib-audit \
      -DCMAKE_CXX_COMPILER=g++-13 -DCMAKE_C_COMPILER=gcc-13
cmake --build $S/audit -j2 --target two_threads4 turns4 mistakes4 page4
cmake -S $T -B $S/m4f -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_M4_FPU=ON \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DTOGETHER4_BUILD=$S/lib-m4f
cmake --build $S/m4f -j2
python3 $T/take4.py m4f $S/m4f $S/plugin/libinsncount.so
```

## The two rules, side by side

| | The hop that completes next | A hop's first frame | From |
|---|---|---|---|
| Designs in the state, step / fade | none / one | one / two and a flag | `../fourth` |
| State at Hop 128, one input, step | 2,072 bytes | 2,088 bytes | `stage4 6` |
| A step's old table is free | from the set | once the hop in progress is out | `../fourth` |
| Its slot is, after how many callbacks | 1, 1, 1, 1 | 1, 4, 3, 2 | `turns4 3` |
| A fade's old table is free | once the next hop is out | up to two hops on | `../fourth` |
| Its slot is, after how many callbacks | 5, 4, 3, 2 | 5, 8, 7, 6 | `turns4 3` |
| First heard, re the frame of the set | 0, -64, -128, -192 | 0, +192, +128, +64 | `turns4 3` |
| Written in callback, from the set's | 4, 3, 2, 1 | 4, 7, 6, 5 | `turns4 3` |
| 1,000 designs, 2 slots, step | 1,000 callbacks, 250 heard | 3,996, 1,000 heard | `turns4 1` |
| 1,000 designs, 2 slots, fade | 4,000 callbacks, 1,000 heard | 7,996, 1,000 heard | `turns4 1` |
| 1,000 designs, 3 slots, step | 1,000 callbacks, 250 heard | 2,000, 501 heard | `turns4 1` |
| 1,000 designs, 3 slots, fade | 2,000 callbacks, 500 heard | 4,000, 501 heard | `turns4 1` |
| Longest wait for a slot, step, 2 / 3 slots | 0 / 0 callbacks | 3 / 2 | `turns4 1` |
| Longest wait for a slot, fade, 2 / 3 slots | 4 / 3 callbacks | 7 / 7 | `turns4 1` |
| Worst callback, a step in every hop | the one at rest | the same | `table4.py` |
| Worst callback, a fade in every hop, M4F | 1.84 to 1.98 of rest | the same | `table4.py` |
| `take_into()`, a design waits, M4F, 4 paths, step / fade | 76 / 57 | 59 / 57 | `take4.py` |
| `take_into()`, the old design's last hop out, step / fade | 18 / 63 | 63 / 64 | `take4.py` |
| Retired too soon by a caller, step / fade | harmless / torn | torn / torn | `mistakes4.py` |
| A state stopped in a hop, step / fade | harmless / no slot | no slot, both | `mistakes4.py` |
| A design set inside a hop is of | the hop in progress | the hop after | `takeup4` |
| The same rule as `fft_fir` | yes | no | CAT-FFT-FIR-005 |
| Holds if a hop's sums were spread over its calls | no | yes | the draft's 5.2 |

Where four numbers stand together, the design was posted ahead of the first, second, third and
fourth callback of a hop of four, Hop 256, two slots. `stage4`, `takeup4` and `table4.py` are
`../fourth`'s, and the bytes and the worst callbacks are its measurements, not repeated here.

## Between two threads

The control thread fills a slot with NaN, designs a response of its own into it and posts it, 10,000
times a row. The responses are 2 by 2 at Hop 128, each path of none to three partitions, one path in
five absent. One design in sixteen is of no path and views no slot, and after one in sixteen a
design still held is posted again. The audio thread runs calls of 0 to 2.5 hops, `take_into()` ahead
of each. The rows are step and fade by both rules, through two slots and three, bare, in `gain |
steady{stage}` and over two states whose calls differ.

**All 24 rows pass under the thread sanitizer: 0 values are unlike the replay's, and there is no
report.** In one run they were 228,289,574 values; of the 10,000 designs posted a row 8,511 to 9,387
were set, the others replaced first, and 8,422 to 9,282 of them inside a hop. Those three counts are
the two threads' timing. The rows pass over a library at `audit` as well, and unsanitized.

## How fast designs pass

Hop 256 in callbacks of 64, the control side ready ahead of every callback, `take_into()` before the
run (`turns4 1`). *Heard* counts the designs a hop was made of. The rest were set and replaced
before a hop completed.

| 1,000 designs | 2 slots: callbacks, heard, longest wait | 3 slots |
|---|---|---|
| next hop, step | 1,000, 250, 0 | 1,000, 250, 0 |
| next hop, fade | 4,000, 1,000, 4 | 2,000, 500, 3 |
| first frame, step | 3,996, 1,000, 3 | 2,000, 501, 2 |
| first frame, fade | 7,996, 1,000, 7 | 4,000, 501, 7 |

**H3 holds for a stage that fades, and it is the draft's own figure.** The draft counted to the
eighth callback in which the last design has settled, seven more than here: 4,000 is its 4,007 and
7,996 its 8,003.

**For a stage that steps, H3 is about slots and not about what is heard.** Its 1,000 callbacks
against 3,996 are designs *posted*. In both rules it hears one design a hop, which is all there can
be: 250 in 1,000 callbacks, 1,000 in 3,996.

- A stage that fades hears one design a hop under the next hop's rule and one in two hops under the
  first frame's, with two slots or three. The third slot gives the first-frame rule no more heard.
- At four callbacks a hop a third slot buys a fade a newer design, not more of them: it passes two
  designs a hop and hears the second. `take_into()` called again after the run gives it the same
  callbacks and designs heard, and a wait one callback shorter; under the first frame's rule it
  gives a fade its hop back, 4,000 callbacks and 1,000 heard.
- **Where a callback is most of a hop or longer both buy more.** With one call and two slots a stage
  that fades passes a design in two callbacks, since the old one is retired a callback after its
  last hop is out. A second call after the run, or a third slot, gives it one a callback (`turns4
  2`; Hop 256, two slots but where three are named, the next hop's rule, the fade: callbacks, and
  heard):

| A callback, frames | 640 | 512 | 256 | 192 | 128 | 64 | 32 |
|---|---|---|---|---|---|---|---|
| the call before the run | 1,999 | 1,999 | 1,999 | 2,000 | 2,000 | 4,000 | 8,000 |
| before and after | 1,000 | 1,000 | 1,000 | 1,334 | 2,000 | 4,000 | 8,000 |
| before, three slots | 1,000 | 1,000 | 1,000 | 1,334, 667 | 1,334, 667 | 2,000, 500 | 4,000, 500 |

All 1,000 are heard where one number stands. A stage that steps takes 1,000 callbacks in every one
of these cells. By the first frame's rule, with the one call and two slots:

| A callback, frames | 640 | 512 | 256 | 192 | 128 | 64 | 32 |
|---|---|---|---|---|---|---|---|
| first frame, step | 1,998 | 1,000 | 1,000 | 1,998 | 1,998 | 3,996 | 7,992 |
| first frame, fade | 1,999 | 1,999 | 1,999 | 3,998 | 3,998 | 7,996 | 15,992 |

## What a caller can still write

Two slots, Hop 128, 300 designs a cell. *One* is one thread with the control side's turn again
between the take and the run; *two* is two threads; `tsan` counts the thread sanitizer's reports
(`mistakes4.py`; the two-thread counts are one run's and move). A cell that is not `ok` gives the
values unlike the replay's on one thread and the reports.

| What is written | next, step | next, fade | first, step | first, fade |
|---|---|---|---|---|
| 1. `take_into()`, run | ok | ok | ok | ok |
| 2. `take_into()`, run, `take_into()` | ok | ok | ok | ok |
| 3. run, `take_into()` | ok | ok | ok | ok |
| 4. `take_into()` twice, run | ok | ok | ok | ok |
| 5. retired by the caller, then the run | ok | 13,208; 55 | 15,616; 48 | 16,759; 62 |
| 6. asked before the take, believed after | ok | 30,734; 52 | 30,848; 51 | 60,944; 55 |
| 7. one state named of two | ok | 27,305; 47 | 27,264; 59 | 33,340; 51 |
| 8. a copy of the stage named | 617,984; 35 | 618,492; 46 | 618,496; 39 | 618,496; 46 |
| 9. a design the caller sets besides | 1,280; 56 | 17,433; 97 | 14,080; 55 | 111,010; 52 |
| 10. a held design posted past the slots | 1,024; 58 | 4,572; 4 | 4,608; 57 | 9,180; 55 |
| 11. a state named that stops inside a hop | ok | stuck | stuck | stuck |
| 12. a state named that stops, a hop just out | ok | stuck | ok | stuck |
| 13. a state named, reset once and not run | ok | stuck | ok | stuck |
| 14. the same, reset after every design set | ok | ok | ok | ok |
| 15. not named, and reset where it runs again | ok | ok | ok | ok |

- **Every form that tears is seen in all three ways**: by the bits on one thread, by the bits on
  two, and by the thread sanitizer. The checks see none of it: over a library at `audit` the
  one-thread table is the same text and nothing stops.
- **Forms 5 and 6 cannot be written with the public call.** The retiring is private (`refused.sh` 1
  and 2). They are written here by handing `take_into()` an object that answers `settled()` for the
  stage, which a host could do.
- **A take after the run is safe by both rules**, and so are two takes.
- **Under the next hop's rule forms 5, 6, 7 and 11 to 13 do no harm to a stage that steps**, since
  nothing reads its old table after the set. Forms 8, 9 and 10 harm all four: the exchange cannot
  see them, and the card has to say them.
- **Form 8's counts are mostly not tears.** The stage that runs is never given a design, so all it
  writes is another response's. What is torn is the values that are not numbers, about half: this
  form makes a new copy each callback, which holds the new design and so answers for a state that
  does not.
- **Forms 11 to 13 are not tears.** A state that is named and runs no more keeps the design of its
  last hop. Where the stage fades and holds another, it never settles, wherever it stopped and even
  if it was reset, since the next design is another than the reset's: the control side is left with
  no slot after one design or two. A stage that steps under the next hop's rule asks nothing of a
  state.
- **What a host does with a parked voice** is form 15: leave it out of the call, and reset it before
  it runs again. The reset takes the stage's design of that moment, so what was retired meanwhile is
  not read. Form 14, a reset after every design set, works too, at a ring's zeroing a design.

`refused.sh` also shows that a `steady` handed for the stage it holds, the `steady`'s state handed
for the stage's, a design posted through a mailbox and a constant chain each give one error with the
library's or the exchange's own message, by GCC 13 and Clang 18.

## The page

`page4.cpp` between its marks is what the guide would show: a stereo matrix of paths at Hop 256 in
`gain | steady{convolver}`, half a second a path, two tables, the first design silence.

```cpp
std::size_t audio(catenae::span<const float> in, catenae::span<float> out) noexcept {
    convolver&  stage = catenae::stage<held>(s_chain).inner();
    const auto& state = held::inner_state(s_chain.stage_state<held>(s_memory.state));
    s_designs.take_into(stage, state);
    return s_chain.process(s_memory, in, out);
}

bool can_load() noexcept { // where not, both tables are in use: ask again later
    return s_slots.writable_slot(s_designs) != s_slots.none;
}

catenae::expected<design, catenae::status> load(const design::spec_type& responses) noexcept {
    const std::size_t slot = s_slots.writable_slot(s_designs); // one, since can_load() said so
    const auto        made =
        design::from_spec(responses.with_longest_taps(longest_response), s_tables[slot]);
    if (made) {
        s_slots.post(s_designs, slot, *made);
    }
    return made;
}

void unload() noexcept {
    s_slots.post(s_designs, s_slots.elsewhere, silence);
}
```

- The lines that are not blank: 6 of the audio thread's, 15 of the control thread's, 17 to set up.
  Two of the audio's only find the stage inside `steady`; a `steady` that answers to what it holds
  makes them one lookup by the stage's type.
- The two sides are the same text under either rule, and for a step and a fade.
- `can_load()` and `load()` are two so that a table not free and a response refused are two answers:
  one `bool` for both told a host to ask again for a response that would never be made.
- Every design carries `longest_response`, in taps. Silence does too, a constant of one line,
  `*design::silence(longest_response)`. The ring and the tables are sized by the same number.
- Loaded 1,000 times from a second thread, with a design of silence before one load in nine, the
  last callback is the last response's own output by bits, and the thread sanitizer reports nothing.

`take_into()` over the real stage costs 18 instructions a callback on the M4F with nothing waiting
(9 on the host) and at most 78 with a design to set (59), against 393,984 for a hop at 0.5 s and one
path (`take4.py`; the hop is `../fourth`'s). `settled()` compares each path's count, so four paths
cost up to 13 more than one.

## What the simpler rule loses

1. **It holds only while a hop is summed in one call.** The first-frame rule's ground was sums
   spread over a hop's calls. If that is ever added, sums made before a design is set are the old
   design's, and the rule has to change with it or the sums be made again. Either the output's bits
   for a design set inside a hop then move, or they depend on whether the stage spreads. The card
   and the requirement should say whole hops, so that such a change is seen as one.
2. **A design is heard early and not late.** One set inside a hop is heard on output frames whose
   input began arriving up to Hop - 1 frames before the set: -64, -128 and -192 of 256 here. The
   other rule is late by as much and never early. A host that places a change at an exact frame has
   to set it at a hop's first frame, where the rules agree. Nothing already written changes.
3. **A stage that steps paces nobody.** Its slot is free at once, so a control side that designs
   whenever a slot is free designs four times for each heard at four callbacks a hop, and eight at
   eight. By the first frame's rule with two slots, `writable_slot()` holds it to one a hop. The
   same designs a second are heard; the control side's work is what is wasted, and a host that minds
   paces itself.
4. **A stage that steps hides mistakes that a fade then shows.** Forms 5, 6, 7 and 11 to 13 pass
   every check here while the stage steps, and tear or stick when one template argument is changed
   to fade. By the first frame's rule both stages show them. So the card's sentences (name every
   state that runs and none that does not) are for every stage, and a host's own test should run the
   fade.
5. **Under a stream of designs a fade's mean cost can be higher**, because twice as many hops fade:
   through two slots every hop, where the other rule fades every other one. The worst callback and
   the cost of a design are the same.

Looked for and not found, here or in the two sketches: a call of several hops; several designs set
before one hop completes; the same design set again, and a held one posted after another; a slot
written again and set under its own view, the identity test's hard case; longer, shorter, empty and
absent paths; `steady`; two states at different places in their hops. A reset with a design waiting
and a chain's flush are `../fourth`'s (`stage4 2` and `5`). A table rewritten in place under one
view is the host's fault under both rules; under the next hop's the hop that completes next is
wholly the new values.

## The hypotheses

- **H1 holds.** A stage that steps passes with no design in its state; its slot was free to the
  first question asked after the callback that set the new design, at every place in a hop.
- **H2 holds.** A stage that fades gives the old slot back at the first `take_into()` after the next
  hop is out, one callback after that hop.
- **H3 holds for a fade where a hop is two callbacks or more**, and not where it is one. For a step
  it holds of designs posted and not of designs heard.
- **H4** is `../fourth`'s, by instructions: the worst callbacks agree to 0.02 %. What the exchange
  adds under either rule is at most 78 instructions a callback on the M4F.
- **H5 holds.** With each design set before the same call, the replay gives the same bits in every
  row, and a design set inside a hop is heard four callbacks sooner at four a hop, which is one hop
  (`turns4 3`).

## Not done

- No arm64 thread, no interrupt as the audio side; the sanitizer ran on x86-64 alone. Clang 18 read
  `refused.cpp` and built nothing else. No MSVC, no AppleClang.
- `float`, 2 by 2, Hop 128 and 256. The stage in `double` and at other hops is `../fourth`'s.
- No exchange during a chain's flush. No voice added while the stream runs.
- Instructions of the designer against a stream of designs on a board, and any time in seconds.
- Nobody has listened to a step or a fade.
