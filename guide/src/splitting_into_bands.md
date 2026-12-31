<!-- Copyright 2026 Timothy Place -->

# Splitting into bands

A multiband effect treats the low, the middle and the high of a signal apart: a level
or a compressor for each. Then it adds them again. This page takes a stereo bus at
48 kHz in three bands that cross at 250 Hz and 4 kHz, with a level in each band, a dry
signal a host may blend in, and crossovers a host may move.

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

private:
    void split(const float* in, float* low, float* mid, float* high, std::size_t frames);
    band_stage m_a, m_b, m_c; // the stage in each band: a gain, a compressor
    float      m_low[2 * max_frames], m_mid[2 * max_frames], m_high[2 * max_frames];
    float      m_dry = 0.0f;
};
```

## What it costs on the target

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
in fixed point, at half, one and twice their level:
  -6.0188 dB at 30 Hz, +0.0140 dB at 1000 Hz, +6.0181 dB at 16000 Hz
in fixed point, half a second of noise: checksum 8114258c1eaa1115, every target's
  the last word that is not 0 comes 763 frames into the silence, of an exact tail of 1899
in fixed point, every band at unity:
  -0.0000 dB at 30 Hz, -0.0000 dB at 236 Hz, +0.0000 dB at 1000 Hz, +0.0000 dB at 4226 Hz, +0.0000 dB at 16000 Hz
CATENAE_EXAMPLE_DONE ok=1
```

- **The input beside the bands cancels.** With every band at unity the sum has the
  input's level and not its phase: at 236 Hz and 4,226 Hz it is half a turn away, and
  half the input beside half the bus is 72.4 and 77.2 dB down.

  ![Half the input beside the bus cancels beside each crossover; half inside each band is flat.](figures/three_bands/dry.svg)

- **New coefficients over old memory click.** A full-scale sine of 1 kHz changes by at
  most 0.1308 a frame. The notebook moves the crossovers to 1,500 Hz and 8 kHz at each
  of 48 places in the period: by a step the largest change is 0.2345 to 0.3848.

  ![A 1 kHz sine as the crossovers move: a step leaps, a ramp of 480 frames goes on as a sine.](figures/three_bands/move.svg)

- **A step down from high up is loud.** A crossover's sections remember values larger
  the nearer its frequency is to Nyquist. The notebook steps the upper crossover from
  20 kHz to 4 kHz under the input within full scale that is worst for it: the sum's
  first frame comes to 10.32 full scales.

## What catenae does instead

### The bands are channels

```cpp
{{#include ../../examples/three_bands.h:bands}}
```

`crossover<S, Ch, Bands, Order, Redesign>` reads `Ch` channels and writes `Bands` times
as many, the bands side by side from the lowest up: band b's channel c is the output's
channel b × Ch + c. `with_dry()` is shown below, and `three_bands_ramped` is the table
the design starts from.

Each crossover is a pair, a low-pass and a high-pass, of an order from 1 to 16, 6 dB an
octave each: 4 unless the type says another. At an even order it is a Linkwitz-Riley
pair: both bands are 6.02 dB down where they meet, and the two sides are in phase. The
bus is split at 250 Hz and then its upper side at 4 kHz, and the lowest band passes an
all-pass at 4 kHz, a filter that changes phase and not level, so that all three have
turned alike. So the bands add as numbers, and their plain sum, `band_sum`, is the input
through one all-pass. In `float` the example's is within 0.001 dB of flat from 20 Hz to
20 kHz at each order below.

![Three bands, each 6 dB down where it meets the next, their sum flat, the bus rising without a dip.](figures/three_bands/bands.svg)

### Choosing an order

| Order | Lowest band at 500 Hz, dB | Sum's longest delay, ms | Instructions a frame |
|--:|--:|--:|--:|
| 2 | -14.0 | 1.35 | 127.8 |
| 3 | -18.1 | 2.82 | 222.6 |
| 4 | -24.6 | 2.28 | 253.2 |
| 8 | -48.2 | 5.18 | 659.4 |
| 16 | -96.5 | 12.25 | 1,477.7 |

Levels and delays are the example's. The costs are four stereo bands' in the static
form on the Cortex-M33.

An even order is the usual choice. Its bands are in phase, so with a gain on each the
sum's level stays between the least gain and the largest (CAT-CROSSOVER-009).

At orders 2, 6, 10 and 14 the band above a crossover is written inverted, which makes
the sum flat (CAT-CROSSOVER-057). A host that sends the bands to separate outputs must
not invert it again: at order 2, the example's middle band turned back leaves the sum
48.6 dB down at each crossover.

![The bands fall more steeply from order 2 to 4, 8 and 16, and the sum's delay grows.](figures/three_bands/orders.svg)

An odd order is a Butterworth pair: 3.01 dB down where its bands meet, a quarter turn
apart. It is for two bands. Three of order 3 an octave apart, at gains of 0 or 12 dB,
sum from -1.26 to +12.43 dB (CAT-CROSSOVER-062). At order 1 the sum is the input, in
value.

### A stage in each band

`multiband_of(crossover, stages...)` makes a chain of three stages: the crossover,
`each_band<Stages...>`, and `band_sum`.

`each_band` runs its first stage on the first band's channels, its second on the next.

It aligns the bands by their types, as [`parallel`](rate_and_latency.md) aligns its
arms: a band ahead of the latest waits for the difference. So each band's latency is
exact and a whole count of frames. A key or a control in a band does not compile, nor
does a band without such a latency, a designed recursive filter among them:
`multiband_of<align::by_caller>(...)` holds no band back, and the caller places a
`delay`.

### Finding a band again

```cpp
{{#include ../../examples/three_bands.h:host}}
```

The crossover is the chain's own stage, found in one hop. A band is two hops away: a
chain's lookup ends at the holder of bands, its stage 1, where the band's name finds it.

`from_spec()` takes the crossovers in cycles per sample, ascending, each at most 0.49,
and returns a design or a status. A control thread would call it and post the design
through a [mailbox](threads_and_clocks.md).

### The dry signal goes inside

```cpp
{{#include ../../examples/three_bands.h:band}}
```

The first mix writes the band twice. `parallel` runs a gain of 1 over the first pair and
the band's stage over the second, at one latency. The last mix is d of the one and 1 − d
of the other. So the dry signal has passed the same crossovers as the wet, in phase with
it.

`levels()`'s second argument is the share of the input added outside the bus.

```cpp
{{#include ../../examples/three_bands.cpp:dry}}
```

Half dry at unity, the response is within 0.001 dB of flat. A band at a level of g with
a dry share of d is the band at d + (1 − d) g.

### Moving the crossovers

```cpp
{{#include ../../examples/three_bands.cpp:move}}
```

The crossover's last template argument says how it takes a new design.
`redesign::ramps`, the default, moves each crossover's coefficient linearly to its new
value over the frames the design holds, with no call of the maths library.

The largest change under the notebook's sine:

| The move | at its gentlest place | at its worst |
|---|--:|--:|
| a step | 0.2345 | 0.3848 |
| over 64 frames | 0.1471 | 0.1576 |
| over 480 frames | 0.1353 | 0.1355 |

The move from 20 kHz, 10.32 full scales by a step, comes to 5.00 over 64 frames and 4.78
over 480, each under its own worst input. At rest at the new frequencies the most any
input makes is 4.72. For loudness the card gives the lengths: with more than two bands,
480 frames from any crossover above 10 kHz at 48 kHz, and 64 from lower.

At rest the moving form is the static form, `redesign::steps`, bit for bit with
contraction off. The static form does not look for a new design in a call, and rests at
zero. A bus whose crossovers never move writes it: `crossover<float, 2, 3, 4,
redesign::steps>`.

### Static memory

```cpp
{{#include ../../examples/three_bands.cpp:memory}}
```

```cpp
{{#include ../../examples/three_bands.cpp:callback}}
```

`example::three_bands` is a constant, its design a table in ROM; `s_bus` is its copy in
RAM, which the host changes.

### In fixed point

```cpp
{{#include ../../examples/three_bands.h:fixed}}
```

The bus with no dry signal runs in Q4.27, which reaches 16 full scales, at orders 4, 8,
12 and 16. In q15 or q31 a crossover does not compile, since bands within full scale sum
past it: a q31 chain converts before the crossover and back after the sum. The convert
is stage 0, so the holder is stage 2.

```cpp
{{#include ../../examples/three_bands.cpp:fixed_memory}}
```

```cpp
{{#include ../../examples/three_bands.cpp:fixed_callback}}
```

A section's memory is 64-bit integers: a 20 Hz tone at -100 dBFS on a constant of 0.5
comes through `float`'s bands 3.04 dB low and Q4.27's within 0.005 dB.

![A quiet tone on a constant: whole in Q4.27, fading in float.](figures/three_bands/quiet.svg)

A move is ramped over 480 frames: a step from 23,520 Hz, the highest a designer
takes, can hold a band at 16 for 5 frames; the ramp, none.

Many bands of a high order can pass 16 at rest: some input within full scale holds a
band there from 12 bands of order 12 and from 9 of order 16 (CAT-CROSSOVER-064). Their
sum passes it sooner: from 10 bands of order 8, 7 of order 12 and 6 of order 16
(CAT-CROSSOVER-055).

### What it costs

At order 4 the table's bands cost 253.7 instructions a frame in the moving form at rest
and 362.3 while it ramps.

In Q4.27 the four bands cost 4,189.0 at rest, 16.5 times `float`'s, and 4,621.5
ramping; on the Cortex-M4 with no floating-point unit, 4,098.0 at rest, a third of
`float`'s.

The size probe holds a static multiband of three stereo bands with a gain in each. On
the M33 its configuration is 72 bytes, its state 176 and its workspace 2,572. A call is
1,316 bytes of code and 108 of stack. The numbers are bench runs
[52453364036](https://github.com/tap/catenae/actions/runs/52453364036)'s in `float`,
[52806836737](https://github.com/tap/catenae/actions/runs/52806836737)'s in Q4.27,
[52512098913](https://github.com/tap/catenae/actions/runs/52512098913)'s for the holder
and [52916046627](https://github.com/tap/catenae/actions/runs/52916046627)'s for the
table's other orders (`bench/README.md`).

### What was given up

**Above order 1 the sum is not the input.** It arrives later at some frequencies than
at others. At order 4 the example's is 1.91 ms late at the lowest and 2.28 ms near
160 Hz. The latency is not exact, so `parallel` will not line the bus up with another
path by its type.

**Peaks rise.** An all-pass moves a waveform's parts apart in time: hence the example's
4.72 full scales at rest. The convert back to q31 clips them: at unity, a full-scale
square wave of 100 Hz in 60.4 % of its frames.

**A ramp is not always the gentler.** Two bands of order 8 moved from 8 kHz to 200 Hz
past a 1 kHz sine sum to 2.25 full scales after a step and 2.61 over 480 frames
(CAT-CROSSOVER-038).

**No bound is claimed of a move.** The requirements' figures are the most a search met:
ten bands of order 4 stepped from 0.49 reach 594.8 full scales (CAT-CROSSOVER-037).

**`float`, `double` and Q4.27 alone.** 2 to 16 bands, in a design of at most 512
bytes: at order 16 that is 14 bands in `float` and 7 in `double`.

The cards are on the pages of [`crossover.h`](api/crossover_8h.html),
[`each_band.h`](api/each__band_8h.html) and [`multiband.h`](api/multiband_8h.html), the
words in the [glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/three_bands.ipynb) measures this page's numbers.
