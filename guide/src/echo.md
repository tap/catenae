<!-- Copyright 2026 Timothy Place -->

# Echo

A call's loudspeaker plays the *far end*, the other party. The room returns it to the
microphone, and what the microphone hears goes back down the line, so the far talker
hears themself, late. The *send* must carry the near end, the talker in the room, and
none of that echo. `canceller` learns the room's path and takes the echo out of the
microphone; `residual_suppressor`, behind it, takes down what the canceller leaves. This
page builds the pair for a wideband call at 16 kHz.

## What you would naturally write

You would write the adaptive filter. Its reference is the far end as the loudspeaker is
given it. It learns the path from the reference to the microphone, runs the reference
through its estimate of that path, and subtracts. What is left, the *residual*, is the
near end, and you would send it.

catenae can say that: `canceller<float, 1, 1, 256, 4>`, one reference, one microphone, a
hop of 256 frames and 4 partitions of them, 1024 taps or 64 ms of room. The example runs
it alone beside the pair, and so measures what it leaves.

## What it costs on the target

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_echo
build/examples/catenae_example_echo
```

```text
after 3.84 s: the estimate's power 0.999 of the microphone's, latched, rescues 1
far end alone: the residual up to +21.6 dB against the echo at first, then 20 dB below it from 1.07 s
the send is 256 frames late, 16.0 ms
far end alone: the residual 36.7 dB below the echo, the send +4.7 dB against the room's noise
both ends: the send +1.8 dB against the near end
near end alone: the send +0.41 dB against the near end
CATENAE_EXAMPLE_DONE ok=1
```

The example's room is 800 frames, 50 ms, and returns the echo 10 dB below the far end.
The far end, at -20 dBFS, talks alone for 4 s in syllables; both ends talk for 2 s, the
near end at -26 dBFS; then the near end talks alone for 2 s. The room's noise is at -70
dBFS.

**A filter that has not learned the room does not cancel.** In the first hops the
canceller's estimate overshoots, and its residual is up to 21.6 dB louder than the echo.
The residual stays 20 dB under the echo only from 1.07 s.

**A filter that has learned it leaves a residual.** From 2 s to 4 s the residual is 36.7
dB below the echo, and a canceller alone sends all of it back to the far talker.

![The example's first 4 s, the far end alone, a hop at a time: the echo at the microphone; the canceller's residual, above the echo in the first hops and 20 dB under it from 1.07 s; and the send, at the room's noise.](figures/echo/convergence.svg)

An adaptive filter cannot do better by adapting harder. Its taps end where the room does
not, the room moves, and when both ends talk the near end is in the error it adapts on.

## What catenae does instead

### The chain

```cpp
{{#include ../../examples/echo.h:chain}}
```

The canceller takes a frame of two values, the far end and the microphone, and writes
three: the far end, the residual and its estimate of the echo. The suppressor takes
those three and writes the send.

The canceller's core here is `kalman`, the default: each bin of each partition has its
own gain, from its own uncertainty, so a bin the near end covers adapts little and no
double-talk detector stands beside it. Its spec is the echo preset,
`echo_canceller_16k::spec_type::echo(16000.0f)`, and the suppressor's is
`echo(rate, hop)`. Each design is a table in flash (`examples/echo_tables.h`), which the
battery checks against `from_spec()`, so the image runs no designer.

The suppressor works on spectra over a segment of 8 hops. Where the estimate and the
microphone are coherent, it learns how much of the estimate's power the residual still
holds, and each bin's gain takes that much out, to 40 dB at most. Where its gains cut a
bin below the noise floor it tracks in the residual, it fills the bin with *comfort
noise* at that floor, so the send does not fall silent each time the far end talks.

At 48 kHz the example's `echo_path_48k` is the same pair with 8 partitions, 2048 taps or
42.7 ms of room.

### The callback and the memory

```cpp
{{#include ../../examples/echo.cpp:memory}}
```

```cpp
{{#include ../../examples/echo.cpp:callback}}
```

Both stages are segmented stages with a hop of 256 frames. From rest a call of 255
frames writes nothing, and a call of 256 writes 256, so this host calls a hop at a time.
[`steady`](bursts_and_buffering.md) takes only a stage whose input and output are one
port type, and this chain takes two values a frame and writes one, so a host whose
buffers are of another length gathers its frames into hops itself.

The memory is static, in `.bss`. On a 64-bit host the path's state at 16 kHz is 100.7
kB: 36.1 kB the canceller's, and the other 64.6 kB the suppressor's. Its workspace is
35,376 bytes and its configuration 164. At 48 kHz the state is 121.3 kB, 56.7 kB of it
the canceller's.

### What the canceller reports

```cpp
{{#include ../../examples/echo.cpp:reading}}
```

A canceller is also read, between calls. Its *explained ratio* is the estimate's power
over the microphone's in the last hop: 0.999 after 3.84 s, inside a syllable of the far
end. It *latches* when that ratio has held above 0.9 for 20 hops, which is how a host
knows it has converged. An overshooting estimate explains more than the microphone
holds, so here it latches by 0.72 s, before the filter has converged. A latched
canceller can *rescue* itself, lifting its uncertainty once to learn again: when its
estimate carries over twice the microphone's power, or a shorter *shadow* filter leaves
under half the main filter's residual. The shadow converges first and lifts it at
1.23 s, which costs 1.4 dB of cancellation. The room never changed.

### What the suppressor adds

While the far end talks alone the send is 4.7 dB over the room's noise: the echo is
gone, and what the far talker hears is the room. While both talk the send is 1.8 dB over
the near end, and with the near end alone 0.41 dB: the suppressor passes what the
estimate does not explain.

It costs a hop. The suppressor's filter is centred a hop late, so the send is 256 frames
behind the microphone, 16.0 ms. A frame also waits up to 255 frames for its hop to fill:
511 frames in all, 31.94 ms at 16 kHz and 10.65 ms at 48 kHz.

### Against the standards

The notebook runs the echo rows of ITU-T P.1110, P.1120 and P.340 on both paths, with
P.501's signals in two rooms, in `float`. They are carried from MuTap, as `NOTICE.md`
records.

```sh
python3 scripts/notebooks.py check echo
```

Every row meets its requirement at 48 and at 16 kHz. The terminal coupling loss is 68.3
and 79.9 dB, against 46. In double talk with a loud near end, the send's attenuation is
1.47 and 2.02 dB in its worst band, against 3 at most. With a quiet one, the echo's loss
is 37.5 and 37.9 dB in its worst band, against 27. With the send reflected back into the
far end, as P.1110's Annex E closes the loop, the path is stable at each of 11 return
losses from 50 dB to 0.

![The two double-talk measurements band by band at 48 and 16 kHz: the near end's attenuation while it is loud, within the 3 dB of the requirement in every band, and the echo's loss while it is quiet, above the requirement of 27 dB and the target of 33.](figures/echo/double_talk.svg)

The rows have targets too, and six are missed:

- **Convergence by 0.6 s**: 33.6 and 34.1 dB of return loss against 40. Both rates meet
  the requirement, 40 dB by 1.2 s, at 47.8 and 45.4.
- **Stability at 16 kHz**: the return loss spans 3.92 dB against 3.
- **The hangover at 16 kHz**: 0.5 s after double talk the return loss is 18.4 dB against
  26.
- **The transfer function's constancy**: the send's response moves 2.76 and 1.56 dB in
  its worst third octave between double talk and the near end alone, against 1.5.
- **Pumping**: the send's level spans 7.7 and 9.7 dB over the far end's bursts, against
  5.
- **A path that moves, at 16 kHz**: the echo reaches -55.6 dBm0(A) against -58.

G.168 is written for a line's echo and disclaims an acoustic path. The notebook carries
its tests' structure and criteria onto one all the same, and calls the result
*G.168-adapted*: it claims nothing by G.168. On the canceller alone, from reset, the
combined loss is 16.5 and 14.6 dB in the first 50 ms, against 12, and 49.3 and 50.1 dB
from 1 to 10 s, against 20. Then the room is changed under a converged canceller, with
no reset. The rescue fires once, within 0.44 and 0.54 s, and from 1 to 2 s after the
change the loss is 41.3 and 35.9 dB, against 20.

![The canceller alone, its residual on G.168's 35 ms meter at 48 and 16 kHz. Left, from reset, falling under Figure 11's bound. Right, after the room changes: the rescue fires in the first half second, and the residual is past 20 dB of combined loss from 1 s.](figures/echo/g168_adapted.svg)

G.167 is withdrawn, and its values were provisional: the notebook runs its row and
claims nothing by it.

### What was given up

**The send is a hop late**, and a frame waits for its hop: 31.94 ms at 16 kHz.

**The memory**: 100.7 kB of state and 35 kB of workspace at 16 kHz.

**The first second.** From reset the path has not converged, and the rows say how far it
has come by 0.6 and 1.2 s. A call's first words are not its steady state.

**The filter's length is the room it knows**: 64 ms at 16 kHz, 42.7 ms at 48 kHz. A
longer room takes more partitions, a template argument, and more state.

**Not every row is carried.** G.168's tests with its nonlinear processor on run with the
comfort noise off, and the example's chains have it on. The battery runs those rows; the
notebook does not, and lists them.

**`float` and `double` only.** And one far end: a stereo far end takes two references,
the `coupled_kalman` core, and a `half_wave_decorrelator` ahead of the loudspeakers, so
that the canceller can tell the two paths apart.

The cards are on the pages of [`canceller.h`](api/canceller_8h.html),
[`canceller_design.h`](api/canceller__design_8h.html),
[`residual_suppressor.h`](api/residual__suppressor_8h.html) and
[`residual_suppressor_design.h`](api/residual__suppressor__design_8h.html), a segmented
stage's rules on [the stage contract's page](api/stage_contract.html), and the words are
in the [glossary](glossary.md). [Feedback](feedback.md) puts the same canceller in a
loop.

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/echo.ipynb) measures this page's numbers again, on the shipping code.
