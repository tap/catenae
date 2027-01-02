<p align="center">
  <img src="assets/icon/catenae-icon-square.svg" width="160" alt="catenae: a cat sitting in a cocktail glass, its tail a decaying sinc wave">
</p>

# catenae

**C**hainable **A**udio **T**ransforms for **E**mbedded, **N**ative & **A**ccelerated **E**nvironments.

A C++17 library of audio processing *stages*, the *chain* that composes them, the
*junctions* that join chains across threads and clocks, the *mailboxes* that carry a value
between threads, the *exchanges* that carry a table, and the *queues* that carry every
item. No heap, no exceptions, no RTTI;
each contract a number a test pins.

**Status: the chain, its first stages, the first junction and the mailbox.** The builds, CI
on every target, the measurement harness and the contracts are in place, and a chain of
stages written as a type runs on every target: `map`, a `gain` that ramps, a fixed `delay`,
the layout converters and `convert` among `float`, `q15`, `q31` and Q4.27; at its edges,
`unpack` and `pack` move samples between ten wire formats and those, `sanitize` makes a
host's samples safe, `mix` takes channels through a matrix and `dither` adds TPDF noise
before a rounding. A `biquad` cascade runs a design made off the audio path, one of the
cookbook's nine responses or a Butterworth low-pass or high-pass of order 1 to 16, by a
`from_spec()` that can fail or from a table in ROM checked as it compiles, in every format. A direct-form `fir`, linear phase
by its type and so of exact latency, runs a Kaiser-windowed low-pass, high-pass, band-pass or
band-stop, or a checked table, in `float`, `double`, `q15`, `q31` and Q4.27; `fir_any` runs
any table. `resample` changes the rate by a compile-time L/M of the form 2^a 3^b through a
Nyquist design generated as a constant, `up2` to `down8` name a profile's pins, and
`oversample` runs a stage at two or four times the rate between them, its latency made a whole
number of frames, so a dry path lines up with it by type. The dynamics are
[catedyn](https://github.com/tap/catedyn)'s, one of catenae's
[companion libraries](https://tap.github.io/catenae/about.html#companion-libraries). `fft_fir`
runs a long FIR by fast convolution a hop at a time, its output's bits the same on every target,
from a spectrum made in double or held in ROM, in `float`, `double`, `q31` and Q4.27. `tap` puts
an analyzer in a chain and passes the audio through, in every format: `peak_meter`
and `rms_meter` read each channel over a window of whole hops, `ppm_meter` follows the EBU's peak programme meter,
`true_peak_meter` reads the waveform between samples by ITU-R BS.1770-4's 4x interpolator,
`loudness_meter` reports momentary, short-term and gated integrated loudness through the
standard's K-weighting carried to any rate, and `autocorrelation` and `cross_correlation` sum
lagged products, read in decibels, LUFS or normalized off the audio path; `band_meter` reads a
`filter_bank`'s bands, in `float` and `double`. `stft`
turns a port into frames of spectra, windowed and overlapped, and `istft` turns them back by
Griffin and Lim's least-squares overlap-add, so the pair reproduces its input a stated number
of frames later, in `float`, `double` and `q31` (`stft` alone in `q15`); five named windows are
constants of the core up to 8192 samples, and `from_spec()` builds them at any length, and
Kaiser's. A spectral gate, an example, runs between them. `steady` makes a segmented stage
frame-synchronous,
`parallel` runs two chains on two groups of a port's channels, and `planar_section` runs a
chain of mono stages over each channel. `crossover` divides a signal into bands, and
`multiband` runs a stage in each and sums them. `handoff` joins two threads of one clock with
a fill policy stated as
numbers, `feeding` and `fed_by` run a chain on either side of it, a `mailbox` carries
a value, an `exchange` a table; none waits. The example chain's memory, start-up
and stack are pinned numbers ([`bench/README.md`](bench/README.md)), and on the Cortex-M the
link-stage gate finds no software `double` in a `float` image of these stages.
The design, its decisions and the milestones are in [`PLAN.md`](PLAN.md); the guide and the
reference are published at <https://tap.github.io/catenae/>.

## Using it

catenae is built from source in your build, with your target's flags, and never shipped
prebuilt. It needs a C++17 compiler; it compiles the same at C++20 and C++23.

- **CMake**: `add_subdirectory(catenae)`, then link `catenae::catenae`.
- **waf**: the `wscript` builds the same files (`waf configure build`).
- **Anything else**: `scripts/amalgamate.py --out DIR` writes the compiled core as one
  `catenae.cpp` beside a copy of the headers and a `catenae/config.h`. Compile it with
  floating-point contraction off (`-ffp-contract=off`).

A failed check calls `catenae::check_failed(check)`, which must not return and which the
library leaves you to define: it is where your system enters its safe state. A trapping
one ships apart, as `catenae::trap_handler` (CMake), `catenae_trap_handler` (waf) or
`check_failed_trap.cpp` (the amalgamation). The checks of your buffers' sizes run in every
build; the library's checks of its own promises run when you build with
`-DCATENAE_CHECKS=audit` (`waf configure --checks=audit`, `amalgamate.py --checks audit`),
and code built at one level does not link with code built at the other.

```cpp
#include <array>

#include "catenae/delay.h"
#include "catenae/gain.h"

// A stereo channel strip, as a type: a level that ramps over 96 frames when it changes, then a
// delay of exactly 32 frames. The configuration is a constant; joints are checked here.
constexpr auto channel_strip = catenae::gain<float, 2>{0.5f, 96} | catenae::delay<float, 2, 32>{};

// Its memory: one instance's state and the thread's workspace, plain storage.
inline catenae::memory_of<decltype(channel_strip)> strip_memory{};

// channel_strip.reset(strip_memory.state) once, then every callback. The buffers are arrays, so
// the compiler checks every size.
inline void audio_callback(const std::array<float, 64 * 2>& in, std::array<float, 64 * 2>& out) noexcept {
    channel_strip.process(strip_memory, in, out);
}
```

The build compiles that block on every leg, so it cannot drift from the library.

## Targets

CI runs the battery on Linux (GCC, Clang) and Windows (MSVC) at C++17, 20 and 23, on arm64 and
macOS at C++17, under the address, undefined-behaviour and thread sanitizers, and under
emulation on the Cortex-M4 (soft float and M4F), Cortex-M33, Cortex-M55 and Hexagon.
How each is built and measured is in [`CLAUDE.md`](CLAUDE.md) and
[`bench/README.md`](bench/README.md).

## License

The license has not been chosen yet. [`NOTICE.md`](NOTICE.md) records the files carried in
from DspTap and SampleRateTap and the license each had there.
