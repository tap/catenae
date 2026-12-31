<!-- Copyright 2026 Timothy Place -->

# The audit's checks, and two prototypes of its fixes

Throwaway evidence for `docs/audits/2026-12-31-filter-surface-design.md`: what the lead ran to
reproduce the three auditors' findings, and two small patches that show a fix is possible. The
design cites this directory as `a/`. No program or patch of `response/`, `rows/` or `cuts/` was
changed for the audit, so there is no `as_audited/`: those three directories are the sketch as it
was audited, at `8b2e3381`. Frequencies are in cycles per sample, lengths in frames.

Every number below is printed by the command beside it into the file named, which is kept here.

## 1. The build copies

No file of the library is edited in the worktree. Copies of the tree are made outside it, patched,
and deleted when the work is done.

```sh
W=/tmp/claude-0/s/726186548417/scratchpad/next/w-design
S=$W/docs/sketches/filter-surface
export B=/tmp/claude-0/s/726186548417/scratchpad/next/fs-build-revise
G=/tmp/catenae-sketch-multiband/host-g++-boundary/_deps/googletest-src   # GoogleTest at catenae's pin
mkdir -p $B/bin $B/out $B/gen
for t in after tree roots after2 cuts ahead fixed; do mkdir -p $B/$t && git -C $W archive HEAD | tar -x -C $B/$t; done
(cd $B/after  && patch -p1 < $S/response/mend.patch)
(cd $B/tree   && patch -p1 < $S/response/mend.patch && patch -p1 < $S/rows/rows.patch)
(cd $B/roots  && patch -p1 < $S/response/mend.patch && patch -p1 < $S/rows/rows.patch && patch -p1 < $S/audit/scan_roots.patch)
(cd $B/after2 && patch -p1 < $S/response/mend.patch && patch -p1 < $S/audit/scan_roots.patch)
(cd $B/fixed  && patch -p1 < $S/response/mend.patch && patch -p1 < $S/rows/rows.patch && patch -p1 < $S/audit/fft_fir_response.patch)
(cd $B/cuts   && patch -p1 < $S/cuts/cuts.patch)
(cd $B/ahead  && patch -p1 < $S/cuts/cuts.patch && patch -p1 < $S/cuts/ramped_ahead.patch)
cp -r $S/response/pins $B/pins
for t in after tree roots after2; do
  nice -n 10 cmake -S $B/pins -B $B/b-$t -G Ninja -DCMAKE_BUILD_TYPE=Release -DCATENAE_ROOT=$B/$t \
      -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$G
  nice -n 10 ninja -C $B/b-$t -j2 catenae catenae_trap_handler
done
```

`./build.sh TREE PROGRAM [flags]` compiles `PROGRAM.cpp` with `g++ -std=gnu++17 -O2
-ffp-contract=off -Wall -Wextra` over the copy `TREE` (`tree` or `roots`) and its core, with
`../rows/rows_support.h`, and writes `$B/bin/PROGRAM-TREE`. The programs over the cuts are built by
`../cuts/build.sh`, as that directory's `README.md` says.

## 2. The findings run again

The numbers in parentheses are the findings' in the audit's record.

| Program | Command | What it prints |
|---|---|---|
| `scan.cpp` (3, 4) | `./build.sh tree scan && $B/bin/scan-tree > scan-audited.txt`; `./build.sh roots scan && $B/bin/scan-roots > scan-roots.txt` | What a designer states as its deviation against a search of the same held words, 512 points to the octave of the tangent from 2^-24 to 2^24 with DC and Nyquist: (a) the cookbook in `double` at eight Q from 0.5 to 0.001, six responses and eight corners; (b) a caller's rows whose first-order factors are paired near and far, and random real pairs. The first file is the scan as audited, the second the revised scan of section 3. |
| `tail_stops.cpp` (19) | `./build.sh tree tail_stops; { $B/bin/tail_stops-tree; echo "exit status $?"; $B/bin/tail_stops-tree svf; echo "exit status $?"; } > tail_stops.txt 2>&1` | Rows the designers make whose exact tail is `SIZE_MAX`, and a chain of such a design and a plain one asked for its tail, which stops the program (status 132, the trap handler's). The shell's own line naming the process is replaced by one line of words. |
| `guard_poles.cpp` (20) | `./build.sh tree guard_poles && $B/bin/guard_poles-tree > guard_poles.txt` | 20,000 rows of two real poles, one far under `float`'s lowest frequency, that guard 1p keeps: how far the `float` design is from the `double` one made of the same rows. |
| `idle_exact_more.txt` (21) | for each of `$B/cuts` and `$B/ahead`, and `CXX` unset and `CXX=clang++-18`: `CONTRACT=-ffp-contract=fast ../cuts/build.sh TREE $B/out/ie ../cuts/idle_exact.cpp -O3 -march=haswell && $B/out/ie` | The sketch's own `cuts/idle_exact.cpp` in two builds it did not run, each under a line that names the build. |
| `svf_last_bit_more.txt` (21) | `../cuts/build.sh $B/cuts $B/out/sl ../cuts/svf_last_bit.cpp && $B/out/sl 1000 1`, then with `CONTRACT=-ffp-contract=fast` and `-mfma`, with `CXX=clang++-18` and `-mfma`, and with both | The sketch's own `cuts/svf_last_bit.cpp`, `float` and `double`, under four flag sets. |
| `ends.cpp` (22) | `../cuts/build.sh $B/cuts $B/out/ends ends.cpp && $B/out/ends > ends.txt` | The shipping stages' settled gain on a tone against the Butterworth formula, at each end of the range of corners, orders 1 to 16 for `biquad` and 1 to 8 for `svf`, in `float`, `double` and q31; and what a high cut leaves of a tone a decade under its corner, as the tone's part of the output and as the output's largest value. |
| `reading_edges.cpp` (23) | `./build.sh tree reading_edges && $B/bin/reading_edges-tree > reading_edges.txt` | Three edges of the `float` reading against the held words in long double: a zero beside the circle, a numerator scaled by 1e-36 to 1e36, a first-order high-pass read toward DC. |
| `no_floor.cpp` (24) | `./build.sh tree no_floor && $B/bin/no_floor-tree > no_floor.txt` | The deviation a q31 low-pass at 0.05 states read `everywhere` with the floor and with none, from the scan itself. |
| `every_buffer.cpp` (35) | for `$B/cuts` and `$B/ahead`: `../cuts/build.sh TREE $B/out/eb every_buffer.cpp && $B/out/eb`, both into `every_buffer.txt` | A host that sets a design at every buffer of 64 frames for 96,000 frames, today's ramp and `ahead`. |
| `residue_rows.cpp` (36) | `./build.sh tree residue_rows && $B/bin/residue_rows-tree > residue_rows.txt` | `float` rows with poles 1e-3 to 1e-5 inside the circle, one section and eight: the output after the stated exact tail as a part of the stated residue. |
| `odd_rows.cpp` (37) | `./build.sh tree odd_rows && $B/bin/odd_rows-tree > odd_rows.txt` | A numerator of zeros, real poles at 0.999 and -0.999, and an svf row of k 0.01, in five formats. |
| `taps_spec.txt`, `taps_spec_cases.txt` (2) | each case of the second file compiled with `g++ -std=c++17 -fsyntax-only -fno-exceptions -fno-rtti -I$B/tree/include -I$B/b-tree/catenae/generated/include` | Seven one-line uses of `fir_taps`: which compile, and the first error of each that does not. |

Finding 1 was run as two commands and kept no file: `(cd $B/tree && python3
scripts/check_fft_namespace.py)` prints "include/catenae/response.h: holds a transform ... does
not open CATENAE_BEGIN_FFT_NAMESPACE", the same of `src/fir_taps_latency.cpp`, and "2 finding(s)".
For a second tree, the step-1 branch's script (`claude/outside-names` at `f5d9bf12`, read from its
worktree and copied to `$B/names` with the sketch's two headers) was run over a tree of one header,
`second_tree_curve.h` as `include/eq/curve.h` with a `workshop.toml` naming `EQ_`: it prints
"include/eq/curve.h: holds a transform (it includes a header of the FFT namespace) and does not
open EQ_BEGIN_FFT_NAMESPACE", and nothing once the header includes `catenae/svf_design.h` in the
reader's place.

## 3. The scan, revised (findings 3 and 4)

`scan_roots.patch` is over `mend.patch`, alone or with `rows.patch`, and edits `src/latency_scan.h`
only. Where a quadratic's roots are real it adds a walk of 65 points about each root's own corner
(four octaves each way, eight to the octave), a second walk in functions of their own so that no
frame passes 512 bytes; and it bisects the band's edges between DC and the first point and between
the last point and Nyquist, from 2^-40 and to 2^40 of them. A prototype: not tuned, and not built
for an Arm core.

| Output | Command | What it shows |
|---|---|---|
| `scan-roots.txt` | section 2's | (a) 384 designs, 0 under 0.95 of the search, the least 0.9988; (b) the far pairing 0.9998, the random pairs 0.9998 and 0.9996. |
| `mended-roots.txt` | `(cd ../response && ./build.sh after2 mended) && $B/bin/mended-after2 > mended-roots.txt`, with `after2` built as `after` is | `response/mended.cpp` over the revised scan: the same lines as `response/mended-after.txt`. |
| `moved-roots.txt` | `(cd ../response && ./build.sh after2 moved) && $B/bin/moved-after2 \| gzip -9 > $B/moved-after2.txt.gz && python3 ../response/moved.py ../response/moved-after.txt.gz $B/moved-after2.txt.gz > moved-roots.txt` | What the revised scan moves again of 14,513 designs, from the mend as audited: the deviation alone. The whole output is not kept. |
| `band-roots.txt` | `g++ -std=gnu++17 -O2 -ffp-contract=off -w -I$B/roots/include -I$B/b-roots/catenae/generated/include -I$B/roots/examples -I$B/roots/src -I$B/gen ../rows/band.cpp $B/b-roots/catenae/libcatenae.a $B/b-roots/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o -o $B/bin/band-roots && $B/bin/band-roots > band-roots.txt` | `rows/band.cpp` over the revised scan. `rows/status.cpp` and `rows/roundtrip.cpp`, built the same way, print the bytes of `rows/status.txt` and `rows/roundtrip.txt`; `rows/words.cpp` and `rows/circle.cpp` differ in the deviation of a low-pass read `everywhere` (4.3346 becomes 4.35225), and their outputs are not kept. |
| `design-time-roots.txt`, `.json` | the 25 design rows of `response/design-targets.txt` built over `$B/after2` and counted as `response/README.md` section 8 counts them, then `python3 ../response/design_time.py ../response/design-time-after.json design-time-roots.json` with its two column heads renamed | The host's design rows, the mend as audited against the revised scan. |

Not run over the revised scan: the six battery images of `response/failing.py`, the M4F's design
time and stack, any other compiler, and the rest of `rows/`.

## 4. The reader's header, split (finding 1)

`fft_fir_response.patch`, over `mend.patch` and `rows.patch`, moves the FFT FIR's overload out of
`catenae/response.h` into `catenae/fft_fir_response.h`, between the FFT namespace's macros. Over
it `python3 scripts/check_fft_namespace.py` prints "14 file(s) hold a transform, each in the FFT
namespace", the second tree of section 2 passes with `catenae/response.h` included, and a source
that reads a `biquad_design` and an `fft_fir_design` through one template compiles
(`g++ -std=c++17 -fsyntax-only`). Nothing else was built over it.
