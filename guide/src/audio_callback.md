<!-- Copyright 2026 Timothy Place -->

# The audio callback

An audio device asks for its samples a buffer at a time. The driver calls a function of
yours, the *callback*, with a buffer of input and room for one of output, and needs the
output before the device runs out of the last one. That deadline comes round every buffer.

A late buffer is a click, or a gap. So nothing in the callback may take longer than its
worst case allows, which rules out anything that can fail, wait or allocate. This chapter
shows what that does to a filter whose cutoff the user can turn.

The example is a stereo channel strip: a low-pass filter (a Butterworth of order 4) and a
level.

## What you would naturally write

You would keep the cutoff as a parameter, and look at it at the top of the callback. When
it has changed, you call the designer, which turns a cutoff into the filter's
coefficients, and store what it returns. Then you filter the buffer. It is four lines
before the loop.

The designer is given a number from a control, so it can be given a bad one: a cutoff
above half the sample rate has no filter. A designer written for the desktop throws, or
returns an error code the four lines pass on or drop.

On a desktop this is correct, and a profiler would not show it. The designer is calls
to `tan` and `sin` and some matrix arithmetic, in `double`, and runs only when the
control moves.

## What it costs on the target

The target is again the Cortex-M33, whose floating-point unit has `float` and no `double`.
The designer works in `double`, so on this core each of its additions and multiplications
is a library routine. The harness counts the instructions of the designer's worst single
call, `from_spec()`, and measures its stack.

| On the Cortex-M33 | Instructions | Stack, bytes |
|---|--:|--:|
| The channel strip's callback: 64 stereo frames through the filter and a gain | about 4,300 | |
| One `from_spec()`, Butterworth of order 4 | 1,730,097 | 2,656 |
| One `from_spec()`, Butterworth of order 16 | 23,807,555 | 22,448 |
| One `from_spec()`, a single equaliser section (the cookbook's) | 909,244 | 2,600 |

The designers' numbers are from [bench run
53116255737](https://github.com/tap/catenae/actions/runs/53116255737), the callback's from
[45837885047](https://github.com/tap/catenae/actions/runs/45837885047), recorded in
`bench/README.md`. The callback's figure is the `recursive` workload: 1000 buffers cost
4,325,126 instructions. The stack is the static worst path; the measured high-water
equals it at order 4. These reproduce the counts, then the stack:

```sh
cmake -S . -B build-17 -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-17
scripts/icount.py --key m33 --build-dir build-17 --plugin /tmp/libinsncount.so
```

```sh
cmake -S . -B build-size -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-size
scripts/ceilings.py measure --key m33 --build-dir build-size
```

[Measuring](measuring.md) explains the plugin and both scripts.

Read the four lines against the table.

- **Making one design costs about 400 callbacks**, all in the buffer where the control
  moves. No deadline sized for the filter survives that.
- **The cost depends on the core, not on your code.** The Cortex-M55 has `double` in
  hardware, and the same order-4 `from_spec()` is 68,164 instructions there. Code that
  met its deadline on one core misses it on the other, unchanged.
- **The stack is the callback's.** 2,656 bytes at order 4, and 22,448 at order 16, land on
  the stack the callback runs on, often an interrupt's, sized for the filtering.
- **It can fail where nothing can be done.** If the designer refuses the cutoff, the
  callback still owes a buffer. It has no one to report to and no time to ask.

The first three are costs. The fourth is structure: a real failure in the wrong place.

## What catenae does instead

catenae splits the four lines by where each may run. Making a design can fail and is
slow, so it happens off the audio path. Applying one cannot fail and is a copy. The
callback only processes.

```cpp
{{#include ../../examples/audio_callback.cpp:channel_strip}}
```

The callback is one call that returns nothing: 64 frames in are 64 out by the channel
strip's type, and no function of the audio path returns an error. It is `noexcept`, and
catenae is built without exceptions.

`process` does check, in every build, that the input is whole frames and the output has
room: the *boundary* checks, at the edge where a caller's buffers enter. Here the buffers
are `std::array`s, so the compiler makes both checks and the callback runs none.

### A design is a value

The filter stage holds no cutoff. It holds a *design*: the coefficients, already in the
sample type the filter runs in, and the numbers the stage reports (its latency and tails).

![The table design's impulse response in float on a logarithmic axis, its two tails marked at frames 69 and 780, and exactly 0 from frame 380.](figures/audio_callback/tails.svg)

The table design reports two tails: 69 frames, from which its impulse response stays more
than 120 dB below full scale, and 780, from which it is bounded by 2^-118. On a thread
that flushes to zero it is exactly 0 from frame 380.

A design is a small constant, and there are two ways to get one. The channel strip starts
from the first, a table:

```cpp
{{#include ../../examples/lowpass_table.h:table}}
```

These are the coefficients `from_spec()` gives at a cutoff of 0.1, printed once and kept
in flash. No designer runs at start-up, so none need be linked. `from_table` still checks
them, as `constexpr` arithmetic: every coefficient finite, every pole inside the unit
circle. A table that fails initialises no constant, so it does not compile;
`tests/compile_fail/biquad_table_unstable.cpp` is that case.

An image whose designs are all tables links no software `double`. The harness proves it
for this channel strip: `link_gate.RecursiveImageHasNoSoftwareDouble` refuses an image
that links one software-`double` routine.

```sh
ctest --test-dir build-size -L link_gate
```

### `from_spec()` can fail, and says so

The second way is `from_spec()`, when the cutoff is known only at run time.

```cpp
{{#include ../../examples/audio_callback.cpp:redesign}}
```

`from_spec()` takes a spec, here the cutoff, and returns an `expected`: a design, or a
`status` that says why there is none. `catenae::expected` has `std::expected`'s interface,
written for C++17. It and `status` are `[[nodiscard]]`, so the compiler warns if the
answer is dropped, and warnings are errors in catenae's builds.

`retune` runs wherever 1.7 million instructions and 2.7 KB of stack are affordable: a
control thread, or the main loop. A failure there has somewhere to go. The caller can show
it, clamp the control, or ignore it. The callback keeps the design it has.

`stage<lowpass_t>()` reaches the channel strip's one stage of that type, as `std::get<T>`
reads a tuple; none or two of a type does not compile. `stage<0>()` reaches it by
position.

When a channel strip has two stages of one type, each can be given a name, a type of the
caller's: `using trim = catenae::named<struct trim_name, catenae::gain<float, 2>>;` names
a gain `trim`, and `strip.stage<trim_name>()` reaches it. The name adds no byte to the
channel strip and no instruction to a call; the card is on [`named.h`'s
page](api/named_8h.html).

`set_design` copies the design into the configuration. It takes a finished design, so it
has nothing to check or refuse. The new coefficients apply from the next buffer, to the
filter's history as it stands. That is a transient, and the stage's card says so;
smoothing it is [`ramped_biquad`'s](api/ramped__biquad_8h.html) work: that stage ramps
every coefficient to a new filter's over a number of frames its design holds, and is
`biquad` otherwise. The ramp is no sweep.
[Low cuts and high cuts](cuts.md) measures one.

Every stage with parameters is set this one way. The channel strip's gain has a design
too, a `gain_design<float>`: two numbers, a level and a ramp, so no designer makes it, and
`with_level` returns a copy with that one member replaced. With `fader` for
`s_strip.stage<catenae::gain<float, 2>>()`, the level changes as
`fader.set_design(fader.design().with_level(0.5f))`. A designer's spec of more than one
number is written by its members' names the same way:
`fir_lowpass{}.with_cutoff(0.1).with_attenuation_db(60.0)` is the next chapter's.

In a class template that takes its chain's type as a parameter, C++ wants the call written
`m_strip.template stage<trim_name>()`. Two functions need no `template` there:
`catenae::stage<trim_name>(m_strip)` is the same stage, and
`catenae::apply_design<trim_name>(m_strip, design)` is its `set_design(design)`. Both take
a position too.

The example runs the channel strip, retunes it, and asks for a cutoff that does not exist:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/examples/catenae_example_audio_callback
```

```text
a tone at 0.05 through the cutoff at 0.1: 1.00
the same tone after retune(0.02): 0.02
retune(0.7): out_of_range
CATENAE_EXAMPLE_DONE ok=1
```

Frequencies are in cycles per sample. 0.7 is above one half, so there is no such filter,
and `from_spec()` says `out_of_range`.

![The channel strip's low-pass as its table, cutoff 0.1, and as from_spec() returns it at 0.02, in dB on a logarithmic frequency axis, the tone at 0.05 marked on both; 0.7, past one half, is out_of_range.](figures/audio_callback/two_designs.svg)

Each design is 3.01 dB down at its cutoff. The tone at 0.05 is below the table's cutoff
and loses 0.01 dB, and above the retuned design's and loses 32.1 dB: the example's 1.00
and 0.02.

`set_design` is called *between* callbacks, never during one. Here one thread does
everything, so that holds by construction. When the control is on another thread, the
design crosses in a mailbox, which [Threads and clocks](threads_and_clocks.md) shows, and
the audio thread applies it at the top of its callback.

### One thing the host must do

A recursive filter fed silence decays toward zero, and on the way its state passes through
*subnormals*, the very small values just above zero. Some processors compute with them far
more slowly. That is a callback whose cost depends on its data, which a deadline cannot
allow.

The cure is a mode of the processor, set per thread: flush subnormal results to zero. It
belongs to the host, which owns the thread. catenae never sets it.

```cpp
{{#include ../../examples/flush_to_zero.h:host}}
```

A host calls this once on each audio thread, before the first callback. The build states
what the host does, with `CATENAE_FLUSH_TO_ZERO`, on by default. At the *audit* check
level, a build option for testing, every recursive stage compares the thread's setting
with that statement on each run, and stops in the check handler (`check::flush_to_zero`)
if they differ. The shipping check level, *boundary*, reads nothing.

### What was given up

A cutoff cannot be set in one call from anywhere. It is two steps in two places, and the
program needs a place off the audio path to run the first. A table design is a constant
someone generated and must regenerate when the filter changes. And the filter does not
ramp between designs.

The cards are on the pages of [`biquad.h`](api/biquad_8h.html) and
[`biquad_design.h`](api/biquad__design_8h.html), with `from_spec()`'s cost at orders 2, 4,
8 and 16, and `expected` is on [`expected.h`'s](api/expected_8h.html).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/audio_callback.ipynb) measures this page's numbers again, on the shipping code.
