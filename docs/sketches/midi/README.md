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
| `host_check.cpp` | 61 checks on the host: the queue's order, drops and wrap; the clock's stamps, its count skipping 0, `from_spec`'s refusals and any ratio against 64-bit floor and ceiling; the parser's rules from the MIDI 1.0 specification, one byte making two packets and the group's range; the scaling against both documents' printed values; the translation's rules, the bank's LSB, a CC 38 alone and CC 6 held; and `play` against the same calls split by hand, bit for bit, with two queues, a handler that sets a design and one that writes a control from its frame, late packets and falling stamps, a stereo key, a planar chain's channels and a fixed extent written in place. |
| `trap_check.cpp` | What `play` refuses at its entry (M23, M24), each case in a child whose check handler exits with 100 and the code: a short and a long control, a partial frame, a short stereo key, a small output, a call above the latency, and the same calls right. Each call carries a packet whose handler exits with 50, so a check made after the first piece shows. |
| `queue_threads.cpp` | The queue and the clock between two real threads, a million items into a queue of 64, each stamped from a counter the audio side may have passed and checked against its reading's frame, the threads made to overlap and the program failing if they did not; built under the thread sanitizer too. |
| `clock_threads.cpp` | The clock's torn read: buffers published in a tight loop against a thread that stamps in another, each stamp checked; its argument the stamps to take, a hundred million by default. With the reader's first form it counts wrong stamps in every run. Built under the thread sanitizer too. |
| `limit_check.cpp` | Where a packet lands in an `offset` behind `up2`, `up3`, `up2 \| down2`, `steady` and a segmented stage: at every frame of buffers of 64, 37 and 1, against f R (M26). |
| `mutate.py` | The checks against the header broken one way at a time: builds `host_check`, `trap_check`, `clock_threads` and `queue_threads` (the last two under the thread sanitizer too) over each copy and prints which caught it. |
| `audit/` | The audit's own checks, over the sketch as audited (`audit/as_audited/midi_sketch.h`, at `7fb7268`). |
| `audit-implementation/` | The lead's checks for the audit of what was built (`docs/audits/2026-12-22-midi-implementation.md`), over the library and not this sketch. `mutants.py` runs the audit's twenty mutants over the corrected tree, each one line of the library changed in a copy and the battery's own test source built and run over it; `mutants_as_audited.py` is the runner as audited and `uart_late.sh` the UART image with every packet ten buffers late, both over the tree at `4d50f86e`; `lead_check.cpp` prints what the library does on one input, a case named on its command line, and builds over either tree; `capi_counts.c` reads the played row's two counts from C; and `ci_uart.sh` reads the summary line the two UART images printed on CI, the line as the images at `4d50f86e` print it. Each file's opening comment has its command. |
| `measure.cpp` | For six counters and rates, how far the clock's multiply alone is exact and that its corrected conversion is exact over 2^32 ticks; the bytes a UART completes in a window of 32 to 512 frames; and the bytes of each piece's state. |
| `midi_main.cpp` | The workloads that are counted, one image a scenario, as the ratchet's are. Its opening comment lists the 22. |
| `uart_main.cpp` | The board's first CMSDK UART as the producer: its receive interrupt parses, translates, stamps and pushes; the main loop drains the queue, runs the voice by `play` and logs each packet; at the end the log is compared with the stream parsed in the main loop, and the interrupts, the most bytes in one, the most packets held and the overruns are printed. Built twice: `midi_uart`, a queue of 128, and `midi_uart_small`, a queue of 4 drained without `play` and slowly, so that it fills (M28). |
| `make_stream.py`, `uart.sh` | The 380 bytes the UART is fed, written as a file and a header; and QEMU's command that feeds the file through a character device, its third argument the image (`midi_uart` by default). |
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
$S/trap_check
$S/queue_threads
$S/clock_threads
$S/limit_check
$S/measure

# The thread sanitizer (GCC 13; Clang 18's runtime is not installed here):
cmake -S docs/sketches/midi -B $S-tsan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DMIDI_CATENAE_ROOT=$PWD \
      -DCMAKE_CXX_FLAGS=-fsanitize=thread -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread
cmake --build $S-tsan -j 4 --target queue_threads clock_threads host_check
$S-tsan/queue_threads && $S-tsan/clock_threads 2000000

# The mutations (about nine minutes at three jobs); it makes its own sanitizer builds:
python3 docs/sketches/midi/mutate.py --catenae $PWD --build $S --jobs 3

# The plugin, as bench.yml builds it (its QEMU_PLUGIN_HEADER_URL fetched to /tmp and checked):
gcc -shared -fPIC $(pkg-config --cflags glib-2.0) -I/tmp -o /tmp/libinsncount.so tools/qemu_insn_plugin/insn_count.c

# One key (m4f here), its counts and its UART:
cmake -S docs/sketches/midi -B $S-m4f -DCMAKE_BUILD_TYPE=Release -DMIDI_CATENAE_ROOT=$PWD \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake --build $S-m4f -j 4
python3 docs/sketches/midi/count.py m4f $S-m4f /tmp/libinsncount.so docs/sketches/midi/counts_m4f.json
docs/sketches/midi/uart.sh m4f $S-m4f
docs/sketches/midi/uart.sh m4f $S-m4f midi_uart_small

python3 docs/sketches/midi/table.py
```

The other keys take `-DCATENAE_M4_FPU=OFF` (`m4-softfp`), `cmake/arm-cortex-m33-mps2.cmake`
(`m33`) and `cmake/arm-cortex-m55-mps3.cmake` (`m55`). Hexagon was not counted: its toolchain is
not in this container, and the receive interrupt is the Cortex-M boards'. Every build is `Release`,
as the ratchet's workloads are, and the workloads and the UART's program are built with
`-fno-exceptions -fno-rtti`, as the library is. QEMU is Ubuntu 24.04's 8.2.2, which CI installs.
