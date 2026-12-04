<!-- Copyright 2026 Timothy Place -->

# trial: three of TapTools' kernels on catenae's contracts (PLAN.md section 10, CG)

The audit of 2026-12-01 (finding 41) advised against a whole fork of TapTools and for a trial
of three kernels, each chosen because it forces a design catenae had left open: `svf` (a
signal-rate control, many parameters), `delay` (a length set at run time) and `vco` (a
source). These are those three, as throwaway skeletons in the manner of CF's (`docs/fit.md`). Nothing under
`include/` or `src/` includes them. Built only with `-DCATENAE_BUILD_TRIAL=ON` (which needs
the battery), into one GoogleTest target labelled `trial`:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TRIAL=ON
cmake --build build
ctest --test-dir build -L trial --output-on-failure
```

With a TapTools checkout the build also compares every stage with TapTools' own kernel,
sample for sample (`taptools/compare_with_taptools.cpp`, at C++20, which TapTools needs):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TRIAL=ON \
      -DCATENAE_TRIAL_TAPTOOLS=/path/to/TapTools -DCATENAE_TRIAL_DSPTAP=/path/to/DspTap
cmake --build build --target catenae_trial_compare && build/trial/catenae_trial_compare
```

CI does not build the trial: it is a record, and the comparison needs a checkout CI does not
have. What was carried from where is in `NOTICE.md` (TapTools at `a2b2260`).

| File | What it is | TapTools' | Lines |
|---|---|---|--:|
| `taptools/ramp.h` | the kernels' parameter ramp as a plain state | the `ramp` in each kernel | 90 |
| `taptools/svf.h` | the state-variable filter, clean circuit: ten modes, orders 2, 4 and 8, with and without a signal-rate cutoff | `svf.h`, 637 lines | 378 |
| `taptools/delay_line.h` | the delay line: Hermite or truncated, feedback through a DC blocker, equal-power mix, with and without a signal-rate time | `delay.h`'s `line`, 419 lines with `multitap` | 287 |
| `taptools/vco.h` | the oscillator, twice: a generator, and a stage whose input carries FM and sync | `vco.h`, 625 lines | 464 |
| `taptools/test_taptools.cpp` | the battery: the generic harness on each, their own numbers, and a host shaped like a Max external | | 6 tests |
| `taptools/compare_with_taptools.cpp` | the comparison with TapTools | | 152 scenarios |

Left out, each by decision of the trial and not because it would not fit unless a finding says
so: the filter's driven circuit and its oversampling; `multitap`; the oscillator's sixteen
presets (T7) and `process_at`.

## What was measured

The comparison, GCC 13.3, `-O2 -ffp-contract=off`, against TapTools at `a2b2260` and DspTap at
`b26a7db`. Each scenario is 7,680 frames in 64-frame blocks with three changes of parameters
on the way, at 44.1, 48 and 96 kHz:

```
build/trial/catenae_trial_compare | tail -1
CATENAE_TRIAL_COMPARE scenarios_failing=0
```

| Kernel | Scenarios | In `double` | In `float`, the largest distance from TapTools' `double` |
|---|--:|---|---|
| `svf`, ten modes by three orders by three rates, two channels | 90 | bit for bit | 3.9e-7 to 2.3e-4 |
| `svf`, signal-rate cutoff | 6 | bit for bit | 2.0e-6 to 5.3e-6 |
| `delay`, Hermite, three rates | 3 | bit for bit | 0.041 to 0.069 |
| `delay`, truncated | 1 | bit for bit | 2.45 |
| `delay`, signal-rate time | 1 | bit for bit | not run |
| `vco`, seven shapes, plain and with drift, jitter, vibrato and imperfection, and with FM and sync, three rates | 51 | bit for bit | 2.9e-4 to 0.44 |

Sizes on x86-64 (`sizeof`): an `svf_design<float>` is 32 bytes and a mono filter's state 248;
a `vco_design<double>` is 152 bytes; a 4,800-frame mono `delay_line`'s state is 19,276.

## What fits as written

- **Each kernel is a stage, or a generator, with no change to a contract.** The generic
  harness passes on all of them unchanged (reset from garbage storage, exact counts, the
  arrival numbers, bit-identity under any chunking), and in `double` each is TapTools' output
  bit for bit.
- **Targets are the configuration and ramps are the state.** TapTools keeps a parameter's
  target and its ramp in one object. Here a design holds the targets (D34) and the state the
  ramps; `run` compares the two before its first frame and starts a ramp where they differ, so
  a change takes effect at the next call (D44). That is where a host calls a setter.
- **Many parameters cross a thread as one value.** A design is 32 to 152 bytes, trivially
  copyable, so a `mailbox<svf_design<float>>` carries all of a filter's parameters in one
  post, and the audio thread applies them with one `set_design`.
- **A run-time rate is `make(params, rate)`.** Nothing about the rate is in a type.
- **A run-time channel count is one mono configuration over as many states** (D42), with one
  workspace for the thread (D50). The test's host does it for three channels and its output is
  the three-channel filter's, bit for bit. A host that has each channel as its own vector, as
  Max has, passes each vector to the mono stage as it is: there is nothing to interleave.
- **A feedback loop inside a stage is just a stage.** The delay's loop is its own business.
- **The oscillator, free-running, is a generator** (D55), and `emit` puts it at the head of a
  chain that runs over the buffer it fills, in vectors of any size.
- **Nothing in the three kernels needed C++20.**

## Findings

For the maintainer to decide. None was worked around by changing a contract.

- **T1. A setter is an event in TapTools and a value here.** TapTools' `set_param`, called
  again with the same target while a ramp runs, starts the ramp again from where it is. A
  design that equals the one before it changes nothing. The comparison's first run called the
  setters before every block and 13,952 of 15,360 samples differed; sending each change once,
  as a wrapper does, none did. The same seam shows in the oscillator: a new frequency re-arms
  the vibrato's onset, which is "a note began", an event. A configuration has no way to say
  that the same value was set again. If catenae is to carry events, they are a control input
  (T2) or a count in the design that the stage watches; which is a decision.
- **T2. A control signal is a channel of the audio port.** The cutoff, the delay time, FM and
  sync each ride as one more channel of the input, and it works. What it costs:
  1. the port has one sample format, so a control beside fixed-point audio, or at another
     rate, cannot be written;
  2. the ports differ, so the stage is no longer in place;
  3. a host that has the control as its own vector must interleave it with the audio first (a
     copy a frame), or the stage must take a planar port;
  4. the channel carries Hz or milliseconds, so the design must hold the rate.
  Whether a control deserves a port kind of its own is open.
- **T3. A kernel that is a generator when nothing is patched in and a stage when something is,
  is two types.** `vco` and `vco_driven` share every line of arithmetic and differ in their
  contract. It is small to write, and the host picks between them, as it picks a channel count.
- **T4. A run-time order fits.** The filter's order is a number of the design and the state is
  sized for the largest, four sections. A change of order is a `set_design`, not a new type.
- **T5. The delay's longest time is a template argument, and the first effect ported needs it
  not to be.** TapTools buys the line at `prepare(sr, max_ms)`. Here it is `MaxFrames`: the
  comparison needed a type for each rate (4,410, 4,800 and 9,600 frames for 100 ms), and a Max
  attribute for the longest delay cannot exist. The line is in the state, (`MaxFrames` + 4)
  samples a channel: two seconds at 192 kHz in `double` is 3.07 MB a channel of static storage.
  Section 13 defers "a delay whose length is set at run time"; this is the case for a state
  that views storage the caller supplies, as a table design views a table (D37).
- **T6. An effect with a dry path has no good latency.** The delay reports a nominal latency of
  0, because its dry path is not delayed, and so it is not exact and `parallel` cannot align
  with it by type. Its tail is computed from the design's time and feedback, which the contract
  allows, but with feedback there is no exact tail: the trial reports the practical one for
  both.
- **T7. A preset bank is not a configuration.** Sixteen presets of thirteen `double`s are
  1,664 bytes, past D54's 512. It is also not the stage's: recalling a preset is `set_design`
  with a stored design. It belongs to the wrapper, and was left there.
- **T8. In `float` these are the same algorithms and not the same output.** TapTools is
  `double` throughout and calls `tan` every frame the cutoff moves, and `pow`, `exp2`, `sin`
  and three `exp` every frame of the oscillator. The trial's `float` profile runs, and the
  table above is how far it lands: a filter to 2.3e-4, a Hermite delay on noise to 0.07 while
  its time ramps, a truncated delay to 2.45 where a rounding picks another sample, an
  oscillator to 0.44 because a `float` phase drifts (what `tone`'s integer phase is for). And a
  `double` stage joins nothing: `convert` is among `float` and the fixed formats (the audit's
  finding 39). On catenae's targets these kernels want designing again, with an integer phase
  and coefficients computed at a control rate, more than they want porting.
- **T9. Writing the stages was uneventful.** Each met the contract at the first build, and the
  harness found nothing. The friction was small: the contract's members were about 25 lines a
  stage as first written, and the bases chosen on 2026-12-03 (`one_to_one`,
  `one_to_one_immediate`) now supply the arrival numbers and the counts, so the driven
  oscillator writes `is_in_place` alone, and the filter and the delay write that,
  `has_exact_latency` and their own latency and tail (T6); `-Wfloat-equal` refuses the exact
  comparisons TapTools' ramps are written with (a helper, `same`, stands in); and a reset
  written `st = state{}` builds a second state beside the first, which the delay's reset cannot
  afford and so does in place.
- **T10. The comparison found a quirk in TapTools.** `vco_osc::process()` reads the frequency
  ramp before `step()` advances the ramps, so the pitch runs one frame behind the other twelve
  parameters. The trial keeps it, for the output's sake. It is harmless, and it is TapTools' to
  know about.
- **T11. TapTools flushes small values itself** (`anti_denormal`, each frame); catenae leaves
  that to the host's flush-to-zero (AOU-008). The trial keeps the flush, for the bits.
- **T12. Fanning out repeats the coefficient work.** One mono configuration over N states
  carries N sets of ramps and coefficients, so under a signal-rate cutoff `tan` runs once a
  channel where TapTools' `tick()` runs it once a frame. With the channel count in the type it
  runs once. Not measured.
- **T13. No Max external was built.** There is no Max SDK for this platform, so the test's
  `host` stands in for the wrapper: a rate and a channel count known at set-up, a vector size at
  each call, each channel its own vector, a design through a mailbox. What a real external
  adds is attributes that fill the design, and it should be built before any of this is
  called settled.
- **T14. An author outside the library writes a spec's setters and a stage's `make()` by hand.**
  Each of the library's specs has a `with_<member>()` for each member, and each stage whose
  design a designer makes has a static `make()` (CAT-STAGE-015, CAT-STAGE-017), through
  `catenae/detail/with.h` and `catenae/detail/made.h`. Both are `detail`, which the trial is
  held out of (`scripts/check_detail.py`), as any outside author is. So `svf_params`,
  `delay_params` and `vco_params` have no setters, their defaults are positional lists (seven
  unnamed numbers for the filter), and a caller writes
  `svf<float, 2>{*svf_design<float>::make(p, rate)}` where the library's stages are
  `fir<float, 1, 63>::make(spec)`. By hand a setter is five lines where the library writes
  three, as `examples/spectral_gate.h`'s `gate_spec` has them, and a `make()` about seven
  where it writes three. `vco_params` holds its thirteen values in an array indexed by an
  enumeration, which a setter for a member does not reach. Found by the check of 2026-12-03,
  not by the trial as first written.

## What to decide

1. Whether D55 stands as proposed: the trial used it once (T3) and found nothing against it.
2. Events (T1) and control inputs (T2), which are one question from two sides.
3. Storage the caller supplies for a state (T5), which is section 13's run-time delay.
4. Whether `convert` learns `double`, so that the golden model can join a chain (T8).
5. Whether the two helpers become public, so that a stage of the reader's own has the
   library's setters and `make()` (T14).
