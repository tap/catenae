<!-- Copyright 2026 Timothy Place -->

# Splitting into bands

A multiband effect treats the low, the middle and the high of a signal apart: a level
for each, or a compressor for each. Then it adds them up again. This page takes a stereo bus at 48 kHz in three bands that cross at 250 Hz and
4 kHz, with a level in each band, a dry signal a host may blend in, and crossovers a
host may move.

## What you would naturally write

```cpp
class three_band {
public:
    void set_crossovers(float lower_hz, float upper_hz); // new coefficients, used from the next buffer
    void set_dry(float dry);                             // 0, none, to 1, all
    void run(const float* in, float* out, std::size_t frames) {
        split(in, m_low, m_mid, m_high, frames); // low-passes and high-passes
        m_a.run(m_low, frames);
        m_b.run(m_mid, frames);
        m_c.run(m_high, frames);
        for (std::size_t i = 0; i < 2 * frames; ++i) {
            out[i] = m_dry * in[i] + (1.0f - m_dry) * (m_low[i] + m_mid[i] + m_high[i]);
        }
    }
};
```

Filters split the input, and the dry signal is the input itself. A new pair of
crossovers is a new set of coefficients.

## What it costs on the target

The example is that bus built from catenae's stages, and it can be asked to do both
things the class does: take half its input beside its output, and jump to new
crossovers.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_three_bands
build/examples/catenae_example_three_bands
```

```text
three bands at half, one and twice their level:
  -6.0188 dB at 30 Hz, +0.0140 dB at 1000 Hz, +6.0181 dB at 16000 Hz
every band at unity:
  +0.0000 dB at 30 Hz, +0.0000 dB at 236 Hz, +0.0000 dB at 1000 Hz, +0.0000 dB at 4226 Hz, +0.0000 dB at 16000 Hz
half the input beside the bus:
  -0.1428 dB at 30 Hz, -72.3614 dB at 236 Hz, -0.0002 dB at 1000 Hz, -77.2327 dB at 4226 Hz, -0.2397 dB at 16000 Hz
half of it inside each band:
  +0.0000 dB at 30 Hz, +0.0000 dB at 236 Hz, +0.0000 dB at 1000 Hz, +0.0000 dB at 4226 Hz, +0.0000 dB at 16000 Hz
half inside, the bands at a half, a half and two:
  -2.4988 dB at 30 Hz, -2.4680 dB at 1000 Hz, +3.5193 dB at 16000 Hz
a 1 kHz sine's largest step from a frame to the next: 0.1306 at rest, 0.1355 as the crossovers
  ramp from 250 Hz and 4 kHz to 1.5 and 8, 0.2722 as they jump there
CATENAE_EXAMPLE_DONE ok=1
```

- **The input beside the bands cancels.** With every band at unity the sum has the
  input's level at every frequency and not its phase. Half the input beside half the
  bus is 72.4 dB down at 236 Hz and 77.2 dB down at 4,226 Hz: a notch beside each
  crossover.

  ![Half the input beside the bus cancels at 236 Hz and 4,226 Hz at order 4, and at four frequencies at order 8; half of it inside each band is a flat line at 0 dB.](figures/three_bands/dry.svg)

- **New coefficients over old memory click.** A full-scale sine of 1 kHz changes by at
  most 0.1308 from one frame to the next. The notebook moves the crossovers to 1,500 Hz
  and 8 kHz at each of 48 places in the sine's period: by a step the largest change is
  0.2345 where the move falls most gently and 0.3848 where it falls worst.

  ![A 1 kHz sine through the summed bands as the crossovers move: by a step it leaps at the move and settles over about a period; by a ramp of 480 frames it goes on as a sine.](figures/three_bands/move.svg)

- **A step down from high up is loud.** Towards the top of its range, what a section
  remembers grows with its crossover's frequency, so a step from there to a low
  crossover hands the new one far more than it would have gathered itself. The notebook
  steps the upper crossover from 20 kHz to 4 kHz under the input within full scale that
  is worst for it. The first frame after the step comes to 10.32 full scales.

## What catenae does instead

### The bands are channels

```cpp
{{#include ../../examples/three_bands.h:bands}}
```

`crossover<S, Ch, Bands, Order, Redesign>` reads `Ch` channels and writes `Bands`
times as many, the bands side by side from the lowest up: band b's channel c is the
output's channel b × Ch + c. Here two channels go in and six come out. It sums
nothing.

Each crossover is a Linkwitz-Riley pair, of order 4 unless the type says 8. Both bands
are 6.02 dB down where they meet. An octave above 250 Hz the lowest band is 24.6 dB
down at order 4 and 48.2 dB down at order 8. The two bands at a crossover are in
phase, and the crossover keeps them so across all three: each side of a split passes
through the all-pass of the crossover the other side goes on to. So the bands add as
numbers, and their plain sum, `band_sum`, is the input through one all-pass. In
`float` it is within 0.001 dB of flat from 20 Hz to 20 kHz at either order.

![Three bands crossing at 250 Hz and 4 kHz, each 6 dB down where it meets the next, their sum a flat line at 0 dB, and the bus rising from -6 dB to +6 dB without a dip.](figures/three_bands/bands.svg)

With a gain in each band the sum stays between the gains. The example's bus is at
-6.02, +0.01 and +6.02 dB at 30 Hz, 1 kHz and 16 kHz, and from any frequency to a
higher one it never falls.

### A stage in each band

`multiband_of(crossover, stages...)` makes a chain of three stages: the crossover,
`each_band<Stages...>`, and `band_sum`. Its calls, its
memory, its latency and its tails are a chain's.

`each_band` runs its first stage on the first band's channels, its second on the next,
each as it would run alone. It works a chunk at a time and in it a band at a time,
through one buffer that the bands take in turn, so its workspace does not grow with
the count of bands.

It aligns the bands by their types, as [`parallel`](rate_and_latency.md) aligns its
arms: a band ahead of the latest waits for the difference. So a band's stage gives one
frame out for each in and has a latency that is exact and a whole count of frames. A
key or a control in a band does not compile. Nor does a band whose latency is not
exact, a designed recursive filter among them: `multiband_of<align::by_caller>(...)`
makes the same chain and holds no band back, and the caller places a `delay` by hand.

A chain's joint compares two counts of channels. The maker holds each band to the
crossover's channels, format and layout, and prints one message for the first thing
wrong.

### Finding a band again

```cpp
{{#include ../../examples/three_bands.h:host}}
```

The crossover is the chain's own
stage, found in one hop. A band is two hops away: a chain's lookup ends at the holder
of bands, the chain's stage 1, and the holder finds the band by its name.

`from_spec()` takes the crossovers in cycles per sample, ascending, each at most 0.49,
and returns a design or a status. The host makes the design between calls, off the
audio path.

### The dry signal goes inside

```cpp
{{#include ../../examples/three_bands.h:band}}
```

The dry signal is taken inside each band, after the crossover. There it has been
through the same crossovers as the wet, so the two are in phase.

```cpp
{{#include ../../examples/three_bands.cpp:dry}}
```

With every band at unity and half dry, the response is within 0.001 dB of flat. A
band at a level of g with a dry share of d is the band at d + (1 − d) g: levels of a
half, a half and two, half dry, are 0.75, 0.75 and 1.5, and the example reads -2.50,
-2.47 and +3.52 dB.

The plain sum of the bands, taken before anything is done to them, has their phase
too: a dry signal may be that. It is never the input.

### Moving the crossovers

```cpp
{{#include ../../examples/three_bands.cpp:move}}
```

The crossover's last template argument says how it takes a new design.
`redesign::ramps`, the default, moves each crossover's coefficient linearly to its new
value over the frames the design holds, and derives the section's other words from it
every frame. Nothing on the audio path calls the maths library. A length of 0 is a
jump.

Under the notebook's sine, whose own largest change is 0.1308:

| The move | its largest change, gentlest place | worst place |
|---|--:|--:|
| a step | 0.2345 | 0.3848 |
| a ramp of 64 frames | 0.1471 | 0.1576 |
| a ramp of 480 frames | 0.1353 | 0.1355 |
| a ramp of 4,800 frames | 0.1313 | 0.1313 |

The move from 20 kHz to 4 kHz, which came to 10.32 full scales by a step, comes to
5.00 over 64 frames and 4.78 over 480. The crossover at rest at the new frequencies
can make 4.72 of that input. The card gives the lengths: with more than two bands, 480
frames from any crossover above 10 kHz at 48 kHz, and 64 from lower.

At rest the moving form is the static form, `redesign::steps`, bit for bit. The static
form compares nothing in a call and rests at zero. A bus whose crossovers never move
names it.

### Static memory

```cpp
{{#include ../../examples/three_bands.cpp:memory}}
```

```cpp
{{#include ../../examples/three_bands.cpp:callback}}
```

The crossover's design starts from a table in ROM, so the bus is a constant.

### What it costs

The ratchet runs four stereo bands of order 4, 64,000 frames in buffers of 64. On the
Cortex-M33 a frame costs 253.2 instructions in the static form, 253.7 in the moving
form at rest and 362.3 while it ramps. The band sum behind the static form makes it
273.2. Over a crossover of five bands, the holder, five gains and the sum add 138.8
instructions a frame. The designer's worst call is 45,256 instructions.

The size probe holds a static multiband of three stereo bands with a gain in each. On
the M33 its configuration is 72 bytes, its state 176 and its workspace 2,572. A call
is 1,316 bytes of code and takes 108 bytes of stack. The crossover's numbers are from
[bench run 52453364036](https://github.com/tap/catenae/actions/runs/52453364036) and
the holder's from
[bench run 52512098913](https://github.com/tap/catenae/actions/runs/52512098913),
recorded in `bench/README.md`.

### What was given up

**The sum is not the input.** It has the input's level at each frequency and arrives
later at some than at others. At order 4 the example's sum is 1.91 ms late at the
lowest frequencies and at most 2.28 ms, near 160 Hz. At order 8 it is 3.53 ms and at
most 5.18 ms, near 222 Hz. The latency is not exact.

![At order 8 the bands fall twice as steeply past each crossover as at order 4; the sum's delay is at most 2.3 ms at order 4 and 5.2 ms at order 8, each near the lower crossover.](figures/three_bands/orders.svg)

**Peaks rise.** An all-pass moves a waveform's parts apart in time. The example's
crossover at rest can make 4.72 full scales of an input within full scale. Nothing
clips in `float`. A converter that follows needs the headroom.

**A ramp is not always the gentler.** A ramp passes every frequency between the old
crossover and the new. Two bands of order 8 swept from 8 kHz to 200 Hz past a 1 kHz
sine come to 2.25 by a step and 2.61 over 480 frames (CAT-CROSSOVER-038).

**No bound is claimed of a move.** The card's figures are the most a search met. With
more bands a step is louder (CAT-CROSSOVER-037).

**One count of frames serves every crossover.** Moving one starts the others' ramps
again.

**`float` and `double` alone.** Orders 4 and 8, and 2 to 16 bands, in a design of at
most 512 bytes.

The cards are on the pages of [`crossover.h`](api/crossover_8h.html),
[`each_band.h`](api/each__band_8h.html) and [`multiband.h`](api/multiband_8h.html),
and the words are in the [glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/three_bands.ipynb) measures this page's numbers on the shipping code.
