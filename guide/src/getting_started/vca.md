<!-- Copyright 2026 Timothy Place -->

# A stage of your own

The bassline's notes never stop: the saw runs on, and only the closing filter separates
one note from the next. A synthesiser ends a note with an amplifier whose level an
envelope moves, a VCA. catenae's `gain` takes its level from its design, not from a
control, so this page writes the stage. It is the way to add anything the library lacks.

## The stage

A stage is a struct that says a fixed set of things about itself. Here is all of it.

```cpp
{{#include ../../../tutorial/vca.h:all}}
```

About a dozen lines are the work. The rest is what the stage tells a chain:

- **The base**, `one_to_one_immediate`: a frame out for each frame in, no delay, and
  nothing left to play out after the input ends.
- **The ports**: `float` samples, `Ch` channels, in and out. A chain checks its joints
  against these.
- **`controls`**: one control, of `unit::level`, a plain multiplier.
- **`state`**: what the stage remembers between calls, here the last level.
  `rests_at_zero` says that a state of zeros is ready to use, so the stage writes no
  `reset`. It also means the stage is silent until a control says otherwise.
- **`workspace`**: scratch space for a call. This stage needs none.
- **`is_in_place`**: the input and the output may be the same buffer.
- **`run`**: the work. The control comes after `out`, and holds a value for each frame.
- **`run_held`**: the work when a call gives no control. A chain makes such a call when it
  plays out a tail. The stage carries on at its last level.
- **`is_stage`**: what opts the type in. Nothing is a stage by accident.

Leave out one the contract needs and the compiler says which, in words. Why each is asked for is
[Writing a controlled stage](../writing_a_controlled_stage.md), which writes an
amplifier like this one, with its tests; that one rests at a level of 1 and clamps its
control to 0 to 1.

Note what is absent: no base class with virtual functions, no registration, no
allocation. The stage is a small constant, as the library's are.

## In the chain

```cpp
{{#include ../../../tutorial/bassline_vca.cpp:synth}}
```

It joins like any stage. Its level is a third buffer, filled in the loop that fills the
other two:

```cpp
{{#include ../../../tutorial/bassline_vca.cpp:level}}
```

The last line is the envelope. A note is 125 ms long. Its level rises from 0 to 1 over
the first 2 ms, holds, and falls to 0 over the 30 ms before 100 ms, which leaves 25 ms of
silence before the next note. The short rise and fall keep the note's edges from
clicking.

```cpp
{{#include ../../../tutorial/bassline_vca.cpp:process}}
```

The third control names your stage by its type, as the others name the library's.

## Hear it

```sh
cmake --build build-tutorial --config Release
cd build-tutorial
./bassline_vca
```

`bassline_vca.wav` is the bassline with a gap after every note: tighter and more
percussive than the second page's. Play the two files one after the other.

Things to try: change `0.100f` to `0.060f` for a shorter note; or put the echo of the
last page after the VCA, so the repeats ring in the gaps.

## Where next

You have built a chain, moved it with controls, run it in a callback, given a stage its
memory and written a stage. The guide takes each further and says why the library is
shaped this way: where a stage's memory lives, what a callback may do, what a chain costs
beside the code you would write by hand. Start at [About this guide](../about.md).
