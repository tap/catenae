<!-- Copyright 2026 Timothy Place -->

# An echo

The bassline is dry. This page puts the library's echo after the filter, and meets the
one kind of memory a chain does not hold for you.

## One more stage

The stage is `feedback_delay`: a delay whose output is fed back to its input, so a sound
repeats, each repeat quieter.

```cpp
{{#include ../../../tutorial/echo.cpp:echo_type}}
```

It is designed from a spec, like the filter, and joins the chain with one more `|`.

```cpp
{{#include ../../../tutorial/echo.cpp:echo}}
```

A time is counted in frames. A note of the tune is a sixteenth, 6,000 frames, so 18,000
is three of them: a dotted eighth, 375 ms at 48 kHz. Each echo lands in time, on the
start of the note three later. `feedback` is the gain of each repeat over the one before.

The defaults do the rest. `feedback_delay_spec<float>{}` is an echo of 12,000 frames, 250
ms at 48 kHz, with a feedback of 0.8, an equal mix of the input and the repeats, and a
longest time of 48,000 frames. The program changes the time and the feedback and keeps
the others.

## The line

An echo remembers audio: here up to a second of it, for two channels. That is far more
than a filter's few numbers, and how much depends on the longest time in the design,
which a program may choose as it runs. So the stage does not hold its line. You supply
it, as a *backing*.

```cpp
{{#include ../../../tutorial/echo.cpp:line}}
```

`backing_sizes()` says how many values each backing of the chain needs; this chain has
one. The program makes a vector of that size and hands it over at the reset, named by the
stage's type as a control is. From then on the echo's state views the vector, so the
vector must live as long as the memory does. Forget the backing and the reset does not
compile; pass one too small and the handler stops the program at check 12, `backing_length`.

Why the caller owns the line, and what that buys on a small machine, is
[A line the caller owns](../slapback.md).

The rest of the program is the bassline's. The tune, the two controls and the call are
unchanged: the echo takes no control, so the call does not mention it.

## Hear it

```sh
cmake --build build-tutorial --config Release
cd build-tutorial
./echo
```

`echo.wav` is the bassline with each note heard again a dotted eighth later, under the
note three after it, and again more quietly after that. The repeats cross the tune's
groups of four and make a rhythm of their own. The file is louder than the last one, since the repeats add to the notes.

Things to try, each a number in the spec:

- `with_feedback(0.8f)`: the repeats last for seconds and pile up.
- `with_frames(9000)`: a note and a half, so the echoes fall between the notes.
- `with_mix(0.25f)`: the repeats further back.

A feedback of 1 or more is refused, and `status_words` says so.

This stage does more than the page shows. Its time can glide, so the pitch of the repeats
bends as a tape machine's does; a filter in its loop can darken each repeat; and its time
can be a control, which makes a chorus or a flanger.
[A tape-loop echo](../tape_echo.md) is the page for those.

Next, [a stage of your own](vca.md).
