# The response to the audit of the FFT lengths design

The audit is `2026-12-07-fft-lengths-design.md`: 45 findings on `docs/design/fft_lengths.md` at
commit `e21e77d` and on its sketch. This file records what was done about it. It is a record: it is
not kept up to date with the design, and where the two differ the design is right, and `PLAN.md`
over both.

The lead's checks of the audit, `docs/sketches/fft_lengths/audit_checks.sh`, run over the sketch as
it was audited (`mixed.cpp`, `tables.cpp`, `trig_any.h`, `tables_any.h`), which stays. The revised
design is measured by `inplace.h`, `inplace.cpp`, `stack_inplace.cpp` and `tables_form.cpp`; the
numbers below are theirs, each quoted with the section that prints it,
`docs/sketches/fft_lengths/measure.sh <section>`, and `revised.txt` is what those sections printed.
"Design" is `docs/design/fft_lengths.md` at the commit that adds this file.


## The decisions

The audit left eight choices to the maintainer, each with a recommendation. The maintainer made them
on 2026-12-07, in an interview that put each with its recommendation: six as the audit recommended,
A with 16 kHz named beside 48 kHz, and F at all 24 new lengths where the audit had recommended
48 kHz's sixteen. C and G were each taken on a condition the sketch was to measure first, and it has.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| A (findings 9, 21) | The set reaches no length of 44.1 kHz's, and the design gave the wrong reason and set the alternatives aside without their costs. | The set as stated, 2^k times 1, 3, 5 or 15, a multiple of 8; 16 kHz named beside 48 kHz, 160 and 320 (10 and 20 ms) among its lengths. 44.1 kHz's whole and half milliseconds are multiples of 441 and another engine. | D60; design 1, 2 |
| B (1, 25) | The predicates the design widened take no format, so q31 at 960 compiled and failed at link. | `fft_accepts<S>` and `fft_accepts_constant<S>` carry the new lengths in `float` and `double`; `fft_tables<S, N>` and `fft_fixed_plan<S, N>` assert the second; `fft_supports(n)` and `fft_has_tables(n)` keep the powers of two and say so; the windows' gate is the format's (`window_accepts<S>`, `window_accepts_constant<S>`). D60 names D48: its signatures hold and its predicates' answers widen. | D60; design 6, 7 |
| C (5, 2, 4, 22) | The scratch rested on a false premise and cost CAT-FFT-010 split by length, a dispatch in the header and a pair's workspace. | In place by cycle leaders, on the condition that it measure within the ratchet's threshold beside the scratch. Measured: the same bits, 2.9 to 4.1 % more instructions than through a scratch at every length from 120 to 7680 (`counts`), and at 960 1.22 times 1024 per N log2 N in `float` and 1.26 in `double`, under 1.6. Taken: no scratch at any length. | D60; design 5.4, 5.6 |
| D (3) | With the FFT widened alone, the windows and the STFT opened at 960 over the arithmetic of 1024. | The first pull request holds the STFT's geometry at powers of two by a clause and a compile-fail case of its own, the windows' gate unchanged; the second opens both with the windows' new arithmetic. | design 8, 12 |
| E (7, 27, 30) | The tables' compile was measured in a form the library does not use, and their constant initialisation was not certain. | To 16384, in the fixed-point tables' form, each length's angles computed once for both formats; MSVC measured in the first pull request and read against `fb39548`'s counts of angles. | D60; design 4 |
| F (23) | Choice F had no bytes. | All 24 new lengths to 8192, 1,132,560 bytes of archive, if their compile in the second pull request is in proportion to the FFT's. | D60; design 7 |
| G (33) | Singleton's radix-5, its constants rounded, leaks a constant out of bin 0. | The form exact on a constant, on the condition that the floor over tones measured with it stay within the powers of two's. Measured: see the first point below. Taken as the form, its floor a limit. | design 5.3, 5.5, 10 |
| H (25) | "Nothing of it gates C9" let CM change a frozen contract after 1.0. | CM before C9. | D60, the CM row; design 6 |


## What the revision found that the audit did not have

- **G's condition, read strictly, is met by no form.** Over 900 tones a tone's error is above white
  noise's at every length, the powers of two's included, and at a new length it stands above the
  powers of two's worst: 1.06 times in `float` and 1.14 in `double` at the lengths with a radix-5
  module, and 1.15 and 1.18 at the radix-3 lengths, which have none (`floor`: 1.96e-7 and 4.03e-16 at
  f = 5 and 15, 2.13e-7 and 4.18e-16 at f = 3, against 1.85e-7 and 3.53e-16). The form exact on a
  constant is under Singleton's over tones in both formats (2.06e-7 and 4.14e-16) and within 1.02
  times it over noise, so G's question, which form, is answered in its favour; whether the new
  lengths' floor is acceptable at all is not G's question, and is put to the maintainer: the design
  takes the form and states the ratio as a limit, CAT-FFT-011.
- **The two shortest lengths are above the threshold in either form.** At 120 and 240 a forward is
  1.89 and 1.62 times its power of two per N log2 N in `float` in place (1.83 and 1.56 through a
  scratch), 2.09 and 1.71 in `double` (`counts`): the pass, the transpose and the post-pass's fixed
  costs are a larger share of fewer operations. The design states the threshold from 480 up, where
  every length is within it, and the ratchet counts 960.
- **The length-15 module in place and in order.** The audit measured the pass as the design
  described it, the 15 values copied out, at 592 bytes; written by Burrus and Eschenbacher's in-place,
  in-order prime-factor form, at most five values live, the engine's largest frame of its own is 192
  bytes, and nothing in its unit passes 512 under GCC or Clang at `-O3`, `-O2` or `-Os` (`stack`). The
  radix-3 and radix-5 passes apart, which the audit's finding offered, are not needed.
- **Fewer leaders at a constant length.** With E at 16384 the constants hold at most 44 leaders at a
  length (1280) and 244 in all, against the audit's 70 and 372 to 65536; a length made at run time
  finds its own by an early-exit test in at most 16.0 steps a value of M to 2^20, the same leaders as
  brute force at every new length (`cycles`, `sizes`). The audit's level-by-level unshuffle was not
  built: the leaders cost what C asked.
- **The table's size at a constant length** is read from a variable template evaluated once a length,
  because Clang does not remember a constexpr call's value and the size counts the cycles. The
  fixed-point tables' form then takes GCC 4.3 s and Clang 15.4 s for the new lengths to 16384, against
  10.7 and 20.3 in today's form, the same 54 sections and bytes under each compiler (`form`).
- **16 kHz.** Every new length is a whole or half millisecond at 16 kHz, as any multiple of 8 is; the
  converse is not true (7 ms is 112 frames, 2^4 7), and the design says so.


## Where each finding went

| Finding | What was done | Where |
|---|---|---|
| 1 | Choice B. A format refuses a length through its own predicates; `fft_fixed_plan<q31, 960>`, `fft_tables<q15, 960>` and `window_design<q15, 960>` are compile-fail cases. | design 6, 7, 11; CAT-FFT-004 |
| 2 | No transform takes a scratch it did not (choice C). A constant plan's every overload, the dynamic-extent ones too, calls its N's path; a plan made at run time dispatches on its length; the form given a scratch ignores it on the own `float` and `double`, as today. | design 5.4, 5.7, 6 |
| 3 | Choice D. | design 8, 12 |
| 4 | Section 5.7 says what a constant plan, a plan made at run time and `make()` each link; "must not grow" is gone. The first pull request records the `fft` probe's ceilings again from CI's run and states the growth, adds a probe at 960 with ceilings of its own and a link-gate check that an image transforming only by constant plans at powers of two holds no symbol of the mixed path (CAT-FFT-012). | design 5.7, 10, 11 |
| 5 | Choice C. Two leaders at 160, 480 and 960, four at 320; the transpose in place the gather's bits at all 33 new lengths to 65536, and the forward the scratch form's (`cycles`, `inplace`). | design 4, 5.4 |
| 6 | The length-15 module in place and in order (above); the stack bound described as it is: GCC's `-Wstack-usage=512` on the Linux GCC, arm64 and four Cortex-M legs, nothing on the others, the ceilings bounding call paths. Arm's GCC measures the frames in the first pull request. | design 5.3, 15; `stack` |
| 7 | The tables' compile measured in both forms on the revised lengths (above); choice E. | design 4; `form` |
| 8 | An image of its own, `catenae_tests_fft_lengths`, with the lengths each leg runs: every constant to 16384 and `make()` to 2^20 hosted; 120 to 960 in both formats and 1920 in `float` on the Cortex-M legs; the window constants on the M55 to 960, in its ITCM. | design 11 |
| 9 | Choice A; the reason is the factors 3^2 7^2, and what reaching them would take is stated. | design 1 |
| 10 | Section 10 drafted as WHEN and THEN with boundary values; the floors kept in CAT-FFT-001 and 002; new rows for the tone's limit (011), the link promise (012) and a new length's table (013); the STFT's segment range in CAT-STFT-004 and its floor in CAT-STFT-003; Kaiser's argument in CAT-WINDOW-001. | design 10 |
| 11 | `stft<q15, 960, 480, 1>` and `istft<q31, 960, 480, 1>`. | design 11 |
| 12 | The tests named and their helpers walking the set; `OutputBitsAreThePins` keeps its 19 and a test of its own pins the new lengths; DC and Nyquist exact zeros, a constant's other bins exactly zero; the STFT at 960 / 320, 960 / 240 and 1920 / 480 among its geometries; compile-fail cases for a fixed-point window, past E's and F's ranges and a back end at 960; five `Expect` lines and the renamed case. A scratch's overwrite and overlap are no longer questions: no new scratch. | design 11 |
| 13 | One floor a format over noise and tones, 900 tones at every length the leg runs. | design 5.5, 11; `floor` |
| 14 | Three seeds at every length; the reference the DFT of the input as rounded to the format, so a `float` row is the transform's error alone; each module written with its parentheses. | design 5.3, 5.5; `floor` |
| 15 | The bound f 2^L <= 2^33 and the error's factors 1.13, 3.04 and 3.04; the 2N grid carried to 2^21; the windows end at 16384, so their 2N grid at 32768. | design 3, 7 |
| 16 | Kaiser's argument 4 i (n - i) / n^2 from integers, exact at every power of two to 2^20, and tested against a reference that does not share it. | design 7, 11; CAT-WINDOW-001 |
| 17 | The window's gate is the format's, not the engine's; `make()` at a new length to 16384; the four run-time places in `src/window.cpp` named. | design 7 |
| 18 | The file lists, with the cards and messages by line and the guide's sentences the first pull request makes false, changed there by the Fable agent (D53). | design 12 |
| 19 | The back-end legs' guards, the C ABI and the notebooks built only where every format is the own engine's. | design 11 |
| 20 | 42 of the 45. | design 2, 9 |
| 21 | Zero padding, a resampler and Bluestein's algorithm, each with its cost. | design 1 |
| 22 | No scratch: an STFT's workspace at 960 is what its formula gives any N. | design 5.4, 8 |
| 23 | Choice F, its bytes stated. | design 7 |
| 24 | The radix-f pass kept scalar under GCC, as `fft_fir.cpp`'s loop is, and the Bench run's outputs on the M55 key read for it. | design 5.3, 15 |
| 25 | Choice H; D60 names D48. | D60, the CM row; design 6 |
| 26 | The sketch's hosts, `quadmath.h` under Clang and the library's noise rows stated. | design 13; the sketch's README |
| 27 | The fixed-point tables' form: a `constexpr` variable, evaluated or refused on every compiler. | design 4 |
| 28 | Counted in instructions under callgrind; the threshold 1.6 times the power of two above per N log2 N, from 480 up (above). | design 5.6, 15; `counts` |
| 29 | The mixed path's 7 KB a format and `make()`'s growth stated; the probe at 960 holds the first. | design 5.7, 15 |
| 30 | CI's limits named: some eight compiles of `src/fft.cpp` a standard, the link tests' cores under 300 s from 42.5 to about 47 under GCC and from 56.5 to about 72 under Clang; MSVC read against the 9,449 angles the new tables add to 32,766. | design 4, 15 |
| 31 | The post-pass is the reason for a multiple of 8, and what a multiple of 4 would add. | design 2 |
| 32 | The inverse is the forward's steps in the other sense. | design 5.2 |
| 33 | Choice G. Every bin but DC exactly 0 for a constant at all 33 new lengths to 65536 in both formats; Singleton's leaves up to 7.44e-9 in `float` at 10 of them (`modules`). | design 5.3 |
| 34 | The kernel's part is `fft_tables<S, 2L>`'s, bit for bit, and the battery checks it. The two are not shared: a plan is a pointer and a length (D54), and a table made at run time is one block. | design 4, 11 |
| 35 | Section 14 holds the record's eight; the proposal's G and I are noted as not the maintainer's. | design 14 |
| 36 | Hexagon's Clang named, with the exclusion it keeps. | design 11, 15 |
| 37 | The Cortex-M lengths are chosen against the heap: a frame at 3,840 in `double` is 30.7 KB; the boards' RAM is checked against the list in the first pull request. | design 11 |
| 38 | `src/fft_mixed.h` opens `CATENAE_BEGIN_FFT_NAMESPACE` (CAT-ABI-002). | design 6 |
| 39 | The parity battery's reference on the vDSP leg stated, and the own engines the reference by `PLAN.md` 7.2. | design 9 |
| 40 | `istft::guard_bits` is written so that a `float` segment of 960 never reaches `stft_log2`. | design 8 |
| 41 | KISS FFT's memory and its twiddles from the maths library; the conclusion rests on D28, 7.2 and CAT-FFT-003. | design 1 |
| 42 | A vDSP adapter at these lengths would widen DEV-010, and waits for a Mac consumer. | design 9 |
| 43 | RNNoise's window has half-sample symmetry; the notebook and the page take its geometry and claim no parity with its output. | design 8 |
| 44 | Singleton's transforms for factors 3 and 5; Gentleman and Sande for decimation in frequency; Cooley, Lewis and Welch for the post-pass, as `fft_srdif.h` cites them; and Burrus and Eschenbacher and Windley for the two things the revision adds. | design 1 |
| 45 | D25's count is right for an odd N; the half-length complex transform and the Nyquist bin need N even. | design 2 |
