<!-- Copyright 2026 Timothy Place -->

# A filter that moves

A filter's cutoff rarely stays where it was put. A knob turns it, an envelope sweeps it,
an automation lane draws it. This page takes a resonant low-pass on a stereo bus at
48 kHz, +12 dB at its corner, whose cutoff rises from 200 Hz to 8 kHz in a second, and
asks what the filter does between one cutoff and the next. `svf`, the state-variable
filter, is catenae's filter for a design that moves.

## What you would naturally write

You would compute new coefficients when the parameter changes and put them in the
filter. Three versions of that are common. The audio thread reads the cutoff under a lock
and computes the coefficients itself, a `tan` at each change, or at each frame for a
smooth sweep. Or a control thread computes them and the audio thread swaps them in at
its next callback. Or the swap is the whole of it, and the filter runs each buffer at
that buffer's coefficients.

The first has the audio thread wait on a lock, which
[Threads and clocks](threads_and_clocks.md) rules out, and call the maths library on the
audio path. The last is the one this page measures. catenae can say it: a design whose ramp is 0 frames is jumped to.

```cpp
{{#include ../../examples/filter_sweep.cpp:jump}}
```

## What it costs on the target

The example sweeps a sawtooth at 110 Hz through the filter, a new design at each of 750
callbacks of 64 frames. Its `move_to` and `audio_callback` are the control thread's half
and the audio thread's, shown below.

```cpp
{{#include ../../examples/filter_sweep.cpp:sweep}}
```

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_filter_sweep
build/examples/catenae_example_filter_sweep
```

```text
a low-pass at Q 4 swept from 200 Hz to 8 kHz in a second, a design every callback of 64 frames:
  jumping to each design lands -41.1 dB from ramping to it over the callback
  from a control thread through a mailbox, the filter ends at 8 kHz's design: yes
CATENAE_EXAMPLE_DONE ok=1
```

- **A jump at every callback is a buzz.** The jumped sweep is -41.1 dB from the ramped
  one: 750 steps a second, spread over the whole band. The notebook sets both against
  the filter the sweep stands for, one designed in `double` at every frame on the same
  path, in dB:

  | Q | ramped | jumping |
  |---|--:|--:|
  | 0.7071 | -119.1 | -57.9 |
  | 4 | -102.4 | -41.1 |
  | 10 | -92.6 | -31.1 |

  The ramp's distance grows with Q, as the corner's peak does. Jumping is about 60 dB
  further at each.

  ![Jumping to each design sits 53 to 67 dB further from the ramped sweep than the ramp is from a filter designed every frame, at every cutoff of the sweep.](figures/filter_sweep/sweep.svg)

  The figure is the Q 4 row, ten callbacks at a time, 640 frames a point, the cutoff on
  its axis. The buzz is no one moment of the sweep: jumping runs from -52.4 to -35.1 dB
  and the ramp from -114.7 to -96.5, and at every point the gap is 53.3 to 66.9 dB, its
  median 61.4.
- **A design at every frame is not the remedy.** The harness brackets fifteen calls of
  the designer in `float`. Their mean on the M33 is 27,646 instructions and the worst
  41,520; on the M4 without a floating-point unit the worst is 658,530. A stereo frame
  of the filter is 58.8.
- **The direct form loses its gain at a low corner.** A sweep that goes low takes a
  `float` biquad where its coefficients nearly cancel. An order-2 Butterworth low-pass
  at 1e-4 of the rate, 4.8 Hz at 48 kHz, settles from a full-scale step +1.16 dB off
  unity, and -0.98 and -3.13 dB off from steps at -40 and -80 dBFS. The battery prints
  the table, and the notebook prints it again.

## What catenae does instead

The stage runs a *design*, which a *designer* makes from a *spec*. The spec is in the
caller's units; the design holds each section's numbers and the count of frames over
which the stage is to reach them, `ramp_frames`.

```cpp
{{#include ../../examples/filter_sweep.h:filter}}
```

The two ends of the sweep are tables in flash, and the battery checks each against
`from_spec()` on every CI leg. The filter starts from one as a constant, so a static chain
of it is built by constant initialisation and no designer runs at start-up.

The designs between the ends are made while the filter runs, on another thread.

```cpp
{{#include ../../examples/filter_sweep.cpp:mailbox}}
```

`from_spec()` works in the stage's own type, so a `float` filter's designer links no
software `double`, and it runs on the control thread, where its `tan` belongs. The design
crosses in a mailbox, which [Threads and clocks](threads_and_clocks.md) introduces:
neither side waits, and the newest design wins. The audio thread takes it at the top of
its callback and calls `set_design()`, which is allowed between calls and nowhere else.

**The stage ramps to the design it is given.** From the next frame each of a section's
five numbers moves linearly to the new design's over `ramp_frames`. Each frame's number
is computed from the goal and the frames left, never accumulated, so rounding does not
carry and the ramp's last frame applies the new design exactly: from there the output
is, bit for bit, that of a stage whose design never moved (CAT-SVF-007 and CAT-SVF-008
in `requirements/svf.sdoc`). The output does not depend on how the frames were cut into
calls. A design that arrives during a ramp is ramped to from where the filter is.

**With no input, no sequence of designs makes it louder.** The battery gives a silent
filter a new design at every frame for 40,000 frames. The energy in its states grows by
at most 1.95e-7 of itself in `float`, the rounding of its own arithmetic, and not at all
in `double` (CAT-SVF-013).

**Its gain at DC is exact.** Settled on a constant, the form's low-pass node is the
input, with no cancellation among coefficients. At the corner of 1e-4, where the biquad
was +1.16 dB off, one section settles within 0.00065 dB of unity from each of the three
steps (CAT-SVF-005).

**It is the filter it claims to be.** The notebook makes each of the ten responses and
sets the stage's impulse response beside scipy's `freqz` of the biquad its numbers
describe. In `double` they agree to 4.8e-14 of the response's largest gain, and in
`float` to 2.3e-6.

### What a frame costs

The harness runs 1000 callbacks of 64 stereo frames through one section, a Butterworth
low-pass from a table: at rest, and with a new design before every callback over a ramp
of 128 frames, so that every frame ramps. The counts are instructions executed.

| Target | at rest | ramping |
|---|--:|--:|
| `m4-softfp` | 87,652,438 | 134,237,178 |
| `m33` | 3,765,110 | 5,601,083 |
| `m55` | 3,501,113 | 5,591,087 |

The numbers are from
[bench run 47618714793](https://github.com/tap/catenae/actions/runs/47618714793),
the designer's above from
[bench run 53116255737](https://github.com/tap/catenae/actions/runs/53116255737) and the bytes below from
[bench run 47857373010](https://github.com/tap/catenae/actions/runs/47857373010), all
recorded in `bench/README.md`. These
reproduce the M33's counts and then its sizes:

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

- **A stereo frame is 58.8 instructions on the M33 at rest and 87.5 ramping**, 1.49
  times. A frame of a ramp takes one division a section; a stage at rest divides
  nothing, and neither calls the maths library. The example's sweep, a ramp of one
  callback at every callback, pays the ramp's price throughout.
- **The page's filter is 84 bytes of state and 52 of design on the M33.** The callback
  that takes a design and processes is 1,242 bytes of code and reaches 224 bytes of
  stack by the static measure, 180 painted. The image links no software `double`.
- **The same stage runs in `q15`, `q31` and Q4.27**, ramp included. One section at rest
  is 15,185,564 instructions on the M33 in `q15`
  ([bench run 47764007144](https://github.com/tap/catenae/actions/runs/47764007144)) and
  29,418,787 in `q31`
  ([bench run 47727083376](https://github.com/tap/catenae/actions/runs/47727083376)),
  over the same 1000 callbacks. Its card says what each format holds, and
  [Fixed point](fixed_point.md) says when to choose one.

### What was given up

**A small signal far under a large one, in `float`.** An integrator's step is added to a
state near the large signal's level, and a step under half that level's last bit is
lost. A tone at a quarter of the corner, riding on a DC of 0.5 through a low-pass at
1e-3 of the rate, leaves 0.002 dB low when it is 60 dB under the DC and 0.858 dB low at
80, and at 100 it is gone. At a corner of 1e-4 it is 0.810 dB low at 60 and gone at 80
(CAT-SVF-006).

**A redesign still has a transient.** A ramp makes it smaller and does not remove it.
A low-pass at Q 4 under a DC and a tone, moved from 0.005 to 0.02 of the rate: the
largest step between two frames of output, 0.0026 before, is 0.0104 after a jump,
0.0050 over a ramp of one period of the new corner and 0.0030 over ten (CAT-SVF-014).
And with an input, no bound on the states under a moving design is claimed
(CAT-SVF-015).

**The ramp is linear in the filter's own numbers.** They follow frequency closely well
below the rate, and 1/Q, not Q. The stage smooths the way from one design to the next;
the sweep is the caller's series of designs, each exact when its ramp lands. A shelf
part way to another shelf is not a shelf.

**A flush mid-ramp runs long.** The tail the stage reports is the design's it is going
to, and a stage flushed while it ramps needs its ramp's frames more (CAT-SVF-017). An
input that is not finite stays in the states until `reset`; `sanitize` ahead of the
filter keeps one out (CAT-SVF-018).

The cards are on the pages of [`svf.h`](api/svf_8h.html) and
[`svf_design.h`](api/svf__design_8h.html), and the words are in the
[glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/filter_sweep.ipynb) measures this page's numbers again, on the shipping code.
