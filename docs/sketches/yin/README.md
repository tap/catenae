<!-- Copyright 2026 Timothy Place -->

# The YIN sketch

Throwaway evidence for `docs/design/yin.md`, as `docs/sketches/taps/` is for `docs/design/taps.md`:
nothing in the library builds on it, and nothing is copied from it unread. It goes when the design's
last pull request lands.

It is the detector whole, over the library's public headers, with the chain a caller puts ahead of it
(`sanitize`, a cascade by 2, 3, 4, 8 or 16 that brings any rate near 12 kHz, a Butterworth low-pass);
a model of the paper in double, written from the papers alone; and the programs whose output, kept in
`out/`, holds every number the design quotes.

| File | What it is |
|---|---|
| `yin_sketch.h` | `sketch::yin<S, Ch, Longest, Hop, Window>` in `float` and `double`, with `yin_spec<S>`, `yin_design<S, Longest>` and `yin_result<S>`. Steps 1 to 5 of the paper; a constant table of 32 rows of 16 weights reads step 5's place, and step 6 is left out. No maths library, and no `double` in a `float` detector. Two macros, for the measurements alone: `YIN_FLOOR` scales the floor under a dip's running sum, 0 for none, and `YIN_SINC_DEPTH` reads a dip's depth by the sinc too. |
| `model.py` | The paper's steps 1 to 5 and Boersma's equation 22 in numpy, with the forms the design chose between: a dip's place by the sinc or by the paper's parabola, its depth by the parabola, at the whole lag or by the sinc. |
| `chains.cpp` | The detector alone and the chains, as the shared library `measure.py` calls, built four times: as it is, with no floor, with a sixteenth of it, and with every dip's depth read by the sinc. |
| `measure.py` | The accuracy, a section to an output file. Every signal is a sum of sines whose frequency is known at every frame, and every seed is fixed. A `saw` and a `pulse` have a phase drawn for each partial, but in a quarter of `rates`' tones, and in `quiet`'s notes, which are in phase. |
| `check.cpp` | What the type itself keeps: ranges, splits of the input, memory, bad input, levels, a tone ever fainter, a range's ends, designs, channels, an `rms_meter` beside it, and the results a long call hides. |
| `yin_main.cpp`, `count.sh` | The counted workloads, and the counts on the M4F, the M33 and the M55 at `-O3` and `-Os`. |
| `run.sh` | Builds and runs all of it. |

## Reproducing

```sh
bash docs/sketches/yin/run.sh BUILD PLUGIN.so            # everything, about half an hour
bash docs/sketches/yin/run.sh BUILD - rates limits       # a part or two, and no counts
```

`BUILD` is a directory outside the checkout and `PLUGIN.so` the repository's counting plugin
(`tools/qemu_insn_plugin/`, built as `bench/README.md` says). The checks run under GCC, under Clang,
under the address and undefined-behaviour sanitizers and at the audit level, and all four print the
same lines. `float` at `-ffp-contract=off` throughout.

## What each part shows

| Output | What it shows |
|---|---|
| `check` | Any split of the input gives the same state and results. A sum is made again from its hops, so 120,000 frames of 1e38, of infinity or of NaN leave nothing behind once they are out of the window. One bad sample, at any place of a hop, gives no pitch while a result rests on it and none after. A tone ever fainter, under a constant or alone, is read as itself and then as nothing, never as a multiple. How far past the range asked for a period can lie. An `rms_meter` in a tap beside the detector moves no bit of it. A call of more than a hop hides results. |
| `agree` | The sketch against the model, over tones of every kind, clean, in noise and gliding, over periods by a whole lag, where the read has a corner, and over noise: no result where one has a pitch and the other none, and the largest difference in frames, cents and aperiodicity. `float` against `double`, the same. |
| `read` | Step 5's place by the paper's parabola and by a sinc of 8, 16 and 24 lags. |
| `depth` | The threshold, for a dip's depth taken at the whole lag, by the parabola and by the sinc. |
| `above` | Where a sine near the detector's own Nyquist is read as itself, with `highest` 0.175 and 0, and by the model with each way of reading a dip's depth. |
| `rates` | Steady tones at the nine rates from 22.05 to 192 kHz, each behind its chain, clean and at 20 dB, 96 a band and ten results of each, and the worst of all; the same without the low-pass; the frames ahead of the detector, and the chain's bytes. |
| `cutoff` | The low-pass's order and its cutoff, as a fraction of the detector's rate. |
| `moving` | Vibrato and glides of a sine, a saw and a pulse through the chain, against the pitch at the instant a result describes and against the pitch when it comes. |
| `change` | A change from one note to another: which pairs give a pitch that is neither, of which kind, for how long, and how soon the new note is settled. |
| `rooms` | A line of notes, and one that wanders with a vibrato, in a synthetic room at five reverberation times and two distances. |
| `limits` | White noise under a tone, noise alone, a strong second partial, a weak first, stretched partials, and tones below the range. |
| `bad` | One bad sample ahead of the chain, with `sanitize` and without it, and runs of samples near the largest a float has. |
| `quiet` | A constant, a tone that fades under one, what the decimator takes away, and notes that end in digital silence, through the chain at five factors, with the floor under a dip's running sum; and without it, and with a `dc_blocker` in its place. |
| `sinc` | The answer not taken to the design's first question (Y10): `change`, `limits`, `above` and `rates`' weak first partials with every dip's depth read by the sinc. |
| `taptools` | A smaller detector, 55 Hz to 2 kHz with a result every 256 frames at 48 kHz, by 4. |
| `unbounded` | `highest` left at 0 against the 0.175 of the other parts. |
| `agreeing` | Whether the wrong results of a change of note agree with each other, as a caller that waits for two alike would ask. |
| `thresholds` | One of `rooms`' rooms at a threshold of 0.1 to 0.3. |
| `count` | Instructions a frame at the full rate and in the worst call of 48 frames, with a pitch found, with none, and in noise that comes again; the chain with no detector; the depth read by the sinc; its bytes; and the routines of software double that a detector designed at run time links. |

An estimate describes the instant half a window and half a period before its last frame, and the chain
ahead delays it further; `moving` compares with the pitch at that instant.

`rooms` is one box of one absorption at all frequencies, simulated, and not a measured room. No
recorded voice or instrument was used anywhere here.

## The literature

Read: A. de Cheveigne and H. Kawahara, "YIN, a fundamental frequency estimator for speech and music",
J. Acoust. Soc. Am. 111(4), 1917-1930, 2002. P. Boersma, "Accurate short-term analysis of the
fundamental frequency and the harmonics-to-noise ratio of a sampled sound", Proc. Institute of
Phonetic Sciences 17, 97-110, 1993 (equation 22, read here of the difference
function at whole lags, 8 a side, with each row of weights divided by its sum; the paper reads an
autocorrelation at half-sample lags, up to 500 a side, and does not divide). J. B. Allen and D. A. Berkley, "Image method for efficiently simulating
small-room acoustics", J. Acoust. Soc. Am. 65(4), 943-950, 1979 (equation 10, each image at its nearest
frame, with Appendix B's high-pass at 100 Hz; equation 12 for the time measured).

Used and not read: C. F. Eyring's formula for the reverberation time, by which the walls' reflection
is set (1930), so the time asked for is only a label and the measured one is printed beside it; and G.
E. Peterson and H. L. Barney's mean formants of a man's /a/ (1952), at which the `vowel` has its three
resonances, whose widths are the sketch's own.
