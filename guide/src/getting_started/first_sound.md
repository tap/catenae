<!-- Copyright 2026 Timothy Place -->

# A first sound

These five pages take you from a checkout of catenae to sound: a filtered saw, a
bassline, the bassline through your sound card, an echo, and a stage of your own. Each
page is one program, in `tutorial/`, and ends with something to hear. The site also
publishes them as [a PDF](../catenae-getting-started.pdf).

## Build it

You need CMake 3.25 or later and a C++17 compiler. From the checkout's root:

```sh
cmake -S tutorial -B build-tutorial -DCMAKE_BUILD_TYPE=Release
cmake --build build-tutorial --config Release
cd build-tutorial
./first_sound
```

With Visual Studio the programs are under `Release\`. The third page's program plays through the
sound card by RtAudio, which the configure step downloads. On Linux that needs ALSA's
headers, the package `libasound2-dev`; or add `-DTUTORIAL_LIVE=OFF` to the first command
and leave that program out for now.

`tutorial/` is a project of its own that uses catenae as yours would. It adds the
checkout:

```cmake
{{#include ../../../tutorial/CMakeLists.txt:catenae}}
```

and builds each program from its own file and `check_failed.cpp`, the handler: a function
catenae declares and leaves to the program, called when a call breaks one of the
library's rules, an output too small, say. The tutorial's prints the check's number,
which `catenae/check.h` lists, and stops the program. `catenae::contraction` is a
compiler flag the third page comes back to:

```cmake
{{#include ../../../tutorial/CMakeLists.txt:steps}}
```

## The program

A saw at 55 Hz through a resonant low-pass at 700 Hz, four seconds of it.

```cpp
{{#include ../../../tutorial/first_sound.cpp:all}}
```

**The filter.** `svf` is a state-variable filter, here of `float` samples, two channels
and one section. You fill in a *spec*, what you want of
the filter, and `from_spec` designs it. Every member of a spec has a default:
`svf_spec<float>{}` is a low-pass at 1/48 of a cycle per sample, which is 1 kHz at 48
kHz, with a Q of 0.7071. The program names only
what it changes, the corner and the Q, each with a `with_` setter.

**Frequencies.** A spec knows nothing of your sample rate. It takes a frequency in cycles
per sample, and `cycles_per_sample(hertz, rate)` makes one.

**What can fail.** catenae throws no exceptions. `from_spec` returns the stage, or a
status that says why not, as for a corner above Nyquist. Test the
result, and `status_words` gives the status as words to print. `*lowpass` is the stage.

**The chain.** `oscillator` is a *generator*: it makes a signal and takes none. `emit`
puts a generator where a chain begins, and `|` joins stages into a chain. The joints are
checked as the program compiles, so a stereo stage into a mono one is a compile error.

**Its memory.** `synth` is a small constant and holds no audio. What the oscillator and
the filter remember from frame to frame is the chain's *state*, and `memory_of` holds
that with the scratch space a call needs. You own it, and reset the state before the
first call.

**Flush to zero.** `flush_subnormals_on_this_thread()` makes the processor round very
tiny results to zero, which keeps a decaying filter from running slowly. catenae's build
expects it of each thread that runs a chain and never sets it itself. The function is the
tutorial's, in `flush_to_zero.h`; why it matters is
[The audio callback](../audio_callback.md).

**The call.** `process` takes the memory, an input and an output, here a `std::vector` of
interleaved stereo. A chain that begins with a generator reads no input, so the program
passes the same buffer twice. The call returns how many frames it wrote.

`wav.h` is the tutorial's too, and writes floats as a WAV file.

## Hear it

`./first_sound` writes `first_sound.wav` beside it. Play it: a low,
buzzing A with a nasal edge. The edge is the filter's resonance
at 700 Hz. Change the `700.0f` or the `4.0f`, build, run, and hear it move.

Next, [a tune](bassline.md).
