# Audit of the design for FFT lengths beyond powers of two

2026-12-07. The maintainer asked for an adversarial audit of the plan for FFT lengths with a factor
3 or 5: D60 and the CM row of `PLAN.md`, the design document `docs/design/fft_lengths.md` and its
sketch `docs/sketches/fft_lengths/`, all at `e21e77d`. Six independent reviewers each read it
through one lens (the mathematics; conformance with the library's decisions and code; what it costs
on the targets; the FFT's users; the evidence and the premises; the work plan and its battery), each
told that the sketch was the author's and proved little by agreeing with him, and each required to
verify a claim before reporting it: by a derivation, by a program of their own, by compiling against
the library. The lead, who wrote the design, then re-ran what stands behind every major finding with
programs of his own, which are `docs/sketches/fft_lengths/audit_checks.sh` and the files it builds
(`audit_patch.py`, `audit_surface.cpp`, `audit_make.cpp`, `audit_kaiser.cpp`, `audit_stack.cpp`,
`audit_checks.py`); a line quoted below as *lead:* is that script's output, and its section is named.
`audit_stack.cpp` is the length-15 pass as section 5.3 describes it, written for its frame alone. The
reviewers' programs were under the session's scratch directory and do not survive it.

No library code exists yet, so nothing here is a defect of the library. Every finding is of the
design or its sketch.

## Result

45 findings. The mathematics stands: the trigonometry with its factor, the index map,
the sense of each step, the radix-3, radix-5 and radix-15 modules, the table and its twiddles read
from the post table, the smallest and the largest lengths and the accuracy at every length were each
attacked with programs that share nothing with the sketch but the library's own kernel, and held
("What held", below). What does not stand is **the surface**: section 6 widens predicates that take
no format and leaves the header's scratch dispatch, a property of the format, as it is, so the
library as the first pull request would leave it compiles q31 at 960, gives a window of the wrong
length and an STFT onto the wrong kernel, and links the new code into every image that makes a plan.
Two of its costs are understated, the length-15 pass's frame and the tables' compile under GCC, and
two premises the plan leans on are wrong: the gather needs no scratch, and the 44.1 kHz lengths are
not "a module" away.

| Severity | Count | Meaning |
|---|---:|---|
| major | 9 | a claim that does not hold, a promise the design cannot keep, a missing piece that would stop or break the work, or a premise of the plan that is wrong |
| minor | 21 | a real point with a small fix or a narrow reach |
| note | 15 | recorded so the record is whole |

Nothing found reopens D60's shape: the set, the powers of two on their own path, `float` and `double`
alone, the trigonometry and the decomposition stand. One finding touches another decision (25: D48,
and with it C9), and eight choices are the maintainer's (the last section).

## Major

### The surface

**1. The length predicates take no format, so a fixed-point plan, table or window at 960 compiles
and fails only at link.** Section 6 widens `fft_has_tables(n)` to "a length of the set", and section 2
says "a length outside a format's set fails to compile where it is a template argument". But
`fft_has_tables(n)` and `fft_supports(n)` take no format (`fft.h:72-81`), and they are the own engines'
whole compile-time refusal: `fft_tables<S, N>` (`fft.h:321`), `fft_fixed_plan<S, N>` (`fft.h:440`,
`!k_own || fft_has_tables(N)`), `window_design<S, N>` (`window.h:216`) and, through `fft_supports`,
`window_has_table` (`window.h:100`). They agree with `fft_accepts_constant<S>` today only because the
four own formats share the powers of two. With section 6 applied, `fft_fixed_plan<q31, 960>` and its
forward compile beside `!fft_accepts_constant<q31>(960)`, breaking CAT-FFT-004's "`of<N>()` compiles
exactly when `fft_accepts_constant<S>(N)`", and section 11's compile-fail case for it would compile; a
q15 window at 960 compiles too. `fft_supports`, whose comment is "Whether `make()` accepts n", is not in
section 6 at all, and is wrong at 960 for `float` or for q15 whichever way it is changed. Three
reviewers found it. *Lead (`surface`):* with section 6's rows applied as written,
`window_design<q15, 960>::half_size == 481` compiles, and "fft_fixed_plan<q31, 960> compiles; the link
fails: undefined reference to `catenae::boundary::fft_own_own_own_own::fft_tables<catenae::boundary::fixed<int,
31>, 960ul>::values'".

**2. The header chooses the scratch by the format, so an STFT at 960 compiles onto the power-of-two
kernel.** Section 6's row for `forward(frame, scratch)` and `inverse(frame, scratch)` says "the same, at
every length". Today both forms, in `fft_plan` and in `fft_fixed_plan`, dispatch on
`traits::k_scratch = !k_own || k_q15` (`fft.h:177`; `379-384`, `405-410`, `510-515`, `570-575`), which is
false for the own `float` and `double` whatever the length: given a scratch, they call the scratch-less
`run_forward(frame)`, the split-radix path. With only section 6's listed changes, `stft<float, 960, 480,
1>` carries a scratch of 480 in its workspace and transforms with the power-of-two kernel over a table of
960, a wrong spectrum with no error. The battery's accuracy at 960 would catch it; the design names
neither the dispatch nor its change. *Lead (`surface`):* the call `stft.h`'s `frame()` makes, at 960
with a scratch, references `fft_plan<float>::run_forward(complex<float>*)` and
`fft_tables<float, 960ul>::values`, and nothing else of the FFT.

**3. The first pull request alone opens the windows and the STFT at the new lengths, with a window of
the wrong length.** Section 12 puts `fft.h` in the first pull request and `window.h`, `src/window.cpp` and
`stft.h` in the second; section 8 says the STFT "compiles as soon as section 6 lands". The windows and
the STFT are gated by the FFT's predicates (`window.h:216`; `stft.h:57-59`), so after the first,
`window_design<float, 960>::make()` compiles and runs today's `src/window.cpp`, whose `window_log2`
rounds 960 up to 10: it writes the first 481 values of the window of 1024. `main` would carry an STFT at
960 over that window, with CAT-WINDOW-003 and the STFT's card still saying a power of two, until the
second lands. Three reviewers found it. *Lead (`surface`):* "hann at 960 by make(): w[240] =
0.450991422 (0.5), w[480] = 0.990392625 (1.0), largest error 0.0587; Hann(1024) at 480 is 0.990392640".

**4. Section 5.7's link claim fails for `make()` and for a plan made at run time, and the `fft` probe's
ceilings would fail in the first pull request.** Section 5.7 says a caller at a power of two "references
neither, and `--gc-sections` drops them", and section 11 asks for a probe that "must not grow".
`fft_plan<S>::make(n, workspace)` is one compiled function of a run-time n (`src/fft_plan.h:95-110`,
`src/fft.cpp:34, 47`), and it must fill a new length's table: every image that makes a plan, at any
length, links the trigonometry's division by f (on 32-bit Arm, the run-time library's 64-bit divide), the
module constants and the new fill. And `fft_plan<S>::forward(frame, scratch)` cannot know its length at
compile time, so whichever way it dispatches it references the new pass, at 512 as at 960; it is the
form the guide teaches as "the same call on every engine" (`fft.h:375`, `examples/fft_back_end.cpp:33`),
and `fft_fixed_plan`'s dynamic-extent overloads reach it (`fft.h:503-505`). The `fft` probe calls
`make(512)` (`bench/probe/fft_probe.cpp:55`). Reviewers measured the fill's growth at 1,886 to 2,630
bytes (x86-64 and a Clang Cortex-M33 object, `-Os`), against ceilings that leave 94 to 146 bytes for
`code.make`. The ceilings are also one-sided at the recorded value plus 3 % (`scripts/ceilings.py:42`):
"must not grow" is not what the gate checks. *Lead (`make`):* "today, x86-64 -Os: 4073 bytes of text";
"dispatch, x86-64 -Os: 6346 bytes of text"; (`counts`): `code.make` "2274 / 2368 (94)" on the M55, "2388 / 2496 (108)" on the M33 and
M4F, "3374 / 3520 (146)" on the soft-float M4.

### The transform

**5. The scratch's premise is false: the gather goes in place with two cycle leaders at 480 and 960,
or with none.** Section 5.4 says the gather in place "needs either a table of cycle leaders per length
or a search with no bound useful on the audio path. So the transform takes a scratch", and choice D
rests on it ("in place would need a permutation table per length or a redesign"). The gather is the
permutation p -> f p mod (M - 1), and its cycles are few: at most 70 leaders at any constant length,
372 for all 33, and `make()` can compute those of a run-time length off the audio path as it computes
the table; cycle-following is then one pass of M moves with one temporary. The mathematics reviewer
found a second route with no table at all, a level-by-level unshuffle of the f x L matrix, checked at
every new length to 2^20 and costing, untuned, about 0.6 to 0.8 of a forward. The scratch costs what
findings 2 and 4 and section 6 list: CAT-FFT-010 split by length, a run-time trap for a frame-only
caller, a compile-fail case, 3,840 bytes more of STFT workspace at 960 (7,680 for a pair, finding 22), and
the link question. The scratch may still be the right choice, on speed; it is not the only one. *Lead
(`cycles`):* "to 65536 (33): most 70, 372 in all"; "N = 480, f = 15: 2 leaders"; "N = 960, f = 15: 2
leaders, the longest cycle 239; in place equals the gather: True"; and so at every f in 3, 5, 15 and L
from 4 to 2048.

**6. Written in place as section 5.3 says, the length-15 pass in `double` breaks the GCC legs' stack
bound, and the bound is not where sections 5.3 and 15 look for it.** Section 5.3 counts the sketch's
copy at 480 bytes and says "the library's works over the 15 in place, by the maps, and the bound is
checked on every leg as today"; section 15 would split the pass "if [it] cannot be held to 512 bytes in
`double` on the Cortex-M and Hexagon legs". Written so, its frame is 592 bytes in `double` at the core's
`-O3`, 560 to 576 at waf's `-O2` and 608 under GCC's thread sanitizer, and the sketch's own
`complex_transform` is 704; radix-5 and radix-3 passes apart stayed under 512 in every build the
embedded reviewer tried. The bound itself is `-Wstack-usage=512` in `tools/warnings/gcc-library.txt`,
GCC's alone: it binds the Linux GCC, arm64 and four Cortex-M legs, where the first build to fail would
be Linux GCC's, and nothing binds Hexagon's Clang, Clang, AppleClang or MSVC. The ceilings bound whole
call paths at their recorded value plus 3 %, not at 512 (`stack.make.static` is 540 / 560 on every
Cortex-M key), and Hexagon's key has no stack figure. Two reviewers found it. *Lead (`stack`):* the pass
written from section 5.3's words for its frame, "-O3: -Wstack-usage=512: stack usage is 592 bytes float
400 B; double 592 B"; at `-O2`, "float 256 B; double 400 B".

### The cost

**7. GCC's compile of the new tables is about two and a half times what section 4 quotes: the sketch
defines them otherwise than the library does.** Section 4 and choice E quote "+12.3 s" under GCC to
65536 and "+2.8 s" to 16384. The sketch's `tables.cpp` defines each table as a `constexpr` member; the
library defines it `CATENAE_CONSTINIT const ... = make_fft_table<S, N>()` (`src/fft_plan.h:91`). The
bytes are the same, and GCC takes some 30 s in the library's form against some 12 in the sketch's; with
the new tables in it `src/fft.cpp` would take about 50 s under GCC, not 35, and 1.1 GB at its peak.
Clang's figures hold. Written as the fixed-point tables are, an inline `constexpr` variable that the
constinit member copies (`k_fixed_fft_values`), the new tables take GCC 11 to 12 s and today's take
6.5 s rather than 20; computing each length's angles once for both formats, as `fb39548` did for the
windows, brings Clang's 56 s to 32 to 36. *Lead (`tables`):* "GCC, the sketch's definition: 11.975464528 s,
2084456 bytes of text and data"; "GCC, the library's definition: 30.087311748 s, 2084456 bytes of text and
data"; "66 rodata sections; the same name and bytes in both objects: yes".

### The plan

**8. The new tests go into the image that has thrice passed the M55's 2 MB of code, and no image is
planned.** Section 11 puts the tests in `test_fft.cpp`, `test_window.cpp` and `test_stft.cpp`, all in
`catenae_tests`, and section 12 names no `tests/CMakeLists.txt` change, while the new pass in `float`
and `double` links into that image too. The file records three splits for this reason, the latest
"by 900 bytes" for the leveler, and `test_fft.cpp` already caps the constants at 256 on the bare-metal
legs, since "the M55's 2 MB code region holds the battery only so": so the constant plans the STFT
uses at 480 and 960 never run on a Cortex-M leg, and the design does not say which lengths each leg
runs. Nor would the new window constants fit where section 12 puts them: the M55's image places
`.rodata` in its 512 KB of ITCM, `test_window.cpp` already stops at 4096 because every shape at 8192
in both formats, 245,820 bytes, has no room, and 3,840 alone would be 115,260 bytes. The leveler's audit
graded the same omission major. *Lead (`image`):* "test_fft.cpp is listed at
tests/CMakeLists.txt:131, among the sources of 109:catenae_add_gtest_executable(catenae_tests";
"tests/CMakeLists.txt:305:# passed the M55's 2 MB of code at the audit level by 900 bytes";
"tests/test_fft.cpp:45: constexpr std::size_t max_constant = max_n < 8192u ? 256u : 65536u;".

### The premises

**9. The 44.1 kHz lengths are not a radix away, and the design gives the wrong reason for leaving them
out.** Section 1 leaves out 441 and 882 frames because the real transform needs N even and the
post-pass a multiple of 8; choice A says "adding 7 ... brings 44.1 kHz's lengths". Every whole or half
millisecond at 44.1 kHz is a multiple of 441 = 3^2 7^2, so none is in the set at any parity, and 80 ms,
3,528 = 2^3 3^2 7^2, is a multiple of 8 and still out. With one radix-f pass of one odd f, adding 7 gives
f in 7, 21, 35 and 105: 441 needs 3 twice and 7 twice, so passes with twiddles between them, a general
mixed radix, which section 1 rules out. And 441 is odd and 882 and 1,764 are not multiples of 8
whatever the radices, so "any even length through Bluestein" contradicts section 2's own rule unless the
post-pass and the table's fill are rewritten. Reaching 10 and 20 ms at 44.1 kHz is another engine, not
a module. The recommendation, the set as stated, stands; the cost the maintainer is shown is wrong.
Context: Opus runs at 8, 12, 16, 24 and 48 kHz only, and RNNoise at 48 kHz. *Lead (`counts`):* "every
whole or half millisecond to 100 ms that is a whole number of frames is a multiple of 441: True; the
first: [441, 882, 1323, 1764]; in the set: []; the first a multiple of 8: 3528".

## Minor

| | Where | Finding |
|---|---|---|
| 10 | 1, 10 | The requirements. Section 1's "(CAT-STFT-005)" is "The fixed-point profiles", and no requirement states the STFT's segment range, which only `stft.h`'s card and assertion do; the geometry is CAT-STFT-004; the pair's floor is CAT-STFT-003 alone; CAT-FFT-001 is "The forward", the document's opening a `[TEXT]` with no UID. CAT-FFT-011 gives a second home to the floors CAT-FFT-001 and 002 already promise at every length. No row is drafted as a WHEN and a THEN with its boundary values, as `docs/contracts/conventions.md` asks and the svf and agc designs did; and section 5.7's link promise (CS made its own one, CAT-SVF-DESIGN-014), the tables within an ulp, each format's refusal and Kaiser's accuracy have no requirement, nor the limit section 5.5 measures. Four reviewers. |
| 11 | 11 | The STFT's compile-fail cases are written `stft<q15, 1, 960, 480>` and `istft<q31, 1, 960, 480>`; the classes are `<S, N, Hop, Ch>` (`stft.h:174, 335`), so they fail on N = 1 with today's message, test nothing, and their controls fail too. `stft<q15, 960, 480, 1>` and `istft<q31, 960, 480, 1>`. Three reviewers. |
| 12 | 11 | The battery as named. `FloatTracksDouble` is `float` against `double` at 512 alone, `LongLengthsTrackTheDftAndDouble` 2^17 to 2^20 on hosted legs; the DFT test is `ForwardIsTheExpMinusDftWithEveryBinStored` (4 to 256) and the round trip `InverseReturnsItsExponentAndRoundTrips`, neither named. The helpers and sweeps visit powers of two by `n *= 2` and call the frame-only forward; `OutputBitsAreThePins` asserts `i == 19`. Untested: DC and Nyquist as exact zeros, the scratch wholly overwritten, a scratch that overlaps the frame (no precondition forbids it; AOU-007 covers a stage's `in` and `out`), an overlap N / Hop of 3, 5 or 15 (960 / 320 is newly legal), the geometries section 8 names (960 / 240, 1920 / 480). Missing compile-fail cases: a q15 or q31 window at 960, a constant past E's range, a back end's plan at 960; five cases' `Expect` lines change, and `fft_length_not_power_of_two.cpp`'s name stops being true. |
| 13 | 5.5, 10 | Rms over white noise does not bound the forward's error. The worst of 300 tones is 1.3 to 2.4 times the noise rms at the same length, at powers of two as at the new lengths, so floors pinned "at twice" the noise (`test_fft.cpp:180`, `:319`) would fail a tone at 24 in `double` (3.38e-16 against 2 x 1.43e-16), and section 5.5's ratios hold for noise only (tones to 1.48). One floor per format over noise and tones: to 8192, 2.21e-7 in `float` and 4.08e-16 in `double`. |
| 14 | 5.5, sketch | Section 5.5's table. "The worst of three seeds" is one seed at 7680 and 8192 (`mixed.cpp:428`); with three, the powers of two's round trip reaches 4.17e-7 in `float` and their `double` rms 2.37e-16, and the gap between the new lengths' round trip and theirs is gone. The `float` column includes the input's rounding to `float` (1 to 4 per cent of it). And the bits, the pins and the "1.29 at 160" follow how section 5.3's radix-5 sums associate: `(x0 + c1 t1) + c2 t2` gives 1.19 at 160 in `double`; 5.3 should write its parentheses. *Lead (`seeds`):* "7680 15 \| 1.35e-07 1.57e-07 4.17e-07 \| 2.44e-16 2.96e-16 8.88e-16"; "8192 1 \| 1.31e-07 1.81e-07 4.17e-07 \| 2.37e-16 2.77e-16 8.88e-16". |
| 15 | 3, 7 | The trigonometry's range. `fft_trig.h`'s precondition 3 <= log2n <= 33 keeps y = floor(theta^2 2^64) at 7 or more; dividing by f makes the smallest angle f times smaller, so at k = 1 sin wraps to 0 from f 2^L = 2^33.58 at f = 3, and the sketch's own bound (`trig_any.h:40`, log2n <= 33 at any f) is false. The bound is f 2^L <= 2^33; nothing the library reaches is near it. Square-root Hann reads its angles on the 2N grid, past 2^20 at 655,360, 786,432 and 983,040, so section 7's "which is in the set too" fails above 2^19, and the sweep stopped at 2^20; carried to 2^21 it holds. `fft_trig.h`'s angle error of 2^-63 becomes 1.13, 3.04 and 3.04 times it at f = 3, 5, 15. *Lead (`trig21`):* "f = 3: 17 lengths 24 to 1572864 ... within 12.68 units ... floats not correctly rounded 0 ... doubles within 0.5036 ulp", and at f = 5 and 15, 11.90 and 11.91 units. |
| 16 | 7 | Kaiser's argument `2i/n - 1` is exact for a power of two n (`window.cpp:214`) and rounded at a new length, and the window's error passes the battery's bound at 7680 (beta 50: 4.14e-15 against 4e-15), which the test cannot see, its reference using the same rounded t. `4 i (n - i) / n^2` from integers is exact to 2^20. Three reviewers. *Lead (`kaiser`):* the argument "within 0.0 ulps" at 512, 1024 and 8192; 30.2 at 960, 326.5 at 1920, 471.0 at 7680. |
| 17 | 7 | The windows' gate. "`make()` at every length the format's FFT takes" is not what `window_design` is: it exists where `fft_has_tables` holds, to 65536 today, so with E at 16384 there is no window from 20,480 up. And the gate must not learn the engine: `window_design<float, 8192>` compiles on the M55, whose CMSIS-DSP float FFT ends at 4096, and `test_window.cpp` relies on it. `src/window.cpp`'s run-time path changes too, beside `octant_table<L>`: `direct_octants::at`, `window_value`'s `window_log2` and `window_one_minus_cos`'s `n = 1 << l`. |
| 18 | 12 | The file lists omit `capi/catenae_manifest.h` and `capi/exports.txt` beside `capi/transform_domain.cpp`, whose helpers hard-code 512; `bench/CMakeLists.txt`, `bench/ceilings.json`, `scripts/ceilings.py` and `bench/README.md`; `tests/CMakeLists.txt`; the cards and messages that list the lengths (`fft.h:27, 71, 77, 260`; `window.h:154, 217`; `stft.h:20, 178, 341`; `src/window.cpp:2`; `requirements/fft.sdoc:80`); and the text the change makes false: "the scratch's size is a constant of the build" (`guide/src/fft_back_ends.md:89-90`, `examples/fft_back_end.cpp:24-25`) and "the own engines take 4 to 2^20" (`fft_back_ends.md:162`), false once the first pull request lands and so changed in it, by the Fable agent (D53). `guide/src/transform_domain.md` is at 1,598 of its 1,600 words, and its "100 tables and 491,640 bytes" moves with F. Four reviewers. |
| 19 | 11 | The back-end legs build the battery, typed over `float` and `double`, the compile-fail cases and the examples with `float` on CMSIS-DSP (the M55) or both on vDSP, which refuse 960: each new case needs the guards the battery has (`if constexpr (fft_accepts_constant<S>(N))`, `// Requires: CATENAE_FFT_F32=own`), and an example at 960 has none. The C ABI and the notebooks are built only where every format is the own engine. |
| 20 | 2, 9 | vDSP's real DFT takes f 2^n with n at least 4 (Apple's documentation of `vDSP_DFT_zrop_CreateSetup`): 24, 40 and 120 are outside it, so an adapter would take 42 of the 45 new lengths, not "the same lengths". *Lead (`counts`):* "of 45 new lengths to 2^20, a multiple of 16 (vDSP's real DFT): 42; not: [24, 40, 120]". |
| 21 | 1, 14 A | The alternatives to a transform at 960 are set aside without their costs. Zero padding to 1024 costs 0.92 times the arithmetic but cannot be written in catenae's STFT (CAT-WINDOW-002 refuses a window with a zero past n = 0, CAT-STFT-004 a hop of 480 at 1024), so the 50 Hz bins are the reason. A resampler to 51.2 kHz is not in the library (`resample` takes 2^a 3^b). Bluestein's algorithm at M = 480 is two complex transforms of 1024 and the chirps, 4.9 times the arithmetic, 3,008 table values against 498 and 8,192 bytes of `float` scratch against 3,840, and its chirp on the 960 grid still needs section 3's division: "two more transforms" undersells it. |
| 22 | 5.4, 8 | The scratch is a stage's: an `stft \| istft` pair at 960 / 480 in `float` has a workspace of 15,632 bytes against 8,468 at 1024 / 512 (`double`: 31,264 against 16,936), two scratches and not one. Section 8 states 3,840. Two reviewers. |
| 23 | 7, 14 F | Choice F has no bytes. The 24 new window constants are 1,132,560 bytes in `float` and `double`, 2.3 times today's 491,640 and more than all 200 of today's tables (737,460); the 15 x 2^j alone are 457,620, and the sixteen whole and half milliseconds 826,080. Those are the archive's bytes, not an image's. *Lead (`counts`):* "today float and double 491,640 bytes, all four formats 737,460; the 24 new lengths in float and double 1,132,560; 15 x 2^j alone 457,620". |
| 24 | 15 | On the M55, GCC 13 at `-O2` and above vectorizes a complex product loop into Helium's `VCMUL` and `VCMLA`, fused with contraction off: commit `7c0c5ec` found it in a Bench run's outputs and not in the battery, which the bare-metal legs build at `MinSizeRel` (`src/fft_fir.cpp:18-24`). The radix-f pass's twiddle multiply has that loop's shape, and section 15's "the battery's pins on every leg are what would show it" would not. |
| 25 | D60, CM | CM changes what public predicates return (`fft_has_tables`, `fft_supports`, `fft_accepts`, `fft_accepts_constant`, `fft_scratch_size<float>`), in the interface D48 fixed for all four types at C4, and `PLAN.md` 10.1 has a workstream add files and not edit shared ones. "Nothing of it gates C9" then lets it change a frozen contract after 1.0. D60 should name D48 and say which holds. |
| 26 | sketch | The sketch's "prints the same on any host" means hosts with `__float128` and libquadmath: Clang does not find `quadmath.h` unless it is put on the path, and then prints the same; the signal is `std::uniform_real_distribution`, whose algorithm the standard leaves to the library. |
| 27 | 4, 15 | A table the compiler cannot finish is not a compile error where the library declares it `extern template` before defining it (`fft.h:621-622`, `fft_plan.h:91`): GCC 13 then puts it in `.bss` behind a guard and a start-up initializer with no diagnostic, and on MSVC `CATENAE_CONSTINIT` is empty. The amalgamation's compile passes no limits (AOU-012: GCC's default 2^25 operations); today's tables need 2^23 to 2^24, the new 49,152 and 61,440 in `double` 2^24 to 2^25, under twice the margin, and past it a 258 KB table would move to RAM unseen by a battery that reads the same bits. The fixed-point tables' form is evaluated or refused on every compiler. |
| 28 | 5.6, 15 | Counted in instructions, the library's measure, a new length costs 1.4 to 2.3 times the power of two above it per N log2 N on the host (1.49 at 960; at 960, 64,678 instructions against 1024's 46,729), not the 1.2 to 1.6 of wall time; by operations, 1.14 to 1.35. Section 15's "far above 1024's" has no number, and the ratchet records whatever CI measures: a threshold is wanted, such as 1.6 times 1024's per N log2 N on any key. |
| 29 | 5.7, 11 | The new path is about 7 KB of code a format at `-Os` (7,014 bytes on the M4F and M33 by Clang's back end, 7,547 by GCC on x86-64: 59 to 74 per cent more than today's forward), against an `fft` `code.forward` of 3,874 bytes on the M4F; no probe transforms at a new length and no ceiling holds it. `make()`'s growth adds `__aeabi_uldivmod`, which the link gate, holding out software double alone, passes. |
| 30 | 4, 15 | "CI's limits" are unnamed. Each hosted job compiles `src/fft.cpp`'s tables about eight times a standard (two CMake trees, each core and the link tests' two; waf at both levels), the link tests' cores serially under a 300 s limit: today 42.5 s with GCC and 56.5 with Clang for every source in turn, about 71 and 110 with the new tables. And the repository has MSVC evidence: `fb39548` records 131,000 first-octant evaluations running the Windows legs past 60 minutes and Hexagon's Clang past 30; the new tables to 65536 add 75,730 (`src/fft.cpp` would hold 108,496, against 32,766), to 16384 18,898. The angles, not the seconds, are what the first MSVC measurement is read against. |

## Notes

| | Where | Note |
|---|---|---|
| 31 | 2 | "A multiple of 8": the post-pass is the reason, and the first octant's reflection "lands on the grid" is not one, since `fill_post` fills every entry at any multiple of 4 given `first_octant` at (2b, L + 1). A multiple of 4 would take the post-pass's last pair alone when the pairs left are odd in number, a branch a multiple of 8 never takes, so no power of two's bit moves; checked at 12, 20 and 60. The lengths it would add are of no use at 48 kHz, and the rule stands. |
| 32 | 5.2 | "The inverse runs them backwards" is wrong; the steps it lists are the forward's, in the other sense, which is right (checked with e = 1 at every length to 65536). |
| 33 | 5.3 | A constant input no longer transforms to one bin at f = 5 and 15: Singleton's `x0 + c1 t1 + c2 t2`, its constants rounded, does not cancel (off-DC to DC: 2.26e-8 at 160 and 7.53e-9 at 960 in `float`; 0 at powers of two and f = 3). The form with (c1 + c2) / 2 = -1/4, `x0 - (t1 + t2) / 4 +- K (t1 - t2)`, K = sqrt 5 / 4, is exact on a constant, its module's worst rms 1.47e-7 against 1.31e-7 in `float` and 2.60e-16 against 2.57e-16 in `double`. Choice G. |
| 34 | 4 | Where f divides k, Q = (k / f) C exactly, so the kernel's part of a new length's table is the power of two's at 2L, bit for bit (36 lengths, none differ): a test against `fft_tables<S, 2L>`, and a table both could share. |
| 35 | 14 | Choices G and I of section 14 are not the maintainer's: twiddles read or stored give the same bits, an implementation question the ratchet answers; the power-of-two engine's speed is out of scope by section 1. H follows his rule of 2026-12-06 already. |
| 36 | 15 | Hexagon's Clang 19.1.5 has miscompiled two recent batteries at `-O3` (B32, R13) and crashes on the long-length FFT test (`tests/CMakeLists.txt:179`); section 15 does not name it. |
| 37 | 11 | On the bare-metal legs a frame and its scratch at 3,840 in `double` are about 30.7 KB each on the battery's heap; the boards' RAM was not checked against it. |
| 38 | 12 | `scripts/check_fft_namespace.py` starts from `fft.h`; a new `src/fft_mixed.h` opens `CATENAE_BEGIN_FFT_NAMESPACE` by convention, as `fft_srdif.h`, `fft_fixed.h` and `fft_backends.h` do (CAT-ABI-002), and the design should say so. |
| 39 | 1 | The parity battery's reference on the vDSP leg is a radix-2 transform in `long double` (`test_fft_backend.cpp:14-15`), not the own engine; the conclusion stands on `PLAN.md` 7.2's "own engines are the reference". |
| 40 | 8 | `stft_log2` "stays where only powers of two reach it" is loose: `istft::guard_bits` is evaluated in every format, and `istft<float, 960, 320, 1>::guard_bits` compiles, unused. |
| 41 | 1 | The allocation argument against PocketFFT is PocketFFT's alone: KISS FFT, which Opus and RNNoise use at these lengths, allocates nothing out of place at radices 2 to 5 with a caller's memory, but takes its twiddles from libm, against CAT-FFT-003. The conclusion rests on D28, 7.2 and CAT-FFT-003. |
| 42 | 9 | DEV-010 makes one vDSP setup a format, of the longest length, serving every shorter power of two; DFT setups are a length and a direction each and can share memory through `Previous`, so a vDSP adapter at these lengths is a widening of DEV-010, not an impossibility. |
| 43 | 1 | RNNoise's window is a Vorbis window with half-sample symmetry (`denoise.c:219-223`), and catenae's windows are periodic with w[n] = w[N - n]: the geometry is RNNoise's, the window is not, and the second pull request's notebook and page should claim no parity with it. |
| 44 | 1, 5 | Citations. "Singleton's rotations" is better "Singleton's transforms for factors 3 and 5", "rotation factor" being his name for the twiddle multiply; `fft_srdif.h` cites Cooley, Lewis and Welch (1970) first for the real post-pass; step 1's orientation is decimation in frequency (Gentleman and Sande, 1966). Every bibliographic detail checked was right. |
| 45 | 1 | D25 itself does not need N even: N/2 + 1 is the right count of bins for an odd N. "DC to Nyquist" and the half-length complex transform do. |

## What held

- **The trigonometry.** At f = 1 the statements are the library's, bit for bit, over 4,194,325 angles
  (L = 3 to 24, k = 0 included), in a transcription that divides by `unsigned __int128`, not the
  sketch's words. The division in 64-bit words matches `__int128` on 16 million random dividends for
  every divisor below 2^32, is constexpr in C++17 and needs no `__int128`. The precondition keeps Q /
  2^(L - 3) below 2^64 (derived). At f = 3, 5 and 15, over every first-octant angle of every grid to
  2^21, every `float` is correctly rounded and every `double` within 0.5036 ulp; the floor's own error
  is largest at k = 1, 4.27 units of the 64-bit mantissa at most.
- **The decomposition.** The index map and the formula of 5.1 (derived); the radix-3, Singleton's
  radix-5 and Good and Thomas's radix-15 modules, both senses, against a direct DFT (each map a
  bijection mod 15; nk = 5 n1 k1 + 3 n2 k2 mod 15 over all 225 pairs); the forward's sense and the
  inverse's e = 1, at every new length from 24 to 65536 and the three largest, by a transform written
  from the design's text over the library's own kernel, against a `__float128` mixed-radix reference
  itself checked against a direct DFT; the smallest lengths, whose L = 4 the kernel takes (it takes any
  L of 1 or more); the bit reversal an involution and the transpose not.
- **The tables.** The post table at f > 1 correctly rounded; the module constants correctly rounded at
  every new length to 2^20; `fill_kernel` over a new length's post table the kernel's twiddles; the
  quarter-turn walk the stored twiddles' bits for all 1,966,000 radix-f twiddles of the 45 lengths to
  2^20, r = N/8 included, the doubling exact. Every size of sections 2 and 4 (33 and 45 lengths,
  173,702 and 419,302 values, 66 to 1014 a length) re-derived; one section a table, and a COMDAT group
  each where the amalgamation compiles without `-fdata-sections`, so `--gc-sections` holds; the bytes
  the same in every form of definition and under both compilers.
- **The accuracy.** Section 5.5's table reproduces exactly from the sketch, and the reviewers' own
  engine agrees with it, under the caveats of findings 13 and 14.
- **The windows' arithmetic.** Rewritten at N = f 2^l over the sketch's trigonometry, `window.cpp`'s
  functions give the library's `make()` bits at every power of two from 16 to 65536 (327,705 values)
  and, at the 33 new lengths, the same error as there (Hann 0.750 ulp, square-root Hann 0.501, Hamming
  1.72 against 1.77, Blackman 4.31 against 4.23, Blackman-Harris 44.1 against 41.9); every octant read
  has k <= N/8 on its grid. The windows are periodic only. 481 values at 960.
- **The STFT** at 960 compiles with only the predicates changed; its loops need N a multiple of 4; its
  workspace carries the scratch by itself (3,840 bytes at 960 in `float`); its latency, tail and ratio
  are formulas of N and the hop; fixed point is refused through `stft_geometry`; the synthesis scale is
  `(2/N) / squares`, rounded once at 960. The FFT FIR keeps its own power-of-two rule and refuses a
  block of 480; the correlations and `planar_section` include no FFT header.
- **The library's own callers at a power of two** (the STFT, `fft_fir`, `fft_fir_design`) choose the
  scratch form at compile time and reference neither form of the new path.
- **The decisions.** D22 and D50 (the scratch is the caller's, in the workspace); D54 (a plan is a
  pointer and a length); D27 (`check::fft_scratch_size` traps before the transform); D25 and D38; D28
  and 7.2's "no silent fallback" (a back end keeps its own `fft_accepts`); D48's letter (no type,
  option or signature added). D60's wording matches the design and the form of D55 and D59.
- **The build.** GCC's default constant-evaluation limits finish the new tables (the amalgamation's
  case, finding 27 giving the margin); the limits are per core target; CMake and waf glob `src/*.cpp`
  and the amalgamation inlines new private headers; Clang's compile figures match section 4's; the
  only new runtime helper is the integer `__aeabi_uldivmod`.
- **The premises.** RFC 6716's frame sizes and its MDCT at 48 kHz; CELT's own complex FFTs of 480,
  240, 120 and 60 points, the cores of the design's 960 to 120; RNNoise's title, author, venue, its
  frame of 480 and window of 960; the set covering 10, 20 and 40 ms at every Opus rate and at 32 and
  96 kHz, the multiple of 8 costing only 20, 30 and 60 frames; every citation's details; PocketFFT's
  per-call allocation and private passes; CMSIS-DSP's powers of two. Every number the design quotes
  from `model.txt` is quoted rightly, and the sketch's exact sections print `model.txt` line for line
  under GCC and, given `quadmath.h`, Clang. Section 5.6's comparison is fair to PocketFFT.

## Not checked

Arm's GCC (Clang 18's Arm back end stood in, so every Cortex-M frame, size and helper above is
Clang's), MSVC, AppleClang, Hexagon's Clang and arm64: none was on the host, and fetching Arm's GCC was
refused. Instruction counts under QEMU on the Cortex-M and Hexagon keys, and the inverse's. The M55's
image with the new tests in it, judged by bytes alone. The windows' compile at the new lengths, which
no code yet makes. vDSP on a Mac. Singleton's 1969 paper itself (his netlib program of 1968 stood in),
Good's and Thomas's texts. `uniform_real_distribution` under libc++ and MSVC. Lengths of twice an odd
number, argued and not built. The STFT pair's numerics at 960, which needs the engine.

## What is the maintainer's

Each with the lead's recommendation. None is acted on in this change.

| | Choice | Recommended |
|---|---|---|
| A | **The set** (9). 44.1 kHz's lengths are 441 j: a general mixed radix and a real transform at odd N, or Bluestein's algorithm (21), another engine. | The set as stated, the cost stated rightly. |
| B | **Where the format enters the predicates** (1, 25). | The per-format predicates (`fft_accepts<S>`, `fft_accepts_constant<S>`) carry the new lengths, and every template a format can refuse asserts them; `fft_has_tables(n)` and `fft_supports(n)` keep the powers of two and say so; a window's gate is the format's and not the engine's (17). D60 names D48: its signatures hold and its predicates' answers widen. |
| C | **The scratch or the gather in place** (5, 2, 4, 22). The scratch costs CAT-FFT-010 split by length, a trap and a compile-fail case for the frame-only form, the dispatch of finding 2, and 7,680 bytes of a pair's workspace at 960; in place costs a list of at most 70 cycle leaders a constant length (372 in all), which `make()` writes for a length made at run time, or a level-by-level unshuffle with no list at all. | In place by cycle leaders, if the sketch measures its pass within the ratchet's threshold (28) beside the gather into a scratch; `forward(frame)` then serves every length and `k_scratch` keeps its meaning. Decided in the sketch before the first pull request. |
| D | **When the windows and the STFT open** (3). | The first pull request holds `window_design` and `stft_geometry` at powers of two by a test of their own, which the second removes with the windows' new arithmetic. |
| E | **The constants' range** (7, 27, 30). | To 16384, the tables in the fixed-point tables' form with each length's angles computed once for both formats; MSVC measured in the first pull request and read against `fb39548`'s 131,000 evaluations. |
| F | **The windows' constants** (23). All 24 to 8192 are 1,132,560 bytes of archive; the sixteen whole and half milliseconds 826,080; 15 x 2^j 457,620. | The sixteen whole and half milliseconds, `make()` for the rest, if their compile measured in the second pull request is in proportion. |
| G | **The radix-5 module** (33). Singleton's form is the more accurate; the form with -1/4 keeps a constant in one bin, as every power of two does. | The form exact on a constant, if the floor of finding 13 measured with it stays within the powers of two's. |
| H | **CM and C9** (25). | CM before C9, as CT is, so the predicates' answers widen before they freeze. |

The rest are corrections the design document owes without a choice: the header's dispatch and what
`make()` and the run-time form link, with the `fft` probe's ceilings re-recorded and a probe at a new
length (2, 4, 29); the length-15 pass written as passes that hold the bound, and the bound described
as it is (6); the tables' compile quoted in the library's form (7) and their constant initialisation
made certain (27); an image of its own, with the lengths each leg runs (8); the 44.1 kHz reasoning (9)
and the alternatives' costs (21); the requirements drafted in form (10); the battery and its
compile-fail cases (11, 12, 19); the floor over tones (13) and section 5.5's table (14); the
trigonometry's bound and the 2N grid (15); Kaiser's argument from integers (16); the file lists (18);
vDSP's lengths (20); the pair's workspace (22); the Helium hazard (24); the sketch's hosts (26); the
instruction counts and a threshold (28); CI's limits by name and the angles (30); and the notes.

## What this does to the plan

The two pull requests stand in shape, and the first grows. It carries the format into the predicates
and the dispatch into the header (B), holds the windows and the STFT at powers of two (D), re-records
the `fft` probe's ceilings and adds a probe at a new length, gives the tests an image of their own,
and writes the tables in the fixed-point form (E). Before it is built the sketch answers C: the gather
in place measured beside the scratch, the length-15 pass in passes under the bound, the radix-5 form
of G, and the floor over tones. Section 15's list of what would stop the work named two of the major
findings in kind, the stack and the compile, and looked for each where it is not; it missed the other
seven, and is rewritten with the document.
