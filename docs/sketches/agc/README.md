# Sketch: the method of `agc`, as a model

<!-- Copyright 2026 Timothy Place -->

Throwaway evidence for `docs/designs/agc.md`, written after the audit of 2026-12-05
(`docs/audits/2026-12-05-agc-design.md`) found that the method as first designed did not
hold its gain in a pause, and written again after the second audit
(`docs/audits/2026-12-06-agc-design-second.md`) found its signals too kind to the method. It
is not library code, nothing is copied from it unread, and it goes when the design does.

`model.cpp` is the method in double, one channel, no weighting, at 48 kHz, with three ways
to gate:

| | The gate | While it is shut |
|---|---|---|
| A | one slow mean sets the level and is tested against the gate: the first design | the mean moves, the gain does not |
| B | the gain moves only while the slow mean and a fast one, the envelope, are both at or above the gate: the first audit's remedy, and the design's | both means move, the gain does not |
| C | the envelope alone is tested, and the slow mean stops with the gain: the second design, withdrawn | the envelope moves, and neither the slow mean nor the gain |

and two sets of a microphone's numbers (target -20 dB, limits +24 and -12 dB, gate -50 dB
in each):

| | Integration | Gate time | Attack | Release |
|---|---:|---:|---:|---:|
| `audited` | 2400 frames, 50 ms | 240, 5 ms | 4800, 100 ms | 96000, 2 s |
| `proposed` | 9600, 200 ms | 480, 10 ms | 12000, 250 ms | 150000, 3.125 s |

```sh
docs/sketches/agc/measure.sh            # every section, about two and a half minutes
docs/sketches/agc/measure.sh pause      # one section
```

`model.txt` is what it printed with GCC 13.3 and libstdc++ on x86-64 Linux. The signals come
from `std::normal_distribution`, whose sequence is the standard library's own, so another
library prints other digits.

| Section | What it shows |
|---|---|
| `pause` | The gain's rise in the ten seconds after a passage. A: 0.2 to 10 dB. B and C: at most 0.05 dB. Then silence after the passage: on how many of its frames the gain still moves, and what the mean does under B and under C. |
| `gate` | The same rise under B against the envelope's time: what a slower envelope costs. |
| `speech` | Speech-like bursts over white room noise, with one level for every syllable and with the levels spread by 5 dB: the syllables' level at the output, the active speech level by ITU-T P.56's method B, the gain's rise across a pause and its movement within a sentence. |
| `window` | The gate's window, with the most gain at 60 dB so the limit plays no part: the talker falling toward the gate; and white, pink and babble noise rising toward it. |
| `bias` | Noise that is steady, and fully modulated at 1 to 8 Hz: how far under the target a fluctuating signal settles. |
| `onset` | A step up of 20 and of 40 dB with the gain at its most: how far over the target the output is, and for how long. |
| `start` | From reset, steady noise and speech at one level: the time to the gain asked for, and the share of frames on which the gain moved. |
| `cough` | 150 ms of loud noise in a pause: the gain before, at its end, at its lowest, and 2 and 6 s after the talker resumes, under B and under C. |
| `rise` | The gain's largest total rise in any one second, as ITU-T G.169 clause 7.1.2 counts a rate. |
| `times` | The trade the integration and the attack make between where speech settles, how far the gain moves within a sentence and how long an onset lasts. |
| `materials` | Four materials fed at one gated loudness, at five pairs of times and at three input levels: where each comes out. |
| `unread` | Forty seconds of NaN frames move neither mean nor the gain. |
| `settle` | Steps 3 to 5 of the design in `float` and in `double`, with their rests, on a constant power: that the gain is exactly the gain its own mean asks for, how far that is from the gain the power asks for, and that its bits then stay. |
| `stall` | The gain's step in `float`, four ways: how far each stops from the gain asked for, by release. |

`agc::run` in the model has no rests under 2^-64: none of its signals reaches them. `settle`
has them.

The speech is synthetic: syllables of noise under a raised cosine, four a second, in words
with gaps of 100 to 400 ms and sentences with pauses of 0.5 to 3 s, each syllable's level
drawn about the talker's with a standard deviation of 5 dB where a section says so. It has
the envelope of speech and nothing else of it: no quiet consonants, no pitch, no spectrum.
The pink noise is three one-poles over white noise; the babble is six of the speech signals
added. The materials' loudness is ITU-R BS.1770-4's gating over a plain mean square, with no
K-weighting. No recording was used, and nothing here was listened to.

`make_forms.cpp` tries how the stage's `make()` tells its two forms apart (the design's
section 3): four constrained templates and one that catches any other call with the
library's own message.

```sh
g++ -std=c++17 -Wall -Wextra -Werror docs/sketches/agc/make_forms.cpp -o /tmp/make_forms && /tmp/make_forms
g++ -std=c++17 -DBAD1 docs/sketches/agc/make_forms.cpp    # make(spec) on a weighted stage: one assertion
g++ -std=c++17 -DBAD2 docs/sketches/agc/make_forms.cpp    # make(spec, weighting) on an unweighted one: the same
```

`k_weighting_formats.cpp` asks the library which formats K-weighting can be made in at each
rate, for the design's section 9. It needs the library built:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --target catenae
g++ -std=c++17 -O2 -fno-exceptions -fno-rtti -ffp-contract=off -Iinclude -Ibuild/generated/include \
    docs/sketches/agc/k_weighting_formats.cpp build/libcatenae.a -o /tmp/k_weighting_formats && /tmp/k_weighting_formats
```

`fixed_model.cpp` is the integer method the design's section 9 proposes, in q15, q31 and Q4.27,
beside the method in double, for the third pull request and its audit. It calls the library's
log domain and runs its K-weighting in Q4.27 and in double, so it needs the library built as
above; `fixed_measure.sh` builds it against `build/` (or `BUILD`) and runs it, about a minute
and a quarter, and `fixed_model.txt` is what it printed with GCC 13.3 on x86-64 Linux. Its noise
is a xorshift's, the same digits under any library; its levels and sines call the host's `pow`
and `sin`, and its reference, the float equations in double without their rests under 2^-64, the
host's `log` and `exp`.

```sh
docs/sketches/agc/fixed_measure.sh            # every section
docs/sketches/agc/fixed_measure.sh static     # one section
```

| Section | What it shows |
|---|---|
| `split` | The one-pole and the gain's step in their complement form, held as 2^32 less the step, against 128-bit arithmetic: the same bits, and neither passes what it moves toward. |
| `widths` | The power at Q4.27's largest sample and Q2.14's largest weight, for 1, 2, 3, 5, 8 and 16 channels, and a million random frames, against 128-bit arithmetic: below 2^62, and equal. |
| `limits` | By the channel count, the power's place and its least unit; a gate rounded to that unit; `log2_q8_24` against `log2`; the gain applied against the exact gain, down to where it is 0; and a time's step rounded to Q0.32, against the time asked. |
| `silence` | Ten seconds of zeros: the mean stays 0, the gain never moves and the log never runs. Then silence after a passage: the frames on which the gain still moves, against the float card's bound, and the frames until each mean is exactly 0. |
| `settle` | A constant for 60 times the release in each format: the envelope and the mean are exactly the power, the gain exactly the gain asked for, and later frames change no bit. |
| `stall` | The gain's step with its carry kept and floored, at four times: how far each stops short (the first audit's finding 14). |
| `rise` | The gain's rise against double's, at its release. |
| `static` | Steady noise from -110 to 0 dB and integrations from 2400 to 2.88 million frames: the mean's level against double's (finding 12), with a mean floored with no carry and a square truncated before its weight beside it. |
| `steps` | The microphone's numbers over level steps in each format: the gain and the output against double's, the frames past the word, the frames on which the gain moves, and the gain against double at the integer's own rounded steps. |
| `kweight` | The programme's copy through K-weighting in Q4.27, stereo, against double's: sines and noise; and a Q4.27 input above full scale, which has no headroom. |
| `programme` | The programme's numbers, K-weighted and stereo, over level steps, as `steps`. |
| `rest` | What the audit of 2026-12-07 measured from here down. Each mean to exactly 0 in silence from a value in the power's units, at the worst of its carries, and the frames on which the gain moves after a passage with the gate set in units, each against the float card's bound and against the bound in the time a step runs. |
| `floor` | Noise near the power's least unit, at 16, 2 and 1 channels: the power floored a channel at a time, as audited, and floored once after the sum, as revised, against double; and how far the mean floored once is from double's on any frame. |
| `edges` | What `make()` is given at the integers' edges: the gate's least unit and the top of the power's range, a gate rounded to its units against its bound, a weight's word under two rules of rounding, the most gain's word. |
| `bounds` | CAT-AGC-015 to 017 at the integer's steps, each against the time asked and against the time its step runs. |
| `exp2` | `exp2_q4_27` over every gain in Q8.24 from -40 dB to the most, and far below unity against half a unit of Q4.27. |
| `highpass` | The example's 80 Hz high-pass in q31 ahead of the detector's copy and in Q4.27 after it, against double, on signals at and near full scale. |
| `workspace` | A weighted fixed-point `agc`'s workspace as the first pull request declares it, beside `float`'s. |
