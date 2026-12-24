<!-- Copyright 2026 Timothy Place -->

# Several reads of one line

A multitap delay is one input heard several times: a pattern of echoes, each at its
own time, level and place between two loudspeakers. [A tape-loop echo](tape_echo.md)
read one line at one point and sent the read back. This page reads one line at four
points and sends nothing back: a dotted eighth, a quarter, a dotted quarter and a half
note behind the input, at a tempo a host may change.

## What you would naturally write

```cpp
struct tap {
    delay line;        // with a line of its own
    float time, gain, pan;
};

class pattern {
public:
    void set_tempo(double bpm);           // each tap's time ramps to its new beat
    void set_pan(std::size_t t, float p); // left = 1 - p, right = p, ramped
    void run(const float* in, float* out, std::size_t frames);
private:
    std::array<tap, 4> m_taps;
};
```

Four echoes are four delays, and every change a straight ramp.

## What it costs on the target

- **Every delay writes the same input into a line of its own.** For a longest time of
  9,600 frames, eight Hermite `delay_line` are eight lines of 9,603 values. One line
  that eight taps read is 9,666 values.
- **A time ramped in a straight line holds one wrong pitch.** While its time moves, a
  tap plays the line faster or slower than it was written. The notebook ramps a time
  from 1,000 frames to 1,500 over 4,800: the tap plays at 0.8958 of its pitch for the
  whole of the ramp.
- **Two gains ramped in a straight line are not a pan.** A pan keeps the sum of the two
  channels' powers. Halfway from the left to the right both gains are a half, and the
  power is half: the notebook measures 3.01 dB down at the middle of the move, and
  0.69 dB from the centre to a side.

## What catenae does instead

### The taps are channels

```cpp
{{#include ../../examples/multitap_pattern.h:types}}
```

`multitap<S, Ch, Taps, Read, Chunk>` writes its input into one line and reads it at
`Taps` times. It sums nothing. A frame out is the frame each tap reads, tap by tap:
channel t × Ch + c of the output is tap t's channel c. Here one channel goes in and four come out. The read is Hermite's unless the type says otherwise.

`mix<float, 4, 2>` is a matrix of two rows of four coefficients, and a tap's level and
place are its column.

### The pattern is a design

```cpp
{{#include ../../examples/multitap_pattern.h:pattern}}
```

```cpp
{{#include ../../examples/multitap_pattern.h:design}}
```

A spec holds each tap's time, as whole frames and a fraction, the longest
time the line is bound for, and the length of a glide. The host's rate and tempo turn
beats into frames. `from_spec()` returns the design or a status: it refuses a fraction
outside [0, 1), a time past the longest, and a Hermite tap at less than 1 frame. A
truncated or linear tap may read at 0 frames, since every frame is in the line before
a tap reads it.

The design holds the spec and the glide's words, and it is held by value. That
bounds the taps: at most 62 in `float`, 30 in `double` and 61 in fixed point, by the design's limit of
512 bytes.

```cpp
{{#include ../../examples/multitap_pattern.h:pan}}
```

Tap t goes to the left at g cos θ and to the right at g sin θ. Their squares sum to g² wherever the tap is: the equal-power path. The cosine and
sine are the host's, taken between calls.

```cpp
{{#include ../../examples/multitap_pattern.h:make}}
```

### One line, and the caller's

```cpp
{{#include ../../examples/multitap_pattern.cpp:memory}}
```

The line is a backing, bound at the chain's reset as [the slapback's](slapback.md) was.
In `float` and `double` a Hermite multitap writes a chunk of frames, 64 unless its type
says otherwise, and then reads them tap by tap; fixed point reads frame by frame.
Either way the line is 63 frames longer than a `delay_line`'s: two seconds, 63 frames and Hermite's 3 are 96,066 values.

The taps cost memory elsewhere. The joint between the multitap and `mix` is the
chain's workspace, a chunk of every tap's channels, and `mix` holds three matrices in
its state to ramp between. With eight taps of one channel and `mix<float, 8, 2>`, the
workspace is 2,308 bytes, the mix's state 196 and its design 68. The multitap's own
state for eight Hermite taps is 472 bytes.

The joint costs time too. After those eight taps, the `mix` to two channels adds 35.1
to 38.1 instructions a frame on a Cortex-M with `float` in hardware, where a sum inside
the stage would add 45.0 to 67.5. On Hexagon it adds 55.8 packets, against 13.0 to
16.1. The counts are
[the design's](https://github.com/tap/catenae/blob/main/docs/design/taps.md), section
4.8, on its sketch in the ratchet's build.

### A tap at rest is a delay line's read

At rest, each tap is `delay_line`'s read at its time, bit for bit. The notebook sends an impulse through four taps 1,000 frames
apart, and each tap gives it back whole on its frame. Spaced 1,000.5 frames, the first
and third taps fall between two frames, and Hermite's cubic spreads the impulse over
four with the weights -1/16, 9/16, 9/16 and -1/16. The centre of that response is
still the tap's time.

The example's pattern, at 48 kHz and 120 beats a minute, puts its taps at 18,000,
24,000, 36,000 and 48,000 frames. The third, halfway to the left, arrives at 0.3234 and 0.1339.

### A new tempo is a glide

```cpp
{{#include ../../examples/multitap_pattern.cpp:callback}}
```

A new tempo is a new design, set between calls. A tap whose time in it is new glides
there by [the feedback delay's glide](tape_echo.md): a critically damped step from
where its read point is, at the speed it has. A tap whose time did not change is not
touched. At 90 beats a minute the example's taps come to
rest at 24,000, 32,000, 48,000 and 64,000 frames.

A gliding tap's pitch bends, each by its own jump. The notebook
moves four taps from a spacing of 1,000 frames to 1,500 with a glide of 4,800, so tap
t jumps by 500 (t + 1) frames. Every tap is within 1 % of its new time 4,801 frames
after the change. A tap's largest change in a frame is 2.4421 times its jump over the
glide, and its playing speed is 1 less that:

| The tap | its jump, frames | its lowest playing speed |
|---|--:|--:|
| 0 | 500 | 0.7456 |
| 1 | 1,000 | 0.4912 |
| 2 | 1,500 | 0.2368 |
| 3 | 2,000 | -0.0175 |

![Over 10,000 frames after a change of time, a linear ramp of the time from 1,000 to 1,500 frames over 4,800 frames plays at 0.90 of the pitch throughout, stepping down at its start and back at its end; tap 0's glide over the same change falls smoothly to 0.75 near frame 720 and returns smoothly to 1; tap 3's glide, four times the jump, falls below 0, reading backward for a while, and returns to 1.](figures/multitap/glide.svg)

Tap 0 makes the straight ramp's move. The ramp steps in and out of 0.8958. The glide has no step and a deeper bend, to 0.7456.

Tap 3 goes below 0. A tap that lengthens its time by more than the glide divided by
2.44 moves its read point away faster than the line is written, and for a while reads
backward.

### A pan is the host's, in steps

`mix` ramps coefficients, not a pan: each moves to a new matrix in a straight line.
One ramp of 960 frames from the left to the right dips 3.01 dB at its middle.

The host walks the path itself. Every callback of 64 frames it sets a new matrix
further along the equal-power path, ramped over those 64 frames, as the
example's `set_pan` does. Each short ramp is a chord of the path.

![Over a pan of 960 frames from the left to the right, one ramp of the mix's coefficients dips to 3.01 dB down at its middle; a new matrix on the equal-power path every 256 frames dips by at most 0.19 dB in each of four arcs, and every 64 frames by 0.012 dB, a line at 0 dB at this scale.](figures/multitap/pan.svg)

A new matrix every 64 frames holds the dip to 0.012 dB, and every 256 to 0.192 dB.

### What it costs

The ratchet runs eight taps of a mono line, 64,000 frames in buffers of 64. On the
Cortex-M33, in instructions a frame for all eight taps:

| The read | every tap at rest | every tap gliding |
|---|--:|--:|
| truncated | 100.0 | 864.4 |
| linear | 187.8 | 990.1 |
| Hermite | 218.8 | 1,155.8 |

Hermite's taps given new times before every buffer cost 1,217.2. Each gliding tap makes new weights every frame, and a glide lasts longer
than its name: a tap is within 1 % after `glide_frames`, and costs as gliding
for 3.6 to 3.9 times that.

On the Cortex-M4, `float` in software, the same frames cost 234.7 to
13,773.1 instructions. On Hexagon they cost 18.3 to 428.6 packets. Making a design
of eight Hermite taps is at most 301 instructions on the M33.

The size probe holds four stereo Hermite taps. On the M33 its state is 256 bytes, a
call takes 216 bytes of stack, and its code is 1,704 bytes for the call, 572 for the
reset and 1,436 for the design. The numbers are from
[bench run 50843385032](https://github.com/tap/catenae/actions/runs/50843385032),
recorded in `bench/README.md`.

### What was given up

**A long move over a short glide reads backward.** A host that
does not want it keeps its glide at 2.44 times its longest lengthening move or more.

**A moving read folds.** A read moving at speed s folds what the line holds above
0.5/s cycles a frame. No filter stands before the read.

**A new glide length in the middle of a tap's own glide can pin the tap.** Its speed
is carried into the long one, and the point can run past
the line's end. The tap then reads at its least time, the input itself, until the
point returns.

**Every tap is read every frame.** A design has no count of taps in use. A tap not
wanted is silenced in the mix, and still costs its read.

**The latency is a nominal 0, and not exact.** Each tap is late by its own time.

**Fixed point glides near `double`.** In q15, q31 and Q4.27 a tap's fraction is a
`std::uint32_t` counting 2^-32 frames, and a read is rounded once and saturates. From
rest, a gliding tap's point stays within 2e-6 frames, plus 2^-33 of `glide_frames` and 2^-32
of its jump, of `double`'s.

The card is on the page of [`multitap.h`](api/multitap_8h.html), the mix's on
[`mix.h`](api/mix_8h.html), and the words are in the [glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/multitap.ipynb) measures this page's numbers on the shipping code.
