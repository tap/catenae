# Sketch: FFT lengths beyond powers of two

<!-- Copyright 2026 Timothy Place -->

Throwaway evidence for `docs/design/fft_lengths.md`. It is not library code, nothing is
copied from it unread, and it goes when the design does. It builds against the library's own
private headers (`src/fft_trig.h`, `src/fft_srdif.h`) under a `catenae/config.h` it writes as a
default build would, so what it measures is the library's own arithmetic wherever the design
reuses it.

| File | What it is |
|---|---|
| `trig_any.h` | `src/fft_trig.h`'s `first_octant` with its angle divided by an odd factor f: theta = 2 pi k / (f 2^L) |
| `tables_any.h` | the design's table at a length N = f 2^L, f = 3, 5 or 15: the post-pass's, the module constants and the split-radix kernel's own twiddles, constexpr |
| `mixed.cpp` | the design's transform: a radix-f pass into a scratch, the library's split-radix kernel on each of the f blocks, a gather, the library's real post-pass; its accuracy against a `__float128` DFT and its time |
| `tables.cpp` | the new lengths' constant tables in `float` and `double`, constant-initialized as `src/fft.cpp` makes the power-of-two ones, to time their compile |
| `trig.cpp` | the trigonometry checked: bit for bit at f = 1 against the library's, and its accuracy at f = 1, 3, 5, 15 against `__float128` |
| `measure.sh` | builds and runs them |
| `inplace.h` | the revised design's transform (after the audit): the radix-f pass in place, the length-15 module in place and in order (Burrus and Eschenbacher), the radix-5 module exact on a constant, the blocks' transpose in place by the cycle leaders its table holds; `forward_scratch()`, the audited order through a scratch, beside it |
| `inplace.cpp` | the revised transform measured: its modules and constants, the cycles, the table's size, in place against the scratch, its floor over noise and tones in both radix-5 forms beside the powers of two, its time, and a mode for callgrind |
| `stack_inplace.cpp` | the revised engine instantiated for its frames |
| `tables_form.cpp` | the revised tables to 16384 in the fixed-point tables' form (angles once for both formats) and in today's, for their compile |
| `audit_checks.sh` | the lead's checks for the audit (`docs/audits/2026-12-07-fft-lengths-design.md`), by section, with what it builds: `audit_patch.py`, `audit_surface.cpp`, `audit_make.cpp`, `audit_stack.cpp`, `audit_kaiser.cpp` and `audit_checks.py` |

```sh
docs/sketches/fft_lengths/measure.sh                 # every section, about ten minutes
docs/sketches/fft_lengths/measure.sh accuracy        # as proposed: trig compile lengths accuracy speed
docs/sketches/fft_lengths/measure.sh floor           # as revised: modules constants cycles sizes inplace
                                                     #   floor inplace_speed counts stack form
POCKETFFT=DIR docs/sketches/fft_lengths/measure.sh speed   # DIR holds PocketFFT's pocketfft_hdronly.h
CXX=clang++-18 docs/sketches/fft_lengths/measure.sh compile
```

It needs GCC or Clang with libquadmath (`__float128`), so an x86-64 or similar host, and `bc`.
`model.txt` is what it printed with GCC 13.3 on a shared four-core x86-64 Linux VM, its speed
section pinned to one core (`taskset -c 2`) and timed against PocketFFT's C++ branch at
`2b80f5e8f323e5c5f5aa8f4f579265d9c364728d`, then the compile section again with Clang 18.1.3.
The speed and compile sections are wall times on a shared host: a row moved by up to a half
between runs, so they are indications, not records. Every other section is exact and prints the
same on any host.

`revised.txt` is what the revised sections printed on the same host with GCC 13.3, `inplace_speed`
pinned to one core, `counts` under valgrind 3.22's callgrind and `stack` and `form` beside Clang
18.1.3. Those sections also need OpenMP (the floor's tones run on every core), valgrind, a
`clang++-18` (or `CLANG=` naming another) and binutils' `readelf`, `objcopy` and `size`. Their
signals come from `std::uniform_real_distribution`, whose algorithm the standard leaves to the
library, so the noise rows of `floor` and the round trip of `inplace` are libstdc++'s; `counts` is
x86-64's at `-O3`.

| Section | What it shows |
|---|---|
| `trig` | At f = 1 the sketch's trigonometry is the library's, every bit, over every first-octant angle of 2^3 to 2^20. At f = 3, 5 and 15, over every first-octant angle of every length to 2^20: the 64-bit mantissas' error, whether every value rounded to `float` is the correctly rounded one, and the `double` values' error in ulps. |
| `compile` | The seconds `src/fft.cpp` takes to evaluate today's constant tables, and the seconds the new lengths' tables take, to 65536 and to 16384 only, with the bytes each adds to the core's archive. |
| `lengths` | The set, the new lengths, which are whole or half milliseconds at 48 kHz, and the values each table holds against today's. |
| `accuracy` | That the post table at f = 1 is the library's; that reading the radix-f twiddles from it gives the same bits as storing them; then the forward's and the round trip's error at mixed lengths beside the powers of two near them, white noise, `float` and `double`. |
| `speed` | Nanoseconds per forward at mixed lengths, with the twiddles read and stored, beside the powers of two near them and, with `POCKETFFT`, beside PocketFFT at the same lengths. |
| `modules` | The radix-3, radix-5 and radix-15 modules, in place and in order, against a `__float128` DFT over 1,000 random columns in each sense; a constant through the forward at every new length to 65536, in the radix-5 form exact on a constant and in Singleton's. |
| `constants` | The four module constants from the trigonometry on each length's grid, correctly rounded or not, at every new length to 2^20. |
| `cycles` | The transpose's cycle leaders at a few lengths and what finding them costs; the leaders by the early-exit test against brute force to 2^20; the most of them; the transpose in place against the gather. |
| `sizes` | The values of T the revised tables hold to 16384, the leaders among them, and a few lengths beside the powers of two above them. |
| `inplace` | The forward in place against the pass through a scratch, bit for bit, in both formats; the inverse's exponent; the round trip. |
| `floor` | The rms error against a `__float128` DFT of the input as rounded, over noise (three seeds) and 900 tones, at every length 16 to 8192, both radix-5 forms beside the powers of two. |
| `inplace_speed` | Nanoseconds per forward in place and through a scratch, beside the power of two above, per N log2 N. |
| `counts` | Instructions per forward under callgrind, in place, through a scratch and at the power of two above, per N log2 N. |
| `stack` | Each frame of the revised engine at `-O3`, `-O2` and `-Os` under GCC and Clang, and whether GCC's `-Wstack-usage=512` fires. |
| `form` | The revised tables to 16384 compiled in the fixed-point tables' form and in today's: the seconds, the bytes, and whether the two forms' sections are the same. |
