<p align="center">
  <img src="assets/icon/catenae-icon-square.svg" width="160" alt="catenae: a cat sitting in a cocktail glass, its tail a decaying sinc wave">
</p>

# catenae

**C**hainable **A**udio **T**ransforms for **E**mbedded, **N**ative & **A**ccelerated **E**nvironments.

A C++17 library of audio processing *stages*, the *chain* that composes them, the
*junctions* that join chains across threads and clocks, and the *mailboxes* that carry a
value between threads. No heap, no exceptions, no RTTI; every contract is stated as numbers
and pinned by a test.

**Status: the chain, its first stages, the first junction and the mailbox.** The builds, CI
on every target, the measurement harness and the contracts are in place, and a chain of
stages written as a type runs on every target: `map`, a `gain` that ramps, a fixed `delay`,
the layout converters and `convert` among `float`, `q15`, `q31` and Q4.27; at its edges,
`unpack` and `pack` move samples between ten wire formats and those, `sanitize` makes a
host's samples safe, `mix` takes channels through a matrix and `dither` adds TPDF noise
before a rounding. A `biquad` cascade runs a design made off the audio path, one of the
cookbook's nine responses or a Butterworth of even order up to 16, by a `make()` that can fail
or from a table in ROM checked as it compiles, in every format. A direct-form `fir`, linear phase
by its type and so of exact latency, runs a Kaiser-windowed low-pass, high-pass, band-pass or
band-stop, or a checked table, in `float`, `double`, `q15`, `q31` and Q4.27; `fir_any` runs
any table. `resample` changes the rate by a compile-time L/M of the form 2^a 3^b through a
Nyquist design generated as a constant, `up2` and `down2` are its pinned half-bands, and
`oversample` runs a stage at two or four times the rate between them, its latency made a whole
number of frames, so a dry path lines up with it by type. `compressor`, `limiter` and
`expander` follow a level taken across the channels: a soft-knee compressor, a look-ahead
limiter whose output never exceeds its ceiling, and a downward expander, a gate at a ratio of
infinity, in every format. `fft_fir` runs a long FIR by fast convolution a block at a time, its output's bits the
same on every target, from a spectrum made in double or held in ROM, in `float`, `double`, `q31`
and Q4.27. `tap` puts an analyzer in a chain and passes the audio through, in every format: `peak_meter`
and `rms_meter` read each channel over a window of whole hops, `ppm_meter` follows the EBU's peak programme meter,
`true_peak_meter` reads the waveform between samples by ITU-R BS.1770-4's 4x interpolator,
`loudness_meter` reports momentary, short-term and gated integrated loudness through the
standard's K-weighting carried to any rate, and `autocorrelation` and `cross_correlation` sum
lagged products, read in decibels, LUFS or normalized off the audio path. `stft`
turns a port into frames of spectra, windowed and overlapped, and `istft` turns them back by
Griffin and Lim's least-squares overlap-add, so the pair reproduces its input a stated number
of frames later, in `float`, `double` and `q31` (`stft` alone in `q15`); five named windows are
constants of the core up to 8192 samples, and `make()` builds them at any length, and
Kaiser's. A spectral gate, an example, runs between them. `steady` makes a stage that works in
blocks frame-synchronous,
`parallel` runs two chains on two groups of a port's channels, and `planar_section` runs a
chain of mono stages over each channel of a port. `handoff` joins two threads of one clock with
a fill policy stated as
numbers, `feeding` and `fed_by` run a chain on either side of it, and a `mailbox` carries a
value from one thread to another; none of them waits. The example chain's memory, start-up
and stack are pinned numbers ([`bench/README.md`](bench/README.md)), and on the Cortex-M the
link-stage gate finds no software `double` in a `float` image of these stages. The FFT under
the transform-domain stages is catenae's own, or, chosen per format when the library is built,
Arm's CMSIS-DSP (`float`, `q15`, `q31`) or Apple's vDSP (`float`, `double`), held to the same
contract by a parity battery on the hardware each runs on.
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

A failed check calls `catenae::check_failed(check)`, which must not return, and which the
library leaves to you to define: it is where your system enters its safe state. A trapping
one ships apart, as `catenae::trap_handler` (CMake), `catenae_trap_handler` (waf) or
`check_failed_trap.cpp` (the amalgamation). The checks of your buffers' sizes run in every
build; the library's checks of its own promises run when you build with
`-DCATENAE_CHECKS=audit` (`waf configure --checks=audit`, `amalgamate.py --checks audit`),
and code built at one level does not link with code built at the other.

Each format's FFT is catenae's own unless you choose a back end when you build it (PLAN.md
section 7.2): `-DCATENAE_FFT_F32=cmsis`, `-DCATENAE_FFT_Q15=cmsis` or `-DCATENAE_FFT_Q31=cmsis`
runs it on your CMSIS-DSP, the CMake target `CATENAE_CMSIS_DSP_TARGET` names (`CMSISDSP` by
default; tested with v1.18.0), and `-DCATENAE_FFT_F32=vdsp` or `-DCATENAE_FFT_F64=vdsp` on
Apple's vDSP. A transform then takes the scratch `fft_scratch_size<S>(n)` names, and the stages
that transform carry it in their workspace.

```cpp
#include <array>

#include "catenae/delay.h"
#include "catenae/gain.h"

// A stereo strip, as a type: a level that ramps over 96 frames when it changes, then a
// delay of exactly 32 frames. The configuration is a constant; joints are checked here.
constexpr auto strip = catenae::gain<2>{0.5f, 96} | catenae::delay<2, 32>{};

// Its memory: one instance's state and the thread's workspace, plain storage.
inline catenae::memory_of<decltype(strip)> strip_memory{};

// strip.reset(strip_memory.state) once, then every callback. The blocks are arrays, so
// every size is checked by the compiler.
inline void audio_callback(const std::array<float, 64 * 2>& in, std::array<float, 64 * 2>& out) noexcept {
    static_cast<void>(strip.process(strip_memory, in, out));
}
```

The build compiles that block on every leg, so it cannot drift from the library.

## Targets

CI builds and runs the battery on Linux (GCC, Clang, arm64), macOS (AppleClang) and Windows
(MSVC) at C++17, 20 and 23, under the address, undefined-behaviour and thread sanitizers, and
under emulation on the Cortex-M4 (soft float and M4F), Cortex-M33, Cortex-M55 and Hexagon.
How each is built and measured is in [`CLAUDE.md`](CLAUDE.md) and
[`bench/README.md`](bench/README.md).

## License

The license has not been chosen yet. [`NOTICE.md`](NOTICE.md) records the files carried in
from DspTap and SampleRateTap and the license each had there.
