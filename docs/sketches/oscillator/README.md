<!-- Copyright 2026 Timothy Place -->

# The oscillator sketch

Throwaway evidence for `docs/design/oscillator.md`, as `docs/sketches/config-state/` is for the
plan: nothing here is library code, nothing builds on it, and nothing is copied from it unread.
Each number the design document quotes is printed by one of the commands below.

The design was audited on 2026-12-10 (`docs/audits/2026-12-10-oscillator-design.md`) over this
sketch as it then was, which is kept as `as_audited/`. The skeleton, the model and the checks
were then mended by the maintainer's choices on that record and recounted
(`docs/audits/2026-12-10-oscillator-design-response.md`); every checksum of the 42 workloads
counted before the audit is the same after it.

| File | What it is |
|---|---|
| `model.py` | A numpy model of an oscillator of two straight segments a cycle (a saw, a pulse, a triangle) over a 32-bit phase: its edges band-limited by a kernel, an edge's fraction held to 1, the kernel a frame at a time as the design words it, with a frequency that moves every frame and a sync source that restarts it, in `double`, in `float` and in integers. It needs numpy and nothing else. `model.py vectors OUT` writes the cases `host_check` reads, and `model.py chain PROGRAM` measures the chain at twice the rate through `twice_chain`; neither is part of a run with no argument. |
| `oscillator_sketch.h` | A skeleton in C++ over the library's generator contract: `sketch::oscillator<S, Ch, Control, Carries>`, the two-point kernel of the design's 4.4 for a saw, a pulse and a triangle and the library's series for a sine, free, with a frequency control, with sync and with both, its design's frequency taken by `tone`'s own conversion and a controlled type resting at its control's conversion of it; `sketch::oscillator4<S, Ch, Control>`, the four-point B-spline kernel beside it, free and with a frequency control; and `sketch::phasor<S, Control>`, with its design, its control port and its held form. `Carries` fixes one shape in the type, which the design does not have, or chooses a loop by shape once a call: it is there to measure what carrying every shape costs an image and a frame (O3). `SKETCH_FRACTION_NOT_HELD` leaves an edge's fraction as it was audited. |
| `host_check.cpp` | The skeleton against the model and against the design's words, on the host, in `double` and `float`; its sections are listed below. It exits with 1 where a case does not hold. |
| `twice_chain.cpp` | The skeleton at 96 kHz into the library's `down2<float, 2>` and `iir_down2<float, 2>`: the largest sample of 2,000 designs a row and each decimator's gain at the higher rate, and with `lines` the raw output `model.py chain` measures. |
| `oscillator_main.cpp` | The workloads that are counted, one image a scenario, built as the ratchet's are. Its opening comment lists the 47. |
| `CMakeLists.txt` | Builds `host_check`, `host_check_not_held` (the same program with `SKETCH_FRACTION_NOT_HELD`, whose section on a restarted frame that begins on an edge fails, which shows that `host_check` reaches the case), `twice_chain` and the workloads against the library. |
| `count.py` | Counts the workloads under QEMU with the ratchet's plugin, between the call markers, and reads each image's `.text`. It runs four emulators at once. |
| `counts_<key>.json` | What `count.py` wrote on each key: 47 scenarios, each with its mean call, its worst call, its checksum and its `.text`. |
| `table.py` | Prints those records as the document's tables, numbered 1 to 10 after one of every scenario. |
| `double_probe.cpp`, `double_probe.sh` | Four images for the M4F with no standard output, one free oscillator or the library's `tone`, its design a constant or made at run time, and the software double each links: the entries, the bodies they enter, and the bytes of libgcc's double arithmetic. |
| `type_names.cpp` | Three conversions no compiler accepts, so that its message prints an oscillator's type with one control and with two. |
| `as_audited/` | `oscillator_sketch.h`, `model.py` and the five `counts_<key>.json` as the audit read them, at `940df07`. |
| `audit_checks.py`, `audit/` | The lead's checks for the audit of the design, over the design and `as_audited/`, whose record quotes their output: `held`, `tone`, `snippets`, `stop6`, `twice`, `sine`, `step1`, `phasor`, `small`, `fixed` and `shapes`, each a one-file program of `audit/` against the audited skeleton and the library, or the audited counts read again. Three patches of the library's `include/` there are the contract reviewer's, kept as they were run, `shape_b.patch` among them, the shape the maintainer chose for `emit` and `inject`. `python3 docs/sketches/oscillator/audit_checks.py` runs every section in about thirty seconds over `build-oscillator`; `shapes` wants `patch` and `fixed` numpy. |


## The commands

```sh
python3 docs/sketches/oscillator/model.py            # every section, about a minute
python3 docs/sketches/oscillator/model.py alias      # one section, or several

cmake -S docs/sketches/oscillator -B build-oscillator -DCMAKE_BUILD_TYPE=Release && cmake --build build-oscillator -j 4
python3 docs/sketches/oscillator/model.py vectors build-oscillator/vectors.txt
build-oscillator/host_check build-oscillator/vectors.txt            # about half a minute
build-oscillator/host_check_not_held build-oscillator/vectors.txt   # exits with 1, as it should
build-oscillator/twice_chain
python3 docs/sketches/oscillator/model.py chain build-oscillator/twice_chain

# The plugin, as bench.yml builds it. It needs QEMU v8.2.2's qemu-plugin.h in /tmp first: that workflow's
# QEMU_PLUGIN_HEADER_URL and its digest, fetched and checked as its step "curl -sfLo /tmp/qemu-plugin.h" does.
gcc -shared -fPIC $(pkg-config --cflags glib-2.0) -I/tmp -o /tmp/libinsncount.so tools/qemu_insn_plugin/insn_count.c

# One key (m4f here), then its counts:
cmake -S docs/sketches/oscillator -B build-oscillator-m4f -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake --build build-oscillator-m4f -j 4
python3 docs/sketches/oscillator/count.py m4f build-oscillator-m4f /tmp/libinsncount.so docs/sketches/oscillator/counts_m4f.json

python3 docs/sketches/oscillator/table.py

docs/sketches/oscillator/double_probe.sh build-oscillator /tmp/double_probe

g++ -std=c++17 -fsyntax-only -I include -I build-oscillator/catenae/generated/include \
    docs/sketches/oscillator/type_names.cpp          # and clang++-18 with the same arguments
```

The other keys take `-DCATENAE_M4_FPU=OFF` (`m4-softfp`), `cmake/arm-cortex-m33-mps2.cmake`
(`m33`), `cmake/arm-cortex-m55-mps3.cmake` (`m55`) and `cmake/hexagon-linux-musl.cmake`
(`hexagon`, with `HEXAGON_TOOLCHAIN_ROOT` set as `scripts/fetch_hexagon_toolchain.sh` leaves it
and a `qemu-hexagon` built with plugins on `PATH`). Every build is `Release`, as the ratchet's
workloads are. `count.py` runs each emulator in `/tmp/catenae-icount-oscillator`, which it
makes, and on Hexagon writes there. `double_probe.sh` takes any configured build of the sketch,
for the library's generated `config.h`.

The model's sections:

| Section | What it prints |
|---|---|
| `check` | The kernel a frame at a time against the same edges rendered at once, for each shape and for a blend of a triangle and a saw, and each polynomial kernel's step and ramp against their definitions. |
| `alias` | A saw at 48 kHz by each way of band-limiting its step: none, the two-point polynomial, the four-point B-spline, three windowed sincs and two minimum-phase tables. The largest line that is not a harmonic below 20 kHz, the largest below the fundamental, the power of all such lines, each kernel's droop at harmonics and by its formula at stated frequencies, and the minimum-phase tables' mean delay. |
| `twice` | The two polynomial kernels at 96 kHz, as an ideal decimator by 2 would then receive them. |
| `shapes` | A pulse of three widths and a triangle, sampled, by the two-point kernel and by the four-point. |
| `bound` | The largest sample of each shape by each kernel over 400 frequencies and starting phases, of a saw and a pulse by the minimum-phase table of 16 crossings, of the two-point kernel under a moving frequency and a sync source, and of a restarted frame that begins on an edge, with an edge's fraction held to 1 and not held. |
| `fraction` | A saw with each edge's fraction of a frame floored to 6 to 24 bits. |
| `fm` | A shape whose frequency a sine moves every frame, through zero too, against the same edges through a kernel of 32 crossings; with the change of slope at each frame corrected, and without; and one row with the moving sine turned by eighths of a cycle. |
| `sync` | A synced oscillator restarted by a sync source: the shape sampled, its own edges by the kernel with the restart on the frame, and all by the kernel; the fraction's bits for each shape; and with the synced oscillator's own frequency moving. |
| `sinesync` | A sine restarted by a sync source: on the frame; where the sync source wrapped, uncorrected; with the restart's step corrected by the kernel; with its step and its slope. And the largest sample, which for a sine can pass the amplitude. |
| `fixed` | The kernel in integers (values in Q1.30, a fraction of 16 bits by one division of 32 bits by 16, or of 31 bits) against the `double` kernel, at the model's tones and at increments that are not multiples of 2^16, and its lines rounded to q31 and to q15. |
| `float` | The kernel's arithmetic past the phase in `float`, against `double`. |
| `sine` | A sine in integers, sin(pi/2 t) as t P(t^2) with P of 3 to 7 terms, against an exact sine rounded to q15 and to q31. |
| `chain PROGRAM` | Not in a run with no argument. A saw through the real chain at twice the rate, `twice_chain lines`, into each of the library's decimators: the five tones, and the largest line of 512 saws from 1 to 10 kHz against the kernels at 48 kHz and an ideal decimator. |

`host_check`'s sections, in the order it prints them:

| Section | What it holds |
|---|---|
| the skeleton against the model | 33 cases from `model.py vectors`, 61 frames a call: the two-point kernel bit for bit in `double`, six of its cases beginning on an edge and restarted there; the sine and the four-point kernel within a stated limit; `float` against the `double` it should be. |
| where a controlled type rests | Over 59,943 designs, the held form from a reset against `generate` with each control at its rest value, and how far the controlled type's increment is from the free one's (Q1). |
| what the model does not run | The free sine against `tone` (Q6); controls out of range and not numbers, a width that is not a number and a negative amplitude (Q8); a sync source at and short of half the rate; one call against calls of 1 to 17 frames, bit for bit; what a straight shape leaves after a sine is set in its place; the part of a frame after its restart against the exact quotient. |
| synced to a phasor of its own design | Against itself free, at eight frequencies, beside 2 over the increment (512 over it in `float`). |
| a restarted frame that begins on an edge | 100,000 designs a row in four bands of increment, a saw, a pulse and a triangle on either edge, backwards and forwards, with a sync source and with a frequency control turning there too (Q2). |
| the largest sample before the clamp | Twelve seeds of 1,500 designs a row of 2,048 frames in calls of 1 to 17 frames, free, under a frequency control, under sync and under both; and a synced sine's, the least and the most of the seeds. |
| a synced sine's largest | A grid of every restart of two frames, against the closed form, and for a design of phase 0 (Q3). |
| a design set between calls | Twelve seeds of 20,000 pairs of designs: the first frame after it, and the 64 after that. |
| bytes | The configuration and the state, and the designs. |

A signal is measured over 65,536 frames, a period of every tone the model uses: a tone on bin k
of that period has the phase increment k 2^16, so its harmonics fall on bins and every other
line is an alias. The bins are 151, 601, 2403, 4807 and 9613, which are 110.6, 440.2, 1760.0,
3520.8 and 7040.8 Hz at 48 kHz. Where the frequency moves, or a sync source restarts the synced
oscillator, a line cannot be told from an alias by its bin, and the output is measured against
the same edges through a windowed sinc of 32 crossings, weighted by the two-point kernel's own
response.

## Where it was run

On 2026-12-10, in one container: `arm-none-eabi-gcc` 13.2.1 and `qemu-system-arm` 8.2.2 from
Ubuntu 24.04, CodeLinaro's clang 22.1.8 for Hexagon with Ubuntu's `libc++1` beside it and a
`qemu-hexagon` 8.2.2 built from QEMU's source with plugins, numpy 2.5.3 under Python 3.13, the
host's programs by GCC 13.3 on x86-64, and Clang 18.1.3 for `type_names.cpp`. The counts are
instructions (packets on Hexagon) between `tools/probe/call_marker.h`'s markers, the mean over
200 calls of 64 frames. The mended skeleton was counted twice on every key, the second time
after its last change, which was to the code `host_check_not_held` alone compiles; the records
were the same.


## What the skeleton found

Each is in the design document where it bears, with the number. The command is `host_check`
unless the line names another.

1. **The first frame after a reset turns no slope.** The kernel corrects a sixth of the turn
   where the increment changes (the design's 4.4), and a state that starts at the rest
   increment made the first control value a change. A triangle then passed its amplitude by up
   to a third of it, and a saw by a sixth, under a control unlike the design's frequency. The
   state has a word that says no frame has run, and the first frame takes its own increment as
   the one before.
2. **What a restarted frame moves after the restart is never more than its increment.** In
   `float` the fraction can round to 1 and the increment's magnitude up, 2^31 - 1 to 2^31, and
   the product would not be a signed word. It is computed unsigned and clamped to the
   magnitude.
3. **A synced sine passes its amplitude before the clamp**, by far more than the model's 1.033,
   which was over 40 cases. The audit found the closed form, sqrt(1 + (pi c)^2 / 9) - 1 with
   every frequency within c of Nyquist, 0.45 at worst; a grid of every restart equals it.
4. **A design set between calls leaves the old design's last edge to the new design's first
   frame**, which before the clamp passes the new amplitude by up to 0.987 to 1.000 of the old
   one, the largest of each of twelve seeds; the 64 frames after it pass the new amplitude by
   nothing.
5. **A frame that nothing touched needs no clamp.** A straight shape's value is within the
   amplitude as computed, so the skeleton clamps a frame only where an edge, a turn, a carry or
   a restart changed it, and is still the model bit for bit.
6. **The control's conversion drops the fraction.** c times 2^31 is truncated, 2^31 - 1 at and
   above 1, -2^31 at and below -1, and 0 where c is not a number. Rounding to the nearest
   increment instead costs a moving saw 6.0 instructions a frame on the M4F, 4.0 on the M33,
   7.0 on the M55 and 3.0 packets on Hexagon (`table.py`, 4).
7. **A design made at run time links software double in a `float` image**, the design's
   members being `double` as `tone_design`'s are: 17 entries of libgcc's double arithmetic on
   the M4F, 14 bodies and 1,896 bytes, for the oscillator and for `tone` alike, where a
   constant design links none (`double_probe.sh`).
8. **GCC prints a type of two controls as a number**, `sketch::oscillator<float, 2,
   (sketch::oscillator_control)3>`, where Clang prints it as it was written (`type_names.cpp`).

And what the audit found in the skeleton as it was, each now mended and held by a section of
`host_check` that fails without the mend:

9. **An edge's fraction passed 1** in a restarted frame that begins on an edge and runs
   backwards; held to 1, nothing in `double` and one rounding in `float` is left, where
   `host_check_not_held` finds 3 amplitudes past.
10. **A controlled type's held form from a reset was not `generate` at its rest value.** It
    rests now where its control's conversion of the design's frequency puts it.
11. **A design's frequency was clamped at a half**, where `tone` takes its own modulo 1; the
    skeleton takes it by `tone`'s conversion, and the free sine is `tone` at every design.
12. **A width that is not a number was undefined behaviour, and a negative amplitude was cut by
    the clamp.**
13. **A run divided into calls could write -0 where one call writes +0.**
14. **A sync source within a word below 0 was not below 0**, the test being said of values; it
    is said of the words.
15. **In a type without sync a straight shape's leftover outlived a sine.**
16. **`phasor` had no design type, no control port and no held form.**
17. **A `Control` with a bit no control has was refused by accident**, and the name `control`
    was ambiguous with the library's `control<Stage, Unit>()`.


## What to know when reading the counts

- **They are this sketch's, not the ratchet's.** No baseline is made from them. The library's
  generator will be measured by CI when it is written, and its numbers copied from that run.
- **A stereo frame, the generator's `generate` called bare.** Every workload is `float` at an
  amplitude of 0.5. A chain around it costs 0.0 to 0.8 instructions a frame (`table.py`, 1).
- **The design is a constant in most workloads, and made at run time in those named `_rt`.**
  With a constant design the compiler keeps one shape's code and the design's numbers; a voice
  that sets a frequency for each note is the other case, and `table.py` prints both.
- **The skeleton runs a frame at a time.** A free oscillator could run from one edge to the
  next with no test in its loop. The skeleton does not, so its free counts are a ceiling for a
  loop written that way and not a measurement of it.
- **A frame's cost is taken as linear in its edges** where `table.py` gives an edge's cost, a
  frame no edge touches and the frequency at which a shape passes `tone` (tables 3 and 10):
  from the workloads at 440 and at 7040 Hz, over the edges the second adds.
- **`tone` is 37.2 instructions a stereo frame on the M4F here** and 42.0 in the ratchet's
  record (`bench/baselines.json`, `tone_f32`), which is over that workload's whole program and
  not between call markers.
- **The M4 without an FPU runs `float` in software**, so its rows count the soft-float library
  and say little about the method.
- **Hexagon counts packets**, several instructions to one, so its rows compare with each other
  and not with a Cortex-M's.
- **A `.text` difference can be negative.** Two images differ by more than the one thing a row
  names, the compiler inlining and laying out each as a whole (`table.py`, 7 and 8, Hexagon's
  above all).
- **Every image has `printf`**, which links software double by itself, so these images cannot
  show that an oscillator links none. `double_probe.sh` builds the images that can.
- **Twenty-four of the 47 workloads print one checksum on every key.** The other 23 have the
  library's `tone` in them, as the generator counted or as the sine that moves a frequency
  control, or a decimator, or the four-point polynomial, which a core with an FPU computes with
  a fused multiply and add, a workload being built without the library's contraction flag as
  the ratchet's are; the soft-float M4 prints the host's.
