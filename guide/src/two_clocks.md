<!-- Copyright 2026 Timothy Place -->

# Two clocks

Two devices that each keep their own time are joined by `async`, the asynchronous
converter. It is a junction that measures the ratio of the two clocks from its own
backlog and resamples the stream by that ratio, so the backlog stays where it was set.

This chapter's constraint is two crystals. A USB or network stream and the local audio
device are both nominally 48 kHz. Each counts its frames with its own oscillator, the two
differ by tens to hundreds of parts per million (ppm), and the difference drifts.

## What you would naturally write

The `handoff` of [Threads and clocks](threads_and_clocks.md): one thread pushes the
stream's frames into a ring, the device's callback pulls them out, and the ring holds
enough backlog for both.

```cpp
{{#include ../../examples/two_clocks.cpp:naive}}
```

The stream pushes 48 frames each millisecond of its clock. The device pulls 64 frames
each callback of its own. Both say 48 kHz, so the ring should hold about its target
for as long as the product runs.

## What it costs on the target

The example sets the stream's clock 200 ppm fast, then 200 ppm slow, and runs two
minutes of each. It runs both clocks on one thread, whichever is due next, so every
count is the same on every run.

```text
handoff, +200 ppm, 120 s: 0 underruns, 0 overruns, 10 resyncs, the first at 8.3 s; 96 frames held at the end
handoff, -200 ppm, 120 s: 17 underruns, 0 overruns, 0 resyncs, the first at 6.7 s; 0 frames held at the end
```

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/examples/catenae_example_two_clocks
```

A fast stream delivers 9.6 frames a second more than the device takes, and the fill
climbs by that much. The ring lets it climb to its target and two pushes, 224 frames. A
pull that finds more is a resync: it drops the oldest frames above the target and pays
out from there. The first comes at 8.3 s, and there are 10 in the two minutes. The
fill stays no more than two pushes above the 128 frames asked for, and no push overruns.
The price is the frames dropped. A slow stream drains the ring instead. It runs dry at
6.7 s, fills to its target, and runs dry again every 6.7 s or so: 17 underruns.

Each resync or underrun is a discontinuity in the audio: frames dropped on the fast
side, silence on the slow one. Between them the ring plays the stream's samples at the
device's rate, so the pitch is wrong too: the notebook finds the stream's 997 Hz coming
out at 996.80 Hz.

No capacity, target or push repairs this. A larger target makes the underruns rarer and
a larger push the resyncs, and each one is larger when it comes. The two sides disagree
about how long a frame lasts, so the number of frames has to change, and a ring can only
drop some or pad with silence.

## What catenae does instead

```cpp
{{#include ../../examples/two_clocks.cpp:converter}}
```

The same capacity, target and push, and the same two runs:

```text
async, +200 ppm, 120 s: locked at 2.39 s, quiet at 5.94 s, estimate +200.00 ppm over the last 10 s; 0 underruns, 0 overruns, 0 resyncs; backlog within 5.3 frames of 128 once locked
async, -200 ppm, 120 s: locked at 1.59 s, quiet at 4.52 s, estimate -200.00 ppm over the last 10 s; 0 underruns, 0 overruns, 0 resyncs; backlog within 4.7 frames of 128 once locked
```

`async` has three parts.

- **A ring**, like the handoff's: `push` on one thread, `pull` on the other.
- **A fractional resampler.** For each output frame it advances its read position by
  1 + the estimate input frames, and interpolates there with a polyphase filter bank
  held in ROM. There are four banks, `async_fast`, `async_balanced` (the default),
  `async_program` and `async_transparent`.
- **A servo.** On each pull it compares the backlog with the target and moves the
  estimate. It runs in `float` and has three stages: acquire, 10 Hz wide; track, 1 Hz;
  quiet, 0.05 Hz. "Locked" above is the first pull in track. Neither run falls back.

At the start it pays out silence until the backlog holds the target and the frames the
bank's taps span. It discards the oldest frames above that, as a handoff does, then fades
in over 64 frames. At an underrun it returns the frames it made and then silence, counts
one, and fills again with its estimate kept. A push that does not fit keeps what fits. If
the backlog reaches the high water it drops to the target, which is counted as a resync.

Any thread may read its report: the phase (`filling`, `acquire`, `track`, `quiet`), the
estimate in ppm, the smoothed backlog, and the three counts.

A target serves pulls of up to Target - Push - 8 frames, here 72. Behind `fed_by` that
is checked when the type is formed, and `tests/compile_fail/async_target_too_small.cpp`
pins the refusal. The configuration is the template arguments and a servo made by
`make(rate, spec)`, a constant expression. The state is plain storage, at rest when
zero, static, with no heap. One thread per side, as for every junction (AOU-001).

### Its own cost

A handoff is a copy. The converter filters every frame. CI's Bench run 46501240530
counted a stereo `async<float, 2, 1024, 200, 64>` on the balanced bank, with pushes and pulls
of 64 (`scripts/icount.py`). On the Cortex-M33 a stereo float frame costs 849
instructions, and the worst pull of 64 frames 55,103, which is 861 a frame. Q15 costs
1.20 times float and Q31 2.08 times. On the soft-float M4, float costs 13.6 times Q15.

Bench run 46506627307 measured its sizes on the M33 (`scripts/ceilings.py measure`).
The state is 9,128 bytes, the ring of 1,024 stereo frames among them. `push` reaches 48
bytes of stack and `pull` 160. `pull` is 2,492 bytes of code, and the bank is 49,152
bytes of read-only data. The float image links no software `double`
(`link_gate.AsyncImageHasNoSoftwareDouble`).

The card's quality is measured with a frame a push and a frame a pull, at +200 ppm, on
the last second of 40 s of a 997 Hz sine at half scale. The balanced bank gives 142.3 dB
in float, 158.2 in double, 76.1 in q15 and 158.1 in q31 (`ctest -R ConverterQuality
-V`). Float, q15 and q31 are each no less than SampleRateTap's converter there, less
1 dB.

### What was given up

- **The block beat.** A push of 48 and a pull of 64 beat. At 200 ppm the stream gains
  9.6 frames a second, and the backlog a pull sees steps by 16 frames, the largest
  block that divides both 48 and 64, every 1.67 s.
  The servo cannot tell that step from the clocks moving, so the estimate follows it.
  Once quiet it swings from +180.07 to +216.30 ppm about the true 200 (the notebook, 60
  to 120 s), and the output's timing stays within 8 µs of its mean, 0.38 of a frame. A
  one-second sine fit counts that as error: 48.6 dB at 997.01 Hz, float and q15 alike,
  where the card's frame-by-frame scenario gives 142.3 dB. A larger step at a slower
  beat swings it further: 32 beside 32 steps by 32 frames every 3.33 s. The card pins 48 beside 64 within 25 ppm and 32 beside 32 within
  150 (`async.WholeBlocksThatBeatSlowlyMoveTheEstimate`). Frame-sized or fast-beating
  pushes and pulls do not have it.
- **A lock in every case.** It may stay in acquisition, still served, where pulls and
  pushes repeat only every few thousand frames (31 beside 32), at 500 ppm or more with
  block pushes, or behind a block larger than its request. Wrap that block in
  `steady<>`.
- **A fixed latency.** Nominally it is the target plus the bank's group delay. Once
  locked it is within a push and 8 frames of that.
- **A copy's price.** The counts and the bank above, against a ring's copy.

### Moving across from SampleRateTap

The converter is SampleRateTap's, ported. Its servo's source calls the beat above the
loop "phase-tracking the block beat as benign latency breathing". In SampleRateTap's own
converter, 48 beside 64 at +200 ppm is still acquiring on every pull of the last 20 s
of 60. Its estimate swings between its clamps of ±1,500 ppm, at 43.1 dB by the same
fit, with no underrun (`tools/reference/srt_async_blocks.cpp`, built and run out of
tree against SampleRateTap at 4496888; its header gives the command). What differs:

- **The target** is a template argument, and the largest pull is checked when the type
  is formed. SampleRateTap raises its effective target at run time when it sees a
  larger pull.
- **The state** is plain static storage with no constructor. SampleRateTap's converter
  holds `std::vector`s, designs its bank when constructed, and throws on a bad
  configuration.
- **The banks** are the same four, bit for bit, as tables in ROM. Any other is made by
  `make()` into the caller's storage, and a bad spec is a `status`.
- **The servo** is rewritten in `float`. SampleRateTap's is `double` and calls `exp` on
  every pull, some fifty software-double calls on a Cortex-M33. Its constants are in Hz
  and seconds, and `make(rate)` turns them into per-frame poles. The three stages and
  their bandwidths are SampleRateTap's. Both promotions are judged on the quiet cascade.
- **The report** is six 32-bit words, each read on its own. SampleRateTap's status has
  `filling`, `acquiring` and `locked`, a `double` estimate and 64-bit counters.
- **The formats** are float, double, q15, q31 and Q4.27, where SampleRateTap has float,
  Q15 and Q31. The resampler's fixed-point output is SampleRateTap's bit for bit.

The cards are on the pages of [`async.h`](api/async_8h.html),
[`async_servo.h`](api/async__servo_8h.html) and [`async_bank.h`](api/async__bank_8h.html).
What every junction promises is on [the junction contract's page](api/junction_contract.html).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/two_clocks.ipynb) measures this page's numbers again, on the shipping code.
