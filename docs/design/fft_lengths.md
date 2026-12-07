<!-- Copyright 2026 Timothy Place -->

# FFT lengths beyond powers of two: the design

This is the design of D60 (proposed): the FFT, its windows and the STFT at lengths with a factor
of 3 or 5, in the detail milestone CM is to be written from. `PLAN.md` says what is decided and
what CM's pull requests are; this document says how: the lengths, the trigonometry, the tables,
the transform, the surface, what each user of the FFT does at the new lengths, the requirements,
the battery and the files of each pull request, and what is the maintainer's to choose (section
14). Where the two disagree, `PLAN.md` is right and this document is wrong.

**As proposed, 2026-12-07.** Nothing of it is decided but what D60 records the maintainer asked
for: segments of 480 and 960 frames, which no power of two is.

**Audited 2026-12-07** (`docs/audits/2026-12-07-fft-lengths-design.md`): 45 findings, 9 of them
major. The mathematics held. What did not: the surface of section 6, whose widened predicates take no
format and whose scratch dispatch is the format's (sections 2, 6, 8, 12); the link claim of section
5.7; the scratch's premise (section 5.4); the length-15 pass's frame (section 5.3) and the tables'
compile under GCC (section 4); the image the tests go into (section 11); and the 44.1 kHz reasoning
(sections 1 and 14 A). This document is as it was audited and is not yet corrected: those sections
are not to be built from until it is, after the eight choices the record leaves to the maintainer.

It is a working document. When a pull request lands, what it settled moves to where the library
keeps such things (the cards, the requirements, the contract pages) and this document says so
beside it; when CM is done the document is evidence, as `docs/fit.md` is.

Each number below is the output of `docs/sketches/fft_lengths/measure.sh`, a sketch of this
design over the library's own private headers that is not library code, and is quoted with the
section that prints it: `docs/sketches/fft_lengths/measure.sh <section>`. `model.txt` beside it is
what it printed; section 13 lists the five sections. The speed and compile sections are wall
times on a shared host and are indications; every other number is exact and host-independent.

Contents: 1 why, scope and sources; 2 the lengths; 3 the trigonometry; 4 the tables; 5 the
transform; 6 the surface; 7 the windows; 8 the STFT; 9 what does not change; 10 the
requirements; 11 the battery; 12 the pull requests, file by file; 13 the sketch; 14 what is the
maintainer's; 15 what would stop the work.


## 1. Why, scope and sources

**The need.** A host at 48 kHz frames its audio in milliseconds: Opus's CELT layer codes frames of
2.5, 5, 10 and 20 ms (IETF RFC 6716), 120, 240, 480 and 960 frames, and an analysis on a
10 ms hop with a 20 ms window (Valin's RNNoise, "A hybrid DSP/deep learning approach to
real-time full-band speech enhancement", IEEE MMSP 2018) is a segment of 960 at a hop of 480.
Today the STFT's segment is a power of two from 16 to 65536 (CAT-STFT-005) because the FFT's
length is (CAT-FFT-004). Zero-padding 960 frames to 1024 is another transform: its bins are
46.875 Hz apart, not 50, and its window is not the segment's. Relaxing the STFT's rule that the
hop divide the segment gives a 10 ms hop but not a 20 ms segment. Neither is what was asked for.

**In.** The own floating engines (`float`, `double`) at every length N = 2^k f with f in
{3, 5, 15} and N a multiple of 8, by `make()` to 2^20 and as constants (section 4 states the
range); the windows and the STFT at those lengths, in `float` and `double`; their requirements,
battery, harness rows and pages.

**Out.** Fixed point (q15, q31) and the back ends (CMSIS-DSP, vDSP) at the new lengths: each
refuses them as it refuses any length outside its range today (section 9). Odd lengths and
lengths of twice an odd number, so 44.1 kHz's 10 and 20 ms (441 and 882 frames): the real
transform through a half-length complex one and the frame of N/2 + 1 bins (D25) need N even, and
the post-pass and the trigonometry need it a multiple of 8 (section 2). A radix 7, a general
radix, Rader's and Bluestein's algorithms. The FFT FIR, whose block stays a power of two. The
speed of the power-of-two engine, which PocketFFT outran in `float` at most lengths on this host
(section 5.6): that is a question of its own and this design does not answer it.

**Sources.** The index map that splits a length-M transform into transforms of its factors is
Cooley and Tukey's: J. W. Cooley and J. W. Tukey, "An algorithm for the machine calculation of
complex Fourier series", Math. Comp. 19(90), 297-301, 1965. The radix-3 and radix-5 butterflies
are the rotations of R. C. Singleton, "An algorithm for computing the mixed radix fast Fourier
transform", IEEE Trans. Audio Electroacoust. AU-17(2), 93-103, 1969. The length-15 transform as
3 x 5 with no twiddle between them is the prime-factor map of I. J. Good, "The interaction
algorithm and practical Fourier analysis", J. R. Stat. Soc. B 20(2), 361-372, 1958, and L. H.
Thomas, "Using a computer to solve problems in physics", in Applications of Digital Computers
(Ginn, 1963). Everything else is the library's own and already cited where it lives: the
split-radix kernel, the real post-pass and the permutation (`src/fft_srdif.h`), and the
trigonometry (`src/fft_trig.h`), which section 3 extends.

**Why not a back end.** PocketFFT (BSD-3), which `scipy.fft` uses, takes any length and was
considered first. It allocates in every transform (`rfftp::exec` makes a buffer of N values) and
its passes are private, so no scratch can be handed to it without changing its source: allocation
on the audio path (D22) or a modified copy in the repository (D28). And a back end re-presents
the own engine's contract; it cannot bring a length the own engine does not have, because the
parity battery measures every back end against the own engine at that length (PLAN.md 7.2).


## 2. The lengths

**The rule.** An FFT length of the own floating engines is N = 2^k f, f in {1, 3, 5, 15}, from 4
to 2^20, and a multiple of 8 when f > 1. Each part has its reason:

| Part | Why |
|---|---|
| N even | The forward reads N real values as N/2 complex ones and writes N/2 + 1 bins (D25, the frame of `fft.h`). |
| N a multiple of 8 | The post-pass pairs bins k and N/2 - k for 0 < k < N/4, the first alone and the rest two at a time, so N/4 - 2 must be even (`srdif::post_pass`); bin N/4 is its own partner. The first octant's reflection about N/8, by which the tables are filled (section 3), then lands on the grid. |
| f in {1, 3, 5, 15} | Half a millisecond at 48 kHz is 24 frames, so the whole and half milliseconds among the lengths are 24 x 2^j (0.5, 1, 2, 4 ... ms) and 120 x 2^j (2.5, 5, 10, 20 ... ms). 3 and 5 are the radices they need; 15 is both. It is also the set Apple's documentation gives for vDSP's DFT routines (2^n times 1, 3, 5 or 15), so a vDSP adapter could follow at the same lengths (section 9). |

**The new lengths** (`lengths`). To 65536, 33 new constant lengths beside the 15 powers of two:
24 40 48 80 96 120 160 192 240 320 384 480 640 768 960 1280 1536 1920 2560 3072 3840 5120 6144
7680 10240 12288 15360 20480 24576 30720 40960 49152 61440; to 2^20 by `make()`, 45. Of them the
whole or half milliseconds at 48 kHz to 8192 frames are 24 (0.5 ms), 48 (1), 96 (2), 120 (2.5), 192
(4), 240 (5), 384 (8), 480 (10), 768 (16), 960 (20), 1536 (32), 1920 (40), 3072 (64), 3840 (80),
6144 (128) and 7680 (160).

**Who has them.** The own engines in `float` and `double` alone. q15 and q31 keep powers of two
(their scaling is a shift per stage, section 9), and so do CMSIS-DSP and vDSP. A length outside a
format's set fails to compile where it is a template argument and is `status::out_of_range` from
`make()` where it is not: CAT-FFT-004's rule, unchanged.


## 3. The trigonometry

`src/fft_trig.h` computes cos and sin of theta = 2 pi k / 2^L, 0 < k <= 2^L / 8, in integer
arithmetic: the exact 128-bit product P = k floor(2 pi 2^61), read at the scale 2^-(61 + L),
then Horner's rule in Q0.64. Every table the engines and the windows hold comes from it, so their
bits are a function of the length alone on every target and no maths library is linked.

**The change.** At N = f 2^L the angle is 2 pi (k / f) / 2^L. `first_octant(k, L, f)` divides P
by f before anything else reads it: Q = floor(P / f), a 128-bit value divided by a small odd
number in 64-bit words (no `__int128`, which MSVC lacks), and every statement after it is the
library's with Q for P. The precondition k <= f 2^L / 8 keeps Q / 2^(L - 3) below 2^64 as k <=
2^L / 8 kept P's. At f = 1 nothing is divided and the statements are the library's: every table
of a power of two keeps its bits.

**Checked** (`trig`):

| | Lengths | Angles | 64-bit mantissas within | Floats correctly rounded | Doubles within |
|---|---:|---:|---:|---|---:|
| f = 1 | 8 to 2^20 (18) | 262,143 | 12.34 units | every one | 0.5036 ulp |
| f = 3 | 24 to 786,432 (16) | 196,605 | 12.50 units | every one | 0.5036 ulp |
| f = 5 | 40 to 655,360 (15) | 163,835 | 11.87 units | every one | 0.5036 ulp |
| f = 15 | 120 to 983,040 (14) | 245,745 | 11.82 units | every one | 0.5032 ulp |

against `__float128`, over every first-octant angle of every length of the set to 2^20, each of
the four values `first_octant` returns (cos, sin, 1 - cos, 1 - sin), and at f = 1 the sketch's
statements give the library's bits over all 262,161 angles of 2^3 to 2^20, k = 0 included. The
floor of the division costs nothing that shows: the worst mantissa at f = 3 is 12.50 units where
f = 1's is 12.34. (`fft_trig.h`'s header quotes 13.44 units and 0.5052 ulp, DspTap's measurement
to 2^30; the sweep here ends at 2^20.)


## 4. The tables

**The layout** at N = 2M, M = f L, L a power of two, in values of T:

| Part | Values | What it holds |
|---|---:|---|
| post | N/2 | the post-pass's C_k = (1 + i W_N^k) / 2 for k < N/4, as the power-of-two table's first part, from the trigonometry at f |
| module constants | 6 | sin 2pi/3; cos and sin of 2pi/5 and 4pi/5; a zero; each from the trigonometry at N, rounded once |
| the split-radix kernel's | its `small` and `kernel` parts at L | the twiddles `srdif::fill_kernel` writes at resolution 32, 64 and L, read out of this length's post table as `srdif::fill_tables` reads them out of its own |

The radix-f pass's twiddles, W_M^(n2 k1) for n2 < L and 0 < k1 < f, are not stored: the pass reads
each from the post table as it runs (section 5.3), as `srdif::unit` reads the kernel's when a
table is built. Read so, they are the same bits as stored ones: the sketch's transform with each
gives the same forward at all 33 new lengths to 65536, `float` and `double` (`accuracy`). Stored,
they would be 2 (f - 1) L more values.

**What they cost** (`lengths`, `compile`):

| | Values per format, every length to 65536 | `src/fft.cpp`'s compile, GCC 13 | Clang 18 | Bytes in the core's archive |
|---|---:|---:|---:|---:|
| Today: the powers of two, 4 to 65536 | 114,974 | 22.5 s | 27.7 s | 1,444,336 (the whole of `fft.cpp`) |
| The new lengths to 65536, as laid out | 173,702 (x1.51) | +12.3 s | +58.8 s | +2,084,456 |
| The new lengths to 16384 only | | +2.8 s | +14.5 s | +523,928 |
| The new lengths, twiddles stored | 419,302 (x3.65) | | | |

At a single length the table is smaller than the power of two's above it: 66 values at 120 (112 at
128), 246 at 480 (484 at 512), 498 at 960 (932 at 1024), 1014 at 1920 (1828 at 2048), because the
split-radix kernel's part is at L, a third, a fifth or a fifteenth of M. An image holds only the lengths
it uses, one section each (`src/fft.cpp`'s own scheme), so the archive's size is the build's cost,
not an image's. MSVC was not measured (section 15). Which range the constants span is the
maintainer's (section 14, E).

**At run time** `make(n, workspace)` writes the same table into the caller's storage by the same
constexpr statements, so a plan made at run time is the constant's bit for bit (CAT-FFT-005, as
today).


## 5. The transform

### 5.1 The decomposition

The real transform is the library's: N real values read as M = N/2 complex ones z, a complex
transform of length M, and the real post-pass (Sorensen, Jones, Heideman and Burrus, as
`fft_srdif.h` cites). Only the complex transform is new, and only at M = f L, f > 1. With n = L n1
+ n2 and k = k1 + f k2 (n1, k1 < f; n2, k2 < L), W_M^(nk) = W_f^(n1 k1) W_M^(n2 k1) W_L^(n2 k2)
(Cooley and Tukey's index map: W_M^(L n1 f k2) = 1), so

    Z[k1 + f k2] = sum over n2 of W_L^(n2 k2) [ W_M^(n2 k1) sum over n1 of z[L n1 + n2] W_f^(n1 k1) ].

### 5.2 The steps

The forward, over the frame a of N/2 + 1 values and a scratch s of M values:

1. **The radix-f pass**, a into s: for each n2 < L, the f values a[L n1 + n2], their f-point DFT,
   output k1 times W_M^(n2 k1), written to s[L k1 + n2].
2. **The split-radix kernel on each block**: for each k1 < f, the library's kernel and
   permutation on s[L k1 .. L k1 + L), unchanged (`srdif::kernel`, `srdif::permute` at length 2L,
   over the kernel's part of this length's table). Block k1 then holds Z[k1 + f k2] at k2.
3. **The gather**, s into a: a[k1 + f k2] = s[L k1 + k2]. The frame holds Z in order.
4. **The real post-pass**, the library's, unchanged (`srdif::post_pass` at N, over this length's
   post table).

The inverse runs them backwards with the conjugate twiddles: the pre-pass (step 4's inverse), step
1 in the other sense, step 2 with the kernel's inverse, step 3. It returns e = 1, as the power-of-two
engine's: the frame times 2 is N x.

The sense: the library's kernel computes the exp(+i) sum in the forward and the post-pass folds
the conjugation into its arithmetic (`fft_srdif.h`'s header), so step 1 is exp(+i) in the forward
and exp(-i) in the inverse, and the twiddles likewise. The sketch's forward against a `__float128`
DFT (section 5.5) checks the sense along with everything else.

### 5.3 The radix-f pass

**Radix 3**, in the sense sigma (+1 or -1), with s3 = sin 2pi/3 from the table: t1 = x1 + x2,
t2 = x1 - x2; y0 = x0 + t1; m = x0 - t1 / 2; r = i sigma s3 t2; y1 = m + r, y2 = m - r. The half
is exact.

**Radix 5** (Singleton's rotations), with c1, s1 = cos, sin 2pi/5 and c2, s2 = cos, sin 4pi/5:
t1 = x1 + x4, t2 = x2 + x3, t3 = x1 - x4, t4 = x2 - x3; y0 = x0 + t1 + t2; a1 = x0 + c1 t1 + c2 t2,
a2 = x0 + c2 t1 + c1 t2; b1 = i sigma (s1 t3 + s2 t4), b2 = i sigma (s2 t3 - s1 t4); y1 = a1 + b1,
y4 = a1 - b1, y2 = a2 + b2, y3 = a2 - b2.

**Radix 15** as 3 x 5 by Good and Thomas's map, no twiddle between: input n = (5 n1 + 3 n2) mod 15,
output k = (10 k1 + 6 k2) mod 15 (10 is 1 mod 3 and 0 mod 5, 6 the reverse), five radix-3
transforms over n1 then three radix-5 transforms over n2. Then W_15^(nk) = W_3^(n1 k1) W_5^(n2 k2)
exactly, since nk = 50 n1 k1 + 18 n2 k2 mod 15.

**The twiddles from the post table.** W_M^(n2 k1) = W_N^(2 n2 k1). For each n2 the angle on the N
grid walks by 2 n2 as k1 rises; the pass keeps it as quarter turns q and a remainder r < N/4, adding
2 n2 to r and subtracting N/4 while it is N/4 or more, and reads cos = 2 im_r and sin = 2
im_(N/4 - r) (zero at r = 0) from the post table, then turns by q quarter turns, which is exact. The
doubling is exact. These are the bits `srdif::unit` reads for the kernel's twiddles, so the same
as stored (section 4).

**The stack.** The library holds every frame to 512 bytes (`-Wstack-usage=512`, the ceilings'
stack bound). The pass holds f values; in `double` fifteen are 240 bytes. The sketch's length-15
transform copies them into a 3 x 5 array, 480 bytes in `double` with the 15 it read: the library's
works over the 15 in place, by the maps, and the bound is checked on every leg as today.

### 5.4 Why a scratch

Steps 1 and 2 could run in place: step 1 reads and writes the same f positions per n2, and step 2
is the library's in-place kernel on contiguous blocks. What cannot is step 3. It is the transpose
of an f x L matrix, and unlike the bit reversal, an involution that the kernel's permutation does
by swaps, it is not its own inverse: in place it needs cycle-following, which needs either a table
of cycle leaders per length or a search with no bound useful on the audio path. So the transform
takes a scratch of M values at a length with a factor 3 or 5. Another in-place route (a series of
in-place shuffles, or a self-sorting in-place algorithm) is a redesign that would be measured
before it was chosen; it is not proposed.

The scratch is the caller's, as q15's forward's and every back end's is today (CAT-FFT-010): a
plan is a constant shared by threads and owns no buffer. 960 frames in `float` take 480 x 8 =
3,840 bytes of it, in the workspace of the call that transforms.

### 5.5 Accuracy

White noise in [-1, 1), the forward against a `__float128` DFT and the round trip, the worst of
three seeds, at the new lengths and the powers of two between them (`accuracy`):

| | `float` rms error | `double` rms error | `float` round trip | `double` round trip |
|---|---|---|---|---|
| 13 new lengths, 96 to 7680 | 9.79e-8 to 1.35e-7 | 1.89e-16 to 2.43e-16 | at most 4.17e-7 | at most 8.88e-16 |
| 7 powers of two, 128 to 8192 | 9.48e-8 to 1.31e-7 | 1.65e-16 to 2.33e-16 | at most 3.87e-7 | at most 8.33e-16 |

rms is ||X - X*|| / ||X*|| over the N/2 + 1 bins; the round trip is the largest |x - x'| with x
in [-1, 1). At 960 against 1024: 1.26e-7 and 1.18e-7 in `float`, 2.14e-16 and 2.12e-16 in
`double`. A new length's rms error is 1.01 to 1.15 times that of the power of two nearest it in
`float`, and 1.0 to 1.29 times in `double` (160 against 128 the worst in both). The battery states
its floor from its own measurement (section 11).

### 5.6 Speed

The sketch is not tuned: its length-15 transform goes through an array, and the gather is a pass
of its own. It shows the order of things, not a promise (`speed`, one core of a shared host, the
fastest of 21 batches; rows moved by up to a half between runs):

| `float`, ns per forward | 120 | 480 | 960 | 1920 | 3840 | 7680 |
|---|---:|---:|---:|---:|---:|---:|
| the sketch | 519 | 1,815 | 4,066 | 10,918 | 17,888 | 40,564 |
| the sketch, twiddles stored | 465 | 1,708 | 3,601 | 10,158 | 16,013 | 42,227 |
| PocketFFT, the same length | 257 | 1,149 | 2,421 | 7,172 | 11,876 | 25,616 |
| the own engine, the power of two above | 443 | 1,357 | 3,633 | 8,150 | 14,435 | 30,557 |

Per N log2 N a new length costs 1.2 to 1.6 times the power of two above it in `float`, and 1.3 to
1.9 in `double` (2.5 at 120, the noisiest row); the sketch takes 1.5 to 2.0 times PocketFFT's time at
the same length in `float` and 1.4 to 2.0 in `double`. Stored twiddles saved 6 to 12 per cent at six
of the seven `float` lengths and nothing at 7680. The library's measure is instruction counts, not
wall time: the first pull request adds the forward at 960 to the ratchet (`bench/baselines.json`),
and its number is the record. On the powers of two PocketFFT was faster than the own engine in
`float` at six of seven lengths (1.1 to 1.9 times) and slower at 8192, and about even in `double`:
the question this design leaves alone (section 1).

### 5.7 What an image links

The new path is reached only through the transforms that take a scratch. Today the own floating
engines compile `run_forward(frame)` and `run_inverse(frame)` alone; they will compile the
scratch-taking pair too, which runs the new path at a length with a factor 3 or 5 and the
split-radix path at a power of two. A caller that transforms without a scratch, which is every
caller at a power of two (the STFT passes one only where `fft_scratch_size<S>(N) > 0`), references
neither, and `--gc-sections` drops them, as it drops an unused length's tables today. The size
probes and the ceilings check it (section 11).


## 6. The surface

`include/catenae/fft.h`, each change with the requirement it moves:

| Name | Today | At the new lengths |
|---|---|---|
| `fft_accepts<S>(n)` | a power of two in the engine's range | also, on the own engines in `float` and `double`, a length of the set from 24 to 2^20 (CAT-FFT-004) |
| `fft_accepts_constant<S>(n)` | to 65536 on the own engines | the same, to the range section 14 E chooses for the new lengths |
| `fft_has_tables(n)` | a power of two from 4 to 65536 | also a length of the set in that range; a `fft_tables<S, N>` at any other N does not compile |
| `fft_table_size<S>(n)` | the power-of-two layout | section 4's layout at a new length |
| `fft_scratch_size<S>(n)` | 0 on the own `float` and `double` | n/2 at a new length, 0 at a power of two (CAT-FFT-010) |
| `fft_plan<S>::forward(frame)`, `inverse(frame)` | the own floating engines' form | at a new length fails `check::fft_scratch_size` before it writes anything, a boundary check (CAT-FFT-010) |
| `fft_fixed_plan<S, N>::forward(frame)` | | at a new N does not compile: "an FFT of a length with a factor 3 or 5 takes its scratch" |
| `forward(frame, scratch)`, `inverse(frame, scratch)` | the same call on every engine | the same, at every length |
| `fft_forward_exponent<S>(n)` | log2 n in q15, log2 n + 1 in q31 | unchanged: fixed point has no new length |

The constants of the core are a second list beside `CATENAE_FFT_LENGTHS`, for `float` and `double`
alone. No build option, inline namespace or `catenae/config.h` value changes: there is no new back
end. The words a reader meets, a length of the set and the radix-f pass, get their rows in the
glossary (PLAN.md 11.2, rule 6) in the change that brings them.


## 7. The windows

`window.h`'s five named windows are cosine sums of t = 2 pi n / N and square-root Hann is sin(t/2),
each from the FFT's trigonometry (`src/window.cpp`). At a new length the cosines are the
trigonometry's at f (section 3), and sin(t/2) is an angle on the 2N grid, which is in the set too.
So a window at a new length is the same arithmetic, with the same promise: the same bits on every
target, from a constant or from `make()`.

**Which lengths.** `make()` at every length the format's FFT takes; constants
(`window_tables<S, Shape, N>`) at new lengths to 8192 in `float` and `double`, which is 24 lengths
of five shapes in two formats (`lengths`), or a subset (section 14, F). q15 and q31 windows keep
powers of two: their STFTs do. `src/window.cpp`'s constant evaluation is templated on log2 N
(`octant_table<L>`) and becomes templated on the length. The sketch does not time the windows'
compile; the second pull request measures it as section 4 measured the FFT's, and the range is
chosen with that number.

**What they cost a reader.** Nothing new: `window_design<S, N>` at N = 960 is 481 values, as at
any N.


## 8. The STFT

`stft.h` asks of its geometry `fft_accepts_constant<S>(N)`, N at least 16, a hop dividing N and at
most N/2 (`detail::stft_geometry`). That predicate is the FFT's, so at a new length the STFT in
`float` and `double` compiles as soon as section 6 lands, and its own code changes in three places:

- **The workspace.** `stft`'s and `istft`'s workspaces already carry the engine's scratch where
  `fft_scratch_size<S>(N) > 0` (`detail::stft_workspace`, `istft_workspace`). At a new length they
  carry it: 960 frames in `float` add 3,840 bytes to the workspace of the call.
- **The synthesis scale.** `istft`'s divisor is 2/N over each phase's sum of squared windows; at a
  power of two 2/N is exact, at a new length it is rounded once. The pair's floor is measured at
  the new lengths and stated, as it is at the powers of two.
- **Fixed point.** q15's `stft` and q31's pair refuse a new length when the geometry is formed, with
  a message naming the rule (`stft_log2`, the q31 overlap-add's guard bits, assumes a power of two
  and stays where only powers of two reach it).

The latency, the tail, the ratio and the stamping are formulas of N and the hop and do not change.
The geometries the need names: 960 at a hop of 480 or 240; 480 at 240 or 120; 1920 at 480.


## 9. What does not change

- **D25 and the frame.** N/2 + 1 bins, every one stored, channels end to end.
- **The powers of two.** Their tables, their path and every pinned bit (CAT-FFT-003); the battery's
  fingerprints are the proof (section 11).
- **Fixed point.** q15 and q31 FFTs, windows and STFTs keep powers of two. Their forward halves at
  each radix-2 or radix-4 stage, so a spectrum's format is a function of log2 N (D38, PLAN.md 5.2);
  a radix-3 or radix-5 stage's gain is no shift, so it would scale by 1/4 or 1/8 and lose about 0.4
  or 0.7 bit, and the q31 block-floating inverse and the STFT's guard bits would each need the same
  thought. That is a design of its own if a consumer asks for it.
- **The back ends.** CMSIS-DSP has no transform at these lengths; vDSP's DFT routines do (2^n times
  1, 3, 5 or 15, per Apple's documentation), but each setup is of one length and allocates, where
  DEV-010 makes one setup at load. Both refuse the new lengths, compile time or `make()`, by
  CAT-FFT-004's rule. A vDSP adapter at these lengths waits for a Mac consumer.
- **The FFT FIR** (`fft_fir`, its design and its block, a power of two from 2 to 32,768): unchanged.
  A block of 480 would be its own decision.
- **The correlations, `planar_section`, the C ABI.** None of them transforms at a length it does not
  name; the C ABI gains a row only if the notebook measures one (section 12).


## 10. The requirements

All in StrictDoc documents that have moved (`requirements/fft.sdoc`, `window.sdoc`, `stft.sdoc`),
each a WHEN and a THEN with its reason in words; each test cites what it checks.

| Requirement | Change |
|---|---|
| CAT-FFT-001 (the document's opening) | the lengths as section 2 states them |
| CAT-FFT-003, the own engines' bits | pinned per length of the set, the powers of two's pins unchanged |
| CAT-FFT-004, the lengths | the rule of section 2 for the own `float` and `double`; fixed point and the back ends as today; the constants' range |
| CAT-FFT-010, the scratch | the own floating engines take one at a new length; the forms without it refuse there (a compile error for a constant plan, `check::fft_scratch_size` for one made at run time) |
| CAT-FFT-011, new: a new length's accuracy | the forward and the round trip within the floor the battery measures, stated per format |
| CAT-WINDOW-003, the constants' lengths | the new constants, and `make()` at every length the format's FFT takes |
| CAT-STFT-005, the geometry | the examples at a new length (at N = 960 a hop of 480 compiles and one of 500 does not) and fixed point's refusal |
| CAT-STFT-002 to 004 | the pair's floor at the new lengths, stated |


## 11. The battery

- **The pins.** The forward-and-inverse fingerprint at each new length to the leg's largest, in
  `float` and `double`, beside the powers of two's (`tests/test_fft.cpp`, `OutputBitsAreThePins`,
  and `tests/support/fft_fingerprints.h`), recorded from the battery's own first output, as every pin
  is. The powers of two's fingerprints do not move; that they do not is the proof that their path
  and tables are untouched.
- **The accuracy.** `fft_floor`'s tests (`FloatTracksDouble`, `LongLengthsTrackTheDftAndDouble`) at
  the new lengths: the forward against a DFT and the `float` engine against the `double` one,
  within the floor CAT-FFT-011 states.
- **The tables.** A plan made at run time holds the constant's tables at each new length
  (`APlanMadeAtRunTimeHoldsTheConstantTables`); each table value within one ulp of the double cosine
  where the leg's `long double` is wider than `double`.
- **The scratch.** A scratch of the wrong size fails the boundary check at a new length; the form
  without scratch fails `check::fft_scratch_size` on a plan made at run time.
- **Compile-fail cases** (`tests/compile_fail/`, each with its control): a constant plan's forward
  without scratch at 960; `fft_tables<float, 968>`; `fft_fixed_plan<q31, 960>`; `stft<q15, 1, 960,
  480>`; `istft<q31, 1, 960, 480>`.
- **The windows** at the new lengths against their closed forms, constants against `make()`.
- **The STFT** at 960 / 480 and 480 / 240 in `float` and `double`: the pair's reconstruction within its
  floor in any chunking, its latency and its tail, through the generic harness.
- **The harness.** The ratchet's forward at 960 in `float` (`bench/icount/`, `bench/baselines.json`)
  and an STFT at 960 / 480; a size probe that transforms only at powers of two and must not grow
  (section 5.7); the stack ceiling of the new pass on every Cortex-M leg.


## 12. The pull requests, file by file

**The first: the engine.** `src/fft_trig.h` (`first_octant` with its factor; the power-of-two callers
unchanged); `src/fft_mixed.h`, new (the radix-f pass, its modules and the gather, over `srdif`'s
kernel and post-pass); `src/fft_srdif.h` (the table fill at a new length, beside `fill_tables`);
`src/fft_plan.h` (the plans' fills and transforms dispatch on the length); `include/catenae/fft.h`
(section 6, the second list of constants, the messages); `src/fft.cpp` (the new constants and the
scratch-taking transforms); `requirements/fft.sdoc`; `tests/test_fft.cpp`,
`tests/support/fft_fingerprints.h`, the compile-fail cases; `bench/icount/` and
`bench/baselines.json` (the forward at 960, its number from CI's run); the size probe;
`docs/contracts/glossary.md` and the guide's Glossary; `PLAN.md` 7.2's table.

**The second: the windows and the STFT.** `include/catenae/window.h`, `src/window.cpp` (the constants
at the new lengths, templated on the length); `include/catenae/stft.h` (the cards, the messages, the
scale's comment); `requirements/window.sdoc`, `stft.sdoc`; `tests/test_window.cpp`,
`tests/test_stft.cpp`, the compile-fail cases; an STFT at 960 / 480 in the ratchet;
`notebooks/transform_domain.ipynb` measuring the pair at 960 and, for that, a row of
`capi/transform_domain.cpp`; the guide's transform-domain page (`guide/src/transform_domain.md`), by
a spawned agent on the Fable model as D53 asks, with the example it includes if one changes; and
`guide/src/fft_back_ends.md`, which says which lengths a back end refuses.

Each lands with its battery green on every leg and its numbers recorded, as every milestone's does.


## 13. The sketch

`docs/sketches/fft_lengths/`, run by `measure.sh`, prints what this document quotes, by section:

| Section | What it shows | Where quoted |
|---|---|---|
| `trig` | the trigonometry at f = 1 is the library's, bit for bit; its accuracy at f = 1, 3, 5, 15 | 3 |
| `compile` | the seconds and bytes of the constant tables, today's and the new | 4 |
| `lengths` | the set, the new lengths, the tables' sizes | 2, 4, 7 |
| `accuracy` | the post table at f = 1 is the library's; twiddles read and stored agree; the error at the new lengths and the powers of two | 4, 5.5 |
| `speed` | nanoseconds per forward, the sketch beside the own engine and PocketFFT | 5.6 |

It builds against `src/fft_trig.h` and `src/fft_srdif.h` as they are, so where the design reuses the
library's arithmetic the sketch runs the library's, not a copy.


## 14. What is the maintainer's

Each with what the author recommends. None is acted on before the maintainer decides.

| | Choice | Recommended |
|---|---|---|
| A | **The set.** 2^k times 1, 3, 5 or 15, a multiple of 8 (section 2). Adding 7, or any even length through Bluestein's algorithm, brings 44.1 kHz's lengths and costs a module or two more transforms per transform. | The set as stated. |
| B | **The powers of two stay on their own path,** untouched to the bit, the new lengths on a path beside it (section 5). One path for all would move every pin. | Beside. |
| C | **Float and double only.** Fixed point and the back ends refuse the new lengths (section 9). | As stated. |
| D | **A scratch at a new length** (section 5.4), the caller's, n/2 values; in place would need a permutation table per length or a redesign. | The scratch. |
| E | **The constants' range** at the new lengths (section 4): to 65536 as the powers of two (+12.3 s GCC, +58.8 s Clang on this host, MSVC unmeasured), or to 16384 (+2.8 s, +14.5 s) with `make()` beyond. The STFT takes only constant plans, so its segment at a new length would end at 15360. | To 16384, unless MSVC's measurement in the first pull request says less. |
| F | **The windows' constants** at the new lengths: all 24 to 8192 in `float` and `double`, or only 15 x 2^j (120 to 7680, 48 kHz's 2.5 to 160 ms). | All 24, if their compile, measured in the second pull request, is in proportion to the FFT's. |
| G | **The radix-f twiddles read from the post table** (x1.51 the values) or stored (x3.65), the same bits either way (section 4). | Read. |
| H | **The milestone's name and the decision's number**: CM and D60, renumbered at merge if another lands first. | As written. |
| I | **The power-of-two engine's speed** (PocketFFT ran six of its seven `float` lengths here 1.1 to 1.9 times faster, and was about even in `double`). | A question of its own, after CM. |


## 15. What would stop the work

- **MSVC's constant evaluation.** The new tables cost Clang twice what they cost GCC; MSVC is not
  measured. If it cannot evaluate them within CI's limits, E's range comes down, and the STFT's
  longest new segment with it.
- **The stack.** If the length-15 pass cannot be held to 512 bytes in `double` on the Cortex-M and
  Hexagon legs, it splits into its 3 and its 5 as separate passes, at the cost of a twiddle set.
- **The trigonometry past 2^20.** Measured to 2^20, which is `make()`'s limit; nothing longer is
  offered.
- **A leg whose `float` does not round as IEEE 754 says.** The sketch ran on x86-64; the battery's
  pins on every leg are what would show it, as they would for the powers of two today.
- **Speed.** If the ratchet's count at 960 is far above 1024's, the pass is tuned before the second
  pull request builds on it; nothing in the contract depends on its speed.
