# Assumptions of use {#assumptions}

<!-- Copyright 2026 Timothy Place -->

What catenae requires of its integrator and cannot check, or checks only at the `audit`
level (PLAN.md section 8). An identifier is never reused.

| Assumption | What the integrator ensures | Checked |
|---|---|---|
| AOU-001 | One thread per side of a junction, a mailbox, a queue or an exchange; one writer of a frame clock and any number of readers. On one core an interrupt counts as a thread, and runs whole between two of the other side's instructions where it preempts them; where the audio side is the interrupt of higher priority, a frame clock's reader reads again. | no; the deployment in which a frame clock's reader reads again is run on the bare-metal legs (`catenae_frame_clock_interrupt`) |
| AOU-002 | A state is reset before its first `process`, and afterwards only between calls, on the thread that runs the chain. | at audit, `check::state_not_reset` (from C1) |
| AOU-003 | A workspace is used by one thread at a time. | no |
| AOU-004 | A value posted through a mailbox or pushed into a queue owns what it refers to. A design that views a table crosses through an exchange, and AOU-028 to AOU-032 are what that asks. | where its type says it holds a view (`holds_view`): a mailbox or a queue of it does not compile (CAT-MAILBOX-004, CAT-QUEUE-005) |
| AOU-005 | A junction's configuration does not change while either side runs. | no |
| AOU-006 | A caller that pushes and pulls a `handoff` by hand in fixed blocks has checked `serves()` for them; `fed_by` asserts it where it makes the pull. | where catenae makes the pull |
| AOU-007 | `in` and `out` do not overlap; a stage that `is_in_place` may also be given one buffer as both. A control given to a chain's call does not overlap `out`. | at audit, in `gain`, whose loop relies on it, and for a control at a chain's entry (`check::buffers_overlap`) |
| AOU-008 | The host's flush-to-zero setting is the one the build states (`CATENAE_FLUSH_TO_ZERO`, on by default). | at audit, by every recursive stage's `run`, `check::flush_to_zero` |
| AOU-009 | `check_failed` does not return. | every check traps behind its call: a handler that returns stops the program there (CAT-CHECK-006) |
| AOU-010 | A setter is called between calls, never during one. A handler `play` calls is between two of the chain's calls, and may set a design. | no |
| AOU-011 | The amalgamation is built with floating-point contraction off. | no |
| AOU-012 | The amalgamation is built with the compiler's constant-evaluation limit raised for the FFT's tables where its default is short: Clang `-fconstexpr-steps=2000000000`, MSVC `/constexpr:steps2000000000` (GCC's defaults suffice). | the compiler: a table it cannot finish does not compile |
| AOU-013 | The storage a run-time FFT plan is made into outlives the plan and is not written while the plan is in use. | no |
| AOU-014 | A build that gives a format to CMSIS-DSP (D28) links a CMSIS-DSP of the tested window, v1.18.0, built with the configuration macros its CMake target hands catenae's adapters. | the instance structures' sizes, when the adapters compile (`src/fft_cmsis.cpp`) |
| AOU-015 | vDSP's transforms may share one FFT setup from any number of threads at once: a setup is only read once it is made. | no |
| AOU-016 | Withdrawn on 2026-12-18 with the stage it was stated for, which left the library; its number is not used again. | no |
| AOU-017 | An event is applied to a stage's state between calls of `process`, on the thread that runs the chain, and not between the calls of a `flush`. | no |
| AOU-018 | A state whose stage takes a backing is not copied to make a second instance: a copy views the same values, and running both corrupts both. A second instance is a second state reset with a backing of its own. | no |
| AOU-019 | A backing lives, and nothing else uses it, from the reset that binds it until its state is reset again or is no longer run. | no |
| AOU-020 | A backing is not a call's `in` or `out`, another backing of the chain, or the chain's state. | at audit, by the chain's reset and its entries, `check::buffers_overlap` (CAT-CHAIN-029) |
| AOU-021 | A frame clock's producer stamps a reading less than 2^31 ticks after the latest buffer's start or at most 2^31 before it: 4.47 s at 480 MHz, 35.8 minutes for a 1 MHz timer. | no |
| AOU-022 | A UART's receive interrupt that feeds a byte parser reads each byte within a byte's time of its arrival, 316.8 µs at MIDI's rate less 1 %, or the next byte overruns it. | no; the bare-metal test reads the UART's overrun bit, which QEMU's model of the UART never sets, so it is evidence on a board alone |
| AOU-023 | A handler that `play` calls takes no item from a queue of its sources, pushes into none as its consumer, and calls `play` again on none of them; one audio thread runs `play` over a set of sources; and an item's stamp plus the clock's latency stands less than 2^31 frames after the first frame of the call that takes it, and at most 2^31 before it. | no |
| AOU-024 | A stage outside the library that reads a `line` holds every time it reads to the line, between `line_least_frames` and `line_most_frames`, counts each read from the frame the line was last pushed or its next, and reads no line it has not bound; else at the boundary level it reads outside its backing, as with any index of its own. | at audit, by the line's checks of each member it indexes (CAT-LINE-009); a read that crosses the write point of a line not written in step, or reads the whole line from the frame just pushed, is in the memory and no check sees it (CAT-LINE-010) |
| AOU-025 | A translation's state (`translator_state`) is given the packets of one group, and a caller whose packets are of several groups holds a state for each. `translate` finds its state by a packet's channel and does not read its group: one state given two groups completes on one group the RPN, the NRPN or the bank that the other half gathered. | no |
| AOU-026 | A type whose author specialises `is_size_exempt<T>` as true holds stages, reads `stage_traits` of each, and keeps no table of its own beside them. | no: the limit of 512 bytes is then on each stage it holds, where that stage's traits are read (CAT-STAGE-007), and on nothing the type adds |
| AOU-027 | A table that a stage's design views, one an exchange has not given back among them, is written only between calls, by the thread that runs the stage or with it stopped, and `set_design()` with a design of the new words and their numbers follows before the next call. | no: the moving form of a filter bank notices new words by their values and ramps to them (CAT-FILTER-BANK-023), its latency, tails and residue staying the old design's until `set_design()` |
| AOU-028 | Every state that runs through the stage an exchange serves is named in each `take_into()`, has been reset, and runs on the thread that makes the call; no state that does not run is named. A state that stops is left out, and reset before it runs again. | no: a state left out may read a table that is being written, one named that never runs keeps every table where the stage fades (CAT-EXCHANGE-013), and one that runs on another thread is a data race |
| AOU-029 | The stage named in `take_into()` is the one that runs, not a copy, and nothing else sets its design while the stream runs. | no (CAT-EXCHANGE-013) |
| AOU-030 | Where a control thread keeps an `exchange_slots`, every design of one of its tables is posted through it, and a table is written only between the `writable_slot()` that gives its slot and that slot's next post. | no (CAT-EXCHANGE-013) |
| AOU-031 | An exchange is reset only while neither side runs and with every state settled or reset, and where there are slots by their `reset()`, which puts both back. | no (CAT-EXCHANGE-012, CAT-EXCHANGE-013) |
| AOU-032 | Where the design a stage was made with does not view the table of slot 0, the control thread says which slot it does view, or `elsewhere`, by the slots' `reset()` before the audio thread runs. | no: said wrongly, the table in use is given out to be written (CAT-EXCHANGE-013) |
