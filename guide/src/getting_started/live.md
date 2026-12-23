<!-- Copyright 2026 Timothy Place -->

# Through the sound card

A sound card does not ask for eight seconds. It asks for a few hundred frames, again and
again, from a function it calls: a *callback*. This page makes the bassline that way, and
then checks that it is the same sound.

## The synth, outside `main`

The callback is a plain function, so the chain and its memory move to file scope, in
`bassline.h`. No class is needed.

```cpp
{{#include ../../../tutorial/bassline.h:synth}}
```

It is the last page's chain. One thing changed: a constant made at file scope has nowhere
to return a status, so `make_synth` calls `value()`, which gives the stage or stops the
program if the designer refused.

## A piece at a time

```cpp
{{#include ../../../tutorial/bassline.h:render}}
```

`render` writes the next `frames` frames, whatever number the sound card asks for.
`position` counts the frames since the song began and is kept between calls, and so is
the chain's state, in `memory`. That is all the carrying on there is.

The controls are made a piece at a time, at most 512 frames, in two arrays of that size.
A callback must not allocate, and now nothing does: the arrays, the chain and its memory
are all static. A call's controls must be as long as its buffer, so a longer request is
made in several calls. [The audio callback](../audio_callback.md) says what else a
callback must not do, and why catenae's stages are built as they are because of it.

## The sound card

```cpp
{{#include ../../../tutorial/live.cpp:all}}
```

RtAudio opens the default output at 48 kHz, stereo, in floats, and calls `callback` on
its own thread whenever it wants more. The callback calls `render`, after the flush to
zero of the first page: it is made here because the callback runs on RtAudio's thread,
not `main`'s. `main` resets the state before the stream starts and then waits for Enter.

RtAudio is not part of catenae, which depends on nothing. The tutorial's own CMake
fetches it, at a pinned release:

```cmake
{{#include ../../../tutorial/CMakeLists.txt:live}}
```

## Hear it

```sh
./live
```

The bassline plays, the phrase going round, until you press Enter.

## Is it the same sound?

The program asks for 256 frames a callback and the sound card may give another number. If
the sound depended on that, you could not trust a file to tell you what a listener hears.

It does not. A chain's output depends on its input and its controls, and not on how the
calls cut them up. `same_sound.cpp` checks it: it calls `render` for buffers of 256, 1,
480, 63, 512, 1024 and 7 frames in turn, eight seconds in all, and compares the result
with the last page's file, byte by byte.

```cpp
{{#include ../../../tutorial/same_sound.cpp:all}}
```

```sh
./bassline
./same_sound
```

It prints `the same bits`. Two programs agree to the bit because the build links
`catenae::contraction`, which keeps the compiler from fusing a multiply and an add into
one operation; a fused pair rounds differently, and each program may fuse different ones.
catenae's own tests run this check wherever there is memory for eight seconds of sound,
which leaves out the small boards, and hold every stage in the library to the same
promise.

So you can work in files, where a result can be compared and plotted, and move to a
callback when the sound is right.

Next, [an echo](echo.md).
