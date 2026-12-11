<!-- Copyright 2026 Timothy Place -->

# FFT back ends

How does a chain use a vendor's FFT, and what changes when it does? A build option for
each sample format chooses the engine: catenae's own, CMSIS-DSP or vDSP. The chain's code
does not change, and the contract does not either: the same packing, signs, growth and
exponent, within a tolerance of the `double` engine that a parity battery measures on the
leg that has the hardware. What changes is the cost, the floor, the image's size and, on
Apple, an allocation at load.

The example is one `float` transform of 512 points, written once and built twice: on the
host over the own engine, and on the Cortex-M55 over CMSIS-DSP's Helium kernels.

## What you would naturally write

You would call the vendor's FFT from the stage that needs it, under an `#ifdef` for each
target: `arm_rfft_fast_f32` on Arm, `vDSP_fft_zrip` on Apple, your own elsewhere. Each
call is followed by a few lines that put the output back into the form the rest of the
stage expects.

## What it costs on the target

The vendor's speed is real. The harness counts the same workloads over the own
engines and over CMSIS-DSP, on the Cortex-M55, which has Helium's vector instructions,
and the Cortex-M33, which has none. The counts are instructions executed, and a
`callmax_` workload is the worst single call.

| Workload | M55, CMSIS-DSP | M55, own | M33, CMSIS-DSP | M33, own |
|---|--:|--:|--:|--:|
| `callmax_fft_f32_512` | 8,787 | 18,046 | (own) | 17,151 |
| `callmax_fft_q31_512` | 9,084 | 176,397 | 41,283 | 186,536 |
| `callmax_stft_q31` | 52,090 | 370,327 | 119,967 | 391,914 |
| `callmax_fft_fir_q31` | 77,146 | 745,806 | 218,657 | 822,559 |
| `callmax_denoise_f32` | 33,781 | 53,117 | (own) | 55,814 |

On the M55, Helium takes a `q31` transform of 512 in about a nineteenth of the own
integer engine's instructions at worst, and a `float` one in under half. On the M33,
CMSIS-DSP's `q31` is about 4.5 times cheaper at worst. CMSIS-DSP serves only `q15` and
`q31` there, so the M33's `float` stays on the own engine. A count is not a time.

The numbers are from
[bench run 46277752424](https://github.com/tap/catenae/actions/runs/46277752424) at
`d197344`. They are reported and gate nothing: `bench/README.md`, "The FFT back ends",
has the full table and how the counts are made.

What it costs is the lines after each call. Each vendor's transform has its own shape,
and they undo it.

- **Two packings.** CMSIS-DSP's `float` transform writes N floats, with the Nyquist
  bin's real part in bin 0's imaginary slot, and it overwrites its input. vDSP writes
  split complex, real parts in one array and imaginary parts in another, with DC and
  Nyquist packed together.
- **Scalings that differ.** vDSP's forward transform is scaled by 2. CMSIS-DSP's `q15`
  and `q31` halve at every pass, so the output's Q format depends on the length: in
  `q15`, 6.10 at 32 points and 14.2 at 8192. They have no block floating.
- **Lengths that differ.** CMSIS-DSP's `float` takes 32 to 4096, its fixed point 32 to
  8192. A length outside the range is found at run time, from the vendor's init.
- **An allocation.** vDSP's setup allocates, and
  [Where memory lives](where_memory_lives.md) explains why a target has no heap.
- **An alignment.** vDSP chooses its kernel by where its buffers sit, and its two kernels
  are not equally accurate. The accurate one needs each half 32 bytes past a 64-byte
  boundary. Nothing fails when a buffer moves: the floor does.
- **A floor for each.** Each transform's error is its own, so a number measured on the
  host over one engine is not the target's.

This is written for each target and each format, in every stage that transforms, and a
mistake in it is a spectrum that is nearly right.

## What catenae does instead

### One option for each format

The engine is chosen when the library is built, one option for each sample format, each
defaulting to `own`.

| Option | Choices |
|---|---|
| `CATENAE_FFT_F32` | `own`, `cmsis`, `vdsp`, `none` |
| `CATENAE_FFT_F64` | `own`, `vdsp`, `none` |
| `CATENAE_FFT_Q15`, `CATENAE_FFT_Q31` | `own`, `cmsis`, `none` |

`none` leaves that format's FFT out of the build, and a stage that needs it fails to
compile with a message naming the option. CMSIS-DSP is not vendored: the consumer brings
its own copy, as a CMake target.

The outlined cells are one build's choice, the M55's, which the namespace
`fft_cmsis_own_cmsis_cmsis` names where the default build's is `fft_own_own_own_own`.

![A grid of sample format by FFT engine, each cell the lengths that engine takes, the M55 build's choice outlined.](figures/fft_engines.svg)

### The same code

The transform is written once. The plan is a constant on every engine, and the scratch's
size is a constant of the build.

```cpp
{{#include ../../examples/fft_back_end.cpp:transform}}
```

The choice is visible only where the code asks for it, from `catenae/config.h`.

```cpp
{{#include ../../examples/fft_back_end.cpp:engine}}
```

On the hosted Linux build, over the own engine, the example prints this:

```text
float FFT: the own engine, scratch of 0 entries
512 points, a tone at bin 37: |X| 128.0 there; at most 6.0e-08 of the peak from the double DFT
CATENAE_EXAMPLE_DONE ok=1
```

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_fft_back_end
build/examples/catenae_example_fft_back_end
```

On the Cortex-M55, built with CMSIS-DSP, the same source prints this:

```text
float FFT: CMSIS-DSP, scratch of 256 entries
512 points, a tone at bin 37: |X| 128.0 there; at most 6.5e-08 of the peak from the double DFT
CATENAE_EXAMPLE_DONE ok=1
```

`scripts/fetch_cmsis.sh DIR` fetches CMSIS-DSP v1.18.0 and CMSIS_6 v6.4.0 at pinned
commits and prints the last two cache values of this configure:

```sh
cmake -S . -B build-m55 -DCMAKE_BUILD_TYPE=MinSizeRel \
      -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m55-mps3.cmake \
      -DCATENAE_FFT_F32=cmsis -DCATENAE_FFT_Q15=cmsis -DCATENAE_FFT_Q31=cmsis \
      -DCATENAE_CMSIS_DSP_SOURCE=... -DCATENAE_CMSIS_CORE=...
```

On macOS, `-DCATENAE_FFT_F32=vdsp -DCATENAE_FFT_F64=vdsp` chooses vDSP. The adapter in
the compiled core undoes each packing and scaling, so the spectrum a stage reads is the
contract's on every engine.

### A mixed link is refused

Every catenae name lives in an inline namespace named for the check level alone,
`catenae::boundary` or `catenae::audit`. The choice of engines is written into
`catenae/config.h` and into a second inline namespace, which surrounds only the
transforms and the classes that hold one: the FFT plans, the windows, `stft` and `istft`,
the FFT FIR and its design. Its name is `fft_` followed by the engine of `float`,
`double`, `q15` and `q31`: `fft_own_own_own_own` in the default build, and
`fft_cmsis_own_cmsis_cmsis` in that M55 build.

An object that calls a transform, compiled for one choice of engines, does not link
against a core built for another: the linker reports the missing symbol, with the engines
in its name. Code that uses no transform, a gain or a biquad, does not carry the choice
and links against either core (`include/catenae/namespace.h`, CAT-ABI-002).

### No silent fallback

A length outside the back end's range is not handed to the own engine. A constant plan
of such a length does not compile:

```text
catenae: CMSIS-DSP's float FFT takes a power of two from 32 to 4096 (PLAN.md 7.2)
```

At run time, `from_spec()` returns `out_of_range`. The own engines take every power of two
from 4 to 2^20. In `float` and `double` they also take 2^k times 3, 5 or 15 where that is
a multiple of 8, from 24 to 2^20: 480 and 960 frames are 10 and 20 ms at 48 kHz. As
constants, the powers of two end at 65536 and those other lengths at 16384. A back end
keeps to the powers of two, vDSP from 4 to 65536 here, and refuses 960 as it refuses any
length outside its range. `fft_accepts<S>(n)` answers for the engine a format has.

### The contract is measured where the hardware is

The own engines are the reference, and their output bits are pinned for each length. A
back end's bits are its own. What it owes is the rest of the contract, and the parity
battery (`tests/test_fft_backend.cpp`) runs it for every format a build gives a back end:
the packing, the exp(-i) forward and its growth, the inverse's exponent, the boundary
checks, the range `from_spec()` states, plans that are constants and scratch that is only
scratch, and the distance from the `double` engine.

That distance is a number for each back end. The M55's Helium `float` measures at most
1.59e-7 of the peak forward, 1.65e-7 inverse and 3.58e-7 on the round trip, from 32 to
4096 ([CI run 46297630453](https://github.com/tap/catenae/actions/runs/46297630453)).
vDSP's `float` measures at most 2.31e-7 forward
([CI run 46282687831](https://github.com/tap/catenae/actions/runs/46282687831)).

Three CI jobs run the whole battery over the back ends: "Cortex-M55 with CMSIS-DSP
(QEMU)" for `float`, `q15` and `q31` on Helium, "Cortex-M33 with CMSIS-DSP (QEMU)" for
`q15` and `q31`, and "macOS AppleClang with vDSP" for `float` and `double`. All three
passed in CI run 46297630453, linked above.

### What was given up

- **Pinned bits.** A back end's output is held to a tolerance, not to a checksum.
  Accelerate is the system's: a macOS that moves the floors is a measurement to record.
- **The `q31` floor.** CMSIS-DSP has no block-floating inverse, so its `q31` round trip
  is fixed scaling both ways: -91.4 dBFS at 4096 on the M55 and -92.0 on the M33, about
  6 dB worse for each doubling (`RoundTripFloorPerLength`, CI run 46297630453). The own engine's
  block-floating inverse measures -142.8 dBFS at 4096, on white noise
  (`ctest -R Q31RoundTripFloorPerLength -V`). The `q31` `istft`'s floor is a number for
  each back end.
- **vDSP's `double` floor.** On Apple Silicon the FFT FIR measures 1.11e-15 of full
  scale and the STFT pair at most 1.44e-15, Blackman-Harris at 512 and 256, where the
  own engine's are 3.2e-16 and 8.9e-16 (CI run 46282687831).
- **Flash.** CMSIS-DSP's tables are linked whole, since its inits name every length's:
  329,792 bytes of the M55 battery's image.
- **An allocation at load, on Apple.** One vDSP setup for each format, of length 65536,
  is made before `main` and shared read-only, so no transform allocates. It is a
  recorded exception to the no-heap rule, on Apple hosts only (DEV-010).
- **An engine chosen per chain.** A format has one engine for the whole build.

The cards are on the pages of [`fft.h`](api/fft_8h.html) and
[`stft.h`](api/stft_8h.html).
