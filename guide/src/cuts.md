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

Three things are in it. The vector is resized on the heap when the slope changes; a
class for each slope and a `switch` is the same idea. The new
coefficients apply from the next frame, to a history the old ones made. And the curve
the panel draws is the textbook's, not what the filter holds.

## What it costs on the target

[Where memory lives](where_memory_lives.md) takes up the heap. This page measures the
other two. Its notebook runs both families, a cut alone and the example's channel:

```sh
python3 scripts/notebooks.py execute cuts
```

**A change of slope is a transient.** The low cut is at 100 Hz and the input at half
scale. The notebook makes each of the 56 changes among orders 1 to 8, at eight phases of
the input, and takes the largest distance by which the output passes the larger of its
two settled levels, in full scales. A step is the code above. In brackets is the change
of order.

| | a constant | 50 Hz | 1 kHz |
|---|--:|--:|--:|
| `biquad`, a step | 17.463 (1 to 2) | 14.817 (3 to 2) | 1.656 (1 to 2) |
| `ramped_biquad`, 480 frames | 0.0001 | 0.203 (3 to 2) | 0.575 (1 to 7) |
| `ramped_biquad`, 4,800 frames | 0.0001 | 0.208 (3 to 2) | 0.476 (4 to 8) |
| `svf`, a step | 0.0000 | 0.351 (1 to 8) | 0.016 (3 to 8) |
| `svf`, 480 frames | 0.0000 | 0.049 (7 to 4) | 0.0002 |
| `svf`, 4,800 frames | 0.0000 | 0.006 (7 to 4) | 0.0001 |

![A 50 Hz tone through a low cut at 100 Hz going from 18 to 12 dB an octave. Stepped, biquad's output swings to 7 full scales below zero and is back in 20 ms, and svf's goes on at the new level. Ramped over 100 ms, on a finer scale, biquad's output opens with a spike to 0.33, 2.7 times its louder settled level and the table's 0.208 past it, and its tone then stands at up to 1.8 times that level while the ramp runs; svf's goes from one level to the other.](figures/cuts/change_of_slope.svg)

With the low cut at 20 Hz under a constant, `biquad` stepped passes by 87.09 and `svf`
stepped by 0.0000. The direct form's states are the signal's history times its
coefficients: a step from an odd order to an even one hands two poles near z = 1 a
history made for one. A ramp's rows between two Butterworths are neither Butterworth.
The state-variable filter's states are its integrators', which new numbers read as they
are.

A change of corner alone, from 160 to 40 Hz at 24 dB an octave under 50 Hz, passes by
0.0257 stepped and 0.0541 over 4,800 frames in `biquad`, and by 0.0155 and 0.0261 in
`svf`.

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
`ramped_butterworth` of order 8, four sections, and the ramp's length is given beside
the design.

```cpp
{{#include ../../examples/cuts.h:biquad}}
```

In `svf` the stage is `svf`, four sections, and the spec holds the ramp.

```cpp
{{#include ../../examples/cuts.h:svf}}
```

Each type runs every slope up to its order. The sections a lower order does not need
pass their input, at the whole type's cost, so a change of slope resizes nothing.
Everything after this takes either family as a template argument.

```cpp
{{#include ../../examples/cuts.h:channel}}
```

`set_cut` makes the design and sets it. Only the setting belongs on the audio thread,
between two calls: a host with a control thread makes the design there and posts it
through a mailbox, as [A filter that moves](filter_sweep.md) does. The state runs on,
and the stage ramps to the new corner and the new slope together, over 4,800 frames. A
corner the designer refuses leaves the cut as it was. The memory is static and the
callback one line.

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

The example prints five frequencies for each slope. At 24 dB an octave they are -24.10 dB
at 50 Hz, -3.01 at 100 Hz, 0.00 at 1 kHz, -3.01 at 8 kHz and -19.14 at 12 kHz, in both
families. The notebook takes every slope wherever the formula is above -60 dB, the cuts
at 100 Hz and 8 kHz. The largest differences, in dB:

| | reading less the formula | output less the reading |
|---|--:|--:|
| `biquad` | 0.0051 | 0.0035 |
| `svf` | 0.0002 | under 0.00005 |

The delay at 94 Hz is 41.5 frames at 6 dB an octave and 707.1 at 48, the same to 0.1 in
both families.

### The two, side by side

Costs are instructions a stereo frame on the Cortex-M4F, from `bench/baselines.json`:
1,000 callbacks of 64 frames, divided by 64,000. Each count holds its workload's input
and checksum too, not the same code in every row, and a ramp's row a `set_design()`
every 64 frames. Distances are the stage's output from the same filter in `double`, on
noise of peak 0.5, in dB below full scale.

| | `biquad` | `svf` |
|---|---|---|
| Orders in one type, at most | 16 | 8 |
| Order 4 at rest: `float`; q31; q15 | 65.6, a gain in the row; 581.7; 140.3 | 81.9; 870.9; 450.1 |
| Order 4, every frame a ramp's | 103.4, with the gain; 829.3; 304.0 | 144.5; 1,374.2; 919.3 |
| `from_spec()`, the dearest of a row's low-passes, `float` | 1,729,742 at two sections, 5,749,819 at four; works in `double` | 41,843 at four sections; works in `float` |
| `float`, low cut at 20 Hz, orders 2, 4, 8 | -82.8, -79.6, -74.2 | -140.8, -133.0, -126.1 |
| `float`, low cut at 5 kHz | -150.5, -149.2, -145.2 | -150.5, -150.6, -144.5 |
| q31, low cut at 20 Hz | -135.7, -133.9, -125.2 | -146.0, -139.2, -133.3 |
| q31, low cut at 5 kHz | -190.3, -192.6, -186.9 | -175.9, -167.2, -163.4 |
| q31, high cut at 20 Hz, order 6 | -113.3 | -139.5 |
| Corners made, cycles per sample: `float`; q31; q15 | 0.0001 to 0.4999; the same; 0.001 to 0.499 | 0.0001 to 0.4999; to 0.49; to 0.49 |
| Order 4 in a longer type against its own: q31; q15 | the same bits; the same bits | the same bits; one low-cut sample in 2,286 by one last bit |

`biquad` has no row at orders 2 and 8 alone. In q15 `svf` makes orders 6 to 8 to 0.4881
at least.

A design's cost turns on its corner, its format and the core. In `biquad` an odd order
costs more than an even one. In fixed point `svf`'s designer sums over the frames the
filter rings for, and costs more as the corner falls. Making a q31 low cut of order 8 at
100 Hz costs 22,689,904 in `biquad` and 16,394,947 in `svf`; at 20 Hz, 24,422,251 and
81,800,077. On the Cortex-M55, with a `double` unit, those are 644,528 and 16,450,370,
then 719,660 and 82,076,494, and the table's four-section low-passes 254,804 and 42,003.

![A low cut of order 4 against the same filter in double, by its corner from 20 Hz to 5 kHz. In float biquad falls from -80 dB at 20 Hz to -149 dB at 5 kHz and svf stays between -133 and -151 dB. In q31 both start near -135 dB at 20 Hz, biquad falling to -193 dB at 5 kHz and svf to -167 dB.](figures/cuts/low_corners.svg)

### What each gives up

**A tone passes its level during a ramp.** The table is of a low cut at 100 Hz; at
other corners the battery pins more. A 50 Hz tone: up to 0.295 through `ramped_biquad`
at any length (CAT-RAMPED-BIQUAD-025), and 0.0196 through `svf` over 4,800 frames
(CAT-SVF-047). A 1 kHz tone through `ramped_biquad`, over 480, 4,800 and 48,000 frames:
0.609, 0.883 and 0.0265 at a low cut of 20 Hz, and 1.09, 7.67 and 18.8 at a high cut of
20 Hz (CAT-RAMPED-BIQUAD-026); two `butterworth` stages faded pass by under 4e-4.
`svf`'s battery pins no 1 kHz tone. None is a bound.

**`float` has a floor in each.** `biquad` is off the formula at the lowest corners.
`svf` does not follow a small signal far below a large one
(CAT-SVF-006, on [A filter that moves](filter_sweep.md)).

**A redesign in fixed point can overflow in each.** The value one `biquad` section
hands the next can pass what its integer holds; it is wrapped or clamped as the type
asks, and the output can stay wrong until a reset ([Fixed point](fixed_point.md)).
`svf`'s states saturate and come back to rest.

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
