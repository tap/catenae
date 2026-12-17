<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the MIDI queue's design

The audit is `2026-12-16-midi-design.md`: 50 findings, 12 of them major, on `docs/design/midi.md`
and its sketch at commit `7fb7268`. This file records what was done about it. It is a record: it
is not kept up to date with the design, and where the two differ the design is right, and
`PLAN.md` over both. Nothing of the design is built, and no contract header has changed.

"Design" below is `docs/design/midi.md` at the commit that adds this file, and a number one of
its sections. The sketch was revised with it: `midi_sketch.h`, `host_check.cpp`,
`queue_threads.cpp`, `midi_main.cpp`, `uart_main.cpp`, `uart.sh`, `table.py` and the build, with
four programs added: `trap_check.cpp`, the helper's refusals at its entry; `clock_threads.cpp`,
the clock's torn read; `limit_check.cpp`, where a packet lands behind a stage that changes rate or
holds frames back; and `mutate.py`, the checks run against the header broken one way at a time.
The numbers below are the revised sketch's, each with the program that prints it, over the counts
made again on the four cores. The sketch's `README.md` has each command in full.

The lead's checks under `docs/sketches/midi/audit/` were left as they were. They build the sketch
as it was audited, kept in `audit/as_audited/`, so they print what the audit quotes.
`audit/play_cost.py` reads the counts, which were made again, and now prints the revised figures:
"fit: 45 a call + 44.4 a packet" on the M4F, "58 a call + 37.3 a packet" on the M33, and on the
M55 "1 packets: excess measured -111.0", "fit: -82 a call + 40.7 a packet".

## The decisions

The audit left eight choices to the maintainer, Q9 to Q16, each with the lead's recommendation.
He answered them on 2026-12-16, each as recommended. They are the design's M22 to M29, in order.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| Q9 (finding 9) | The frame clock is a fourth place where threads meet, and the rule named three. | M22. The clock is the queue's companion, a section of `queue.md`; the rule reads "a junction, a mailbox, or a queue and its frame clock"; the audio side alone writes it and any number of producers read it; `stamp` is lock-free and not wait-free; its orders' requirement states its argument. | design 2.3, 4.1, 4.2, 8, 11 |
| Q10 (1, 13) | The helper took spans alone, checked no buffer, and returned the frames where `process` returns nothing. | M23. It takes, checks and returns what `process` does: the chain's own arguments, the whole call checked once at its entry by the chain's codes, each view cut by its own values a frame, and `process`'s return. | design 6.1; `midi_sketch.h`, `host_check.cpp`, `trap_check.cpp` |
| Q11 (4) | Nothing checked that a call is no longer than the clock's latency. | M24. A boundary check at the helper's entry, code 12 as written, 13 as built: D67's backing took 12 first. | design 4.6, 6.1, 7.3, 8; `trap_check.cpp` |
| Q12 (6) | A CC 6 with no CC 38 is held without bound, unstated. | M25. Held, as D.3.3 allows, a Limit on the card; a timeout later; a CC 6 valid until the number changes. | design 2.1, 5.2; `host_check.cpp` |
| Q13 (12) | S72 asked for a voice behind a rate change, and M18 refuses the library's own. | M26. M18 stands; such a voice is given its packets by a caller who splits by hand; for a chain M18 admits, the Limit is measured. | design 6.5, 7.4; `limit_check.cpp` |
| Q14 (11) | D61's rows were said to be carried unchanged and were reworded, and the opening let S11 override M4 and M12. | M27. Section 1 quotes `control.md`'s rows word for word, and the opening says which document is right on what. | design opening, 1 |
| Q15 (32) | The second pull request's UART test ran the third's helper. | M28. It drains without the helper; the third adds the voice by `play`. | design 7.1, 11; `uart_main.cpp` |
| Q16 (26) | `sources` took one capacity for every queue. | M29. Each queue at its own capacity. | design 3.2, 5.6, 6.1; `midi_sketch.h` |

## What the revision found that the audit did not have

- **The thread test ran past where a stamp is a frame.** Loaded, `queue_threads`' consumer
  published buffers past 2^32 ticks, where a frame equals its reading over two only modulo 2^31,
  and the test printed "every stamp its reading's frame: FAIL" with the clock right. It now
  compares modulo 2^31, and the consumer waits when it is four million buffers past the last the
  producer waited for, so a reading stays within the 2^31 ticks `stamp` asks (design 3.6,
  `queue_threads.cpp`).
- **A check made after the first piece looks like no check.** The helper's output check could be
  removed and a refusal test still pass, since the chain's own entry checks each piece's output.
  So each of `trap_check`'s calls carries a packet due at frame 10 whose handler exits with 50: a
  check made after the call's first piece shows as 50 and not as its code (design 6.1).
- **The relaxed stores are not seen on x86.** The queue's two release stores made relaxed pass
  every program on x86; only the thread sanitizer reports the race. `mutate.py` builds
  `queue_threads` and `clock_threads` under it too, and those two mutations are caught there
  alone (design 3.6, 5.1).
- **The torn read is narrow.** With the first form, `clock_threads` alone counted 19 to 158 wrong
  stamps a run in a hundred million, so at the five million `mutate.py` first ran it counted none,
  and on a machine shared by three jobs its two threads may not run at once. The form was caught
  in each full run all the same, by `queue_threads` under the sanitizer in one and without it in
  the other; `clock_threads` runs a hundred million now, about six seconds alone (design 4.2).
- **The M55's fit has a negative cost a call.** Its compiler inlined the helper and the hand split
  differently at one packet, so the fit over 1, 4 and 16 packets gives -82 a call and 40.7 a
  packet. The design says so and does not quote a cost a call for that core (design 6.7).
- **A small queue does not fill on every board at every pace.** With a wait of 20,000 iterations
  after each drain, the M33 dropped nothing; at 100,000 every board fills its queue of 4 and drops
  some. QEMU's timing on the host sets how many, so the test checks the account and not a count
  (design 7.1).

## Major findings

| Finding | What was done | Where |
|---|---|---|
| 1. The helper checks none of the caller's buffers. | By M23: the whole call is checked once at the entry with the chain's own codes (1, 10, 11, 2) before any piece is cut, a fixed extent by the compiler; the output is a view written in place, never copied; nothing is returned for a fixed extent through a frame-synchronous chain. `trap_check` runs each refusal: "trap_check: 8 of 8 passed". `host_check` checks the fixed extent's return and in-place write. | design 6.1; `midi_sketch.h`, `trap_check.cpp`, `host_check.cpp` |
| 2. A key of more than one channel is cut by frames alone. | Each view is cut by its own values a frame, a key by its channels. `host_check` plays a stereo key through the ducking example's compressor against the call split by hand, bit for bit; `trap_check`'s `short_key` stops with code 11. | design 6.1, 6.3; `midi_sketch.h` |
| 3. The count of buffers published wraps to 0. | It skips 0, from 2^32 - 1 to 2. `host_check`: "its count skips 0 after 2^32 buffers, and a stamp is still its reading's frame". | design 4.1; `midi_sketch.h` |
| 4. A stamp can fall below the one before it, uncounted. | A packet whose frame is before the frame the helper has reached is applied there and counted late; by M24 a call longer than the latency is refused. `host_check`: "a stamp below the one before it is applied where the call stands, counted late"; `trap_check`'s `above_latency` stops with code 12. | design 4.5, 4.6, 6.2; `midi_sketch.h` |
| 5. A CC 38 alone is lost. | A CC 6 stays valid until the number changes, so a CC 38 alone is sent as a fine adjustment. `host_check`: "a CC 38 alone is a fine adjustment of the CC 6 held, and is sent"; "after a new number a CC 38 with no CC 6 for it sends nothing". | design 5.2; `midi_sketch.h` |
| 6. A CC 6 with no CC 38 is held without bound. | M25: stated as a Limit. `host_check`: "CC 6 alone, three values: two sent, the last held (a Limit, M25)". | design 2.1, 5.2 |
| 7. 6.7 adds two costs that overlap. | The derived rows give the helper's excess over the hand split at 1, 4 and 16 packets and its least-squares fit as a cost a call and a cost a packet, said not to be added to the rows above; the 157 against an unsplit `process` is named as another comparison. `table.py` prints the fit. | design 6.7; `table.py` |
| 8. A test reaches the clock's torn read in every run. | `clock_threads` reaches it: over the sketch's header it counts no wrong stamp in a hundred million, and with the first form put back seven runs alone counted 19 to 158. `mutate.py` runs it at a hundred million beside `queue_threads`; `seqlock_first_form` was caught by `queue_threads` in its full run, where the machine was shared by three jobs, and `seqlock_no_recheck` by `clock_threads`. 4.2's account of the window is said again and section 13's sentence struck. The library's battery carries the test (7.1). | design 4.2, 7.1, 13; `clock_threads.cpp`, `mutate.py` |
| 9. The frame clock is a fourth meeting place. | M22. | design 2.3, 4.1, 4.2, 8 |
| 10. Section 8 leaves out sentences and gives no words. | Section 8 gives each passage its old words, its new words and its pull request: D19, D44, D43 (no change, said why), D45 (no change), the charter, the opening lines of `PLAN.md`, `README.md` and `CLAUDE.md`, `CLAUDE.md`'s rule, 6.1's cores, section 6's new section, 6.3's assumptions of use, 7.3's sanitizers, 7.5's tenth kind, `c_abi.md` and its requirements, section 8's register and orders, AOU-001, the new assumptions, AOU-010, 11.2's rule 6 and the glossary, 11.3's table, the guide's Threads and clocks (by a spawned agent), `control.md` 4.4, D61, CC's row, section 13 and `check.h`. | design 8 |
| 11. D61's rows are said to be carried unchanged and are reworded. | M27: quoted word for word from `control.md` lines 67, 75, 86, 87, 107 and 136, and 8.2; a paragraph says where M4 and M12 amend S11, where S23's "without loss" holds, and that a block is a buffer here. | design opening, 1 |
| 12. M18 refuses the library's own voice at twice the rate. | M26. 6.5 places both cases: a chain M18 admits lands every packet at f R (`limit_check`: six chains, 102 packets each, "every packet landed at f R"), and one it refuses is given its packets by a caller who splits by hand. | design 6.5, 7.4; `limit_check.cpp` |

## Minor findings

| Finding | What was done | Where |
|---|---|---|
| 13. The helper takes spans alone. | By M23: a container or either extent of span, and a planar chain's channels in the caller's own containers. `host_check`: "a planar chain's channels in the caller's own containers, bit for bit the call split by hand"; a vector returns the frames. | design 6.1; `midi_sketch.h` |
| 14. A handler that touches the queue corrupts it. | The helper's comment, the design and the C handler's limits say the handler leaves the queues alone. | design 6.1, 7.3 |
| 15. The one-core sentence is one arrangement. | 4.2 says both: where the producer interrupts the audio it reads once, and where the audio side is an interrupt of higher priority the loop makes it right. AOU-001's new words say both. | design 4.2, 8 |
| 16. `queue_threads` is weaker than 3.6 says. | The producer waits for a new buffer every thousand items, and the program fails unless it waited a thousand times and kept more than 64; each item carries the producer's count of those kept, which the consumer checks. "961928 kept, 38072 dropped, 11775634 buffers, 1000 of them waited for by the producer as it ran ... ok". | design 3.6; `queue_threads.cpp` |
| 17. `host_check` does not check each rule. | A case for each of the fifteen mutations and each untested rule (F9 and FD, FE, F1, F3, F6, F5, an F0 inside SysEx, Note Off's velocity, the bank after a program change, the group kept, a CC 38 after a new number, a change of kind, a packet due at the call's length, the correction far from the buffer's start, the reader's check by `clock_threads`, the relaxed stores by the sanitizer). `host_check`: 61 of 61. `mutate.py` breaks the header 51 ways, each caught. The comment's "F4 and F5" now has a case each. | design 5.1; `host_check.cpp`, `mutate.py` |
| 18. 4.6's causes of a late packet are not the ones there are. | 4.6 names the three there are, with the audit's case, and says calls of varied sizes are not one. | design 4.6 |
| 19. 5.3 overstates where the two scalings differ. | 5.3 says where the difference is heard (RPN 0 1, 0 5, 0 7 and RP-049's 3D 00 to 08) and where it falls in ignored bits (RPN 0 0, 0 2, 0 3, 0 4, 0 6); "from 64 semitones and 1 cent". | design 5.3 |
| 20. A bank's LSB survives a new MSB. | A new CC 0 sets the held LSB to 0, as p. 12 says, M20 kept. `host_check`: "a new bank MSB sets its LSB to 0". | design 5.2; `midi_sketch.h` |
| 21. One byte can make two packets. | 3.2's bound is a window's bytes and one; the workloads count F0 01 F6 through the interrupt's path (worst 213 on the M4F) and a stamp behind the buffer's start (64). `host_check`: "one byte, two packets". | design 3.2, 4.3, 5.1, 5.5; `midi_main.cpp` |
| 22. "59 against 49" is an older sketch's. | The correction costs 9, 8, 8 and 8, from the audit's counts. | design 4.3 |
| 23. `from_spec` accepts what it should refuse and refuses a counter the design names. | It refuses a 0 in any field and accepts any other ratio, by whole frames and a fraction. `host_check`: "from_spec refuses a ratio or latency of 0"; "a counter slower than the frames (1 kHz, an RTC) and one of a tick a frame, exact either way", against 64-bit floor and ceiling. | design 4.1, 4.3; `midi_sketch.h` |
| 24. A group above 15 corrupts the message type. | `byte_parser::from_spec` refuses it. `host_check`: "a group above 15 refused". | design 5.4; `midi_sketch.h` |
| 25. The UART test exercises neither the capacity nor 7.1's account. | It counts interrupts, the most bytes in one, the most packets held and overruns, and prints them; a second image of a queue of 4 fills it and checks the account. Section 13's "as fast as they are read" is corrected. | design 7.1, 13; `uart_main.cpp`, `uart.sh` |
| 26. One capacity for every queue. | M29. | design 6.1 |
| 27. "Falls before the call's last frame" is one frame short. | "At or before". `host_check`: "a packet due at the call's length is the next call's frame 0, not late". | design 6.2 |
| 28. Words without a row. | Section 8 gives the glossary rows of queue, frame clock, packet, stamp and late, and tells the two groups and the two handlers apart. | design 8 |
| 29. What the integrator must hold is not registered. | Section 8 adds three assumptions and rewords AOU-010; the latency is a check (M24), not an assumption. | design 8 |
| 30. Section 10 leaves out what the draft decides. | Section 10 has each, and says F4, F5, F9 and FD are MIDI 1.0's own. | design 10 |
| 31. The parser, the translation and the clock are not templates. | By D4 they are compiled into `catenae`, and the counts are taken again across the call in the second pull request. | design 2.3, 5.5, 11, 13 |
| 32. The second pull request's UART test runs the helper. | M28. | design 7.1, 11 |
| 33. The clock's `from_spec` takes no spec. | `frame_clock_spec` with `with_` setters, and `from_spec` takes it; the parser's spec is its design, with `with_group`. | design 4.1, 5.4; `midi_sketch.h` |
| 34. A quote and a commit. | The two quotes cited to their pages, 5 and 30; the commit given in full with where it was read and the tags that have it. | design 2.2, 7.1 |
| 35. M16's q31 words meet a `float` voice. | 6.6 says the handler then converts by `convert`'s rule. | design 6.6 |
| 36. Section 12's second item is not a stop. | Moved below the list, as what does not stop the work. | design 12 |

## Notes

| Note | What was done | Where |
|---|---|---|
| 37 | 6.7 gives the split at 4 a call, names `control.md`'s chain, and says the rows "a gain set" are not the helper's price. | design 6.7 |
| 38 | The late count is read on the audio thread, said in 3.5 and 7.3. | design 3.5, 7.3 |
| 39 | Late packets of two queues taken the lower queue first, said in 6.4 and section 10. | design 6.4, 10 |
| 40 | A call of no frames, said in 6.2. | design 6.2 |
| 41 | MSVC's atomic loads, said in 3.1. | design 3.1 |
| 42 | System Reset is sent and leaves the state; what p. 33 asks is the handler's, a decision of the draft's. | design 5.1, 10 |
| 43 | CC 88 and a stray F7's clearing, said in 5.2 and 5.1. | design 5.1, 5.2 |
| 44 | MIDI's ±1 %, said in 4.5 and 5.5. | design 4.5, 5.5 |
| 45 | The AN386's second line, said in 7.1. | design 7.1 |
| 46 | Lamport's PUT waits, said in 2.2 and 3.6. | design 2.2, 3.6 |
| 47 | The refusal of M18 prints alone, said in 6.3. | design 6.3 |
| 48 | Recorded by the audit and not relied on; the revision relies on `clock_threads`. | design 4.2 |
| 49 | Nothing to do. | |
| 50 | The boards with one line alone, said in 7.1. | design 7.1 |
