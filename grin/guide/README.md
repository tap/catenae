<!-- Copyright 2026 Timothy Place -->

# GRIN · Getting Started and Guide

[Introduction](src/about.md) · [Contents](src/SUMMARY.md) · [Complete programs](../tutorial) · [Public API audit](../audits/public-api.md)

**[Getting Started](src/start/message.md)** takes one gain fader from a
20-byte Open Sound Control message to an audible change in a 440 Hz note.
The controller and instrument exchange packets in memory. The final
lesson writes a WAV file. A C++17 compiler and CMake 3.25 are enough.

For a local instrument, [declare the permissions and derive a writer](src/start/instrument.md).
For a controller, [ask and set](src/start/conversation.md), then
[check the binding and subscribe](src/start/looking_glass.md). The controller
keeps its own idea of what the fader means.

**[The Guide](src/guide/packet_cost.md)** explores seven design questions.
Each chapter starts with a small problem, counts bytes or measures work,
then follows a compiled solution. You can go straight to
[binding](src/guide/units.md), [routing](src/guide/routing.md),
[serial links](src/guide/framing.md), [retries](src/guide/replay.md),
[grouped changes](src/guide/transaction.md) or [time](src/guide/time.md).

## Build and listen

Run these commands from the directory containing GRIN's CMakeLists.txt.
In a Catenae checkout on the OSC branch that directory is `grin/`.
Choose a fresh filename for the audio. The example overwrites it.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGRIN_BUILD_TESTS=ON -DGRIN_BUILD_TUTORIAL=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
./build/tutorial/message
./build/tutorial/schedule build/gain.wav
```

Open `build/gain.wav` in an audio player. With a multi-configuration
generator, look for executables in `build/tutorial/Release/`. On Windows,
append `.exe`. The code needs no sound device, network, or Catenae library.
For an installed package, configure `tutorial/` as its own CMake project
and set `CMAKE_PREFIX_PATH` to the installation prefix. The
[isolation test](../tests/breakout.sh) does this for all twelve programs.

## Check or render the book

The chapters are ordinary Markdown. CTest runs each example. With Python
3.9 or newer available at configure time, CTest also checks the book and
runs the programs again to compare their output, including the WAV format,
pitch and amplitude ratio. The following commands run those checks directly
and optionally build a searchable book using mdBook 0.4 on PATH.

```sh
python3 guide/check.py
python3 guide/check.py --bin-dir build/tutorial
python3 guide/check.py --html build/book
```

Choose a new destination each time you render. Open `build/book/index.html`.
The source appendix travels with the book. Links to measurements, integrations
and headers open the OSC branch. Set `GRIN_SOURCE_URL` to another base URL
for the GRIN directory when rendering from a different revision.

## Edit a chapter

Keep one program per chapter in [tutorial](../tutorial). Use the same stem
for the Markdown and C++ files. Register new programs in
[tutorial/CMakeLists.txt](../tutorial/CMakeLists.txt) and link their chapters
in [SUMMARY.md](src/SUMMARY.md). Waf discovers the programs automatically.

Mark complete regions in a source file with `// ANCHOR: name` and
`// ANCHOR_END: name`. A comment such as
`<!-- source: tutorial/message.cpp#encode -->` immediately above a C++ fence
selects the region. Run `python3 guide/check.py --refresh` and inspect the
diff. It removes common indentation and preserves the code. Review the
expected text under `<!-- stdout: message -->` independently. Refreshing
excerpts never updates expected results. Rebuild and run CTest after edits.
