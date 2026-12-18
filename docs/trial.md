<!-- Copyright 2026 Timothy Place -->

# The TapTools trial's findings (PLAN.md section 10, CG)

The audit of 2026-12-01 (finding 41) advised against a whole fork of TapTools and for a trial
of three kernels, each chosen because it forces a design catenae had left open: `svf` (a
signal-rate control, many parameters), `delay` (a length set at run time) and `vco` (a
source). Each was written as a throwaway skeleton on catenae's contracts, in the manner of CF's
(`docs/fit.md`), in a directory of its own, `trial/`. The `svf` was removed when the library's
own state-variable filter landed (D58, `docs/design/svf.md`), the `vco` when the library's
oscillator did (D62, `docs/design/oscillator.md`), and the `delay`, with the directory, when the
feedback delay did (D68, `docs/design/feedback_delay.md`), each written from the literature and
not from the trial. This page is what the trial found: the record behind D61, D62 and D67.

The skeletons and their tests are in the history: `681de78` is the last commit on `main` that
holds `trial/`, with the delay alone, and every command below is run there, configured with
`-DCATENAE_BUILD_TRIAL=ON` (which needed the battery), into one GoogleTest target labelled
`trial`:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TRIAL=ON
cmake --build build
ctest --test-dir build -L trial --output-on-failure
```

With a TapTools checkout that build also compared the stage with TapTools' own kernel, sample
for sample (`trial/taptools/compare_with_taptools.cpp`, at C++20, which TapTools needs):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TRIAL=ON \
      -DCATENAE_TRIAL_TAPTOOLS=/path/to/TapTools -DCATENAE_TRIAL_DSPTAP=/path/to/DspTap
cmake --build build --target catenae_trial_compare && build/trial/catenae_trial_compare
```

CI never built the trial: it was a record, and the comparison needed a checkout CI does not
have. What was carried from where was in `NOTICE.md` (TapTools at `a2b2260`). The delay's
arithmetic is carried on, as a model in `double`, in the feedback delay's test support
(`tests/feedback_delay_support.h`), whose battery compares the stage with it
(CAT-FEEDBACK-DELAY-016); `NOTICE.md` records that.

| File | What it was | TapTools' | Lines |
|---|---|---|--:|
| `trial/taptools/ramp.h` | the kernels' parameter ramp as a plain state | the `ramp` in each kernel | 90 |
| `trial/taptools/delay_line.h` | the delay line: Hermite or truncated, feedback through a DC blocker, equal-power mix, with and without a signal-rate time | `delay.h`'s `line`, 419 lines with `multitap` | 287 |
| `trial/taptools/test_taptools.cpp` | the battery: the generic harness on the delay and its own numbers | | 2 tests |
| `trial/taptools/compare_with_taptools.cpp` | the comparison with TapTools | | 5 scenarios |

Left out by decision of the trial, and not because it would not fit: `multitap`. While the
oscillator was there, its sixteen presets (T7) and `process_at` were left out too.

## What was measured

The comparison, GCC 13.3, `-O2 -ffp-contract=off`, against TapTools at `a2b2260` and DspTap at
`b26a7db`. Each scenario is 7,680 frames in 64-frame buffers with three changes of parameters
on the way, at 44.1, 48 and 96 kHz. Its 96 scenarios of the filter (ten modes by three orders by
three rates, two channels, and a signal-rate cutoff at two orders) went with it; in `double`
each was bit for bit, and in `float` its largest distance from TapTools' `double` was 3.9e-7 to
2.3e-4. The oscillator's 51 (seven shapes, plain and with drift, jitter, vibrato and
imperfection, and with FM and sync, at three rates) went with the `vco`; in `double` each was
bit for bit, and in `float` its largest distance was 2.9e-4 to 0.44. What is left:

```
build/trial/catenae_trial_compare | tail -1   # at 681de78
CATENAE_TRIAL_COMPARE scenarios_failing=0
```

| Kernel | Scenarios | In `double` | In `float`, the largest distance from TapTools' `double` |
|---|--:|---|---|
| `delay`, Hermite, three rates | 3 | bit for bit | 0.041 to 0.069 |
| `delay`, truncated | 1 | bit for bit | 2.45 |
| `delay`, signal-rate time | 1 | bit for bit | not run |

Sizes on x86-64 (`sizeof`): a 4,800-frame mono `delay_line`'s state is 19,276; the oscillator's
`vco_design<double>` was 152 bytes.

## What fits as written

- **Each kernel was a stage, or a generator, with no change to a contract.** The generic
  harness passed on all of them unchanged (reset from garbage storage, exact counts, the
  arrival numbers, bit-identity under any split into calls), and in `double` each was TapTools'
  output bit for bit, as the delay was to its removal.
- **Targets are the configuration and ramps are the state.** TapTools keeps a parameter's
  target and its ramp in one object. Here a design holds the targets (D34) and the state the
  ramps; `run` compares the two before its first frame and starts a ramp where they differ, so
  a change takes effect at the next call (D44). That is where a host calls a setter.
- **Many parameters cross a thread as one value.** A design is trivially copyable, and the
  oscillator's was 152 bytes, so a mailbox of its design carried all thirteen of its parameters
  in one post, and the audio thread applied them with one `set_design`. The filter's host showed
  it through a `mailbox` and went with the filter, and the oscillator went with the `vco`.
- **A run-time rate is `from_spec(params, rate)`.** Nothing about the rate is in a type.
- **A run-time channel count is one mono configuration over as many states** (D42), with one
  workspace for the thread (D50). The filter's host did it for three channels, its output the
  three-channel filter's bit for bit, and went with the filter. A host that has each channel as
  its own vector, as Max has, passes each vector to the mono stage as it is: there is nothing to
  interleave.
- **A feedback loop inside a stage is just a stage.** The delay's loop is its own business.
- **The oscillator, free-running, was a generator** (D55), and `emit` put it at the head of a
  chain that ran over the buffer it filled, in vectors of any size. The library's `oscillator`
  is one too.
- **Nothing in the kernels needed C++20.**

## Findings

Each was the maintainer's to decide, and each is decided or answered below. None was worked
around by changing a contract.

- **T1. A setter is an event in TapTools and a value here.** TapTools' `set_param`, called
  again with the same target while a ramp runs, starts the ramp again from where it is. A
  design that equals the one before it changes nothing. The comparison's first run called the
  setters before every buffer and 13,952 of 15,360 samples differed; sending each change once,
  as a wrapper does, none did. The same seam showed in the oscillator: a new frequency re-armed
  the vibrato's onset, which is "a note began", an event. A configuration has no way to say
  that the same value was set again. If catenae is to carry events, they are a control input
  (T2) or a count in the design that the stage watches; which is a decision.
- **T2. A control signal is a channel of the audio port.** The delay time, FM and sync each
  ride as one more channel of the input, as the filter's cutoff did, and it works. What it
  costs:
  1. the port has one sample format, so a control beside fixed-point audio, or at another
     rate, cannot be written;
  2. the ports differ, so the stage is no longer in place;
  3. a host that has the control as its own vector must interleave it with the audio first (a
     copy a frame), or the stage must take a planar port;
  4. the channel carries Hz or milliseconds, so the design must hold the rate.
  Whether a control deserves a port kind of its own is open.
- **T3. A kernel that is a generator when nothing is patched in and a stage when something is,
  is two types.** `vco` and `vco_driven` shared every line of arithmetic and differed in their
  contract. It was small to write, and the host picked between them, as it picks a channel count.
  Answered by D61 and D62: a generator may declare controls, and the library's `oscillator` is
  one template whose controls are a parameter (`docs/design/oscillator.md` 4.1).
- **T4. A run-time order fits.** The filter's order is a number of the design and the state is
  sized for the largest, four sections. A change of order is a `set_design`, not a new type.
  The library's `svf` (D58) took the other way: its sections are a count of its type, as
  `biquad`'s are.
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
  with a stored design. It belongs to the wrapper, and was left there; the library's
  `oscillator` has none either (`docs/design/oscillator.md` 2.1).
- **T8. In `float` these are the same algorithms and not the same output.** TapTools is
  `double` throughout and calls `tan` every frame the cutoff moves, and `pow`, `exp2`, `sin`
  and three `exp` every frame of the oscillator. The trial's `float` profile ran, and the
  figures above are how far it landed: a filter to 2.3e-4, a Hermite delay on noise to 0.07 while
  its time ramps, a truncated delay to 2.45 where a rounding picks another sample, an
  oscillator to 0.44 because a `float` phase drifts (what `tone`'s integer phase is for). And a
  `double` stage joins nothing: `convert` is among `float` and the fixed formats (the audit's
  finding 39). On catenae's targets these kernels want designing again, with an integer phase
  and coefficients computed at a control rate, more than they want porting. The filter was
  (D58): a designer makes its coefficients between calls in the stage's own type, the stage
  ramps to them, and nothing on the audio path calls the maths library. The oscillator was too
  (D62), over a 32-bit integer phase.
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
  parameters. The trial kept it, for the output's sake, while the `vco` was here. It is
  harmless, and it is TapTools' to know about.
- **T11. TapTools flushes small values itself** (`anti_denormal`, each frame); catenae leaves
  that to the host's flush-to-zero (AOU-008). The trial kept the flush, for the bits; the feedback delay's DC blocker flushes nothing. The
  library's `svf` flushes nothing: its exact tail is counted to the level at which the host's
  flush-to-zero can hold its states.
- **T12. Fanning out repeats the coefficient work.** One mono configuration over N states
  carries N sets of ramps and coefficients, so under the filter's signal-rate cutoff `tan` ran
  once a channel where TapTools' `tick()` runs it once a frame. With the channel count in the
  type it runs once. Not measured, and the filter it was found on is gone: the library's `svf`
  has its channel count in its type, and its signal-rate cutoff waits on a control input (T2).
- **T13. No Max external was built.** There is no Max SDK for this platform, so a test's
  `host` stood in for the wrapper: a rate and a channel count known at set-up, a vector size at
  each call, each channel its own vector, a design through a mailbox. It was built on the
  filter and went with it. What a real external adds is attributes that fill the design, and it
  should be built before any of this is called settled.
- **T14. An author outside the library writes a spec's setters and a stage's `from_spec()` by hand.**
  Each of the library's specs has a `with_<member>()` for each member, and each stage whose
  design a designer makes has a static `from_spec()` (CAT-STAGE-015, CAT-STAGE-017), through
  `catenae/detail/with.h` and `catenae/detail/made.h`. Both are `detail`, which the trial is
  was held out of (`scripts/check_detail.py`), as any outside author is. So `delay_params` has no
  setters, nor had the `vco`'s `vco_params`, and their defaults are positional lists (the
  filter's were seven unnamed numbers), and a caller writes
  `delay_line<float, 2, 4800>{*delay_design<float>::from_spec(p, rate)}` where the library's stages
  are `fir<float, 1, 63>::from_spec(spec)`, its `svf` among them. By hand a setter is five lines where
  the library writes three, as `examples/spectral_gate.h`'s `gate_spec` has them, and a
  `from_spec()` about seven where it writes three. `vco_params` held its thirteen values in an array indexed by an
  enumeration, which a setter for a member does not reach. Found by the check of 2026-12-03,
  not by the trial as first written.

## What to decide

1. Whether D55 stands as proposed: the trial used it once (T3) and found nothing against it.
   Decided on 2026-12-09: D55 is accepted with D61, which amends it so that a generator may
   declare control ports.
2. Events (T1) and control inputs (T2), which are one question from two sides. Decided on
   2026-12-09 as D61, *Controls and events* (`docs/design/control.md`).
3. Storage the caller supplies for a state (T5), which is section 13's run-time delay.
   Decided on 2026-12-16 as D67, *Storage the caller supplies* (`docs/design/caller_storage.md`):
   a state views a *backing* the caller gives at the chain's reset, and `delay_line` is its first
   user, with the time and the longest time numbers of its design.
4. Whether `convert` learns `double`, so that the golden model can join a chain (T8).
   Closed on 2026-12-10 with D62: `convert` stays among `float` and the fixed formats, and
   `double` stays the golden model, compared with the other formats by a battery and kept out
   of chains.
5. Whether the two helpers become public, so that a stage of the reader's own has the
   library's setters and `from_spec()` (T14). Decided on 2026-12-10 with D62: `detail/with.h` and
   `detail/made.h` become public, in a change of their own, before the `vco` is removed. Done:
   they are `catenae/with.h` and `catenae/made.h`, which `catenae/stage.h` brings, and the
   example's `gate_spec` writes its setters through `with`; the `vco` went after them.
