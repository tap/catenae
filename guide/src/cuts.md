<!-- Copyright 2026 Timothy Place -->

# Low cuts and high cuts

A channel strip's *low cut* takes away what is below its corner: a high-pass. Its
*high cut* takes away what is above: a low-pass. A panel gives each a corner in hertz
and a menu of slopes from 6 to 48 dB an octave, and the host changes both under a
running signal. A cut's *order* is its count of poles, and its slope is 6 dB an octave
for each. catenae has two families of recursive filter that make these cuts, `biquad`
and `svf`. This page writes the channel once, runs it in each, and sets what each
measures side by side. Which to take is the reader's choice, made for an application.

## What you would naturally write

```cpp
class cut {
public:
    void set(float hertz, int order) {      // a knob or the menu moved
        m_sections.resize((order + 1) / 2); // one section for every two poles
        design(m_sections, hertz, order);   // tan, and new coefficients over the running ones
    }
    void  run(const float* in, float* out, std::size_t frames);
    float curve_db(float hertz) const; // the panel's curve, by the Butterworth's formula

private:
    std::vector<section> m_sections;
};
```

Three things are in it. The vector is resized when the slope changes, on the heap; a
class for each slope and a `switch` is the same idea without the vector. The new
coefficients apply from the next frame, to a history the old ones made. And the curve
the panel draws is the textbook's, not what the filter holds.

## What it costs on the target

[Where memory lives](where_memory_lives.md) takes up the heap, and
[Threads and clocks](threads_and_clocks.md) a `set` on one thread beside a `run` on another. This page
measures the other two. Its notebook runs both families through the example's channel:

```sh
python3 scripts/notebooks.py execute cuts
```

**A change of slope is a transient.** The low cut is at 100 Hz and the input at half
scale. The notebook makes each of the 56 changes among orders 1 to 8, at eight phases of
the input, and takes the largest distance by which the output passes the larger of its
two settled levels, in full scales. A step is the code above: the new design from the
next frame. In brackets is the change of order that does it.

| | a constant | 50 Hz | 1 kHz |
|---|--:|--:|--:|
| `biquad`, a step | 17.463 (1 to 2) | 14.817 (3 to 2) | 1.656 (1 to 2) |
| `ramped_biquad`, 480 frames | 0.0001 | 0.203 (3 to 2) | 0.575 (1 to 7) |
| `ramped_biquad`, 4,800 frames | 0.0001 | 0.208 (3 to 2) | 0.476 (4 to 8) |
| `svf`, a step | 0.0000 | 0.351 (1 to 8) | 0.016 (3 to 8) |
| `svf`, 480 frames | 0.0000 | 0.049 (7 to 4) | 0.0002 |
| `svf`, 4,800 frames | 0.0000 | 0.006 (7 to 4) | 0.0001 |

![A 50 Hz tone through a low cut at 100 Hz going from 18 to 12 dB an octave. Stepped, biquad's output swings to 7 full scales below zero and is back in 20 ms, and svf's goes on at the new level. Ramped over 100 ms, on a scale twenty times finer, biquad's tone is up to twice its settled level while the ramp runs, and svf's goes from one level to the other.](figures/cuts/change_of_slope.svg)

With the low cut at 20 Hz under a constant, `biquad` stepped passes by 87.09 and `svf`
stepped by 0.0000. The direct form's states are the signal's history times its
coefficients, and a step from an odd order to an even one hands two poles near z = 1 a
history made for one. A ramp's rows between two Butterworths are neither Butterworth.
The state-variable filter's states are its integrators', which new numbers read as they
are.

A change of corner alone is smaller in both. From 160 to 40 Hz at 24 dB an octave under
50 Hz, `biquad` passes by 0.0256 stepped and 0.0541 over 4,800 frames, and `svf` by
0.0155 and 0.0261.

**The formula is not the filter.** In `float`, a high cut at 1e-4 of the rate, 4.8 Hz
at 48 kHz, passes a tone at its corner at -2.94, -3.33, -3.94 and -9.85 dB in `biquad`
at orders 2, 4, 8 and 16, and at -3.01 dB in `svf` at orders 2, 4 and 8. The formula
says -3.01 dB at every order.

## What catenae does instead

The host asks in its own units. A slope is an order, and each cut has a name that both
families answer to.

```cpp
{{#include ../../examples/cuts.h:ask}}
```

A family is a structure that makes its stage. In `biquad` the stage is
`ramped_butterworth`, eight sections, and the ramp's length is given beside the design.

```cpp
{{#include ../../examples/cuts.h:biquad}}
```

In `svf` the stage is `svf`, four sections, and the spec holds the ramp.

```cpp
{{#include ../../examples/cuts.h:svf}}
```

Each type is of order 8 and runs every slope up to it. The sections a lower order does
not need pass their input, at the whole type's cost, so a change of slope resizes
nothing. Everything after this takes either family as a template argument, and nothing
in it tells the two apart.

```cpp
{{#include ../../examples/cuts.h:channel}}
```

`set_cut` runs between two calls. The state runs on, and the stage ramps to the new
corner and the new slope together, over 4,800 frames. A corner the designer refuses
leaves the cut as it was. The memory is static and the callback one line.

```cpp
{{#include ../../examples/cuts.cpp:callback}}
```

**The panel draws a reading.** A *reading* is what a design's numbers do at one
frequency. `response_at()` gives one for either family's design, and `in_series()`
multiplies the two cuts'.

```cpp
{{#include ../../examples/cuts.h:response}}
```

```sh
cmake --build build --target catenae_example_cuts && build/examples/catenae_example_cuts
```

The example prints what comes out at five frequencies for each slope. At 24 dB an
octave it is -24.10 dB at 50 Hz, -3.01 at 100 Hz, 0.00 at 1 kHz, -3.01 at 8 kHz and
-19.14 at 12 kHz, in both families. The notebook takes every slope, wherever the formula
is above -60 dB, with the low cut at 100 Hz and the high cut at 8 kHz. The largest
differences, in dB:

| | reading less the formula | output less the reading |
|---|--:|--:|
| `biquad` | 0.0051 | 0.0035 |
| `svf` | 0.0002 | under 0.00005 |

The delay at 94 Hz is 41.5 frames at 6 dB an octave and 707.1 at 48, the same to 0.1 in
both families.

### The two, side by side

Costs are instructions a stereo frame on the Cortex-M4F, from `bench/baselines.json`:
1,000 callbacks of 64 frames, divided by 64,000. The notebook prints each. Distances
are the stage's output from the same filter in `double`, on noise of peak 0.5, in dB
below full scale.

| | `biquad` | `svf` |
|---|---|---|
| Orders in one type, at most | 16 | 8 |
| Order 4 at rest: `float`; q31; q15 | 65.6, a gain in the row; 581.7; 140.3 | 81.9; 870.9; 450.1 |
| Order 4, every frame a ramp's | 103.4, with the gain; 829.3; 304.0 | 144.5; 1,374.2; 919.3 |
| `from_spec()`, its dearest call, `float` | 1,729,742 at order 4 and 5,749,819 at order 8; works in `double` | 41,592 over every response at four sections; works in `float` |
| `float`, low cut at 20 Hz, orders 2, 4, 8 | -82.8, -79.6, -74.2 | -140.8, -133.0, -126.1 |
| `float`, low cut at 5 kHz | -150.5, -149.2, -145.2 | -150.5, -150.6, -144.5 |
| q31, low cut at 20 Hz | -135.7, -133.9, -125.2 | -146.0, -139.2, -133.3 |
| q31, low cut at 5 kHz | -190.3, -192.6, -186.9 | -175.9, -167.2, -163.4 |
| q31, high cut at 20 Hz, order 6 | -113.3 | -139.5 |
| Corners made, cycles per sample: `float`; q31; q15 | 0.0001 to 0.4999; the same; 0.001 to 0.499 | 0.0001 to 0.4999; to 0.49; to 0.49 |
| Order 4 in a longer type against its own: q31; q15 | the same bits; the same bits | the same bits; one sample in 4,571 by one last bit |

`biquad` has no row at orders 2 and 8 alone, and the gain in its `float` row is not
counted apart. `svf`'s designer figure is to be recorded again, about 0.3 % higher. In q31 and q15 `svf` makes orders 6 to 8 to 0.4881 at least.

![A low cut of order 4 against the same filter in double, by its corner from 20 Hz to 5 kHz. In float biquad falls from -80 dB at 20 Hz to -149 dB at 5 kHz and svf stays between -133 and -151 dB. In q31 both start near -135 dB at 20 Hz.](figures/cuts/low_corners.svg)

### What each gives up

**A tone passes its level during a ramp.** Through `ramped_biquad`'s ramp of 4,800
frames it passes by up to 0.476 at 1 kHz and 0.208 at 50 Hz; through `svf`'s, by up to
0.0001 and 0.006. Two tones were measured. Neither number is a bound.

**`float` has a floor in each.** `biquad` is off the formula at the lowest corners, as
the tables show. `svf` does not follow a small signal far below a large one
(CAT-SVF-006, on [A filter that moves](filter_sweep.md)).

**A redesign in fixed point can overflow in each.** A joint of `biquad`'s can leave its
word, and is wrapped or clamped as its type asks. `svf`'s states saturate.

**A reading is the design's numbers, exactly, not the stage's rounding.** At a corner
of 1e-4 a tone a decade under a `float` low cut of order 4 leaves at -54.34 dB in
`biquad` and -79.97 in `svf`; the formula says -80. Below about -50 dB there, the
`float` `biquad`'s own noise is louder than what it leaves of the tone.

**In either, a lower order costs what its type does, and the latency is not exact.** A
dry path beside the cuts is not aligned by type.

The cards are on the pages of [`biquad.h`](api/biquad_8h.html),
[`ramped_biquad.h`](api/ramped__biquad_8h.html),
[`biquad_design.h`](api/biquad__design_8h.html), [`svf.h`](api/svf_8h.html),
[`svf_design.h`](api/svf__design_8h.html) and [`response.h`](api/response_8h.html), and
the words are in the [glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/cuts.ipynb) measures this page's numbers again, on the shipping code.
