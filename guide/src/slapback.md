<!-- Copyright 2026 Timothy Place -->

# A line the caller owns

A slapback is one echo, some 90 ms behind the dry signal and quieter. Its delay needs a
*line*: the last two seconds of input, if two seconds is the longest time a host may
set. Two seconds is a count of frames only once the rate is known, and a host learns
its rate at run time. This page builds the slapback as a dry and wet pair, and puts the
line where it belongs: in storage the caller supplies, a *backing*.

## What you would naturally write

```cpp
class delay {
public:
    explicit delay(double rate) : m_line(2 * static_cast<std::size_t>(2.0 * rate)) {}
    void set_time(double frames) { m_read = m_write - frames; } // the read point moves
private:
    std::vector<float> m_line;
    double             m_write{}, m_read{};
};
```

The line is a vector sized in the constructor, and a new time moves the read point.
Where there is no heap you would write a `std::array` in its place, sized for the
highest rate the product might ever run at. And between two frames you would
interpolate, linearly, since it is two multiplies.

## What it costs on the target

- **A vector is a heap.** catenae has none, and a state is a plain aggregate that can
  sit in `.bss`. Memory whose size is learnt at run time has to come from somewhere
  the target chooses.
- **An array for the worst rate is paid for at every rate.** Two seconds of stereo
  `float` at 192 kHz, with the three frames the read reaches past them, is
  2 × (384,000 + 3) values, 3,072,024 bytes. At 48 kHz the delay needs 768,024. Every
  instance carries four times its need, inside its state, in whatever memory the state
  is in.
- **A read point that jumps clicks.** The output goes from one part of the signal to
  another in a single frame. The stage's own battery measures it on a tone: a change
  of time with no fade moves the output in one frame by more than ten times any
  frame's move at rest.
- **A read between frames is a filter.** Its fraction is fixed for as long as the read
  lives, so its interpolator is a fixed filter, and at a fraction of a half it is a
  low-pass.

The notebook measures each read on the shipping stage, at a time of 10.5 frames:

| The read | weights | at half of Nyquist, dB | at 0.9 of Nyquist, dB |
|---|--:|--:|--:|
| truncated, at 10 frames | 1 | 0 | 0 |
| linear | 2 | -3.010 | -16.113 |
| Hermite | 4 | -1.072 | -12.663 |

![From 0 to Nyquist, the linear read at a fraction of a half falls to 3.0 dB down at half of Nyquist and to minus infinity at Nyquist; Hermite's read at a half is 1.1 dB down at half of Nyquist and falls steeply after it. At a fraction of a quarter both are flatter, linear's ending near 6 dB down and Hermite's near 3 dB down.](figures/slapback/reads.svg)

## What catenae does instead

### A delay that holds no line

```cpp
{{#include ../../examples/slapback.h:types}}
```

`delay_line<S, Ch, Read>` reads truncated, linear or, by default, by Hermite's cubic:
Keys' cubic convolution at a = -1/2, four weights the designer computes once. Its state
holds a view of a line and no line. The slapback's first `mix` writes the stereo input
twice, to four channels; the `parallel` runs the dry `gain` over the first pair and the
delay over the second; the last `mix` sums them, the wet pair at its level. The pair is
`align::by_caller`: `parallel` would otherwise delay the dry arm to meet the later one,
and here the lateness is the effect.

### The design is made when the rate is known

```cpp
{{#include ../../examples/slapback.h:design}}
```

The spec is in frames: the time's whole frames and its fraction, the longest time the
line is to serve, and the frames a change of time takes. The host's milliseconds become
frames here, in the host's own code, at the rate it was told. `from_spec()` makes the
design in the stage's own type, `float`, or returns the designer's status.

```cpp
{{#include ../../examples/slapback.h:make}}
```

Other pages hold their chains as constants. This one is made at run time, since its
numbers in frames come from the host's rate; only the seconds are constants.

### The caller sizes the line and binds it

```cpp
{{#include ../../examples/slapback.cpp:line}}
```

```cpp
{{#include ../../examples/slapback.cpp:reset}}
```

The stage's design says how many values one state needs: the longest time plus the
read's reach, 3 frames for Hermite's, times the channels. The chain publishes each of
its stages' sizes through `backing_sizes()`, so the caller sizes every backing from the
chain alone. At 48 kHz the slapback asks for 2 × (96,000 + 3) values, 192,006, which
are 768,024 bytes of `float`.

The reset takes the backing after the state, named by the stage it is for:
`catenae::backing<example::slap_line_t>(values)`. It binds the state to the first
`backing_size()` values, zeroes them, and leaves the rest untouched. A chain that holds
such a stage has no reset without its backings, so none is forgotten: a reset that
leaves one out, or names a stage that takes none, does not compile.

Here the storage is a static array for rates up to 48 kHz, and the example refuses a
rate that asks for more. It need not be static, nor beside the state. It is the
caller's, so it goes where the target wants it: an arena filled once at start-up, a
slower and larger memory, a region the host's own allocator gave before the audio
began.

A backing's length is in no type, so the reset checks it in every build:
`check::backing_length`. Through the C ABI the same mistake is a status. The notebook
gives the chain a line one value short and is refused, `backing_length`; then makes the
slapback again at 96 kHz, where it asks for 384,006 values, and is refused the 48 kHz
line the same way until a longer one is bound.

```cpp
{{#include ../../examples/slapback.cpp:callback}}
```

The callback is any chain's. The backing is not an argument of it: the state views the
line from the reset on.

### A change of time is a crossfade

```cpp
{{#include ../../examples/slapback.cpp:retime}}
```

A new time is a new design, set between calls. The backing stays bound, since the
design's longest time is the one the line was sized for. The delay never moves its read
point. It starts a second read at the new time and fades from the first to it over the
design's fade, here 10 ms: frame k of a fade of L frames has a gain of k/L.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_slapback
build/examples/catenae_example_slapback
```

```text
at 44100 Hz the line is 176406 values, 88203 frames of stereo
the chain's latency: 3969.0 frames, the later arm's
an impulse at frame 0 returns at 3969 at 0.5000
an impulse returns 125 ms later as -0.03125 0.28125 0.28125 -0.03125
CATENAE_EXAMPLE_DONE ok=1
```

At 44.1 kHz, 90 ms is 3969 frames exactly, and the slap is one frame at 0.5. 125 ms is
5512.5 frames, between two, and Hermite's read shares the slap over frames 5511 to 5514
with the weights -1/16, 9/16, 9/16 and -1/16, halved by the wet level. At 48 kHz the
notebook hears the first slap 4320 frames late.

### What the fade does to the signal

While a fade lasts the output is two times of one signal at once, and that is a comb
filter whose notches the times' difference sets. The notebook retimes a truncated read
from 10 frames to 18 over a fade of 4096 frames, on a tone whose period is 16 frames,
so that its two reads are half a period apart, and on noise.

![Over a fade of 4096 frames from a time of 10 frames to one of 18, a tone whose two reads are half its period apart falls linearly to nothing at the middle and rises back, and noise falls to about 0.71 of its level, 3 dB, at the middle and returns to 1.](figures/slapback/fade.svg)

The tone is the worst case: its amplitude follows |1 - 2g|, and over the fade's middle
128 frames it is at most 0.0308 of what it was. Noise, whose two reads are
uncorrelated, passes at the linear fade's power, (1 - g)² + g²: -2.989 dB over the
middle 256 frames, where the law gives -3.005. A fade trades the click for a dip that
lasts as long as the fade does. That is the trade a slapback wants, and it is not a
tape's bend of pitch.

### What was given up

**The fade is a comb**, as measured above. A fade of 0 frames is allowed, and clicks.

**An interpolated read is a low-pass at most fractions**, by the table above. A time of
whole frames costs nothing: Hermite's read at a fraction of 0 is the frame itself.

**Hermite overshoots.** Its weights' magnitudes sum to 5/4 at a fraction of a half,
where the notebook reads -1, 1, 1, -1 as 1.25. A full-scale signal ahead of a `convert`
to a fixed-point format can clip there.

**A time past the line is not served.** The example's `slap_design` refuses one. The
notebook's entry holds one at the longest, and hears the slap 96,000 frames late.

**A copy of a state is not a second delay.** It views the same line, so what one
writes the other reads. A second instance is a second state, reset over a backing of
its own.

**The line serves one state** and nothing else while that state runs, and it must
outlive it. A design whose longest time is not the one the state was bound with is the
caller's error; the audit level catches it at the next call.

**There is no feedback.** An impulse comes out once, as the read's weights. An echo
that repeats is a later stage's, `feedback_delay`, whose line is a backing too.

The card is on the page of [`delay_line.h`](api/delay__line_8h.html), a backing's rules
on the pages of [the stage contract](api/stage_contract.html) and
[the chain contract](api/chain_contract.html), and the words are in the
[glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/slapback.ipynb) measures this page's numbers again, on the shipping code.
