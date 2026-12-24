<!-- Copyright 2026 Timothy Place -->

# A tape-loop echo

A tape echo records onto a loop and plays it back a little further along. The player's
output goes back to the recorder, so the echo repeats, and each pass through the tape
dulls it. Turn the time and the tape changes speed, so the repeats bend in pitch until
it settles. [A line the caller owns](slapback.md) built one echo over a backing, and
changed its time by a crossfade. This page adds the loop and the bend, at 48 kHz, and
then lets an LFO set the time every frame, which is a chorus and a flanger.

## What you would naturally write

```cpp
class echo {
public:
    void set_time(double frames) { m_time = frames; } // from the knob, once a callback
    float run(float in) {
        const float wet = read_linear(m_line, m_write - m_time);
        m_line[m_write++ % m_line.size()] = in + m_feedback * wet;
        return (1.0f - m_mix) * in + m_mix * wet;
    }
private:
    std::vector<float> m_line;
    std::size_t        m_write{};
    double             m_time{};
    float              m_feedback{}, m_mix{};
};
```

The read goes back into the line, the knob sets the time, and the mix is a linear
blend. The last page's crossfade removes a click and the bend with it, so to keep the
bend you would move the one read point.

## What it costs on the target

- **The vector is a heap**, as on the last page.
- **A time that jumps clicks, and here the click is recorded.** The read goes back
  into the line, so the click returns with every repeat.
- **A time set once a callback is a staircase.** Smoothed by hand between callbacks,
  the read point moves at a speed the callback's length sets, and the pitch steps at
  each one: a zipper. Nothing bounds how fast the line is played, or whether it is
  played backward.
- **The loop passes everything.** No repeat is darker than the one before, and an
  offset in the input goes round with the signal: at a feedback of f the loop holds it
  at 1/(1 - f) times its size.
- **A linear blend dips.** At a mix of a half the input and an echo unlike it are each
  halved, and their powers sum to a half, 3 dB down.
- **A moving read is not a fixed filter.** The last page's table of the reads' droop
  was for a fraction that stays. Here the fraction changes every frame.

## What catenae does instead

### A delay with a stage in its loop

```cpp
{{#include ../../examples/tape_echo.h:tape_types}}
```

`feedback_delay<S, Ch, Read, Loop, Chunk, Control>` is a delay whose line is a backing
and whose repeats return through a stage the caller names, by value: any stage of the
same port, frame for frame, with no control, key or backing of its own. Here it is one
section of [the state-variable filter](filter_sweep.md), a low-pass. Left out, it is
`dc_blocker`, a zero at DC and a pole at 0.999, so that no offset goes round.

The stage works a chunk at a time: it reads a chunk of frames from the line, runs the
loop stage over those reads, and then writes each frame's input plus the feedback times
the loop's output. The line is read before it is written, so the least time is the
chunk, by default 32 frames, and one more for Hermite's read.

### The design is the knob's position

```cpp
{{#include ../../examples/tape_echo.h:tape_design}}
```

The spec is the last page's and four numbers more: the feedback, the mix, the frames
the two of them take to ramp to a new value, and the glide, in place of the fade.

```cpp
{{#include ../../examples/tape_echo.h:tape_make}}
```

The loop's low-pass is at 3 kHz, made by its own `from_spec()`, and the echo is made
from its design together with that stage.

### The line, as before

```cpp
{{#include ../../examples/tape_echo.cpp:memory}}
```

```cpp
{{#include ../../examples/tape_echo.cpp:reset}}
```

Two seconds and Hermite's reach of 2 frames, for two channels, are 192,004 values,
768,016 bytes of `float`.

At 375 ms the time is 18,000 frames. An impulse comes out at once at 0.7071, the dry
level, and again at frame 18,000 at 0.7071: the first repeat leaves the line as it
went in. Each later repeat has passed the loop once more, the feedback's half and the
low-pass. The notebook measures each repeat against the first with the feedback's
factor taken out:

| The repeat | at 3 kHz, dB | at 6 kHz, dB |
|---|--:|--:|
| second | -3.01 | -12.97 |
| third | -6.02 | -25.94 |

### The mix keeps the power

The output is c(x) times the input plus c(1 - x) times the read, x the mix. c is a fit
of an equal-power law, with c(0) = 1 and c(1) = 0 exactly, so a mix of 0 is the input
untouched. At a half both are 0.7071. Over 101 mixes the notebook sums the two powers:
they are 1 within 2.25e-7, under the card's 3.6e-7.

### A turn of the knob is a glide

```cpp
{{#include ../../examples/tape_echo.cpp:knob}}
```

A new time is a new design, set between calls. The delay keeps one read
point and moves it: a critically damped step toward the new time, started from where
the point is and at the speed it has. While the point moves the line is played past it
faster or slower than it was recorded, and the pitch bends.

For a jump of J frames over a glide of G, the read point is within
1 % of its new time on frame G + 1, and its largest change in a frame is 2.4421 J / G.
The playing speed is 1 less that change, so shortening the time plays the line at up
to 1 + 2.4421 J / G times its speed.

![Above, the time read rises or falls smoothly from 4800 frames to its new value, halving within about 4800 frames and doubling within 4800 or, more slowly, 11,800. Below, the playing speed: halving rises to about 2.2 and returns to 1; doubling over 4800 frames falls to about -1.4, reading backward, and over 11,800 frames dips to just above 0.](figures/tape_echo/glide.svg)

Halving 4800 frames over a glide of 4800 plays the line at up to 2.22 times its speed,
over an octave up. Doubling it over the same glide takes the speed to -1.44:
the read point moves away faster than the line is written, and for a while the echo
plays backward. A lengthening glide of at least 2.443 times its jump never does.
Doubling over 11,800 frames keeps the speed above 0, at 0.0066 at its least.

The example's glide is half a second, 24,000 frames. Its turn from 375 to 250 ms is
6000 frames, so the largest change is 0.6105 a frame: the repeats rise by up to 61 %,
about 8.25 semitones, and settle. The program reads the pitch of a 1 kHz tone through
the turn: it rises to about 1597 Hz, falls to about 399 Hz when the knob is turned
back, and settles on 1000 Hz. With this glide a turn that lengthens the time by at
most 9823 frames, 205 ms, never reads backward.

### What a moving read does to the signal

The notebook holds each read at a constant playing speed and compares a tone with the
same tone read exactly at the same points. The speed does not change the error: at
speeds from 0.531 to 1.963 it is the read's own, as at rest.

| SNR in dB, the tone in cycles a frame | 0.01 | 0.05 | 0.10 | 0.20 |
|---|--:|--:|--:|--:|
| truncated | 28.8 | 14.9 | 8.9 | 3.1 |
| linear | 68.9 | 40.9 | 28.9 | 17.1 |
| Hermite | 110.9 | 68.3 | 48.7 | 27.9 |

That holds while the tone as played, its frequency times the speed, stays below half a
cycle a frame. Past that it folds, wholly: the read has no filter before it. Halving
4800 frames over 4800 folds what the line holds above 0.225 cycles a frame, 10.8 kHz.

### The time as a control

```cpp
{{#include ../../examples/tape_echo.h:chorus}}
```

With `feedback_delay_control::frames` the time is a control of `unit::frames`, a value
a frame, and the read point itself. A controlled stage reads neither its design's time
nor its glide, and holds the control between its least time and its longest. Its LFO
is a chain, as [the swept filter's](lfo_sweep.md) was: a tone through a `gain` and an
`offset`, making frames. The chorus reads 960 frames, 20 ms, give or take 96 at 0.8 Hz,
with no feedback and an equal mix. Its pitch moves by up to 1.005 %, 17.3 cents.

```cpp
{{#include ../../examples/tape_echo.cpp:callback}}
```

The second callback runs the LFO's chain into a buffer of times, then hands it to the
chorus beside the audio.

```cpp
{{#include ../../examples/tape_echo.h:flanger}}
```

The flanger needs times shorter than the default chunk allows. Its chunk is 8, so its
least time is 9 frames. Its LFO moves it between 24 frames and 240, 0.5 to 5 ms, at
0.2 Hz, 4.9 cents at most, and its repeats return at 0.7 through the DC blocker. Held
at a time T it is a comb, 0.7071 (1 + z^-T / (1 - 0.7 L z^-T)), L the DC blocker: peaks
of +9.73 dB at multiples of 1/T cycles a frame and notches of -10.72 dB between them.
Measured on the stage, the comb is the formula's to 1e-4 dB above 100 Hz.

![From 0 to 2 kHz, the flanger's magnitude response at three times: at 240 frames its peaks of about +9.7 dB and notches of about -10.7 dB come every 200 Hz, at 132 frames every 364 Hz, and at 24 frames the first notch is at 1 kHz and the next peak at 2 kHz. As the LFO moves the time, the teeth sweep together.](figures/tape_echo/comb.svg)

### What was given up

**A long turn over a short glide reads backward.** A host that
does not want it keeps its glide at 2.443 times the longest lengthening turn.

**A fast read folds.** A band-limited read is not designed.

**The least time is the chunk.** A smaller chunk reaches shorter times and hands the
loop stage fewer frames at a time.

**The loop stage is the caller's.** The tail the card states is for a loop of gain at
most 1; a resonant filter that passes it has none stated. A loop stage's latency adds
to every repeat's period.

**A value that is not finite stays in the line** until a reset, at any mix and any
feedback.

**A controlled time has no glide.** What the control asks for is read that frame, so a
control that jumps clicks.

**Fixed point** counts a spec's fraction in 2^-32 frames and its feedback and mix in
Q1.30, holds its longest time to 8,388,607 frames, and rounds repeats toward zero,
so a line rests.

The card is on the page of [`feedback_delay.h`](api/feedback__delay_8h.html), the
default loop's on [`dc_blocker.h`](api/dc__blocker_8h.html), and the words are in the
[glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/tape_echo.ipynb) measures this page's numbers on the shipping code.
