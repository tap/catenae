<!-- Copyright 2026 Timothy Place -->

# The oscillator sketch

Throwaway evidence for `docs/design/oscillator.md`, as `docs/sketches/config-state/` is for the
plan: nothing here is library code, nothing builds on it, and nothing is copied from it unread.
Each number the design document quotes is printed by one of the commands below.

| File | What it is |
|---|---|
| `model.py` | A numpy model of an oscillator of two straight segments a cycle (a saw, a pulse, a triangle) over a 32-bit phase: its edges band-limited by a kernel, the kernel a frame at a time as the design words it, with a frequency that moves every frame and a sync source that restarts it, in `double`, in `float` and in integers. It needs numpy and nothing else. |

There is no C++ here yet. The design document says so where it matters: no count on a target
has been taken, and a skeleton that the ratchet's plugin counts is this sketch's next step.


## The commands

```sh
python3 docs/sketches/oscillator/model.py            # every section, about 35 seconds
python3 docs/sketches/oscillator/model.py alias      # one section, or several
```

| Section | What it prints |
|---|---|
| `check` | The kernel a frame at a time against the same edges rendered at once, for each shape and for a blend of a triangle and a saw, and each polynomial kernel's step and ramp against their definitions. |
| `alias` | A saw at 48 kHz by each way of band-limiting its step: none, the two-point polynomial, the four-point B-spline, three windowed sincs and two minimum-phase tables. The largest line that is not a harmonic below 20 kHz, the largest below the fundamental, the power of all such lines, each kernel's droop, and the minimum-phase tables' mean delay. |
| `twice` | The two polynomial kernels at 96 kHz, as a decimator by 2 would then receive them. |
| `shapes` | A pulse of three widths and a triangle, sampled, by the two-point kernel and by the four-point. |
| `bound` | The largest sample of each shape by each kernel over 400 frequencies and starting phases, of a saw and a pulse by the minimum-phase table of 16 crossings, and of the two-point kernel under a moving frequency and a sync source. |
| `fraction` | A saw with each edge's fraction of a frame floored to 6 to 24 bits. |
| `fm` | A shape whose frequency a sine moves every frame, through zero too, against the same edges through a kernel of 32 crossings; with the change of slope at each frame corrected, and without. |
| `sync` | A synced oscillator restarted by a sync source: restarted on the frame, and by the kernel; the fraction's bits; and with the synced oscillator's own frequency moving. |
| `sinesync` | A sine restarted by a sync source: on the frame; where the sync source wrapped, uncorrected; with the restart's step corrected by the kernel; with its step and its slope. And the largest sample, which for a sine can pass the amplitude. |
| `fixed` | The kernel in integers (values in Q1.30, a fraction of 16 bits by one division of 32 bits by 16, or of 31 bits) against the `double` kernel, and its lines rounded to q31 and to q15. |
| `float` | The kernel's arithmetic past the phase in `float`, against `double`. |
| `sine` | A sine in integers, sin(pi/2 t) as t P(t^2) with P of 3 to 7 terms, against an exact sine rounded to q15 and to q31. |

A signal is measured over 65,536 frames, a period of every tone the model uses: a tone on bin k
of that period has the phase increment k 2^16, so its harmonics fall on bins and every other
line is an alias. The bins are 151, 601, 2403, 4807 and 9613, which are 110.6, 440.2, 1760.0,
3520.8 and 7040.8 Hz at 48 kHz. Where the frequency moves, or a sync source restarts the synced
oscillator, a line cannot be told from an alias by its bin, and the output is measured against
the same edges through a windowed sinc of 32 crossings, weighted by the two-point kernel's own
response.