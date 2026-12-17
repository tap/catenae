# Getting started: a spike

**Status: explored 2026-12-16, against the library at `66bfcfc`. The maintainer decided on it the
next day, in six rounds of questions: `PLAN.md`'s *Getting started*, and its milestone CN.
Everything in this directory is throwaway evidence, as the other sketches are: no library file
changed, and nothing is copied from it unread.** The maintainer listened to `bassline.wav` on
2026-12-16 and said it sounds great. The live step has not reached a speaker: the machine it was
written on has no sound card.

## 1. The question

The guide argues for the library's shape, for a reader who will read 28 chapters. Nothing takes a
newcomer from a clone to sound. No example makes any: each prints numbers and `ok=1`, and the
repository has no device code and no WAV writer.

The spike asks whether a newcomer can get from a clone to sound they would play twice in 30
minutes, in code they would have written themselves, and what in the library is in their way. It
was written as a newcomer writes, the natural thing first, and each stumble kept (section 4).

## 2. The programs

A project of its own, which adds the checkout as a reader's would (`CMakeLists.txt`).

| Step | Files | Lines | What it makes |
|---|---|---|---|
| 1 | `first_sound.cpp` | 27 | A saw at 55 Hz through a resonant low-pass, four seconds, to `first_sound.wav` |
| 2 | `bassline.cpp` | 55 | Sixteen notes set the saw's pitch, and each opens the filter and lets it fall shut, a slow sweep opening it further; eight seconds, to `bassline.wav` |
| 3 | `bassline.h`, and `live_rtaudio.cpp` or `live_miniaudio.cpp` | 65 and 32 | Step 2's bassline made a callback at a time, through the sound card |

`wav.h` (21 lines) writes interleaved `float` as a WAV file. `same_sound.cpp` is a check and not a
step: step 3's synth, called for 256, 1, 480, 63, 512, 1024 and 7 frames in turn, against step 2's
file. `probe/` holds two programs and a script that answer one question each (sections 4 and 5).

The rules the code was held to: one file a step, `main()`, the umbrella header, locals and
`std::vector` in the reader's own code, no macro, no anchor and no assertion.

## 3. The commands

From this directory, with GCC 13.3.0 and CMake 3.28.3 on x86-64 Linux:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release          # fetches miniaudio 0.11.22
cmake --build build -j8
cd build && ./first_sound && ./bassline && ./bassline_vca && ./same_sound && ./same_sound_file_scope && ./defaults && ./count_callbacks
./live_miniaudio                                         # plays until Enter

cmake -S . -B build-rtaudio -DCMAKE_BUILD_TYPE=Release -DLIVE_MINIAUDIO=OFF -DLIVE_RTAUDIO=ON
cmake --build build-rtaudio --target live_rtaudio -j8    # fetches RtAudio 6.0.1
./build-rtaudio/live_rtaudio
```

`-DCATENAE_SOURCE=` names another checkout. The two WAV files are not committed: the first two
steps write them.

## 4. Findings

**G1. It can be done in the time.** A first configure and build of the library, the steps and
miniaudio took 21 s on eight jobs, and a rebuild after an edit to a step 1.1 s (`touch
first_sound.cpp`, then `time cmake --build build --target first_sound`). Step 1 compiled as first
written and step 2 at its second attempt (G3).

**G2. The sound is right.** Each of step 2's 64 notes has the tune's pitch within 2.3 cents, by
the peak of its fundamental in the note's own spectrum (`python3 probe/pitch.py
build/bassline.wav`, with numpy); `first_sound.wav` peaks at -4.9 dB re full scale and
`bassline.wav` at -4.1 (`ffmpeg -i FILE -af astats -f null -`).

**G3. A control names the `emit`, not the oscillator in it.** The natural
`control<saw_t, unit::frequency>(pitch)` is refused with "a control names no one controlled stage
of this chain", under several thousand characters of template names. The stage is
`emit<2, saw_t>`, and the fix is `name<voice>(emit{...})`. It was the only compile error in the
three programs.

**G4. Frequency is written in two units in one program.** A design and a spec take cycles per
sample (hertz over 48000) and a control takes a fraction of Nyquist (hertz over 24000). The wrong
one compiles and plays an octave off. Step 2 holds both `rate` and `nyquist`.

**G5. A spec has no usable defaults.** `svf_spec<float>{}` with a response and a frequency and no
Q is refused (`./defaults`), and the newcomer's program returns 1 with no word of why.

**G6. A call over a `std::vector` is `[[nodiscard]]`.** The natural first call,
`synth.process(memory, sound, sound)`, draws a warning of some 600 characters, four times in a
build of the spike. A fixed extent returns nothing and draws none.

**G7. No library stage takes a level as a control.** A note cannot stop. The filter's cutoff
falling after each note articulates the bassline, so the envelope the spike expected to need it
did not need; a gate would be a stage of the reader's own, as `examples/amplifier.h` is.

**G8. A chain as a class's member is written `decltype(make_synth())`.** Its filter is designed
at run time, so its type is a function's result, and `lowpass.value()` stops the program where
the designer refuses. It is the least natural line of step 3.

**G9. Step 3 is step 2, bit for bit.** `./same_sound` prints "the same bits" for callbacks of 1
to 1024 frames against the file one call wrote. A newcomer's fear in moving to a callback, that
the sound changes with the buffer, is one the library answers by its contract, and the page can
show it.

**G10. With no class, step 3 is shorter and the same bits.** `bassline_file_scope.h` holds the
synth as `const auto synth = make_synth();` at file scope, its memory beside it, and a function
`render()`: 57 lines against the class's 65 (`wc -l bassline_file_scope.h bassline.h`), with no
`decltype` of a call. `./same_sound_file_scope` prints "the same bits". It was written on
2026-12-17, to give the question G8 raises a second answer that had been compiled.

**G11. A stage of the reader's own, a VCA, is 41 lines and compiled the first time.** The maintainer
withdrew `gain`'s level control on 2026-12-17 (a level as a control is for a library built on this
one, or for the guide's example) and asked whether it is a subject for these pages. `vca.h` is
that stage, written as a newcomer would after reading one: its ports, a control of `unit::level`,
a state of one float that rests at zero, so it writes no `reset`, and its two forms of the work.
`bassline_vca.cpp` is step 2 with it after the filter and a third control, each note up in 2 ms
and down over 30 ms. It built with no error and no warning, and in `bassline_vca.wav` the 25 ms
between notes are zeros, the peak -4.4 dB (`./bassline_vca`, then the file read with numpy: the
largest sample in frames 4900 to 5990 of each of the 64 steps is 0.0). Each of six things left
out (the `is_stage` line, `run_held`, `rests_at_zero`, `is_in_place`, `workspace`, the base) is
refused in words that name what is missing, tried one at a time with `g++ -fsyntax-only`. Of the
41 lines about 12 are the work; the rest is what the contract asks a stage to say.

## 5. RtAudio and miniaudio

The device's file is 32 lines with either, and the synth does not know which is behind it.

| | RtAudio 6.0.1 | miniaudio 0.11.22 |
|---|---|---|
| A Linux machine without ALSA's headers | Configure stops: "ALSA API requested but no ALSA dev libraries found", until `apt-get install libasound2-dev` | Builds with nothing installed |
| Its own compile | 1.8 s | 13.9 s |
| Language | C++ | C |
| Licence, by its own file | MIT's terms | Public domain or MIT No Attribution |
| With no sound card | Exits: "RtApi::openStream: output device ID is invalid." | Falls back to a null device |

The compile times are `touch` of the library's one source and `time cmake --build ... --target
rtaudio` or `miniaudio`. On miniaudio's null device the callback ran 102 times in a second, 480
frames each (`./count_callbacks`). RtAudio's callback was not run: the machine has no device and
RtAudio has none to stand in. Neither was built on macOS or Windows.

## 6. What is not here

A decision: those are `PLAN.md`'s. And the echo's page, which is to use the library's
`feedback_delay` and so has no program here.
