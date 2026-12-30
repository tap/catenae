<!-- Copyright 2026 Timothy Place -->

# A real-time analyzer

A real-time analyzer shows a signal's level in each of a row of bands while the signal
passes: the bars beside a mixer's output, or the display a room is measured on with pink
noise. This page builds the usual one, 31 third-octave bands from 20 Hz to 20 kHz on a
stereo bus, and carries its levels to the thread that draws them.

## What you would naturally write

```cpp
class analyzer {
public:
    explicit analyzer(float rate) {
        for (int b = 0; b < 31; ++b) {
            m_band[b] = bandpass(nominal_hz[b], 4.3f, rate); // 20, 25, 31.5, 40, ... 20000
        }
    }
    void process(const float* in, std::size_t frames) { // the audio thread
        for (std::size_t i = 0; i < frames; ++i) {
            for (int b = 0; b < 31; ++b) {
                const float y = m_band[b].run(in[i]);
                m_level[b] += (y * y - m_level[b]) * m_step;
            }
        }
    }
    float level_db(int b) const { // the display's thread
        return 10.0f * std::log10(m_level[b]);
    }
    void set_slow(bool slow); // a new m_step

private:
    biquad m_band[31];
    float  m_level[31] = {};
    float  m_step;
};
```

A band-pass at each label, a running mean of each band's square, and a logarithm where
the display asks.

## What it costs on the target

- **One section a band is a wide hill.** A single band-pass falls slowly. The notebook
  plays a sine of 1 kHz at half of full scale: its own band reads -9.03 dB, and with
  one section a band the bands beside it read -16.1 and the next pair -21.6. With three
  sections they read -27.3 and -46.0. White noise reads 1.90 dB over the power
  between the 1 kHz band's edges with one section, and 0.20 with three.

  ![One tone on the analyzer: with one section a band its neighbours read 7 dB under it, with three 18; a tone on an edge reads alike in both bands.](figures/third_octaves/tones.svg)

- **The labels are not the centres.** 31.5 and 12,500 are names. A band's centre is
  1000 × 10^(n/10) Hz, and its edges are the geometric means with its neighbours, so
  that each band ends where the next begins. A band designed at its label does not.

- **The top band passes Nyquist.** The band at 20 kHz runs up to 22,387 Hz. A device
  that opens at 44.1 kHz has no such frequency. The class designs by a centre and a Q,
  so it makes a narrower band and says nothing; a design by edges takes a tangent that is
  negative there.

- **Thirty-one tangents at start-up.** The constructor calls the maths library for each
  band. On a core whose floating-point unit is single precision, an image that designs
  in `double` links software `double`
  ([What arithmetic costs](what_arithmetic_costs.md)).

- **A display that reads while the callback writes.** The levels are 31 values, and the
  reader sees some from one buffer and some from the next: a data race
  ([Threads and clocks](threads_and_clocks.md)). `set_slow()` from the display's thread
  is the same race the other way.

The example's program plays two tones and reads them:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_third_octaves
build/examples/catenae_example_third_octaves
```

```text
a second of two tones:
  left:  794 Hz -27.34 dB; 1000 Hz -9.03 dB; 1259 Hz -27.32 dB;
  right: 79 Hz -33.33 dB; 100 Hz -15.05 dB; 126 Hz -33.37 dB;
a quarter of a second of silence, F:
  left:  794 Hz -35.52 dB; 1000 Hz -17.64 dB; 1259 Hz -35.63 dB;
  right: 79 Hz -37.91 dB; 100 Hz -22.92 dB; 126 Hz -38.92 dB;
a quarter more, S:
  left:  794 Hz -36.63 dB; 1000 Hz -18.74 dB; 1259 Hz -36.74 dB;
  right: 79 Hz -39.01 dB; 100 Hz -24.03 dB;
a second of the two at 44.1 kHz:
  left:  794 Hz -27.34 dB; 1000 Hz -9.03 dB; 1259 Hz -27.31 dB;
  right: 79 Hz -33.37 dB; 100 Hz -15.08 dB; 126 Hz -33.36 dB;
at 32000 Hz: out of range: an argument outside the range the design supports
at 192000 Hz: out of range: an argument outside the range the design supports
CATENAE_EXAMPLE_DONE ok=1
```

## What catenae does instead

### A band meter in a tap

```cpp
{{#include ../../examples/third_octaves.h:analyzer}}
```

`band_meter<S, Ch, Bands, Sections>` is an analyzer, as the meters of
[Meters](meters.md) are: `tap{meter}` stands in a chain and passes its input bit for
bit. Inside, it runs the band-passes of a `filter_bank`, the stage that writes the bands
as channels, and writes none of them. For each band and channel it keeps a level, a mean
square, and every hop of frames, 480 unless the type says another, it takes a result.

The bands here are a table in ROM, `third_octaves_design`, which a table generator wrote
for 48 kHz. `from_table()` checks its words as it compiles, so `analyzer` is a constant
and its image runs no designer: the link-stage gate holds a band meter's audio path to
no function of the maths library
(`link_gate.FilterBankAudioPathLinksNoMathsLibrary`).

### The bands

`standard_bands<31>(20.0f, 20000.0f)` gives the list: the exact centres behind the two
labels and every one between, with the edges where two neighbours meet. Each band is a
Butterworth band-pass between its edges, of as many sections as the type says, a half of
a tone's power passing at each edge. The notebook holds every band of three sections to
that formula within 0.005 dB wherever it passes more than -60 dB.

![The 31 bands of three sections, each 3 dB down where it meets the next.](figures/third_octaves/bands.svg)

A tone of 1,122 Hz, the edge between two bands, reads -12.04 dB in both, 3 dB under its
level. White noise rises 1.00 dB a band, the mean from 50 Hz to 10 kHz, each being
wider by that much. Pink noise reads flat, within 0.013 dB over ten seconds made with an
exact spectrum. Near Nyquist the bands lean: a tone at the 16 kHz band's centre reads
-21.2 dB in the band above, 12 dB under its own, where one at 1 kHz reads 18 under.

Ten bands of one section fit in the design itself. These 93 sections do not: the design
views its table, and so does the tap and the chain that holds it.

### Reading a level

```cpp
{{#include ../../examples/third_octaves.cpp:memory}}
```

```cpp
{{#include ../../examples/third_octaves.cpp:callback}}
```

A result is an array of mean squares, band b's channel c at b × 2 + c. It is complete at
its hop's last frame and stands until the next. `results_ready()` counts them, so the
callback posts one when the count has moved. The mailbox takes the array by value: one
poster, one taker, neither waits, and the reader gets all 62 levels of one hop.

A mailbox carries only a value that owns what it refers to. The result does. The
analyzer views its table, and a mailbox of one does not compile.

```cpp
{{#include ../../examples/third_octaves.cpp:read}}
```

`decibels()` is a static function, the reader's: 0 dB is a mean square of 1, so a sine
of amplitude 1 reads -3.01 dB. Silence brings a level to 0 or to the foot of the format,
and a display floors what it draws.

### F and S

A level moves toward each frame's square by a = 1 − exp(−1 / T), T its *time constant*
in frames. A sound level meter names two: F, an eighth of a second, and S, a second,
which are 6,000 and 48,000 frames at 48 kHz. The meter's design holds a, beside the
bands.

```cpp
{{#include ../../examples/third_octaves.h:weighting}}
```

`from_table()` takes the bands as they stand and a new a. No band is designed again, the
filters' memory stays, and the levels go on from where they are. The example's two
values of a are constants. Since the design holds a view, what the display's thread
posts is the coefficient, a `float`, and the callback sets the design before its call.
At another rate, `band_meter_design`'s `coefficient_of(time_weighting_slow<float>(rate))`
makes the coefficient, on the thread that asks.

![A tone's reading in the 1 kHz band: under F it rises in half a second and falls 35 dB a second; under S both take eight times as long.](figures/third_octaves/ballistics.svg)

A tone at 1 kHz reads within 0.1 dB of its level 0.48 s after it starts under F and
3.79 s under S. When it stops the reading falls 34.7 dB a second, or 4.34.

S buys a steadier reading of noise. Under F the notebook's pink noise strays from its
mean by about 3 dB rms in the 20 Hz band, 0.5 at 1 kHz and 0.1 at 16 kHz; under S by
about 1, 0.2 and 0.04.

### A rate learnt at run time

```cpp
{{#include ../../examples/third_octaves.h:rate}}
```

`at_rate()` takes the centres from hertz to cycles per sample, and the meter's
`from_spec()` designs the 93 sections into words the host keeps, in `float`, while neither
the callback nor the display runs. It returns the meter or a status.

```cpp
{{#include ../../examples/third_octaves.cpp:learnt}}
```

The type is the same at any rate, so the memory, the callback and the reader do not
change. The mailboxes are emptied, since a coefficient is one rate's. The analyzer starts
in F, and a display that shows S posts the new rate's.

In `float` the list is made from 44.1 to 176.4 kHz. At 32 kHz `at_rate()` refuses it, for
the centre past Nyquist. At 192 kHz the designer does: the 20 Hz band's lower edge is
under the lowest corner `float` holds (CAT-FILTER-BANK-DESIGN-027). A host refused runs
without the analyzer or, at 192 kHz, with the meter in `double` between two converts.

### What it costs

A frame runs 93 sections a channel, then a square and a step for each of the 31
levels: no logarithm and no division. The ratchet counts the meter over one channel, ten
bands and 31 of one section and of three (`band_meter_10_1_f32` to
`band_meter_31_3_f32`), each beside the static filter bank of the same design, and the
size probe `filter_bank` holds this page's 31 bands. `bench/README.md` describes both, and
[Measuring](measuring.md) the scripts.

### What was given up

**The top band is held at 44.1 kHz.** Its upper edge would be 22,387 Hz; the designer
holds it at 0.49 of the rate, 21,609 Hz. The band is narrower, and reads noise low by
what its lost width held: pink noise 0.71 dB, white 0.79. A tone at 20 kHz still reads
-9.0 dB at either rate, and the other bands read noise as they did.

![The 20 kHz band at 48 kHz and at 44.1 kHz, where its upper edge is held under Nyquist.](figures/third_octaves/top_band.svg)

**A low band answers late.** A level follows its band's output, and a narrow band is
slow. At 48 kHz the 20 Hz band's delay at its centre is 6,637 frames, and a tone there
reads as one that started 7,697 frames later (CAT-BAND-METER-014). A quarter of a second
after a tone stops, F has fallen 8.6 dB at 1 kHz and 4.4 at 20 Hz. A display that is to
move its bands together delays the high ones.

**A low band's reading moves.** The 20 Hz band is 4.6 Hz wide, and an eighth of a second
holds little of what is in it. Under F a steady tone of 20 Hz swings by 0.26 dB, and
noise by the figures above.

**No class of a standard is claimed.** The centres are the standard series, the bands
Butterworth's, and F and S the two time constants. None is held to a standard's
tolerances.

**A long time constant stops short in `float`.** A level stops where its step rounds to
nothing: with S, up to 0.0124 dB from the square it follows (CAT-BAND-METER-017). In
`double` it does not.

**`float` and `double` alone**, and a design that steps: new bands run over the memory
the old ones left. An input that is not finite stays in its channel's readings until a
reset (CAT-BAND-METER-018); `sanitize` ahead of the tap is the remedy.

The cards are on the pages of [`band_meter.h`](api/band__meter_8h.html),
[`filter_bank.h`](api/filter__bank_8h.html) and [`bands.h`](api/bands_8h.html), the
words in the [glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/third_octaves.ipynb) measures this page's numbers.
