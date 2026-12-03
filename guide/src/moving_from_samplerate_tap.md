<!-- Copyright 2026 Timothy Place and the catenae contributors -->

# Moving from SampleRateTap

The filters do not change, and in `double` and fixed point neither does a bit of their
output. catenae carries
SampleRateTap's designs, kernels and machines by copy, from SampleRateTap at commit 4496888
and DspTap at 4b30a02 (`NOTICE.md` records both), into one namespace, `catenae`, in C++17.
What changes is the shape around them: a converter object becomes a constant, a state and a
workspace; a profile becomes a type; a call names the memory it runs on; and `float` adds
up in `float`.

This page covers the two synchronous engines, `tap::sr::rational` and `tap::sr::bridge`.
Each has a page of its own for a reader starting fresh:
[Changing the rate within a family](rate_within_a_family.md) and
[Between 44.1 and 48 kHz](between_44k1_and_48k.md). The asynchronous engine,
`tap::sr::async`, is a junction in catenae, and what changes for it is in
[Two clocks](two_clocks.md#moving-across-from-sampleratetap).

## What stays the same

- **Nothing routes by rate.** Neither library has an `(in_hz, out_hz)` lookup. The caller
  names the ratio as a type.
- **The ratios.** Within a family a ratio is L/M, each a product of twos and threes.
  Between the families it is 160/147 or 147/160.
- **The four profiles' numbers.** 70 dB with the passband to 1/3, 3/8 and 19/48 of the
  chain's lowest rate, and 120 dB to 5/12: at 48 kHz, 16, 18, 19 and 20 kHz.
- **The coverage divisor rule.** A stage in a chain is designed for where it sits, by
  SampleRateTap's rule.
- **Exact latency.** A FIR stage's latency is an exact fraction of output frames.
- **Channel counts** are compile-time in both.

## An object becomes a constant and a state

In SampleRateTap a converter is an object: `tap::sr::rational::converter<2, down2> down;`.
Its constructor designs the filter from a run-time `profile`, in double arithmetic, into
tables held in `std::vector`s, and the object then holds its history and its position. The
constructor can throw `std::invalid_argument`; `validate(profile)` gives the same verdict
as a `const char*` for a build without exceptions.

In catenae the stage is a *configuration*, a small trivially copyable constant:
`catenae::down2<float, 2>{}`. Its design is a table generated when the library is built,
and it sits in ROM. What an instance remembers is a separate *state*, a plain aggregate with no
constructor, which can live in `.bss`. What a call needs as scratch is a *workspace*, one
for each thread. `reset(state)` is called once before the first use.

```cpp
{{#include ../../examples/rate_within_a_family.h:family}}
```

Nothing allocates and nothing throws. There is also nothing to validate: a ratio outside
the charter, or a profile that is not one of the four, does not compile.
[Where memory lives](where_memory_lives.md) explains the three parts.

## A profile becomes a type

SampleRateTap's profiles are values: `profile::economy()`, `balanced()`, `transparent()`,
`super_economy()`, and custom profiles searched at construction. catenae's are the types
of [`profile.h`](api/profile_8h.html): `catenae::super_economy`, `economy`, `balanced` and
`transparent`. `economy` is the default. There are four, and there is no custom profile.

## The names

A stage's sample type is its first template argument, and is always written: `float` has
no shorter name. SampleRateTap's `_q15` and `_q31` aliases become that argument
(`catenae::rational<catenae::q15, Ch, Ratio>`), and catenae adds `double` and `q4_27`,
Q4.27, which runs as Q31's words.

| SampleRateTap, `tap::sr::rational` | catenae |
|---|---|
| `converter<2, down2>` | `down2<float, 2>`; at another profile `down2<float, 2, balanced>` |
| `converter<1, ratio2over3>` | `rational<float, 1, ratio_t<2, 3>>` |
| `converter_q15<Ch, R>`, `converter_q31<Ch, R>` | `rational<q15, Ch, Ratio>`, `rational<q31, Ch, Ratio>` |
| `chain<2, up2, ratio4over3>` | `rational_chain<float, 2, economy, ratio_t<2, 1>, ratio_t<4, 3>>` |
| `down4_down4_down3<float, 1>` | `down4_down4_down3<float, 1>`; in full, `down4_down4_down3<S, Ch, Profile>` |
| `down_by8<float, 2>` | `down_by8<float, 2>` |
| `iir_converter<2, down2>` | `iir_down2<float, 2>` |
| `iir_converter_near_linear_q15<2, up2>` | `iir_up2<q15, 2, economy, 1, iir_phase::near_linear>` |
| `iir_down_by<float, 1, iir_phase::near_linear, 16>` | `iir_down_by<float, 1, 16, economy, iir_phase::near_linear>` |
| `guard_band_filter<float, 2, guard_phase::nonlinear>` | `guard_band<float, 2, half_band_kind::nonlinear>` |

Four things in the table need a sentence each.

- `ratio_t<L, M>` is the ratio type. Where SampleRateTap's stage takes a design divisor,
  catenae's takes it after the profile: `rational<S, Ch, Ratio, Profile, Divisor, Slack>`.
  The divisor is 1 by default.
- In `rational_chain` the profile comes before the ratios. Each stage is designed at the
  divisor the rule computes, when the type is formed.
- SampleRateTap constructs its guard band filter with
  `guard_band_settings::economy(half_band_kind::nonlinear)`. In catenae the half-band kind
  it serves, the profile and the form (`guard_phase::nonlinear` or `linear`) are template
  arguments. The custom form designed at run time is not carried.
- `Slack`, SampleRateTap's 64 spare frames on each history line, is the last template
  argument of `resample`, of `rational` and `up2` to `down8`, of `guard_band`, and of
  `bridge`, `bridge_to_48k` and `bridge_to_44k1`. It is 64 by default. The recursive
  half-bands, their cascades and the chains have no such argument.

| SampleRateTap, `tap::sr::bridge` | catenae |
|---|---|
| `converter_to_48k<2>` | `bridge_to_48k<float, 2>` |
| `converter_to_44k1<2>` | `bridge_to_44k1<float, 2>` |
| the `_q15` and `_q31` forms | the same names, with `q15` or `q31` first |
| `converter_to_96k`, `converter_to_88k2`, `converter_to_192k`, `converter_to_176k4` | none |
| a chain through bridge, written by the caller | `bridge_chain<S, Ch, Profile, Ratios...>` |

The rate-scaled types have no counterpart because the ratio is the type: 160/147 or
147/160, and nothing else. A profile's edges are fractions of the rate, so 88.2 kHz to
96 kHz runs the same `bridge_to_48k`, with the same coefficients.

A chain across the families is one type. Exactly one of its ratios is bridge's, and each
rational stage is designed at SampleRateTap's coverage divisor: a stage below the chain's
lower end is designed at the divisor 147/160, its passband tightened by that fraction.

```cpp
{{#include ../../examples/between_44k1_and_48k.h:across}}
```

## The calls

A call is made on a chain. A single stage becomes one with `catenae::chain(stage)`, and
stages join with `|`. `catenae::memory_of<T>` holds a chain's state and its workspace
together.

| SampleRateTap | catenae |
|---|---|
| `process(in, n_in, out)` | `process(state, workspace, in, out)`, or `process(memory, in, out)` |
| `outputs_for(n)` | `outputs_for(state, n)`, exact from the current state; `max_outputs_for(n)`, a compile-time bound |
| `frames_needed(n)` | `frames_needed(state, k)` |
| `flush(out)` with `flush_output_frames()` | `flush(memory, out)`, resumable, with `tail_frames()` and `practical_tail_frames()` |
| `latency_output_frames()` | `exact_latency`, a compile-time ratio in output frames |
| `pull(out, n, pop_fn)` | none on a stage: `frames_needed` gives the exact input for k outputs |

A block whose length is a whole number of the chain's input group can be passed as
`std::array`s, and the compiler checks both sizes. The group is one frame for the
half-band up, so a callback of 64 frames qualifies.

```cpp
{{#include ../../examples/rate_within_a_family.cpp:callback}}
```

For bridge to 48 kHz the group is 147 frames. A block of any other length goes through
spans, and its sizes are checked at run time.

```cpp
{{#include ../../examples/between_44k1_and_48k.cpp:callback}}
```

`exact_latency` is on every FIR stage and chain. A recursive stage's latency is nominal
only: `latency()` returns a nominal value and its deviation, and `has_exact_latency` is
false. [Bursts and buffering](bursts_and_buffering.md) covers input groups and the exact
pull.

## The numbers

In `double`, Q15 and Q31, catenae's output is SampleRateTap's, bit for bit: the stages,
the chains, the recursive stages, the guard band filter and bridge. The battery pins this
with fingerprints of SampleRateTap's own stages at 4496888, in
`tests/support/rational_fingerprints.h` and its siblings, which
`tools/reference/srt_rational_fingerprints.cpp` makes. Q4.27 gives Q31's words.

`float` is the exception, by design. SampleRateTap's float bridge accumulates in `double`.
catenae's `float` accumulates in `float`, in four partial sums (the plan's decision D36).
`float` is therefore held to catenae's `double` within a measured floor, and is not
bit-identical to SampleRateTap's. The floors are measured in the notebooks of
[Changing the rate within a family](rate_within_a_family.md) and
[Between 44.1 and 48 kHz](between_44k1_and_48k.md).

## The C ABI

SampleRateTap's C ABI is handle-based and runs any channel count. catenae's is written for
each notebook, each entry a fixed type, as `docs/contracts/c_abi.md` describes. It is not a
general C API.

## What was given up

- A profile designed at run time, and the guard band filter's custom form.
- The rate-scaled bridge types, which the one ratio replaces.
- `pull` with a callback, which `frames_needed` replaces.
- Bit-identical `float` against SampleRateTap, for arithmetic that stays in `float`.

The cards are on the pages of [`resample.h`](api/resample_8h.html),
[`rational_chain.h`](api/rational__chain_8h.html),
[`iir_halfband.h`](api/iir__halfband_8h.html), [`guard_band.h`](api/guard__band_8h.html),
[`bridge.h`](api/bridge_8h.html) and [`bridge_chain.h`](api/bridge__chain_8h.html).
