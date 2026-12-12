<!-- Copyright 2026 Timothy Place -->

# The transform domain

Some processing is easier on a signal's spectrum than on its samples. The signal is cut
into overlapping *segments*. Each is multiplied by a *window* and transformed into one
frame of a spectrum, whose *bins* are changed, and the frames are transformed back and
added. This page is about what that region does to a callback.

The example is a mono spectral gate in `float`: segments of 512 frames, one every 128,
under the periodic Hann window, 257 bins to a frame of the spectrum. A bin whose power
reaches a threshold passes, and any other is turned down 20 dB: the noise gate applied
bin by bin, as in Zölzer (ed.), "DAFX: Digital Audio Effects" (2nd ed.,
chapter 7). The synthesis is the least-squares rule of Griffin and Lim, "Signal
estimation from modified short-time Fourier transform" (1984). The windows are those of
Harris, "On the use of windows for harmonic analysis with the discrete Fourier
transform" (1978).

## What you would naturally write

You would write a class. Its constructor makes the window with `std::cos`, asks a
desktop FFT library for a plan, and sizes some vectors. Its callback collects frames,
and processes a segment whenever a *hop* is full.

```cpp
std::vector<float> window, fifo, overlap;          // sized in the constructor
std::vector<std::complex<float>> bins;
if (++filled == hop) {                             // in the callback
    plan.forward(segment, bins);
    for (auto& b : bins) { if (std::norm(b) < threshold) b *= floor; }
    plan.inverse(bins, segment);
    for (int i = 0; i < n; ++i) { overlap[i] += segment[i] * window[i] / 1.5f; }
}
```

The 1.5 is the sum of the squared Hann windows at a hop of a quarter of the segment,
worked out once, for this window and this overlap. The gate decides each bin afresh in
every frame of the spectrum.

## What it costs on the target

- **A heap, and a plan made at run time.** The vectors and the plan are allocations, and
  the target has no heap for them ([Where memory lives](where_memory_lives.md)). The
  window is 512 calls of `cos` at start-up, for numbers known when the program was
  written.
- **A burst.** The hop is 128 frames. Under a callback of 64, one call only collects,
  and the next runs two transforms of 512 points. The frames it returns are uneven too,
  unless the class keeps a FIFO of its own, whose delay nobody wrote down.
  [Bursts and buffering](bursts_and_buffering.md) has the terms.
- **A latency that is nowhere.** The region is late by its segment less its hop, plus
  whatever the FIFO adds. A dry path beside it must be as late, and the class does not
  say by how much.
- **A constant for one window.** Change the window or the hop and the 1.5 is wrong. The
  output is scaled, or ripples at the hop's rate, and nothing fails.
- **A gate that chatters.** A bin of noise near the threshold passes in one frame of the
  spectrum and not in the next, audibly.

Nothing removes the burst's work. The harness runs the region inside `steady`, below,
over 1000 callbacks of 64 frames: a tone in noise, 500 hops
(`bench/icount/denoise_main.cpp`). `denoise_f32` is the whole run,
`callmax_denoise_f32` its worst callback. The counts are instructions executed, on
Hexagon packets.

| Key | `denoise_f32` | `callmax_denoise_f32` |
|---|--:|--:|
| `m4-softfp` | 523,166,052 | 1,021,300 |
| `m4f` | 29,519,587 | 55,913 |
| `m33` | 29,475,064 | 55,814 |
| `m55` | 27,938,592 | 53,117 |
| [`hexagon`](https://github.com/tap/catenae/actions/runs/47820068078) | 20,234,622 | 39,483 |

On the Cortex-M33 that is 461 instructions a frame and 29,475 a callback on average:
the total over 64,000 and over 1000. The worst callback, the one that completes a hop,
is 55,814, about 1.9 times the average. A transform of 512 points is 17,151
instructions at worst (`callmax_fft_f32_512`), so the two transforms are
34,302 of it. A deadline is met by the worst callback: budget 55,814.

The numbers are from
[bench run 46102211148](https://github.com/tap/catenae/actions/runs/46102211148), and
Hexagon's row, with clang 22.1.8, from
[bench run 47820068078](https://github.com/tap/catenae/actions/runs/47820068078);
`bench/README.md` records both. This reproduces the M33's; [Measuring](measuring.md)
explains the script.

```sh
cmake -S . -B build-17 -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-17
scripts/icount.py --key m33 --build-dir build-17 --plugin /tmp/libinsncount.so
```

## What catenae does instead

### A spectrum is a port

`stft<float, 512, 128, 1>` reads an audio port and writes a `spectrum<float, 1, 257>`:
one frame of 257 complex bins for every 128 frames in. `istft` is the reverse. A stage
between them reads and writes spectra, and is otherwise ordinary: the gate,
written as [Writing a stage](writing_a_stage.md) describes, on the base
`one_to_one_immediate`: frame by frame, no latency, no tail.

```cpp
{{#include ../../examples/spectral_gate.h:card}}
{{#include ../../examples/spectral_gate.h:stage}}
```

The stage names `bin` for what its ports' spans hold. It names its `design_type` and has
`set_design()`, as every stage whose parameters change does; a new design keeps each
bin's openness.

A spectrum joins only a spectrum: `stft | gain` stops the compiler with "a spectrum
cannot feed a time-domain port" (`tests/compile_fail/stft_spectrum_into_gain.cpp`).

### The region says what it is

```cpp
{{#include ../../examples/spectral_gate.h:region}}
```

The asserts are the facts the class kept to itself. The region is 1:1, its input group
the hop, and not frame-synchronous. Its latency is 384 frames, 512 less 128, a constant
of the type.

A host whose callback is a hop runs the region bare, 128 frames for 128.

```cpp
{{#include ../../examples/denoise.cpp:bare}}
```

The same call with two arrays of 64 does not compile: "a fixed extent must be a whole
number of the chain's input groups; wrap the chain in steady"
(`tests/compile_fail/stft_fixed_extent_half_hop.cpp`). A callback of any other size runs
the region inside `steady`, which returns n frames for n.

```cpp
{{#include ../../examples/denoise.cpp:steady}}
```

`steady` costs 127 frames, the hop less one, and the type says that too: 511 in all.
Both latencies are `exact_latency`, so `parallel` can delay a dry arm to match
([Rate and latency](rate_and_latency.md)). `steady` evens out the frames, not the
work: the table's worst callback is this chain's.

### The synthesis fits any window

`istft` multiplies each inverse segment by the window, adds the overlapping segments, and
divides each sample by the sum of the squared windows that cover it: Griffin and Lim's
rule, the least-squares signal of a changed spectrum and the input itself of an
unchanged one. Its `reset` computes the divisors from the window it holds, one for
each frame of a hop.

![Dividing by 1.5 returns a constant unchanged only under Hann at a hop of 128; istft returns it under every window.](figures/transform_domain/overlap.svg)

The figure divides a constant by the natural code's 1.5, which returns it unchanged only
under Hann at a hop of 128. Hamming comes out scaled, 0.50 dB high, and Hann at a hop of
256 ripples between -9.54 and -3.52 dB. `istft` returns it under every one.

So every window reconstructs at every legal hop. For noise within [-1, 1], `stft | istft`
returns its input within 4.2e-7 in `float` and 8.9e-16 in `double`, over every window at
512 by hops of 256, 128 and 64. A legal hop divides the segment and is at most half of
it, so every frame is in two segments at least. Any other does not compile
(`stft_hop_not_dividing.cpp` and `stft_hop_above_half.cpp`, in `tests/compile_fail/`).

A segment is a power of two from 16 to 65536. In `float` and `double` it may also be of
the FFT's *set*: 2^k times 3, 5 or 15, a multiple of 8, to 15360. 960 and 480 frames
are 20 and 10 ms at 48 kHz, 320 and 160 the same at 16 kHz, and a hop may be a third,
960 by 320. Fixed point and the FFT back ends keep the powers of two. At 960 by hops of
480, 320 and 240, 480 by 240, 320 by 160 and 1920 by 480 the pair is within 5.4e-7 and
1.1e-15, both under Blackman-Harris at 960 by 480 (all four:
`ctest --test-dir build -R stft`).

### The window is in ROM

`window::hann` names a constant of the compiled core. A periodic window is symmetric, so
half is stored: 257 floats at 512, 1,028 bytes. The core has such a table for five
windows at every power of two from 16 to 8192 and at the set's 24 lengths from 24 to
7680: in `float` and `double`, 340 tables and 1,624,200 bytes (`nm -S` over the core's
`window.cpp` object, GCC 13 on x86-64). Each is in its own section, and section garbage
collection keeps only the one a chain names.

On the M33 the image keeps 2,964 bytes of the core's constants: the window, and the
transform's tables at 512, 1,936 bytes. The region's state, inside `steady`, is 6,684
bytes and its workspace 5,148, plain storage, all zero at rest, in `.bss` when static.
`process` reaches 648 bytes of stack by the static bound, 632 painted: the `denoise`
probe's figures.

```sh
cmake -S . -B build-size -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-size
scripts/ceilings.py measure --key m33 --build-dir build-size
```

The link-stage gate finds no software `double` in the region's image on the M4, the M4F
and the M33: `link_gate.DenoiseImageHasNoSoftwareDouble`
(`ctest --test-dir build-17 -L link_gate`).

### A gate with ballistics

```cpp
{{#include ../../examples/spectral_gate.h:design}}
```

`gate_spec` is what a caller asks for, in dB and in frames of the spectrum, with a
`with_<member>()` setter for each member. `hann_gate` is the designer: it turns the
threshold into a power, set against the bin a full-scale sine reaches under this window.
It is `constexpr`, so the region's design is a constant.

Each bin has an openness between 0 and 1. It rises by the attack step in a frame where
the bin reaches the threshold, and falls by the release step in any other. The bin's
gain follows it, from the floor to 1. The example's gate opens over 2 frames and closes
over 8, so a bin near the threshold drifts and does not switch. At rest the state is
zero, every bin closed, so the stage needs no `reset`.

### What it does

The example plays a tone at the centre of bin 32, 3 kHz at 48 kHz, in noise. It runs the
bare region in hops and the steady one in callbacks of 48, and prints:

```text
region latency 384 frames bare, 511 in steady
steady is the bare region 127 frames later, bit for bit: yes
signal to noise 23.7 dB in, 40.8 dB out: the noise 17.1 dB down
```

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_denoise
build/examples/catenae_example_denoise
```

![Each bin's mean power in and out of the gate: the noise's bins come out 20.0 dB lower.](figures/transform_domain/gate.svg)

In the figure the tone holds bins 31 to 33 open, its own at -12.05 dB in and out; the
other 254's median falls from -58.1 dB to -78.1, the floor's 20.0 dB, a hundredth of their
power. That predicts the last line: (3 + 2.54) / 257 of the noise's power is left, 16.7 dB
down (`examples/spectral_gate_battery.cpp` states the same).

### What was given up

- **Latency.** 384 frames bare, 511 in `steady`: 8 and 10.6 ms at 48 kHz.
- **An even load.** A callback that completes a hop does two's work.
- **A geometry chosen at run time.** The segment, the hop and the channel count are in
  the type.
- **Resynthesis from Q15.** In fixed point `stft` takes `q15` and `q31`, `istft` only
  `q31`. The gate stays `float`.

The cards: [`stft.h`](api/stft_8h.html) and [`window.h`](api/window_8h.html).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/transform_domain.ipynb) measures this page's numbers again.
