<!-- Copyright 2026 Timothy Place -->

# Feedback

A microphone that hears its own loudspeaker is a loop: what the loudspeaker plays comes
back round the room, is amplified and played again. Every room has a gain at which its
loudest frequency comes back as loud as it left, the *room's limit*, and past it the
loop *howls*. `feedback_loop` closes that loop around a `canceller`, which learns the
room's path and takes the loudspeaker's part out of the microphone, so the system can be
turned up past the limit. This page builds one for a talker at 48 kHz.

## What you would naturally write

You would write the canceller of [Echo](echo.md), an adaptive filter whose reference is
the loudspeaker's feed, which learns the path from the feed to the microphone and
subtracts its estimate. catenae can say that, a `canceller` with its `nlms` core and nothing else,
and the notebook measures it in a loop.

One thing is easy not to think of. An echo canceller's reference comes from a far end.
Here the reference is the talker, a moment ago and amplified. A filter that adapts on a
microphone and a reference which are the same voice cannot tell the room from the voice,
and it learns to cancel the voice.

## What it costs on the target

The notebook's room is 256 frames, and each canceller runs at hops of 64 frames over 4
partitions.

```sh
python3 scripts/notebooks.py check feedback
```

**With no canceller the loop howls.** The gain ramps over 4 s from 8 dB below the room's
limit to 4 dB above it, under three steady tones. The howl shows 2.0 dB past the limit,
at the frequency where the room is loudest.

**The adaptive filter alone can be worse than none.** Each canceller converges in the
loop 6 dB below the limit, and a bisection then finds the highest gain that does not
howl. That gain less the limit is the canceller's *added stable gain*. On white noise,
which has no past to be mistaken for the room, the NLMS core alone adds 7.4 dB. On a
speech envelope it adds -1.6 dB, and on three tones and on a voiced source -12.0 dB: the
system howls 12 dB sooner with the canceller than without it.

![The added stable gain of three cancellers on white noise, a speech envelope, three tones and a voiced source: the Kalman core and the NLMS core behind the speech cascade, above zero on each, and the NLMS core alone, below zero on all but white noise.](figures/feedback/scoreboard.svg)

## What catenae does instead

### A model of the talker

A `canceller`'s *prewhitening* fits a model of the near end, the talker, to the
residual's last window each hop. The references and the microphone are filtered by it
before the core adapts on them, so what the core sees of the voice is no longer
predictable from its past. The cancellation itself uses the raw pair.
`speech_prewhitening`, the speech cascade, is a predictor with a pitch tap. Behind it
the NLMS core adds 9.7, 11.7, 9.7 and 3.9 dB on the four sources.

In the `kalman` core each bin's gain comes from its own uncertainty. Behind the speech
cascade it adds 19.2 dB on white noise, 18.6 on the speech envelope, 8.8 on the voiced
source and 4.8 on the three tones, where NLMS does better. The example uses it, because
only the Kalman core takes a howl guard.

### The loop

```cpp
{{#include ../../examples/feedback.h:loop}}
```

`feedback_loop<Canceller, Forward, MaxDelay>` holds the canceller and a forward chain.
Each hop it reads the canceller's reference, the feed of a hop and the design's delay
ago, from a ring; runs the canceller on the reference and the microphone; runs `Forward`
on the reference, the residual and the estimate; and writes the feed out and into the
ring. Here `Forward` is a `mix` that takes the residual at the system's gain.

The delay is the host's to know. The room's direct path is 192 frames, 4 ms. The loop's
reference must not arrive after the room's copy of it, so the delay is those 192 frames
less the hop and a margin: 95. The hop and the delay are the *loop period*, which the
loop writes into the canceller's design for the guard's detector.

The canceller is a segmented stage, and the loop is frame-synchronous around it, through
a FIFO primed with 63 frames of silence, as `steady` makes one. Its latency is nominal,
63 frames, and it takes a buffer of any length.

### A design from a preset

```cpp
{{#include ../../examples/feedback_tables.h:spec}}
```

`feedback(rate, hop)` is the feedback preset: the core, the speech cascade and the guard
at the rate and the hop. The example changes one number of it, below. Its design is a
table in flash, which the battery checks against `from_spec()` of this spec, so the
image runs no designer.

```cpp
{{#include ../../examples/feedback_tables.h:design}}
```

### The transient floor

The preset leaves the Kalman core's *transient floor* at 0, off. The example turns it on
at 4, for a talker who pauses.

In a pause the microphone holds only its own noise, and the core's estimate of the near
end falls to it. When the talker starts again the error jumps far past that estimate,
and the core takes the jump for feedback. With the floor at 4, a bin whose error passes
4 times its noise estimate takes the error as its noise, and its gain falls with it.

The notebook runs the loop 20 dB under the room's limit for 8 s, with a white talker at
-26 dBFS in syllables of 250 ms and gaps of 150 ms, into a microphone whose noise is at
-70 dBFS. It measures the feed over the last 3 s against the talker at the system's
gain. At its preset the Kalman core's feed ends more than 20 dB over the talker: the
loop has diverged, under its limit. The same core with no gaps in the talker holds
within 1 dB, and so does the core with its floor at 4. The NLMS core at its preset does
not stay within 20 dB either, and with its own protection, the IPC's step scaling and
its transient gate, it holds within 1 dB.

### The callback and the memory

```cpp
{{#include ../../examples/feedback.cpp:memory}}
```

```cpp
{{#include ../../examples/feedback.cpp:callback}}
```

The configuration is a copy, because the host changes it between calls. The memory is
static, in `.bss`, reset once.

```cpp
{{#include ../../examples/feedback.cpp:events}}
```

The loop gives its canceller and the canceller's part of the state. The system's gain is
the forward path's design.

### The guard and its soundcheck

A canceller protects its loop only once it has learned the room. Until then the *howl
guard* does: it holds a gain on the residual. From reset it is *arming*, 30 dB down. It
reads two of the canceller's statistics each hop, the shadow ratio D and the uncertainty
ratio A', and once both have held under their thresholds it *opens*. Open, a howl
detector over the residual can *trip* it, and it ducks.

The thresholds belong to a room. A *soundcheck* collects D and A' between two events and
suggests them.

```cpp
{{#include ../../examples/feedback.cpp:soundcheck}}
```

```cpp
{{#include ../../examples/feedback.cpp:thresholds}}
```

An event is a call on the stage's configuration with its state, between calls, on the
thread that runs the chain. The soundcheck only suggests: the reading holds its numbers,
and the host writes them into the guard's design with `with_thresholds()` and sets the
design.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_feedback
build/examples/catenae_example_feedback
```

```text
the room's largest gain is +6.8 dB: alone, the loop rings past -6.8 dB
the soundcheck sampled 2250 hops: D at 4.1 dB and A' at -4.9 dB, written back
6 dB past the room's limit: the feed +0.1 dB against the talker at that gain, the guard open at +0.0 dB, 0 trips
cleared: 0 strikes, a level of +0.0 dB
CATENAE_EXAMPLE_DONE ok=1
```

The example's room is 1100 frames, and its largest gain is +6.8 dB, so its limit is a
system gain of -6.8 dB. The talker speaks for 13 s in syllables. For 7 s the system is 6
dB below the limit. The soundcheck runs from 1 s to 4 s, 2250 hops, and suggests 4.1 dB
for D and -4.9 dB for A'. At 7 s the host turns the system up by 12 dB.

![The example's 13 s. Above, the feed against the talker at the system's gain: some 30 dB under it until 5.5 s, then with it, past the limit too. In the middle, the guard's gain, 30 dB down while it arms and 0 dB from 5.5 s. Below, D and A' against the thresholds written at 4 s.](figures/feedback/loop.svg)

With the thresholds written, the guard opens at 5.5 s. Past the limit, over the last 3
s, the feed is within 0.1 dB of the talker at that gain: the loudspeaker plays the
talker and nothing the loop adds. The guard is open and has not tripped.

The notebook runs the same 13 s without writing the thresholds back. At the policy's
own, the verdict never holds on this room. The guard is still arming at the end, and the
feed is -30.0 dB against the talker: the system has been 30 dB down throughout.

```cpp
{{#include ../../examples/feedback.cpp:clear}}
```

A trip soon after opening is a *strike*, and each lowers the level the guard opens to.
`clear` takes every strike and the level back to 0.

### What was given up

**The floor costs stable gain on steady tones.** The reflex that holds through a burst
also holds back the ring a canceller in the loop learns from. In the notebook's room, on
the three tones, the Kalman core adds 4.8 dB with its floor at 0, -1.0 dB at 4 and 2.2
dB at 8. The battery measures the cost in `double` over five seed
sets (CAT-FEEDBACK-LOOP-023). A system that carries held notes chooses again.

**The speech cascade is for speech.** On a low chord in three rooms it adds 0.3 to 6.6
dB behind the NLMS core, and `warped_prewhitening`, its resolution in the bass, 10.0 to
14.7 dB with the IPC's step scaling.

**The system starts 30 dB down**, until the guard opens: here for 5.5 s. And a
soundcheck's thresholds are of the room as it stood.

**A closed loop is not flushed.** It runs on its own model of the room, so a host opens
it, by its design's `closed`, before a flush.

**`float` and `double` only.** A `Forward` that takes a control is refused.

The cards are on the pages of [`feedback_loop.h`](api/feedback__loop_8h.html),
[`canceller.h`](api/canceller_8h.html),
[`canceller_design.h`](api/canceller__design_8h.html) and
[`howl_guard.h`](api/howl__guard_8h.html), an event's rules on [the control contract's
page](api/control_contract.html), and the words are in the [glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/feedback.ipynb) measures this page's numbers again, on the shipping code.
