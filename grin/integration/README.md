<!-- Copyright 2026 Timothy Place -->

# GRIN controller, panel and DSP reference

This deterministic host experiment exercises S10, S11 and the software
part of S17. It uses Catenae's public biquad, gain, frame clock, MIDI play
and queue contracts. The portable GRIN library has no Catenae dependency.
Configure [the optional GRIN consumer](../README.md) in `build-grin` and run

```sh
cmake --build build-grin --target grin_system
ctest --test-dir build-grin -R '^grin_system$' --output-on-failure
```

For the separate Linux GCC battery pass the absolute include directory
containing the configured catenae/config.h and the GRIN checkout to
`sh grin/integration/run.sh /absolute/generated/include /absolute/grin-osc`.
It tests C++17, 20 and 23 at both GRIN check levels, then ASan and UBSan.
The Catenae configuration stays as supplied. The Catenae battery sets the
floating-point environment in this test process.

## One 256-frame trace at 48 kHz

The controller finds a statically declared device on a trusted link, checks
identity and clock uncertainty, compares control semantics and subscribes
through a dual-role panel bridge. The simulated SLIP receiver consumes one
byte per step. The controller and encoder both edit gain. Suppress the first
receipt and retransmit its ID. One target revision is consumed. A second
change from the panel gets the next revision. Both are due 64 frames after
arrival at frame 3. The panel uses the urgent reservation.

| Frame | Expected effect |
|---|---|
| 0 | Low-pass at 1,000 Hz, Q 1, linear gain 1 |
| 67 | UI gain 0.75 then panel gain 0.5, then MIDI note on |
| 94 | Swap to 4,000 Hz and Q 1.5 from the first dated pair |
| 127–128 | Mute frame 127 and unmute on the next window boundary |
| 145–178 | MIDI note off forces silence until note on at 179 |
| 188 | Swap to 2,000 Hz and Q 0.75 from the second dated pair |

A bad second field fails before either parameter is visible. Each valid
transaction carries an owned copy of its precomputed trivially copyable
design. The byte copy is local to this executable and ABI. Never persist or
send it as a wire representation. The audio owner updates both values at the
effective sample and publishes one report to the reverse queue. After
rendering, the control owner applies the reports in order to its host
snapshot. Reconnect uses a fresh session, ignores an old update and reads
back both filter fields at revision 2 and gain at revision 2. The controller
also receives the peak and panel LED state.

The mono impulse train has explicit excitations at both filter cuts. Remove
each swap in turn and compare all preceding samples and the first changed
sample. Compare all callback sizes from 2 through 64 with the one-frame
trace byte for byte. MIDI timestamps enter native play as arrivals. OSC
deadlines split the call before play, so native latency applies only to
the arrivals. This simulation supplies synthetic ticks for each slice.
It does not model a concurrent hardware timestamp reader.

## Render interval

The [Linux callback probe](rt/README.md) measured the calls to dsp.process
in this trace. At each check level it recorded 1,758 calls and 16,896
frames without a monitored allocation, release or lock. Three independent
controls exercised the counters. Device timing remains open.

## Calendar limits

One serialized authority owns the pending calendar. Every reset or
replacement at the same window start needs a fresh epoch, with outstanding readers and
writers quiesced first. Handles bind epoch, window start and sequence and expire at seal. The tests
cover cancellation, replacement, a full ordinary window, urgent admission,
late versus missed cutoffs, stale plans after restart and an update from
48,000 to 48,002.4 frames/s. A pending one-second date moves three frames
after ceiling. A sealed date stays fixed.

A clock sample names one NTP era and a rational rate with denominator
1–10,000 and maximum 192 kHz. The caller supplies expiration and uncertainty.
Four 64-frame windows reserve at most four groups each including one
urgent slot. Submit records pending work. The batch commits and seals all
four windows together or leaves both output and counters unchanged. A
callback intersects at most two windows. All plans in this finite reference
are prepared before rendering. It demonstrates no live scheduling horizon,
clock synchronization service, hardware throughput or deadline guarantee.
A device deployment still needs real arrival capture, measured preparation
and publication margins, interrupt tests, reset under load and device traces.
