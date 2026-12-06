# Sketch: the method of `agc`, as a model

<!-- Copyright 2026 Timothy Place -->

Throwaway evidence for `docs/designs/agc.md`, written after the audit of 2026-12-05
(`docs/audits/2026-12-05-agc-design.md`) found that the method as first designed did not
hold its gain in a pause. It is not library code, nothing is copied from it unread, and it
goes when the design does.

`model.cpp` is the method in double, one channel, no weighting, at 48 kHz, with three ways
to gate:

| | The gate | A frame that is not read |
|---|---|---|
| A | one slow mean sets the level and is tested against the gate: the design as audited | moves the mean, not the gain |
| B | the gate is tested on the smaller of the slow mean and a fast one: the audit's remedy | moves both means, not the gain |
| C | a fast mean, the envelope, decides whether a frame is read: the gated measurement | moves the envelope, and neither the slow mean nor the gain |

and three sets of a microphone's numbers (target -20 dB, limits +24 and -12 dB, gate
-50 dB in each):

| | Integration | Gate time | Attack | Release |
|---|---:|---:|---:|---:|
| `audited` | 2400 frames, 50 ms | 240, 5 ms | 4800, 100 ms | 96000, 2 s |
| `slow` | 19200, 400 ms | 480, 10 ms | 24000, 500 ms | 144000, 3 s |
| `proposed` | 9600, 200 ms | 480, 10 ms | 12000, 250 ms | 150000, 3.125 s |

```sh
docs/sketches/agc/measure.sh            # every section, about two minutes
docs/sketches/agc/measure.sh pause      # one section
```

`model.txt` is what it printed with GCC 13.3 and libstdc++ on x86-64 Linux. The signals come
from `std::normal_distribution`, whose sequence is the standard library's own, so another
library prints other digits.

| Section | What it shows |
|---|---|
| `pause` | The gain's rise in the ten seconds after a passage. A: 0.2 to 17 dB. B and C: under 0.05 dB. |
| `gate` | The same rise under C against the envelope's time: what a slower envelope costs. |
| `speech` | Speech-like bursts over room noise: the level of the syllables at the output, the gain's rise across a pause and its movement within a sentence; then the gate's window, the talker falling toward the gate and the noise rising toward it. |
| `bias` | Noise that is steady, and fully modulated at 1 to 8 Hz: how far under the target a fluctuating signal settles. |
| `onset` | A step up of 20 and of 40 dB with the gain at its most: how far over the target the output is, and for how long. Then the time from reset to the target. |
| `rise` | The gain's largest total rise in any one second, as ITU-T G.169 clause 7.1.2 counts a rate. |
| `times` | The trade the integration and the attack make between the last three. |
| `materials` | Four materials fed at one gated loudness: where each comes out, by attack and release. |
| `unread` | Forty seconds of NaN frames move neither the mean nor the gain. |
| `settle` | Steps 3 and 4 of the design in `float` and in `double` on a constant power: how far the gain stops from the gain asked for, and that its bits then stay. |
| `stall` | The gain's step in `float`, four ways: how far each stops from the gain asked for, by release. |

`k_weighting_formats.cpp` asks the library which formats K-weighting can be made in at each
rate, for the design's section 9. It needs the library built:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --target catenae
g++ -std=c++17 -O2 -fno-exceptions -fno-rtti -ffp-contract=off -Iinclude -Ibuild/generated/include \
    docs/sketches/agc/k_weighting_formats.cpp build/libcatenae.a -o /tmp/k_weighting_formats && /tmp/k_weighting_formats
```

The speech is synthetic: syllables of noise under a raised cosine, four a second, in words
with gaps of 100 to 400 ms and sentences with pauses of 0.5 to 3 s. It has the envelope of
speech and nothing else of it. The materials' loudness is ITU-R BS.1770-4's gating over a
plain mean square, with no K-weighting. No recording was used, and nothing here was listened
to.
