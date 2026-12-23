<!-- Copyright 2026 Timothy Place -->

# A voice from MIDI

[A voice](voice.md) made a saw whose frequency is a control. This page plays one from
MIDI, on a stereo bus at 48 kHz: a note and pitch bend set the saw's frequency, a
Note On opens its level and a Note Off closes it, and controller 74 sets the cutoff of
[the LFO page's](lfo_sweep.md) low-pass. MIDI's bytes arrive when the player sends
them, on a thread or in an interrupt that is not the audio's, and each message has to
land in the sound at a known frame.

## What you would naturally write

You would keep the bytes as they arrive, and as each callback starts, read what has
come, parse it and set the voice: a new frequency, a level, a cutoff. The callback then
runs its 64 frames with them.

So a message takes effect at a callback's first frame, whenever it arrived in the
callback before. Writing the voice's parameters from the receiving thread instead is
the race of [Threads and clocks](threads_and_clocks.md).

## What it costs on the target

The example's phrase is 58 bytes of MIDI 1.0 over 1.25 seconds, 22 messages. At 31,250
bits a second a byte takes 320 microseconds, 15.36 frames, so the phrase gives each
byte the frame it arrives in, a message's bytes 16 frames apart. The notebook feeds it
to the shipping code both ways, in callbacks of 64 frames:

```sh
python3 scripts/notebooks.py check midi_voice
```

Taken as each callback starts, the phrase's messages land from 4 to 64 frames after
their last bytes, measured: a spread of 60 frames, 1.25 ms. Any phrase can spread from
1 to 64. The delay itself is no fault. Its wander is: two notes played evenly come out
unevenly, by where each fell in its callback, and a larger buffer makes it worse.

![Each of the phrase's 22 messages against the frames from its last byte to where it is applied: stamped, every one at 64 frames; taken at the callback's start, from 4 to 64.](figures/midi_voice/onsets.svg)

## What catenae does instead

A byte is stamped where it arrives, with the frame it arrived in. The audio thread
applies each message one fixed latency after its stamp, at that frame of whichever
callback holds it. Three things carry it: a *queue*, its *frame clock*, and `play`.

### The voice and its controls

```cpp
{{#include ../../examples/midi_voice.h:voice}}
```

The carrier is [A voice](voice.md)'s oscillator, in an `emit` with a name. The level is
a `gain` at 0, whose design spreads a change over 96 frames. Every design is a
constant.

```cpp
{{#include ../../examples/midi_voice.h:controls}}
```

Two chains of one channel make the controls, as the LFO's chain did. Each works in
octaves from Nyquist and ends in `octaves_to_frequency`. The pitch chain scales the
bend by its range and adds the note's octaves, which are an `offset`'s design. The
library gives no mapping from a message to a parameter: these chains and the handler
below are the example's own.

### The producer: parse, translate, stamp, push

```cpp
{{#include ../../examples/midi_voice.h:clock}}
```

A frame clock is given a counter the caller names and its ratio to frames as integers,
here 1000 ticks a frame, and a latency, here one callback. The audio side publishes
each buffer's first frame with the counter's reading as it began. A producer reads the
same counter when a byte arrives, and `stamp` turns that reading into the frame it
falls in, exactly, with no division.

```cpp
{{#include ../../examples/midi_voice.cpp:receive}}
```

`byte_parser` turns MIDI 1.0's bytes into Universal MIDI Packets by MIDI 1.0's rules,
running status among them. `translator` turns each channel voice message into the
MIDI 2.0 protocol's, so the handler reads one form whatever the source: a velocity of
16 bits, a controller and pitch bend of 32, and a Note On of velocity 0 as the Note Off
it means. The packet is stamped and pushed into a `midi_queue<64>`, a queue of packets
with their stamps.

A queue carries every item, in order, from one thread to one other, and neither side
waits. It is the third place two threads meet, beside the mailbox, which keeps only
the newest value, and the junction, which carries frames. A push into a full queue
drops its packet and counts it, and `dropped` reads the count.

On a board `receive` is the body of the UART's receive interrupt, the counter a
hardware timer; `tests/bare_metal/uart.cpp` is such a driver, run under QEMU. Here the
bytes arrive on the one thread between callbacks, each with the counter's value at its
frame, which is what the clock would stamp on any thread.

### The handler

```cpp
{{#include ../../examples/midi_voice.cpp:held}}
```

```cpp
{{#include ../../examples/midi_voice.cpp:handle}}
```

`play` calls the handler with a packet and the frame of the call it falls on. A Note On
sets the level's design to its velocity and the pitch chain's `offset` to the note's
octaves. Its Note Off sets the level to 0. Pitch bend and controller 74 change what is
held. Then every case writes the two controls again, from the packet's frame to the
call's end, so the frames before it keep what they had.

A design is set between two of a chain's calls, never during one, and that is where
`play` calls the handler.

```cpp
{{#include ../../examples/midi_voice.h:words}}
```

A control is a number in a unit, and a controller is 32 bits. The example takes a
controller's top 31 bits as a q31 word on [0, 1), which keeps every bit a MIDI 1.0
controller had. It flips pitch bend's top bit, which gives a signed q31 word on
[-1, 1) with the centre, 0x80000000, at 0. The voice is `float`, so each word then goes
by `convert`'s rule: one rounding to nearest, and none for a word of at most 24
significant bits.

### The callback

```cpp
{{#include ../../examples/midi_voice.cpp:memory}}
```

```cpp
{{#include ../../examples/midi_voice.cpp:callback}}
```

`play` takes what the chain's `process` takes, the controls included, and beside it the
call's *sources* (the clock, its state and the consumer's side of each queue), the
counter's reading as the buffer began, and the handler. It publishes the buffer to the
clock. A packet is due where its stamp plus the latency falls inside the call. `play`
runs the chain up to the earliest due packet's frame, calls the handler, takes the
packet and goes on, and runs the rest after the last. The output is bit for bit that of
the same calls split by hand at the same frames.

The whole call is checked once, as it enters, by the chain's own checks. A call longer
than the clock's latency is refused with `check::call_above_latency`, so a packet
pushed before the call that holds its frame looks at the queue lands on that frame.
Three are still late, applied where the call stands and counted in the sources' `late`:
one whose producer was held between its reading and its push, one stamped just before a
buffer began and pushed after that buffer's call had looked, and one stamped below the
one before it.

### What it measures

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_midi_voice
build/examples/catenae_example_midi_voice
```

```text
  message      last byte   applied   after
  controller        432       496      64
  Note On          2432      2496      64
  Note Off        11920     11984      64
  ...
  Note Off        59016     59080      64

  the carrier's frequencies, Hz: 220.00 261.63 329.63 440.00 452.89 466.17 479.83 493.88
  the largest error against equal temperament: 0.018 cents
  22 packets, 0 dropped, 0 late; every one 64 frames after its last byte
CATENAE_EXAMPLE_DONE ok=1
```

Every one of the 22 messages is applied exactly 64 frames, 1.33 ms, after the frame its
last byte arrived in, wherever that falls in a callback, none dropped and none late.

![The phrase over its 1.25 seconds: the voice's output, each note opening and closing, and the carrier's frequency the controls make, stepping through the notes and up the bend, against the frames each message's last byte arrived at.](figures/midi_voice/phrase.svg)

The carrier follows the notes, A3, C4, E4 and A4, then the bend's four steps to two
semitones above A4: the eight of the example's line. The notebook measures them
through the C ABI with the phrase's last note too, A2 at 110.00 Hz, each within 0.018
cents of equal temperament.

### What it costs

The harness plays a voice of a ramped `gain` and the controlled filter for 200 calls of
64 stereo frames, by `play` and by the same split written by hand. On the Cortex-M33
`play` with no packet costs 311.0 instructions a call over `process`: the clock
published and the checks at the entry. Over the hand split, which takes the same
packets from the queue, the helper's own cost fits 100.5 instructions a call and 10.5 a
packet. The producer's side, a byte parsed and each packet it completes translated,
stamped and pushed, costs 99.2 instructions a byte on a mixed stream, with its share
of the queue's drain. The numbers are from bench runs
[50158465272](https://github.com/tap/catenae/actions/runs/50158465272) and
[50065026959](https://github.com/tap/catenae/actions/runs/50065026959), recorded in
`bench/README.md`.

### What was given up

**A message is a latency late.** The latency is at least the longest call, so every
message waits that long, here 1.33 ms. What was bought is that the wait is the same for
each that is not late.

**The stamp is the last byte's.** A Note On of three bytes is stamped when its third
arrives. The wire's time, the interrupt's latency and a callback that starts late are
outside the clock, and its card states them as a limit. A stamp taken during a stall
runs ahead of the frames the audio side has counted, unless it counts those it missed,
the clock's `end(state, missed)`, before the next `play`.

**It is exact for a chain of input group 1.** The voice here is frame-synchronous and
of ratio 1, so a note lands on its frame. A chain whose input group is above 1 cannot
be cut at any frame: `play` does not compile around it. [A voice](voice.md)'s `twice`,
the oscillator at twice the rate into `down2`, is one, its input group 2. Such a voice
is given its packets by a split written by hand, at a buffer's start or at a multiple of
its group.

**A full queue drops.** Neither side waits, so a queue too small for its source loses
the packet that arrives, a Note Off as readily as any. Its capacity is the integrator's
to choose, from the bytes that can arrive between two callbacks.

**One thread on each side.** The queue has one producer and one consumer. The clock
has one writer, the audio side, and any number of producers reading. The handler
leaves the queues alone: `play` alone takes from them.

The cards are on the pages of [`queue.h`](api/queue_8h.html),
[`frame_clock.h`](api/frame__clock_8h.html), [`midi.h`](api/midi_8h.html) and
[`play.h`](api/play_8h.html), the rules the three keep on
[the queue contract's page](api/queue_contract.html), and the words are in the
[glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/midi_voice.ipynb) measures this page's numbers again, on the shipping code.
