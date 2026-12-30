# Deviation log {#deviations}

<!-- Copyright 2026 Timothy Place -->

What knowingly departs from the rules catenae is written to (PLAN.md section 8, D31). The
opening entries are from public summaries of MISRA C++:2023 and are unverified against its
text; no rule is quoted or numbered. An identifier is never reused.

"Uses" counts the suppressions of a warning that cite the entry, and
`scripts/check_suppressions.py` fails the build when the count differs; "—" marks a construct
rather than a suppression, which no suppression may cite. Where a construct is used is in the
last column, and in a comment citing the entry where it is.

| Entry | Departure | Why | Uses | Where |
|---|---|---|---|---|
| DEV-001 | A compiler extension: `CATENAE_CONSTINIT` | C++17 has no `constinit`; GCC's and Clang's spellings make a static that start-up code would build an error | — | `catenae/compiler.h` |
| DEV-002 | A compiler extension: inlining control | kernels and checks inline where they are called, cold paths stay out of line | — | `catenae/compiler.h` |
| DEV-003 | A compiler extension: `restrict` | a kernel's pointers do not alias, and the compiler is told so | — | `catenae/compiler.h`; used by `catenae/gain.h`'s steady loops, on a stage's `in` and `out` (AOU-007, checked at audit), and by `src/fft_mixed.h`'s twiddles, on the frame and the plan's table |
| DEV-004 | A compiler extension: atomic operations on a plain word | a `std::atomic` member would give a junction's state a constructor from C++20 on | — | `catenae/compiler.h` |
| DEV-005 | A compiler extension: reading the floating-point control register | the audit check of the host's flush-to-zero setting | — | `catenae/compiler.h`; read by `catenae/biquad.h`'s `run` at audit |
| DEV-006 | `memcpy` bit casts, and the `memset` behind `rests_at_zero` | C++17 has no `std::bit_cast`; zeroing a plain state in place builds no temporary | — | `catenae/stage_traits.h`; `catenae/tap.h`, whose reset is its analyzer's rest; `catenae/sanitize.h`, which reads a sample's exponent through its bits; `catenae/detail/residue.h`, which orders residues by theirs, read back through a volatile so that the compiler compares integers (CAT-CHAIN-018); `catenae/detail/bits.h`, whose `same_bits` compares two values by theirs; `catenae/compiler.h`, where MSVC's atomic operations on a float copy its bits in and out of a `long` |
| DEV-007 | A shift of a signed value | the fixed-point formats scale by shifting; one helper does every such shift, and shifts only values that are not negative, so none is implementation-defined | — | `catenae/shift.h` |
| DEV-008 | Guard-clause early returns, against a single exit point | a precondition handled first reads more plainly than a nested body | — | where a function has one |
| DEV-009 | `-Wunsafe-buffer-usage` off | a kernel indexes spans in its inner loop; the audit level checks the indices | — | `tools/warnings/clang.txt` |
| DEV-010 | vDSP's allocation | Accelerate's FFT setup allocates: one per format, of the longest length, is made at load, before `main`, and shared read-only (AOU-015), so no transform allocates; a transform that finds none fails `check::fft_backend_setup` | — | `src/fft_vdsp.cpp` |
| DEV-011 | Static storage for states, configurations, workspaces, mailboxes and exchanges | no heap (D22); a caller's arena is the alternative the guide shows | — | an integrator's |
| DEV-012 | Implicit conversions of `span` and `expected` | the standard's interface has them | — | `catenae/span.h`, `catenae/expected.h` |
| DEV-013 | Placement new and `std::launder` in the triple buffer a mailbox and an exchange hold | a post constructs the value in its slot, a take reads it through the laundered pointer | — | `catenae/detail/triple_buffer.h`; `scripts/check_slots.py` refuses an assignment into a slot (CAT-MAILBOX-003) |
| DEV-014 | Two members `stage_traits` looks for | to insist that a stage declares exactly one way to rest, it detects both `reset` and `rests_at_zero` | — | `catenae/stage_traits.h` |
| DEV-015 | MSVC's C4611 off around the battery's one `setjmp` | a failed check reaches a handler that must not return, and only `setjmp` and `longjmp` bring it back to the test that expected it on every leg without exceptions (D21); MSVC warns at any `setjmp` in C++, and this one's frame holds nothing to destroy | 1 | `tests/support/catenae_test/check_trap.cpp` |
| DEV-016 | `reinterpret_cast` in the FFT back ends | CMSIS-DSP and vDSP take their buffers as arrays of their scalars or of their own interleaved pairs; a bin is two of the scalar with nothing between, asserted where it is cast; and vDSP's split halves are placed by their address's alignment | — | `src/fft_cmsis.cpp`, `src/fft_vdsp.cpp` |
| DEV-017 | Clang's `-Wglobal-constructors` off around vDSP's setups | they are made at load, before `main`, so no transform allocates (DEV-010): a namespace-scope initializer, which is a global constructor, and AppleClang 21 reports a constructor function the same way, so no spelling escapes the warning; a function-local static alone would make them at a first call | 1 | `src/fft_vdsp.cpp` (Apple hosts only) |
| DEV-018 | A compiler extension: the trap | `CATENAE_TRAP()` stops the program where it stands: behind a check's handler, should it return, and in the default handler; C++17 has `std::abort`, which is the hosted library's and may run handlers of its own | — | `catenae/compiler.h`; `catenae/check.h`, `src/handler/trap.cpp` |
| DEV-019 | Clang's `-Wmissing-noreturn` off around a check handler's definition | `check_failed` is declared without `[[noreturn]]` so that the trap behind each check stands (PLAN.md section 3.4, CAT-CHECK-006), and the attribute cannot be added at a definition; a handler that does not return is what the warning then reports | 3 | `src/handler/trap.cpp`, `tests/support/catenae_test/check_trap.cpp`, `tutorial/check_failed.cpp` |
| DEV-020 | Clang's `-Wfunction-effects` off in the realtime sanitizer's build | the battery calls the audio path from a test function marked nonblocking, and Clang 20 then asks to prove each call it makes cannot block; the compiled core's entry points carry no attribute, so the proof cannot be made, and the sanitizer checks at run time what it would check | 1 | `cmake/catenae_warnings.cmake` (`CATENAE_REALTIME_SANITIZER` alone) |
| DEV-021 | Clang's `-Wdisabled-macro-expansion` off around Getting started's handler | the handler prints to `stderr`, which musl defines as a macro that names itself, `(stderr)`; Clang's `-Weverything` reports that at any use, on the Hexagon leg alone, and the handler is the one file built there that names a standard stream | 1 | `tutorial/check_failed.cpp` |
