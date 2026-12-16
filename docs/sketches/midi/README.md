<!-- Copyright 2026 Timothy Place -->

# The MIDI sketch

Throwaway evidence for `docs/design/midi.md`, as `docs/sketches/config-state/` is for the plan:
nothing here is library code, nothing builds on it, and nothing is copied from it unread. It builds
against the library as it is on `main` (no patch: the queue, the clock, the parser, the translation
and the helper add to the library and change nothing in it). Each number the design document quotes
is printed by one of the commands below.

| File | What it is |
|---|---|
| `midi_sketch.h` | `queue<T, Capacity>`; `frame_clock` with its design and state; `packet`, `stamped` and `midi_queue<Capacity>`; `byte_parser`, MIDI 1.0's bytes to packets of message types 1, 2 and 3; `translator`, type 2 into the MIDI 2.0 protocol's type 4 by M2-104-UM's Appendix D.3, with D.1.3's scaling; and `play`, a chain's call split at each packet due in it. |
| `host_check.cpp` | 34 checks on the host: the queue's order, drops and wrap; the clock's stamps; the parser's rules from the MIDI 1.0 specification; the scaling against both documents' printed values; the translation's rules; and `play` against the same calls split by hand, bit for bit, with two queues, a handler that sets a design and one that writes a control from its frame, and a late packet. |
| `queue_threads.cpp` | The queue and the clock between two real threads, a million items into a queue of 64, each stamped from a counter the audio side may have passed and checked against its reading's frame; built under the thread sanitizer too. It does not reach a torn read of the clock: with the clock's first check put back (`published - n < 2u` for `== n` in `stamp`), five runs still pass. |
| `measure.cpp` | For six counters and rates, how far the clock's multiply alone is exact and that its corrected conversion is exact over 2^32 ticks; the bytes a UART completes in a window of 32 to 512 frames; and the bytes of each piece's state. |
| `midi_main.cpp` | The workloads that are counted, one image a scenario, as the ratchet's are. Its opening comment lists the 20. |
| `uart_main.cpp` | The board's first CMSDK UART as the producer: its receive interrupt parses, translates, stamps and pushes; the main loop runs the voice by `play` and logs each packet; at the end the log is compared with the stream parsed in the main loop. |
| `make_stream.py`, `uart.sh` | The 380 bytes the UART is fed, written as a file and a header; and QEMU's command that feeds the file through a character device. |
| `count.py` | The key sketch's, its run directory renamed: counts the workloads under QEMU with the ratchet's plugin between the call markers, and reads each image's `.text`. |
| `counts_<key>.json` | What `count.py` wrote on each key. |
| `table.py` | Prints those records as the document's tables. |
| `CMakeLists.txt` | Builds the host programs, the workloads and the UART's program against a checkout. |


## The commands

```sh
S=build-midi    # any directory
cmake -S docs/sketches/midi -B $S -DCMAKE_BUILD_TYPE=Release -DMIDI_CATENAE_ROOT=$PWD
cmake --build $S -j 4
$S/host_check
$S/queue_threads
$S/measure

# The thread sanitizer (GCC 13; Clang 18's runtime is not installed here):
cmake -S docs/sketches/midi -B $S-tsan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DMIDI_CATENAE_ROOT=$PWD \
      -DCMAKE_CXX_FLAGS=-fsanitize=thread -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread
cmake --build $S-tsan -j 4 --target queue_threads host_check && $S-tsan/queue_threads

# The plugin, as bench.yml builds it (its QEMU_PLUGIN_HEADER_URL fetched to /tmp and checked):
gcc -shared -fPIC $(pkg-config --cflags glib-2.0) -I/tmp -o /tmp/libinsncount.so tools/qemu_insn_plugin/insn_count.c

# One key (m4f here), its counts and its UART:
cmake -S docs/sketches/midi -B $S-m4f -DCMAKE_BUILD_TYPE=Release -DMIDI_CATENAE_ROOT=$PWD \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake --build $S-m4f -j 4
python3 docs/sketches/midi/count.py m4f $S-m4f /tmp/libinsncount.so docs/sketches/midi/counts_m4f.json
docs/sketches/midi/uart.sh m4f $S-m4f

python3 docs/sketches/midi/table.py
```

The other keys take `-DCATENAE_M4_FPU=OFF` (`m4-softfp`), `cmake/arm-cortex-m33-mps2.cmake`
(`m33`) and `cmake/arm-cortex-m55-mps3.cmake` (`m55`). Hexagon was not counted: its toolchain is
not in this container, and the receive interrupt is the Cortex-M boards'. Every build is `Release`,
as the ratchet's workloads are, and the workloads and the UART's program are built with
`-fno-exceptions -fno-rtti`, as the library is. QEMU is Ubuntu 24.04's 8.2.2, which CI installs.
