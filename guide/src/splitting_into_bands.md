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

Filters split the input, the dry signal is the input, and new crossovers are new
coefficients.

## What it costs on the target

The example's program does what the class does: half the input added to the bus's
output, and a jump to new crossovers.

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
  input's level and not its phase: at 236 Hz and 4,226 Hz it is half a turn away, the
  input inverted, and half the input beside half the bus is 72.4 and 77.2 dB down.

  ![Half the input beside the bus cancels beside each crossover; half inside each band is flat.](figures/three_bands/dry.svg)

- **New coefficients over old memory click.** A full-scale sine of 1 kHz changes by at
  most 0.1308 from one frame to the next (0.1306 in the example, sampled elsewhere in
  the period). The notebook moves the crossovers to 1,500 Hz and 8 kHz at each of 48
  places in the period: by a step the largest change is 0.2345 to 0.3848, and the
  example's jump, 0.2722, lies between.

  ![A 1 kHz sine as the crossovers move: a step leaps, a ramp of 480 frames goes on as a sine.](figures/three_bands/move.svg)

- **A step down from high up is loud.** A crossover's sections each remember two values
  a channel, larger the nearer its frequency is to Nyquist. A step from there leaves a
  low crossover holding far more than it would have gathered itself. Stepped from 20 kHz
  to 4 kHz under the input within full scale that is worst for the step, the notebook's
  upper crossover makes 10.32 full scales in its first frame.

## What catenae does instead

### The bands are channels

```cpp
{{#include ../../examples/three_bands.h:bands}}
```

`crossover<S, Ch, Bands, Order, Redesign>` reads `Ch` channels and writes `Bands` times
as many, the bands side by side from the lowest up: band b's channel c is the output's
channel b × Ch + c. `with_dry()` is shown below, and `three_bands_ramped` is the table
the design starts from.

Each crossover is a Linkwitz-Riley pair, a low-pass and a high-pass, of order 4 unless
the type says 8. Both bands are 6.02 dB down where they meet. An octave above 250 Hz the
lowest band is 24.6 dB down, and 48.2 at order 8. The two sides of a pair are in phase.
The bus is split at 250 Hz and then its upper side at 4 kHz, and the lowest band passes
an all-pass at 4 kHz, a filter that changes phase and not level, so that all three have
turned alike. So the bands add as numbers, and their plain sum, `band_sum`, is the input
through one all-pass. In `float` the example's is within 0.001 dB of flat from 20 Hz to
20 kHz at either order.

![Three bands, each 6 dB down where it meets the next, their sum flat, the bus rising without a dip.](figures/three_bands/bands.svg)

With a gain in each band the sum stays between the gains: the example's bus never falls
as the frequency rises.

### A stage in each band

`multiband_of(crossover, stages...)` makes a chain of three stages: the crossover,
`each_band<Stages...>`, and `band_sum`.

`each_band` runs its first stage on the first band's channels, its second on the next.
It works a chunk at a time and in it a band at a time, through one buffer that the bands
take in turn, which does not grow with the count of bands. Its workspace holds that and
each band's own.

It aligns the bands by their types, as [`parallel`](rate_and_latency.md) aligns its
arms: a band ahead of the latest waits for the difference. So the bands run at one
ratio, each with a latency that is exact and a whole count of frames. A key or a control
in a band does not compile. Nor does a band without such a latency, a designed recursive
filter among them: `multiband_of<align::by_caller>(...)` holds no band back, and the
caller places a `delay`.

The maker holds each band to the crossover's channels, format and layout: a chain's
joint compares two counts of channels, and would pass bands of 1, 2 and 3 channels for
three stereo ones.

### Finding a band again

```cpp
{{#include ../../examples/three_bands.h:host}}
```

The crossover is the chain's own stage, found in one hop. A band is two hops away: a
chain's lookup ends at the holder of bands, its stage 1, where the band's name finds it.
A band is itself a chain: its level is its stage 1's second arm, and its dry share its
last mix.

`from_spec()` takes the crossovers in cycles per sample, ascending, each at most 0.49,
and returns a design or a status. Here one thread does both. A control thread that moves
the crossovers calls `from_spec()` itself and posts the design through a mailbox
([Threads and clocks](threads_and_clocks.md)); the audio thread sets it between calls.

### The dry signal goes inside

```cpp
{{#include ../../examples/three_bands.h:band}}
```

The first mix writes the band twice. `parallel` runs a gain of 1 over the first pair and
the band's stage over the second, at one latency. The last mix is d of the one and 1 − d
of the other. So the dry signal has passed the same crossovers as the wet, in phase with
it.

`levels()` reads the bus's response, its second argument the share of the input added
outside the bus.

```cpp
{{#include ../../examples/three_bands.cpp:dry}}
```

Half dry at unity, the response is within 0.001 dB of flat. A band at a level of g with
a dry share of d is the band at d + (1 − d) g: a half, a half and two, half dry, are
0.75, 0.75 and 1.5, and the example reads -2.50, -2.47 and +3.52 dB; at 1 kHz the bands
beside it add 0.03 dB.

A dry signal may also be the bands' plain sum, and never the input.

### Moving the crossovers

`largest_step()` runs that many callbacks of the sine.

```cpp
{{#include ../../examples/three_bands.cpp:move}}
```

The crossover's last template argument says how it takes a new design.
`redesign::ramps`, the default, moves each crossover's coefficient linearly to its new
value over the frames the design holds, with no call of the maths library. A length of 0
is a jump.

The largest change under the notebook's sine:

| The move | at its gentlest place | at its worst |
|---|--:|--:|
| a step | 0.2345 | 0.3848 |
| over 64 frames | 0.1471 | 0.1576 |
| over 480 frames | 0.1353 | 0.1355 |
| over 4,800 frames | 0.1313 | 0.1313 |

The move from 20 kHz, 10.32 full scales by a step, comes to 5.00 over 64 frames and 4.78
over 480, each under its own worst input. At rest at the new frequencies the most any
input makes is 4.72. For loudness the card gives the lengths: with more than two bands,
480 frames from any crossover above 10 kHz at 48 kHz, and 64 from lower. Against the
click, the table shows what longer buys.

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

The design starts from a table in ROM, so `example::three_bands` is a constant. `s_bus`
is its copy in RAM, which the host changes.

### What it costs

The ratchet runs four stereo bands of order 4 in buffers of 64. On the Cortex-M33 a
frame costs 253.2 instructions in the static form, 253.7 in the moving form at rest and
362.3 while it ramps. The band sum behind the static form makes it 273.2. Over a
crossover of five bands, the holder, five gains and the sum add 138.8 instructions a
frame. The designer's largest of twelve designs, of two to five bands, is 45,256
instructions; more bands cost more.

The size probe holds a static multiband of three stereo bands with a gain in each. On
the M33 its configuration is 72 bytes, its state 176 and its workspace 2,572. A call is
1,316 bytes of code and takes 108 bytes of stack. The example's bus, with its moving
crossover and its mixes, is larger. The crossover's numbers are [bench run
52453364036](https://github.com/tap/catenae/actions/runs/52453364036)'s and the holder's
[bench run 52512098913](https://github.com/tap/catenae/actions/runs/52512098913)'s
(`bench/README.md`).

### What was given up

**The sum is not the input.** It arrives later at some frequencies than at others. At
order 4 the example's is 1.91 ms late, about 92 frames, at the lowest and at most 2.28
ms, near 160 Hz; at order 8, 3.53 ms and at most 5.18 ms, near 222 Hz. The latency is
not exact, so `parallel` will not line the bus up with another path by its type.

![The bands at order 8 fall twice as steeply as at order 4, and the sum's delay is longer.](figures/three_bands/orders.svg)

**Peaks rise.** An all-pass moves a waveform's parts apart in time: hence the example's
4.72 full scales at rest. A converter that follows needs the headroom.

**A ramp is not always the gentler.** It passes every frequency between the old
crossover and the new. Two bands of order 8 swept from 8 kHz to 200 Hz past a 1 kHz
sine: the sum comes to 2.25 full scales after a step and 2.61 over 480 frames. At order
4 the ramp is the gentler (CAT-CROSSOVER-038).

**No bound is claimed of a move.** The figures in `requirements/crossover.sdoc` are the
most a search met. With more bands a step is louder: at ten of order 4, from the highest
crossover, 594.8 full scales (CAT-CROSSOVER-037).

**One count of frames serves every crossover.** Moving one starts the others' ramps
again.

**`float` and `double` alone.** Orders 4 and 8, and 2 to 16 bands, in a design of at
most 512 bytes.

The cards are on the pages of [`crossover.h`](api/crossover_8h.html),
[`each_band.h`](api/each__band_8h.html) and [`multiband.h`](api/multiband_8h.html), the
words in the [glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/three_bands.ipynb) measures this page's numbers.
