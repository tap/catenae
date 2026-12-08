<!-- Copyright 2026 Timothy Place -->

# FFT lengths beyond powers of two: the design

This is the design of D60 (accepted 2026-12-08): the FFT, its windows and the STFT at lengths with a factor
of 3 or 5, in the detail milestone CM is to be written from. `PLAN.md` says what is decided and
what CM's pull requests are; this document says how: the lengths, the trigonometry, the tables,
the transform, the surface, what each user of the FFT does at the new lengths, the requirements,
the battery and the files of each pull request, and what the maintainer chose (section 14). Where
the two disagree, `PLAN.md` is right and this document is wrong.

**As proposed, 2026-12-07.** Nothing of it is decided but what D60 records the maintainer asked
for, segments of 480 and 960 frames, which no power of two is, and the choices of section 14.

**Audited 2026-12-07** (`docs/audits/2026-12-07-fft-lengths-design.md`): 45 findings, 9 of them
major. The mathematics held; the surface, the link claim, the scratch's premise, the length-15
pass's frame, the tables' compile under GCC, the test image and the 44.1 kHz reasoning did not.

**Revised 2026-12-07** by the maintainer's eight choices of that record, made the same day
(section 14), and by every finding: `docs/audits/2026-12-07-fft-lengths-design-response.md` says
what was done for each. The transform is now in place and takes no scratch; the format enters the
predicates; the first pull request holds the windows and the STFT at powers of two; 16 kHz is named
beside 48 kHz.

**Accepted 2026-12-08**, its two pull requests on `main` (62 and 64). CM is done, and this document
is evidence, as `docs/fit.md` is.

It is a working document. When a pull request lands, what it settled moves to where the library
keeps such things (the cards, the requirements, the contract pages) and this document says so
beside it; when CM is done the document is evidence, as `docs/fit.md` is.

Each number below is the output of `docs/sketches/fft_lengths/measure.sh <section>`, a sketch of
this design over the library's own private headers that is not library code, quoted with the
section that prints it. The design as revised is measured by `inplace.cpp`, `stack_inplace.cpp`
and `tables_form.cpp` (sections `modules`, `constants`, `cycles`, `sizes`, `inplace`, `floor`,
`inplace_speed`, `counts`, `stack`, `form`) and by `trig.cpp` (`trig`); `revised.txt` is what they
printed. The design as proposed was measured by `mixed.cpp` and `tables.cpp` (`lengths`,
`accuracy`, `speed`, `compile`), whose output is `model.txt`; the audit's checks are
`audit_checks.sh`. The speed and compile sections are wall times on a shared host and are
indications; every other number is exact and host-independent.

Contents: 1 why, scope and sources; 2 the lengths; 3 the trigonometry; 4 the tables; 5 the
transform; 6 the surface; 7 the windows; 8 the STFT; 9 what does not change; 10 the
requirements; 11 the battery; 12 the pull requests, file by file; 13 the sketch; 14 what the
maintainer chose; 15 what would stop the work.


## 1. Why, scope and sources

**The need.** A host frames its audio in milliseconds. Opus (IETF RFC 6716) runs at 8, 12, 16, 24
and 48 kHz with frames of 2.5 to 60 ms: its CELT layer at 48 kHz codes 120, 240, 480 and 960
frames (2.5, 5, 10 and 20 ms), and at 16 kHz, wideband speech, a frame of 10 or 20 ms is 160 or
320. An analysis on a 10 ms hop with a 20 ms window (Valin's RNNoise, "A hybrid DSP/deep learning
approach to real-time full-band speech enhancement", IEEE MMSP 2018) is a segment of 960 at a hop
of 480 at 48 kHz, and of 320 at 160 at 16 kHz. Today the STFT's segment is a power of two from 16
to 65536 (`stft.h`'s card and its assertion) because the FFT's length is (CAT-FFT-004). The
alternatives are not that segment:

- **Zero padding** 960 frames to 1024 costs 0.92 times the arithmetic, but its bins are 46.875 Hz
  apart and not 50, and catenae's STFT cannot be made to do it: a window with a zero past n = 0 is
  refused (CAT-WINDOW-002), and a hop of 480 does not divide 1024 (CAT-STFT-004).
- **Resampling** to 51.2 kHz, where 1024 frames are 20 ms, is not in the library: `resample` takes
  2^a 3^b.
- **Bluestein's algorithm** at M = 480 is two complex transforms of 1024 and the chirps: 4.9 times
  the arithmetic, 3,008 table values against 498 and 8,192 bytes of `float` scratch, and its
  chirp on the 960 grid still needs section 3's division.

**In.** The own floating engines (`float`, `double`) at every length N = 2^k f with f in {3, 5, 15}
and N a multiple of 8: by `make()` to 2^20 and as constants to 16384 (choice E). The windows at
those lengths, by `make()` to 16384 and as constants at all 24 to 8192 (choice F), and the STFT, in
`float` and `double`, to a segment of 15360. Their requirements, battery, harness rows and pages.

**Out.** Fixed point (q15, q31) and the back ends (CMSIS-DSP, vDSP) at the new lengths: each
refuses them through its own predicate (section 6). The FFT FIR, whose block stays a power of two.
The speed of the power-of-two engine, which PocketFFT outran in `float` at most lengths on this
host (`model.txt`, `speed`): a question of its own. And **44.1 kHz** (choice A). Every whole or half
millisecond at 44.1 kHz is a multiple of 441 = 3^2 7^2 frames, so none is in the set at any parity;
80 ms, 3,528 = 2^3 3^2 7^2, is a multiple of 8 and still out (`audit_checks.sh counts`). Reaching
them is another engine: passes of 3, 3, 7 and 7 with twiddles between them, a general mixed radix,
and a real transform at odd N (441), or Bluestein's algorithm with the post-pass and the table's fill
rewritten for lengths that are not multiples of 8. Not a module more.

**Sources.** The index map that splits a length-M transform into transforms of its factors is
Cooley and Tukey's: J. W. Cooley and J. W. Tukey, "An algorithm for the machine calculation of
complex Fourier series", Math. Comp. 19(90), 297-301, 1965; the pass first, its outputs twiddled,
is decimation in frequency (W. M. Gentleman and G. Sande, "Fast Fourier transforms: for fun and
profit", Proc. AFIPS Fall Joint Computer Conference 29, 563-578, 1966). The radix-3 and radix-5
modules are Singleton's transforms for factors 3 and 5 (R. C. Singleton, "An algorithm for
computing the mixed radix fast Fourier transform", IEEE Trans. Audio Electroacoust. AU-17(2),
93-103, 1969), the radix-5 written in a form exact on a constant (section 5.3). The length-15
transform as 3 x 5 with no twiddle between them is the prime-factor map of I. J. Good, "The
interaction algorithm and practical Fourier analysis", J. R. Stat. Soc. B 20(2), 361-372, 1958,
and L. H. Thomas, "Using a computer to solve problems in physics", in Applications of Digital
Computers (Ginn, 1963), done in place and in order by C. S. Burrus and P. W. Eschenbacher, "An
in-place, in-order prime factor FFT algorithm", IEEE Trans. ASSP 29(4), 806-817, 1981. The
blocks' transpose in place follows each cycle of the permutation from its leader (P. F. Windley,
"Transposing matrices in a digital computer", Computer Journal 2(1), 47-48, 1959). Everything else
is the library's own and already cited where it lives: the split-radix kernel, the real post-pass
(Cooley, Lewis and Welch first, `src/fft_srdif.h`) and the permutation, and the trigonometry
(`src/fft_trig.h`), which section 3 extends.

**Why not a back end.** PocketFFT (BSD-3), which `scipy.fft` uses, takes any length and was
considered first. It allocates in every transform (`rfftp::exec` makes a buffer of N values) and
its passes are private, so no scratch can be handed to it without changing its source. KISS FFT,
which Opus and RNNoise use at these lengths, allocates nothing when given a caller's memory, but
takes its twiddles from the maths library. Either would put an allocation on the audio path (D22),
a modified copy in the repository or a libm cosine in the tables (D28, CAT-FFT-003); and a back end
re-presents the own engine's contract, which the own engines define (PLAN.md 7.2): it cannot bring
a length the own engine does not have.


## 2. The lengths

**The rule.** A length of the own floating engines is N = 2^k f, f in {1, 3, 5, 15}, from 4 to 2^20,
and a multiple of 8 when f > 1. Each part has its reason:

| Part | Why |
|---|---|
| N even | The forward reads N real values as N/2 complex ones and writes the bins from DC to Nyquist, N/2 + 1 of them (D25, the frame of `fft.h`). D25's count is right for an odd N too; the half-length complex transform and the Nyquist bin are what need N even. |
| N a multiple of 8 | The post-pass pairs bins k and N/2 - k for 0 < k < N/4, the first alone and the rest two at a time, so N/4 - 2 must be even (`srdif::post_pass`); bin N/4 is its own partner. A multiple of 4 would need a branch for a last pair alone, which a power of two never takes, and would add only 12, 20 and 60 frames and their doublings by 2 and 4, of no use at the rates below. |
| f in {1, 3, 5, 15} | Every new length is a whole or half millisecond at 16 kHz, as any multiple of 8 is: 24 is 1.5 ms, 160 and 320 are 10 and 20 ms (not every one is in the set: 7 ms is 112 frames, 2^4 7). At 48 kHz the set's whole and half milliseconds are 24 x 2^j and 120 x 2^j. The set covers 10, 20 and 40 ms at 8, 12, 16, 24, 32, 48 and 96 kHz. 3 and 5 are the radices it needs; 15 is both. Apple's vDSP takes f 2^n with n at least 4 in its real DFT (`vDSP_DFT_zrop_CreateSetup`): 42 of the 45 new lengths to 2^20, all but 24, 40 and 120 (`audit_checks.sh counts`). |

**The new lengths** (`model.txt`, `lengths`). To 16384, 27 constant lengths beside the 15 powers of
two: 24 40 48 80 96 120 160 192 240 320 384 480 640 768 960 1280 1536 1920 2560 3072 3840 5120 6144
7680 10240 12288 15360; by `make()` six more to 65536 and 45 in all to 2^20. Of the 24 to 8192, the
whole or half milliseconds at 48 kHz are 24 (0.5 ms), 48 (1), 96 (2), 120 (2.5), 192 (4), 240 (5),
384 (8), 480 (10), 768 (16), 960 (20), 1536 (32), 1920 (40), 3072 (64), 3840 (80), 6144 (128) and
7680 (160); at 16 kHz, all 24.

**Who has them.** The own engines in `float` and `double` alone, through each format's own
predicates (section 6): `fft_accepts<S>` and `fft_accepts_constant<S>`. q15 and q31 keep powers of
two (section 9), and so do CMSIS-DSP and vDSP. A length outside a format's set fails to compile
where it is a template argument and is `status::out_of_range` from `make()` where it is not:
CAT-FFT-004's rule, unchanged.


## 3. The trigonometry

`src/fft_trig.h` computes cos and sin of theta = 2 pi k / 2^L, 0 < k <= 2^L / 8, in integer
arithmetic: the exact 128-bit product P = k floor(2 pi 2^61), read at the scale 2^-(61 + L),
then Horner's rule in Q0.64. Every table the engines and the windows hold comes from it, so their
bits are a function of the length alone on every target and no maths library is linked.

**The change.** At N = f 2^L the angle is 2 pi (k / f) / 2^L. `first_octant(k, L, f)` divides P
by f before anything else reads it: Q = floor(P / f), a 128-bit value divided by a small odd
number in 16-bit digits, each digit's dividend below 2^32 (no `__int128`, which MSVC lacks, and no
64-bit division, a library routine on a 32-bit core; constexpr in C++17), and every statement
after it is the library's with Q for P. Its precondition is k <= f 2^L / 8 and f 2^L <= 2^33: at
k = 1 the smallest angle is f times smaller than the power of two's, and past 2^33 its square no
longer holds the 7 bits Horner's rule reads (at f = 3 it wraps from f 2^L = 2^33.58). Nothing the
library reaches is near it. A power of two has its own entry, `first_octant(k, L)`, which divides
nothing, so every table of a power of two keeps its bits and an image that makes only a power of
two's tables, such as a fixed-point plan's, links no division. The two entries are inlined where
they are called, over one core out of line that both share. The truncated constant's relative
error of 2^-63 becomes 1.13, 3.04 and 3.04 times it at f = 3, 5 and 15.

**Checked** (`trig`, and `audit_checks.sh trig21` to 2^21):

| | Lengths | Angles | 64-bit mantissas within | Floats correctly rounded | Doubles within |
|---|---:|---:|---:|---|---:|
| f = 1 | 8 to 2^20 (18) | 262,143 | 12.34 units | every one | 0.5036 ulp |
| f = 3 | 24 to 786,432 (16) | 196,605 | 12.50 units | every one | 0.5036 ulp |
| f = 5 | 40 to 655,360 (15) | 163,835 | 11.87 units | every one | 0.5036 ulp |
| f = 15 | 120 to 983,040 (14) | 245,745 | 11.82 units | every one | 0.5032 ulp |

against `__float128`, over every first-octant angle of every length of the set to 2^20, each of
the four values `first_octant` returns (cos, sin, 1 - cos, 1 - sin), and at f = 1 the sketch's
statements give the library's bits over all 262,161 angles of 2^3 to 2^20, k = 0 included. Carried
to 2^21, which square-root Hann's 2N grid would reach past 2^19, the worst mantissa is 12.68, 11.90
and 11.91 units at f = 3, 5 and 15, every float still correctly rounded and every double within
0.5036 ulp; the windows end at 16384 (section 7), so their 2N grid ends at 32768. (`fft_trig.h`'s
header quotes 13.44 units and 0.5052 ulp, DspTap's measurement to 2^30.)

**The module constants** come from the same trigonometry on each length's own grid, each rounded
once: sin 2 pi/3 is cos 30 degrees (k = N/12), sin 2 pi/5 is cos 18 (N/20), sin 4 pi/5 is sin 36
(N/10), and K = sqrt 5 / 4 = (cos 36 + sin 18) / 2, the two 64-bit mantissas added in integers
before the rounding. All four are correctly rounded in `float` and `double` at every new length to
2^20 (`constants`); K is `0x1.1e3779b97f4a8p-1` in `double`.


## 4. The tables

**The layout** at N = 2M, M = f L, L a power of two, in values of T:

| Part | Values | What it holds |
|---|---:|---|
| post | N/2 | the post-pass's C_k = (1 + i W_N^k) / 2 for k < N/4, as the power-of-two table's first part, from the trigonometry at f |
| module constants | 4 | sin 2 pi/3, K = sqrt 5 / 4, sin 2 pi/5, sin 4 pi/5 (section 3); zero where f has no such factor |
| the split-radix kernel's | its `small` and `kernel` parts at L | the twiddles `srdif::fill_kernel` writes at resolution 32, 64 and L, read out of this length's post table as `srdif::fill_tables` reads them out of its own |
| the transpose's cycles | 1 + c | their count c and each cycle's leader (section 5.4), exact integers in T: every index is below 2^19, which `float` holds exactly |

The radix-f pass's twiddles, W_M^(n2 k1) for n2 < L and 0 < k1 < f, are not stored: the pass reads
each from the post table as it runs (section 5.3), as `srdif::unit` reads the kernel's when a table
is built. Read so, they are the same bits as stored ones (`model.txt`, `accuracy`: the forward the
same at all 33 new lengths to 65536), so reading them is no longer a choice: the ratchet measures
it. Where f divides k, Q = (k / f) floor(2 pi 2^61) exactly, so the kernel's part of a new length's
table is the power of two's at 2L, bit for bit (36 lengths, `audit_checks.sh`), which the battery
checks against `fft_tables<S, 2L>`.

**What they cost** (`sizes`, `form`): to 16384, 27 lengths and 43,875 values a format, 244 of them
cycle leaders and 27 their counts, against 114,974 for the powers of two from 4 to 65536. At a
single length the table is smaller than the power of two's above it: 67 values at 120 (112 at 128),
247 at 480 (484 at 512), 499 at 960 (932 at 1024), 1041 at 1920 (1828 at 2048), because the
split-radix kernel's part is at L. An image holds only the lengths it uses, one section each, so
the archive's 526,532 bytes are the build's cost, not an image's.

**The form** (choice E). Each length's first-octant angles are an inline `constexpr` array,
computed once for both formats; each format's table is an inline `constexpr` variable built from
them; and `fft_tables<S, N>::values` is a constant-initialized copy of it: the form
`k_fixed_fft_values` gives q15 and q31 today. A `constexpr` variable is a constant expression or
the program is ill-formed, so the table is evaluated when the core compiles or the compile fails,
on every compiler; today's form, `CATENAE_CONSTINIT const ... = make_fft_table()` behind an
`extern template`, leaves that to `CATENAE_CONSTINIT`, which is empty on MSVC. The table's size at
a constant N is read from a variable template evaluated once a length: it counts the cycles, a loop
of a few steps per value of M, and Clang does not remember a constexpr call's value, so a size
computed where each type names it is computed again at each. Measured on the new lengths to 16384,
`form`:

| | GCC 13 | Clang 18 | Bytes | First-octant angles |
|---|---:|---:|---:|---:|
| Today's form, each format its own angles | 10.7 s | 20.3 s | 526,532 (Clang 526,500) | 18,898 |
| The fixed-point tables' form, angles once | 4.3 s | 15.4 s | the same, section for section | 9,449 |

The two forms' 54 sections have the same names and bytes under each compiler. `src/fft.cpp` holds
32,766 angle evaluations today for the powers of two; `fb39548` records 131,000 first-octant
evaluations in `src/window.cpp` running the Windows legs past their 60 minutes and Hexagon's
Clang past its 30, so MSVC's compile is measured in the first pull request and read against those
counts, not seconds. Each hosted job compiles `src/fft.cpp` about eight times a standard (two
CMake trees, each core and the link tests' two at both levels; waf at both): GCC's 4.3 s more is
some 35 s a job, Clang's 15.4 s some 125, and the link tests' cores, compiled in turn under their
300 s limit, go from 42.5 s to about 47 under GCC and from 56.5 to about 72 under Clang (the
audit's finding 30).

**At run time** `make(n, workspace)` writes the same table into the caller's storage by the same
`constexpr` statements, so a plan made at run time is the constant's bit for bit (CAT-FFT-005).
It finds the cycles' leaders with no storage of their own, testing each index by following its
cycle until a smaller one appears: at most 16.0 steps a value of M at every new length to 2^20
(`cycles`), so `fft_workspace_size<S>(n)`, which counts them, and `make()` stay outside the audio
path, as `make()` is today.


## 5. The transform

### 5.1 The decomposition

The real transform is the library's: N real values read as M = N/2 complex ones z, a complex
transform of length M, and the real post-pass (Sorensen, Jones, Heideman and Burrus, as
`fft_srdif.h` cites). Only the complex transform is new, and only at M = f L, f > 1. With n = L n1
+ n2 and k = k1 + f k2 (n1, k1 < f; n2, k2 < L), W_M^(nk) = W_f^(n1 k1) W_M^(n2 k1) W_L^(n2 k2)
(Cooley and Tukey's index map: W_M^(L n1 f k2) = 1), so

    Z[k1 + f k2] = sum over n2 of W_L^(n2 k2) [ W_M^(n2 k1) sum over n1 of z[L n1 + n2] W_f^(n1 k1) ].

### 5.2 The steps

The forward, over the frame a of N/2 + 1 values, in place:

1. **The radix-f pass**: for each n2 < L, the f values a[L n1 + n2], their f-point DFT, output k1
   times W_M^(n2 k1), written back to a[L k1 + n2].
2. **The split-radix kernel on each block**: for each k1 < f, the library's kernel and
   permutation on a[L k1 .. L k1 + L), unchanged (`srdif::kernel`, `srdif::permute` at length 2L,
   over the kernel's part of this length's table). Block k1 then holds Z[k1 + f k2] at k2.
3. **The transpose**: a[k1 + f k2] = a[L k1 + k2], in place by the cycles (section 5.4). The frame
   holds Z in order.
4. **The real post-pass**, the library's, unchanged (`srdif::post_pass` at N, over this length's
   post table).

The inverse is the pre-pass (step 4's inverse), then steps 1 to 3 as written, in the other sense:
the same pass, kernel and transpose with the conjugate twiddles. It returns e = 1, as the
power-of-two engine's: the frame times 2 is N x. The sense: the library's kernel computes the
exp(+i) sum in the forward and the post-pass folds the conjugation into its arithmetic
(`fft_srdif.h`'s header), so step 1 is exp(+i) in the forward and exp(-i) in the inverse, and the
twiddles likewise. Step 1 first, its outputs twiddled, is decimation in frequency.

### 5.3 The radix-f pass

Each module is written with its parentheses, since how its sums associate is its bits.

**Radix 3**, in the sense sigma (+1 or -1), with s3 = sin 2 pi/3 from the table: t1 = x1 + x2,
t2 = x1 - x2; y0 = x0 + t1; m = x0 - t1 / 2; r = i sigma s3 t2; y1 = m + r, y2 = m - r. The half
is exact.

**Radix 5**, in the form exact on a constant (choice G). With s1, s2 = sin 2 pi/5, sin 4 pi/5 and
K = (c1 - c2) / 2 = sqrt 5 / 4, where (c1 + c2) / 2 = -1/4 exactly: t1 = x1 + x4, t2 = x2 + x3,
t3 = x1 - x4, t4 = x2 - x3, u = t1 + t2; y0 = x0 + u; m = x0 - u / 4; d = K (t1 - t2); a1 = m + d,
a2 = m - d; b1 = i sigma (s1 t3 + s2 t4), b2 = i sigma (s2 t3 - s1 t4); y1 = a1 + b1, y4 = a1 - b1,
y2 = a2 + b2, y3 = a2 - b2. The quarter is exact, so a constant input makes m and d exactly 0 and
every bin but DC exactly 0 at every new length to 65536 in both formats, as at every power of two;
Singleton's x0 + c1 t1 + c2 t2, its constants rounded, leaves up to 7.44e-9 of DC in the other bins
in `float`, at 10 of the 33 (`modules`). Its accuracy is section 5.5's.

**Radix 15**, as 3 x 5 by Good and Thomas's map, in place and in order (Burrus and Eschenbacher):
the map n = (5 n1 + 3 n2) mod 15 is used on input and on output, so nk = 10 n1 k1 + 9 n2 k2 mod 15
and W_15^(nk) = W_3^(2 n1 k1) W_5^(3 n2 k2). Five radix-3 modules over n1, each writing its outputs
rotated by 2 (position k takes output 2k mod 3), then three radix-5 modules over n2, each writing
rotated by 3 (position k takes 3k mod 5), leave X[k] at position k. The 15 values never leave the
frame, and at most five live at once. Against a direct DFT in `__float128`, over 1,000 random
columns in each sense, the three modules in `double` are within 5.35e-16, 9.70e-16 and 1.91e-15
(`modules`).

**The twiddles from the post table.** W_M^(n2 k1) = W_N^(2 n2 k1). For each n2 the angle on the N
grid walks by 2 n2 as k1 rises; the pass keeps it as quarter turns q and a remainder r < N/4, adding
2 n2 to r and subtracting N/4 while it is N/4 or more, and reads cos = 2 im_r and sin = 2
im_(N/4 - r) (zero at r = 0) from the post table, then turns by q quarter turns, which is exact. The
doubling is exact. These are the bits `srdif::unit` reads for the kernel's twiddles, the same as
stored (section 4).

**Helium.** On the M55, GCC 13 at `-O2` and above vectorizes a loop of complex products into MVE's
`VCMUL` and `VCMLA`, whose accumulation is fused though the core is built with contraction off
(`src/fft_fir.cpp:18-24`, Bench run 46021806011). The twiddle multiply has that loop's shape, so the
pass is kept scalar under GCC as `fft_fir.cpp`'s loop is, and since the bare-metal battery builds at
`MinSizeRel`, where it would not show, the Bench run's outputs on the M55 key are read for it.

**The stack** (`stack`). The library holds a function's frame to 512 bytes by GCC's
`-Wstack-usage=512` (`tools/warnings/gcc-library.txt`): it binds the Linux GCC, arm64 and four
Cortex-M legs, and nothing binds Clang, AppleClang, MSVC or Hexagon's Clang. The ceilings bound
whole call paths at their recorded value plus 3 % (`stack.make.static` is 540 / 560 on every
Cortex-M key); Hexagon's key has no stack figure. In place, the engine's largest frame of its own
is 176 bytes at `-O3`, 144 at `-O2` and 192 at `-Os` under GCC on x86-64 (`double`'s length-15
column), 120 to 168 under Clang, and nothing in its translation unit passes 512. The audited form,
which copied the 15 values out, was 592 bytes in `double` at `-O3`. Arm's GCC was not on the
sketch's host: the first pull request's Cortex-M legs measure it, and its stack ceilings.

### 5.4 In place: the transpose by its cycles

Step 3 is the transpose of an f x L matrix: the value at i = L k1 + k2 moves to k1 + f k2, which is
f i mod (M - 1) for 0 < i < M - 1, 0 and M - 1 staying. Unlike the bit reversal, an involution the
kernel's permutation does by swaps, it is not its own inverse, so it is done by following each
cycle from its leader, the least index in it, with one temporary: M moves, and the next index is
(i >> log2 L) + f (i & (L - 1)), with no division. The cycles are few (`cycles`, `sizes`): 2 at 160,
480 and 960, 4 at 320, 28 at 1920, at most 44 at a constant length (1280), 244 in all to 16384, and
at most 1,330 at any length to 2^20 (327,680). The table holds them (section 4), and `make()` finds
them for a length made at run time, the same by its test as by brute force at every new length to
2^20.

In place and through a scratch the forward is the same, bit for bit, at all 33 new lengths to
65536 in both formats (`inplace`), and counts 2.9 to 4.1 % more instructions at every length from
120 to 7680 in both (`counts`: 66,547 against 64,185 at 960 in `float`). So the transform takes no
scratch at any length (choice C): `forward(frame)` serves every length, `k_scratch` and
`fft_scratch_size<S>` keep their meaning, CAT-FFT-010 does not move, and an STFT's workspace at
960 is what its formula gives any N, with no scratch in it.

### 5.5 Accuracy

The rms error ||X - X*|| / ||X*|| over the N/2 + 1 bins, X* the DFT in `__float128` of the input as
rounded to the format (so a `float` row is the transform's error alone), its mixed-radix reference
within 2.12e-32 of a direct DFT at 96, 120 and 160; the worst of three seeds of white noise in
[-1, 1) and of 900 tones, each a random frequency and phase (`floor`):

| Worst, 16 to 8192 | `float`, noise | `float`, tones | `double`, noise | `double`, tones |
|---|---:|---:|---:|---:|
| the powers of two | 1.30e-7 | 1.85e-7 | 2.37e-16 | 3.53e-16 |
| the new lengths, f = 3 (24 to 6144) | 1.32e-7 | 2.13e-7 | 2.38e-16 | 4.18e-16 |
| the new lengths, f = 5 and 15, the form exact on a constant | 1.34e-7 | 1.96e-7 | 2.47e-16 | 4.03e-16 |
| the same, Singleton's radix-5 | 1.32e-7 | 2.06e-7 | 2.44e-16 | 4.14e-16 |

A tone's error is above white noise's at every length, powers of two included, by up to 1.7 times.
Over noise a new length is within 1.04 times the powers of two's worst; over tones within 1.15 times
in `float` and 1.18 times in `double`, the worst in each at an f = 3 length (6144 and 1536), which
has no radix-5 module. Over tones the form exact on a constant is under Singleton's in both formats
(1.96e-7 against 2.06e-7, 4.03e-16 against 4.14e-16), over noise within 1.02 times it. The
round trip of noise in [-1, 1), inverse(forward(x)) x 2/N, is within 5.66e-7 of x in `float` and
1.01e-15 in `double` at every new length to 65536 (`inplace`). The battery pins one floor per
format over noise and tones at every length it runs (section 11); the tones' ratio is a limit of
its own (section 10).

### 5.6 Speed

The library's measure is instruction counts, the ratchet's (`counts`, callgrind on x86-64,
`-O3`, a forward's count as 101 forwards less one, over 100):

| Per N log2 N, to the power of two above | 120 | 240 | 480 | 960 | 1920 | 3840 | 7680 |
|---|---:|---:|---:|---:|---:|---:|---:|
| `float`, in place | 1.89 | 1.62 | 1.28 | 1.22 | 1.20 | 1.18 | 1.16 |
| `double`, in place | 2.09 | 1.71 | 1.35 | 1.26 | 1.22 | 1.20 | 1.17 |
| `float`, through a scratch | 1.83 | 1.56 | 1.23 | 1.18 | 1.16 | 1.14 | 1.13 |

The threshold is 1.6 times the power of two above, per N log2 N, from 480 up, on every key the
ratchet counts: at 960, the ratchet's row (section 11), 1.22 and 1.26 on the host. The two shortest
lengths are above it in either form: there the pass, the transpose and the post-pass's fixed costs
are a larger share of fewer operations. Wall time on one core of a shared host (`inplace_speed`)
puts in place at 0.93 to 1.36 times through a scratch, an indication; the counts are the measure.

### 5.7 What an image links

The core compiles two transforms a format: the split-radix path, today's, and the mixed path
(steps 1 to 3 and the post-pass), each a function of its own.

- **A constant plan** (`fft_plan<S>::of<N>()`, `fft_fixed_plan<S, N>`) has N in its type, and every
  overload of its forward and inverse, the dynamic-extent ones too (`fft.h:503-505`), calls its N's
  path. The library's own callers transform by constant plans: the STFT, `fft_fir` and
  `fft_fir_design` at powers of two reference the split-radix path alone, as today.
- **A plan made at run time** (`fft_plan<S>::make(n, workspace)`) does not know its length when it
  compiles. Its forward and inverse dispatch on the length and reference both paths, and `make()`
  references the new fill: the trigonometry's division by f (on 32-bit Arm, the run-time library's
  `__aeabi_uldivmod`, which the link gate, holding out software double alone, passes), the module
  constants and the cycles' search. Measured on x86-64 at `-Os`, `make()` grows from 4,073 bytes to
  some 6,346 (`audit_checks.sh make`, the audited fill), and the mixed path is about 7 KB a format
  (finding 29). Every image that makes a plan pays it, at a power of two as at 960: the `fft`
  probe, which calls `make(512)`, has its `code.make` and `code.forward` ceilings recorded again in
  the first pull request from CI's run, the growth stated in `bench/README.md`.

So the first pull request adds a probe that transforms by a constant plan at 960, with ceilings of
its own, and a link-gate check that an image transforming only by constant plans at powers of two
holds no symbol of the mixed path (CAT-FFT-012). The ceilings, one-sided at the recorded value
plus 3 %, do not check that a size stays as it is; the symbol check does.


## 6. The surface

`include/catenae/fft.h`, each change with the requirement it moves. No type, option or signature is
added: D48's signatures hold, and its predicates' answers widen (choice B).

| Name | Today | At the new lengths |
|---|---|---|
| `fft_accepts<S>(n)` | a power of two in the engine's range | also, on the own engines in `float` and `double`, a length of the set from 24 to 2^20 (CAT-FFT-004) |
| `fft_accepts_constant<S>(n)` | to 65536 on the own engines | also, in `float` and `double`, a length of the set to 16384 |
| `fft_supports(n)`, `fft_has_tables(n)` | a power of two, 4 to 2^20 and to 65536 | unchanged, and say so: the powers of two every format takes; a format's own set is `fft_accepts<S>` and `fft_accepts_constant<S>` |
| `fft_tables<S, N>` | asserts `fft_has_tables(N)` | asserts `fft_accepts_constant<S>(N)`, the format's: `fft_tables<q31, 960>` does not compile |
| `fft_fixed_plan<S, N>` | asserts `!k_own \|\| fft_has_tables(N)` | asserts `!k_own \|\| fft_accepts_constant<S>(N)`; every transform calls its N's path |
| `fft_table_size<S>(n)` | the power-of-two layout | section 4's layout at a new length in `float` and `double`; a constant N's size read from a variable template evaluated once |
| `fft_scratch_size<S>(n)`, `forward`, `inverse` | | unchanged at every length: no scratch on the own `float` and `double` (CAT-FFT-010); the form given a scratch ignores it there, as today, and takes its length's path |
| `fft_plan<S>`'s transforms | the split-radix path | dispatch on the length, at run time |
| `fft_forward_exponent<S>(n)` | log2 n in q15, log2 n + 1 in q31 | unchanged: fixed point has no new length |

Each message that names the lengths says which set is whose: "catenae: an FFT's constant tables
are, in float and double, a power of two from 4 to 65536 or 2^k times 3, 5 or 15 from 24 to 16384,
a multiple of 8; in q15 and q31, a power of two". The constants of the core are a second list
beside `CATENAE_FFT_LENGTHS`, for `float` and `double` alone. The mixed path is a private header,
`src/fft_mixed.h`, which opens `CATENAE_BEGIN_FFT_NAMESPACE` as `fft_srdif.h` does (CAT-ABI-002).
No build option, inline namespace or `catenae/config.h` value changes. The words a reader meets
(a length of the set, the radix-f pass, a cycle's leader) get their rows in the glossary in the
change that brings them.

D60 changes what public predicates answer in an interface D48 fixed at C4, and edits `fft.h`,
`window.h` and `stft.h`, which `PLAN.md` 10.1 has a workstream not edit. D60 says so, and CM lands
before C9 freezes them (choice H).


## 7. The windows

`window.h`'s five named windows are cosine sums of t = 2 pi n / N and square-root Hann is sin(t/2),
each from the FFT's trigonometry (`src/window.cpp`). At a new length the cosines are the
trigonometry's at f (section 3), and sin(t/2) is an angle on the 2N grid, a length of the set to
32768. Kaiser's argument, today 1 - t^2 with t = 2i/n - 1, is exact at a power of two and rounded at
a new length (30.2 ulps at 960, 471.0 at 7680, `audit_checks.sh kaiser`), where the window's error
would pass the battery's bound unseen, its reference reading the same t; it becomes 4 i (n - i) /
n^2 from integers, exact at every power of two to 2^20, so their bits do not move, and rounded once
at a new length. Rewritten so, `window.cpp`'s functions give the library's `make()` bits at every
power of two from 16 to 65536 and, at the 33 new lengths, the same errors as there (`audit` record,
"What held").

**The gate is the format's.** `window_design<S, N>` exists where `window_accepts<S>(N)`: in `float`
and `double` a power of two from 16 to 65536 or a length of the set from 24 to 16384, in q15 and q31
a power of two from 16 to 65536. It does not ask the engine: `window_design<float, 8192>` compiles
on the M55, whose CMSIS-DSP float FFT ends at 4096, and the battery relies on it. A named window's
constant, `window_tables<S, Shape, N>`, exists where `window_accepts_constant<S>(N)`: the same, to
8192. `window_has_table(n)` keeps the powers of two and says so. These two predicates are D60's
only new names.

**The constants** (choice F): all 24 new lengths to 8192, five shapes, `float` and `double`:
1,132,560 bytes of archive, 2.3 times today's 491,640 (`audit_checks.sh counts`), each a whole or
half millisecond at 16 kHz, and the 16 of 48 kHz among them. An image holds those it names.
They are written in the form `fb39548` gave the windows, each length's angles computed once; their
compile is measured in the second pull request, and if it is out of proportion with the FFT's the
choice returns to the maintainer. `make()` builds any length `window_accepts<S>` takes.

**What changes in `src/window.cpp`.** `octant_table<L>` becomes templated on the length, and the
run-time path changes in four places: `direct_octants::at`, `window_value`'s `window_log2`,
`window_one_minus_cos`'s `n = 1 << l`, and Kaiser's argument. A window at 960 is 481 values, as any
N's.


## 8. The STFT

`stft.h` asks of its geometry `fft_accepts_constant<S>(N)`, N at least 16, a hop dividing N and at
most N/2 (`detail::stft_geometry`). That predicate is the engine's, which is right for the STFT: on
a build whose `float` FFT is CMSIS-DSP's, an STFT at 960 is refused where it is formed.

- **The segment.** In `float` and `double` on the own engines, a power of two from 16 to 65536 or a
  length of the set from 24 to 15360; in q15 and q31, powers of two. The card says so, and
  CAT-STFT-004 states it with its boundary values.
- **The first pull request holds it** (choice D): `stft_geometry` keeps powers of two by a clause of
  its own, with a message ("an STFT's segment is a power of two until its windows take the new
  lengths") and a compile-fail case, `stft<float, 960, 480, 1>`; the second pull request removes
  both with the windows' new arithmetic. `window_design<float, 960>` does not compile in the
  first, its gate unchanged until the second.
- **The workspace** is unchanged: the own `float` and `double` engines take no scratch at any
  length (section 5.4).
- **The synthesis scale.** `istft`'s divisor is 2/N over each phase's sum of squared windows: exact
  at a power of two, rounded once at a new length. The pair's floor is measured at the new
  geometries and stated (CAT-STFT-003).
- **Fixed point.** q15's `stft` and q31's pair refuse a new length where the geometry is formed,
  through `fft_accepts_constant<S>`. `istft::guard_bits`, evaluated in every format, is q31's alone,
  and is written so that a `float` segment of 960 never reaches `stft_log2`.

The latency, the tail, the ratio and the stamping are formulas of N and the hop and do not change.
The geometries the need names: 960 at a hop of 480 or 240, 480 at 240 or 120, 320 at 160, 1920 at
480; and a hop of a third, newly legal, 960 at 320. catenae's windows are periodic, w[n] = w[N - n];
RNNoise's is a Vorbis window with half-sample symmetry, so the second pull request's notebook and
page take RNNoise's geometry and claim no parity with its output.


## 9. What does not change

- **D25 and the frame.** N/2 + 1 bins, every one stored, channels end to end.
- **The powers of two.** Their tables, their path and every pinned bit (CAT-FFT-003); the battery's
  fingerprints are the proof (section 11).
- **Fixed point.** q15 and q31 FFTs, windows and STFTs keep powers of two. Their forward halves at
  each radix-2 or radix-4 stage, so a spectrum's format is a function of log2 N (D38, PLAN.md 5.2);
  a radix-3 or radix-5 stage's gain is no shift, so it would scale by 1/4 or 1/8 and lose about 0.4
  or 0.7 bit, and the q31 block-floating inverse and the STFT's guard bits would each need the same
  thought. That is a design of its own if a consumer asks for it.
- **The back ends.** CMSIS-DSP has no transform at these lengths. vDSP's DFT routines take 42 of the
  45 (section 2), each setup a length and a direction, which can share memory through its
  `Previous` argument, where DEV-010 makes one setup of the longest length serve every shorter
  power of two: an adapter at these lengths would widen DEV-010, and waits for a Mac consumer. Both
  refuse the new lengths by their own `fft_accepts<S>`, compile time or `make()`. The parity battery's
  reference on the vDSP leg is a radix-2 transform in `long double` (`test_fft_backend.cpp:14-15`); the
  own engines are the reference by `PLAN.md` 7.2, and a back end at a new length would be held to them.
- **The FFT FIR** (`fft_fir`, its design and its block, a power of two from 2 to 32,768): unchanged.
  It refuses a block of 480.
- **The correlations, `planar_section`, the C ABI.** None of them transforms at a length it does not
  name; the C ABI gains a row only where the notebook measures one (section 12).


## 10. The requirements

In the StrictDoc documents (`requirements/fft.sdoc`, `window.sdoc`, `stft.sdoc`), each a WHEN and a
THEN with its reason in words, its boundary values in the THEN, as `docs/contracts/conventions.md`
asks; each test cites what it checks.

| Requirement | WHEN | THEN |
|---|---|---|
| `fft.sdoc`'s opening text | | plans of a length N the format takes: a power of two, and in `float` and `double` also 2^k times 3, 5 or 15, a multiple of 8 |
| CAT-FFT-001, 002 | as today | their floors hold at every length the format takes; the battery pins them per format |
| CAT-FFT-003 | as today | the bits pinned per length of the set, the powers of two's pins unchanged |
| CAT-FFT-004, the lengths | a plan is asked for at n by `make()` or N by `of<N>()` | `fft_accepts<S>(n)` is, on the own engines in `float` and `double`, a power of two from 4 to 2^20 or 2^k f, f 3, 5 or 15, a multiple of 8, from 24 to 2^20: 960 and 983,040 are taken, 20, 968 and 1,966,080 are not; in q15 and q31 a power of two from 4 to 2^20, so q31 at 960 is `status::out_of_range` and does not compile as a constant; the back ends as today. `fft_accepts_constant<S>(N)` the same, to 65536 at a power of two and 16384 at a new length: 15360 compiles, 20480 does not |
| CAT-FFT-005, 010 | as today | unchanged: they hold at the new lengths, and no transform takes a scratch it did not |
| CAT-FFT-011, Limit: a tone's error at a new length | a forward in `float` or `double` at a length with a factor 3 or 5 transforms a tone | its rms error stands up to 1.15 times the powers of two's worst in `float` and 1.18 in `double`, over 900 tones to 8192; the battery measures and pins the ratio |
| CAT-FFT-012, what an image links | an image transforms only by constant plans at powers of two | it holds no symbol of the mixed path; a plan made at run time holds both, at any length |
| CAT-FFT-013, a new length's table | a table at a new length is built, constant or by `make()` | each cosine and sine correctly rounded in `float`, within 0.5036 ulp in `double`; the module constants correctly rounded; the kernel's part `fft_tables<S, 2L>`'s, bit for bit |
| CAT-WINDOW-001 | as today | Kaiser's argument from integers; the window within its format's rounding at every length |
| CAT-WINDOW-003, the constants' lengths | a named window's constant is asked for at N | in `float` and `double` a power of two from 16 to 8192 or a length of the set from 24 to 8192: 7680 compiles, 15360 and 968 do not; in q15 and q31 a power of two: q15 at 960 does not |
| CAT-STFT-003 | as today | the floor stated at the new geometries |
| CAT-STFT-004, the geometry | a geometry is formed | the segment as section 8 states it; at 960 a hop of 480, 320 or 240 compiles, one of 500 does not; q15 and q31 at 960 do not |


## 11. The battery

- **An image of its own**, `catenae_tests_fft_lengths`: `catenae_tests` has passed the M55's 2 MB of
  code three times, the latest by 900 bytes (`tests/CMakeLists.txt:305`), and `test_fft.cpp`
  already caps its constants at 256 on the bare-metal legs (`test_fft.cpp:45`). The new image holds
  the new lengths' tests, the windows' and the STFT's at the new lengths. On the hosted legs it runs
  every constant length to 16384 and `make()`'s to 2^20, the longest where `LongLengths` runs
  (Hexagon's Clang crashes on that test today, `tests/CMakeLists.txt:179`, and keeps the same
  exclusion). On the Cortex-M legs it runs 120, 160, 240, 320, 480 and 960 in both formats, and
  1920 in `float`: a frame at 3,840 in `double` is 30.7 KB of the battery's heap, and the boards'
  RAM is checked against the list in the first pull request. The window constants it reads on the
  M55 are placed in the 512 KB of ITCM that holds `.rodata` (3840's alone are 115,260 bytes), so
  there they stop at 960.
- **The pins.** The forward-and-inverse fingerprint at each new length the leg runs, in `float` and
  `double`, in a test of its own beside `OutputBitsAreThePins`, whose count of 19 stays; recorded
  from the battery's own first output, as every pin is. The powers of two's do not move, which is
  the proof that their path and tables are untouched.
- **The floor**, over noise and tones, one per format, at every length the leg runs, the helpers
  walking the set instead of doubling: the forward against a DFT (`ForwardIsTheExpMinusDft...`,
  to 240 at the new lengths), the round trip and its exponent (`InverseReturnsItsExponent...`), the
  `float` engine against the `double` (`FloatTracksDouble`, at 960 beside 512), and the long lengths
  (`LongLengthsTrack...`, at 983,040 beside 2^20). DC's and Nyquist's imaginary parts exactly zero;
  a constant's other bins exactly zero; the tones' ratio (CAT-FFT-011).
- **The tables.** A plan made at run time holds the constant's tables at each new length; the
  kernel's part is `fft_tables<S, 2L>`'s; the module constants correctly rounded; the leaders the
  cycles', against brute force.
- **Compile-fail cases**, each with its control: `fft_fixed_plan<q31, 960>`; `fft_tables<float,
  968>`; `fft_tables<q15, 960>`; `fft_plan<float>::of<20480>()`, past E's range;
  `window_design<q15, 960>`; `window_tables<float, window_shape::hann, 15360>`, past F's; `stft<q15,
  960, 480, 1>` and `istft<q31, 960, 480, 1>` (the classes are `<S, N, Hop, Ch>`); in the first
  pull request alone, `stft<float, 960, 480, 1>`; and a back end's plan at 960, under `// Requires:
  CATENAE_FFT_F32=cmsis`. Five cases' `Expect` lines change with their messages, and
  `fft_length_not_power_of_two.cpp` becomes `fft_length_not_in_the_set.cpp`.
- **The back-end legs** build the battery, typed over `float` and `double`, with `float` on
  CMSIS-DSP or both on vDSP, which refuse 960: each new test is guarded by `if constexpr
  (fft_accepts_constant<S>(N))`, each new case by `// Requires: CATENAE_FFT_F32=own`, and an example
  at a new length is built only where the format is the own engine's. The C ABI and the notebooks are
  built only where every format is.
- **The windows** at the new lengths against their closed forms, constants against `make()`,
  Kaiser's from its integer argument against a reference that does not share it.
- **The STFT** at 960 / 480, 960 / 320, 960 / 240, 480 / 240, 320 / 160 and 1920 / 480 in `float` and `double`: the pair's
  reconstruction within its floor in any chunking, its latency and its tail, through the generic
  harness.
- **The harness.** The ratchet's forward at 960 in `float` (`bench/icount/`, `bench/baselines.json`),
  its count read against the threshold of section 5.6, and an STFT at 960 / 480 in the second; the
  `fft` probe's ceilings recorded again and the probe at 960 (section 5.7); the link-gate check
  (CAT-FFT-012); the stack ceiling of the new pass on every Cortex-M leg.


## 12. The pull requests, file by file

**The first: the engine.**

- **The core:** `src/fft_trig.h` (`first_octant` with its factor and its bound); `src/fft_mixed.h`,
  new (the radix-f pass and its modules, kept scalar under GCC, the transpose, the fill, over
  `srdif`'s kernel and post-pass); `src/fft_plan.h` (the tables in the fixed-point tables' form,
  the fills and the two paths); `src/fft.cpp` (the second list of constants and the mixed entries).
- **The header:** `include/catenae/fft.h` (section 6, the cards and messages that list the lengths at
  lines 27, 71, 77 and 260); `include/catenae/stft.h` (the hold of choice D).
- **Requirements and tests:** `requirements/fft.sdoc` and `stft.sdoc`; `tests/CMakeLists.txt` (the
  image); `tests/test_fft_lengths.cpp`; `tests/support/fft_fingerprints.h`; the compile-fail cases
  and the renamed one.
- **The harness:** `bench/icount/` and `bench/baselines.json` (the forward at 960, its number from
  CI's run); `bench/probe/`, `bench/CMakeLists.txt`, `bench/ceilings.json` and `scripts/ceilings.py`
  (the probe at 960, the `fft` probe again); the link-gate check; `bench/README.md` (the run named).
- **The words:** `docs/contracts/glossary.md` and the guide's Glossary; `PLAN.md` 7.2's table; and
  `guide/src/fft_back_ends.md`, whose "the own engines take 4 to 2^20" (line 162) is false once this
  lands, changed by a spawned agent on the Fable model (D53).

**The second: the windows and the STFT.**

- **The code:** `include/catenae/window.h` (the two predicates, the cards at lines 154 and 217);
  `src/window.cpp` (the constants at the 24 new lengths, angles once, the four run-time places,
  Kaiser's argument; its file comment at line 2); `include/catenae/stft.h` (the hold removed, the
  cards at lines 20, 178 and 341, the scale's comment, `guard_bits`).
- **Requirements and tests:** `requirements/window.sdoc` and `stft.sdoc`; the new image's window and
  STFT tests; the compile-fail cases; the STFT at 960 / 480 in the ratchet.
- **The C ABI and the notebook:** `notebooks/transform_domain.ipynb`, measuring the pair at 960, with
  the row of `capi/transform_domain.cpp` it needs (its helpers hard-code 512),
  `capi/catenae_manifest.h` and `capi/exports.txt`.
- **The pages**, by a spawned agent on the Fable model (D53): `guide/src/transform_domain.md`, at
  1,598 of its 1,600 words, whose "100 tables and 491,640 bytes" moves with F; with the example it
  includes if one changes.

Each lands with its battery green on every leg and its numbers recorded, as every milestone's does.


## 13. The sketch

`docs/sketches/fft_lengths/`, run by `measure.sh`, prints what this document quotes, by section.
The design as revised:

| Section | What it shows | Where quoted |
|---|---|---|
| `trig` | the trigonometry at f = 1 is the library's, bit for bit; its accuracy at f = 1, 3, 5, 15 | 3 |
| `modules` | the three modules in place and in order against a DFT; a constant through each radix-5 form | 5.3 |
| `constants` | the module constants correctly rounded at every new length to 2^20 | 3 |
| `cycles` | the leaders, by the test and by brute force, their cost, the transpose against the gather | 4, 5.4 |
| `sizes` | the tables' values | 4 |
| `inplace` | in place against through a scratch, bit for bit; the round trip | 5.4, 5.5 |
| `floor` | the error over noise and tones, both radix-5 forms, the powers of two beside | 5.5 |
| `inplace_speed`, `counts` | wall time, and instructions under callgrind | 5.4, 5.6 |
| `stack` | each frame under GCC and Clang | 5.3 |
| `form` | the tables' compile in the two forms, their bytes, the angles | 4 |

It builds against `src/fft_trig.h` and `src/fft_srdif.h` as they are, so where the design reuses the
library's arithmetic the sketch runs the library's, not a copy. It needs `__float128` and
libquadmath: under Clang, `quadmath.h` must be put on the include path. Its signals come from
`std::uniform_real_distribution`, whose algorithm the standard leaves to the library, so its noise
rows are libstdc++'s; the rest prints the same on any host that builds it.


## 14. What the maintainer chose

The audit left eight choices; the maintainer made them on 2026-12-07 in an interview, each as it
recommended: A with 16 kHz named beside 48 kHz, and F at all 24 lengths, where the audit record had
recommended 48 kHz's sixteen.

| | Choice | Decided | Where |
|---|---|---|---|
| A | The set | 2^k times 1, 3, 5 or 15, a multiple of 8, as proposed, its cost stated rightly; 16 kHz named beside 48 kHz, 160 and 320 among its lengths. 44.1 kHz is another engine. | 1, 2 |
| B | Where the format enters the predicates | The per-format predicates carry the new lengths, every template a format can refuse asserts them, the format-free ones keep the powers of two; a window's gate is the format's; D60 names D48. | 6, 7 |
| C | Scratch or in place | In place by cycle leaders, if within the ratchet's threshold beside the scratch: measured, 2.9 to 4.1 % more instructions than through a scratch, 1.22 and 1.26 of 1024 per N log2 N at 960 against 1.6. Taken. | 5.4, 5.6 |
| D | When the windows and the STFT open | The first pull request holds them at powers of two by a test of its own; the second opens them. | 8, 12 |
| E | The constants' range | To 16384, in the fixed-point tables' form, angles once for both formats; MSVC measured in the first pull request against `fb39548`'s counts. | 4 |
| F | The windows' constants | All 24 new lengths to 8192, so 16 kHz's lengths have one as 48 kHz's do, 160 and 320 among them; if their compile in the second pull request is in proportion. | 7 |
| G | The radix-5 module | The form exact on a constant, if its floor stays within the powers of two's: measured, it is under Singleton's over tones in both formats and within 1.02 times it over noise, and neither form, nor the radix-3 lengths that have no radix-5 module, is within the powers of two's over tones (1.06 and 1.14 times at f = 5 and 15, 1.15 and 1.18 at f = 3). Taken as the form, the ratio stated as a limit (CAT-FFT-011); whether that ratio is acceptable was the maintainer's to confirm, who confirmed it on 2026-12-08 at 1.15 in `float` and 1.18 in `double`. | 5.3, 5.5, 10 |
| H | CM and C9 | CM before C9. | 6 |

Of the proposal's own list, B (the powers of two on their own path, beside the new one) and C
(`float` and `double` only) stand as written; G (twiddles read or stored) and I (the power-of-two
engine's speed) were not the maintainer's (the record's note 35); H (the names, CM and D60) follows
the maintainer's rule of 2026-12-06.


## 15. What would stop the work

- **MSVC's constant evaluation.** Not measured. The new tables add 9,449 first-octant evaluations
  to `src/fft.cpp`'s 32,766; `fb39548`'s 131,000 in one file ran the Windows legs past their limit.
  If MSVC cannot evaluate them within CI's limits, E's range comes down, and the STFT's longest new
  segment with it.
- **Hexagon's Clang 19.1.5**, which has miscompiled two recent batteries at `-O3` (B32, R13) and
  crashes on the long-length FFT test: a new miscompile is answered as those were, the function out
  of line, and recorded.
- **Arm's GCC.** The frames, the code sizes and the instruction counts of sections 5.3, 5.6 and 5.7
  are x86-64's and Clang's Arm back end's; the Cortex-M legs measure them in the first pull request,
  where a frame past 512 bytes is an error.
- **The M55's image.** If the new image passes 2 MB of code or its constants pass the ITCM, its
  lengths on that leg come down; the hosted legs still run them all.
- **Speed.** If the ratchet's count at 960 is above 1.6 times 1024's per N log2 N on any key, the
  pass is tuned before the second pull request builds on it; nothing in the contract depends on it.
  Bench run 47961073548 counted 1.81 on Hexagon (54,998,754 packets at 960 against 30,754,294 at
  1024), whose packets the twiddles' quarter-turn switch and the transpose's index broke up. The
  pass was tuned in the first pull request, no bit moving: each column's twiddles are taken a
  quarter turn at a time, each its own loop with its rotation fixed, and the transpose's next index
  is f j - (M - 1)(j / L). The same run counted the power-of-two transforms on the M55 31 to 38 %
  above their baselines: in `src/fft.cpp`, the mixed engine had spent GCC's growth budget for
  inlining, and the kernel's butterflies were no longer inlined. The mixed engine is compiled in a
  unit of its own, `src/fft_mixed.cpp`. Bench run 47986160689, on the tuned pass in its own unit,
  counted 1.13 (the soft-float M4) to 1.49 (Hexagon: 45,395,706 packets against 30,754,294), and
  the power-of-two baselines within the ratchet's tolerance on every key (`bench/README.md`).
- **A run-time plan's growth.** If the cost to every image that makes a plan, about 2 KB in `make()`
  (Bench run 47986160689 counted 1,580 bytes more of the code `make()` reaches on the M33, and 288
  more of its static stack) and 7 KB of path a format, is too much for an image that only ever transforms at powers of two, a
  build without the new lengths would be a new build option: the maintainer's to decide, not this
  document's.
- **A leg whose `float` does not round as IEEE 754 says.** The pins on every leg would show it, as
  they would for the powers of two today; the Helium hazard of section 5.3 is the one known, and is
  guarded.
