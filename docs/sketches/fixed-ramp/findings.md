# Findings of the exploration (R1 to R14)

What `README.md` section 1 asks, measured on 2026-12-06 against the library at `3db42b2`; R9 to
R12 answer the maintainer's question of the same day, whether the arithmetic should saturate.
Everything here is throwaway evidence: no library file changed. Each finding names the program
that prints its numbers; the commands are in `README.md` section 4. A full scale (FS) is the
output's; a joint holds 4 of them in q15 and 8 in q31 and Q4.27 (Q4.27 runs q31's integers and
is not run separately). "Asks" is what the model in double, with no word, puts in a joint;
"wraps" is the ladder's own joint leaving its word; "stays wrong" is a run still more than 1/100
FS from the new design run alone over the same input, 18,000 to 20,000 frames after the change,
long after any linear transient of these filters has died.

## R1. `biquad`'s own redesign can wrap a joint, and the filter stays wrong

Under full-scale noise and sines, a jump between two of the eight unlike sections wraps the last
joint in 24 of the 56 pairs in q15 and 16 in q31, and 22 and 11 of those pairs stay wrong. The
model asks the last joint for up to 92.8 FS. Between Butterworths of order 8 at 0.01 and 0.4 it
wraps one direction of the two in either format and stays wrong; it asks for 13.3 FS inner and
25.9 FS last. (`recovery`, `asks`)

The history of direct form I is the signal's: the last joint's history is the old filter's
output, and a new section whose poles lie low integrates the difference of two such frames,
which after a filter of high frequencies is large. A two's-complement section that overflows can
then hold an oscillation of its own (Ebert, Mazo and Taylor, "Overflow Oscillations in Digital
Filters", Bell Syst. Tech. J. 48 (9), 2999-3020, 1969). Here it holds one under the input as
well. No requirement of `biquad`'s states this: CAT-BIQUAD-002 says the redesign is a step, and
the limits that state a wrap (CAT-BIQUAD-010, 013 and 017) are of one design.

## R2. A redesign that changes the gain shift scales the output's history

Of 186 adjustments of +1 dB on a peaking section or a shelf, 4 change the gain shift. The jump
wraps in 2 of those 4 in either format (q15's stay wrong, q31's come back) and in none of the
182 that keep it. With the last joint's two histories shifted to the new gain shift when the
design changes, none of the 4 wraps. (`recovery`, `jump_rescaled`)

`biquad` cannot make that shift itself. `set_design` belongs to the configuration and does not
see the state (D34). The stage would have to keep the gain shift it last ran at in its state, as
`ramped_biquad` keeps its goal.

## R3. For adjustments, the ramp stays inside the word

Over the 558 runs of +1 dB adjustments (each pair at 48, 480 and 4,800 frames), including the 12
that change the gain shift, the ramp asks the last joint for at most 3.54 FS. Each filter from
rest asks the same 3.54 FS under the same noise, and nothing wraps in either format. Over the
168 runs that move a cutoff by a semitone or an octave (low-pass, high-pass, Butterworths of
order 4 and 8), it asks for 1.42 FS inner and 2.88 FS last, and the jump asks for 1.67 and 3.69.
Nothing wraps. (`asks`, `recovery`)

## R4. Between unlike filters, the ramp can wrap, and stay wrong

Between the eight unlike sections the ramp asks for up to 48.1 FS. It wraps in 48 of 168 runs in
q15 and 20 in q31, and 13 and 8 of those runs stay wrong. That is fewer than the jump, which
wraps in 24 and 16 of the 56 pairs whatever the length and stays wrong in 22 and 11 (R1).
Through the Butterworths' ramp it asks for 53.6 FS inner and 206.7 FS last. All 6 runs wrap in
either format, and 4 and 3 of them stay wrong, more than the jump. This is the float card's
limit carried (CAT-RAMPED-BIQUAD-013): the rows between unlike filters are no design, and the
ramp is for a change a listener would call an adjustment. In fixed point, louder than either
filter means a wrap, and a wrap may last until the stage is reset.
(`asks`, `recovery`)

## R5. Saturating while the rows move does not bound it

With each joint saturated to its word while the rows move, and wrapping again once they rest, 43
of the 168 runs between unlike sections saturate in q15. 18 of them then wrap under the new
design's own arithmetic, and 10 stay wrong (against 48 and 13 when the ramp wraps throughout).
In q31, 14 runs saturate, 12 wrap and 6 stay wrong. Through the Butterworths' ramp, 4 of 6 runs
wrap in q15 and 3 in q31, and 2 stay wrong in each. Saturation moves the wrap past the ramp's
end and buys no bound. (`saturating`)

## R6. A crossfade from rest never wraps, at twice the cost and with an onset

A crossfade of two cascades, the new one started from rest, wraps in no run of any set. It asks
the joints for what each filter asks from rest: 3.54 FS between single sections, and 1.40 FS
inner and 1.70 FS last for the Butterworths. It is bounded wherever each design switched on from
rest is, which CAT-BIQUAD-017 does not promise at the +12 dB edge. Its costs:

- a second cascade's state, held always, and twice the sections while it fades;
- an onset: the new filter starts from rest, so under a fade shorter than that filter's own
  settling its start shows. A constant of 0.5, settled in a low-pass at 0.01 that becomes one
  at 0.1, leaves its level by 0.0150, 0.00150 and 0.000150 over fades of 48, 480 and 4,800
  frames, with largest steps of 0.0097, 0.00098 and 0.000097, where the jump and the ramp do
  not move it at all (R7);
- what is left afterwards: 2,000 frames after a +1 dB adjustment ends, the output is up to 0.041
  FS from the new filter run alone, where the jump leaves 0.0041 and the ramp 0.0038 (1,336, 133
  and 126 LSBs in q15). The old filter's history is nearer the new filter's settled state than
  rest is;
- while it fades, the output is the sum of two filters' outputs, not the output of a filter.

(`asks`, `recovery`)

## R7. Direct form I leaves a constant alone

The float card's swell (CAT-RAMPED-BIQUAD-011) comes from the transposed form. Under the same
change (a constant settled in a low-pass at 0.01 that becomes one at 0.1, both of Q 0.7071 and
unity gain at DC, here at a level of 0.5 and one gain shift), the fixed-point jump, the ramp at
48, 480 and 4,800 frames and the crossfade from the old state leave the output exactly where it
was in q15 and q31. The histories are the input's and the output's own past, and every row on
the way has unity gain at DC. (`asks`)

## R8. A crossfade from the old state is the jump, at twice the cost

A crossfade whose new cascade starts from the old one's joints carries the jump's transient into
the cascade it ends on. It wraps in 72 of 168 runs in q15 and 54 in q31, and 66 and 42 stay
wrong. Where the gain shift falls it asks for up to 164.5 FS. (`asks`, `recovery`)

## R9. A saturating section gives the same bits wherever nothing overflows

A saturating section clamps each section's exact value to its joint's word, so inside the word it
is the wrapping section. The run confirms it: half-scale noise was put through 106 designs
(peaking sections at four frequencies, three Qs and -12 to +9 dB, and Butterworths of order 4 and
8 at five cutoffs). That is 2,120,000 frames in each format, no run overflows, and no frame
differs. (`saturating_throughout`)

## R10. In `biquad`'s three overload limits, saturation removes the wrong sign

The three cases are the ones `biquad`'s requirements state a wrap for, in one section of q15.
Each shows the frames of the wrong sign, and the largest error where the design's own output is
inside full scale:

| Case | Wraps | Saturates |
|---|---|---|
| A square at a resonance (CAT-BIQUAD-010) | 725 frames, 1.91 FS | 0 frames, 1.29 FS |
| A sine switched on (CAT-BIQUAD-017), the last 4,000 of 20,000 frames | 400 frames, 0.86 FS | 0 frames, 0.000006 FS |
| The matched input (CAT-BIQUAD-013), four times over | 1,544 frames, 0.25 FS | 0 frames, 0.73 FS |

Where a wrapping section inverts, a saturating one clips. Only the switched-on sine comes back to
the design. In the other two the clipped state drives the recursion, so the error inside full
scale is not always smaller. None of the three overflows q31's word. (`saturating_throughout`)

## R11. After a redesign, saturation leaves fewer runs wrong, not none

Runs still wrong 18,000 frames after the change, with the section wrapping or saturating
throughout:

| | q15 wraps | q15 saturates | q31 wraps | q31 saturates |
|---|---|---|---|---|
| The jump between unlike sections, of 56 pairs | 22 | 7 | 11 | 5 |
| The ramp between unlike sections, of 168 runs | 12 | 6 | 8 | 3 |
| The jump between the Butterworths, of 2 | 1 | 0 | 1 | 0 |
| The ramp between the Butterworths, of 6 | 4 | 0 | 3 | 0 |

(This program shifts the last joint to the new gain shift at the ramp's end by saturating, so its
wrapping ramp leaves 12 runs wrong where R4's leaves 13.)

Every input left wrong under saturation is a full-scale sine between 0.04 and 0.4 of the rate,
through a new design whose own output there peaks at 0.95 FS or more. The output stays 1.94 to
2.00 FS from that design's, which is the sine inverted. A saturating section driven near its limit
by a periodic input has a second steady state, and the redesign's transient puts it there.
(`saturating_throughout --list`)

## R12. A saturating section costs 1.9 times q15's wrapping one and 1.15 times q31's

These are instructions per section call on the Cortex-M4 under QEMU's counting plugin, less a
call that returns its input, over 10,000 frames of half-scale noise through a +6 dB peak of Q 2
at 0.05:

| | `-Os` (MinSizeRel) | `-O2` |
|---|---|---|
| q15, wraps (the library's) | 29 | 25.5 |
| q15, saturates | 54 | 46.5 |
| q31, wraps (the library's) | 155 | 122 |
| q31, saturates | 179 | 153.5 |

Each saturating section first sums a coarse product of the top bits of each coefficient and each
joint in 32 bits: (c >> 18)(v >> 18) in q15 and (c >> 18)(v >> 50) in q31. That sum is within
2^53 (2^85) of the exact sum's scale. At 2^26 or more in size it says the value is past the word,
and the section saturates by its sign. Below that, the exact sum cannot have wrapped, and is read
and clamped. A first version that counted each 64-bit sum's overflow cost 100 and 275 at `-Os`.
Both versions are exact against the section in 128 bits over 20,000,000 cases, half of which
saturate, and the wrapping and saturating images print the same checksum. (`saturating_cost`,
`saturating_cost_m4`)

## R13. Hexagon's clang 19.1.5 miscompiled the ramp's start inlined into one test at -O3

This one is from the pull request, after the exploration. On its Hexagon leg (CI run 47682650390)
one test of 1484 failed: `ramped_biquad_fixed.AnAdjustmentKeepsEveryJointInItsWord` counted one
q31 ramp whose joint leaves its word, where every other leg, and the host under ASan and UBSan,
counts none. At `ce4b88e`:

```sh
cmake -S . -B build-hexagon -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/hexagon-linux-musl.cmake
cmake --build build-hexagon --target catenae_tests_ramped_biquad
ctest --test-dir build-hexagon -R ramped_biquad_fixed.AnAdjustmentKeepsEveryJointInItsWord --output-on-failure
```

`tests/test_ramped_biquad_fixed.cpp` compiled again by the build's own command with one option
added, and the image linked again:

| Added | The test |
|---|---|
| nothing (`-O3`) | 1 q31 ramp counted as leaving its word |
| `-O2` | passes |
| `-mllvm -hexagon-noopt` | passes |
| `-mllvm -disable-hsdr`, `-mllvm -rdf-opt=0` or `-mllvm -hexagon-bit=0`, each alone | passes |
| `-mllvm -break-anti-dependencies=none` | passes |
| `-mllvm -post-RA-scheduler=false` | passes |

With `-mllvm -opt-bisect-limit=N` added instead, 206779 passes and 206780 fails, and step 206780
is the post-RA top-down list latency scheduler on the test's lambda for a pair of q31 designs of
one section, `adjustments<q31>`'s, into which the ramp's helper and the stage are inlined. The
function's disassembly at the two steps (`llvm-objdump -d --mcpu=hexagonv68`) differs in two
blocks, the two branches of the ramp's start where the two filters' gain shifts differ: each
shifts a numerator to the other's gain shift, rounded half up. Before the step each adds a word
read from the stack to a 64-bit rounding term with `add(Rss,Rtt):raw:hi`, which reads one half of
the pair `Rss`. After it, one branch writes the sum to `r3:2` and the other loads the word into
`r2`, while `r2` holds the low half of a 64-bit value of the test's own, live until
`r21:20 = combine(r3,r2)` before the next call. That is the anti-dependence breaker renaming a
register into a pair whose other half is live, and `-break-anti-dependencies=none` turns it off.

Unlike B32 (`docs/sketches/third-band/findings.md`), the instructions moved are the library's,
`ramped_biquad`'s start inlined; the value they overwrote was its caller's, so the stage's rows
were right and the test's count went wrong. Inlined into another caller the same code could
overwrite that caller's. The helper the test calls for each ramp, `stays_inside`, is now held out
of line, and the image's 76 tests pass at `-O3` at boundary and at audit (`qemu-hexagon` 8.2.2).
Whether the pinned toolchain moves, or the leg's builds take `-mllvm -break-anti-dependencies=none`,
is the maintainer's.

The maintainer chose to try a newer toolchain first. CodeLinaro's releases after 19.1.5 are
20.1.4, 21.1.8, 22.1.8 and 23.1.2, the last of 2026-10-04 (the artifactory's listing,
`https://artifacts.codelinaro.org/artifactory/api/storage/codelinaro-toolchain-for-hexagon`).
Two of the three builds tried do not run on the leg's host, Ubuntu 24.04 with glibc 2.39:

- 23.1.2's (`clang+llvm-23.1.2-cross-hexagon-unknown-linux-musl.tar.zst`, its compiler hosted on
  glibc) carries its own copy of glibc's `stat` and `fstatat` (`nm clang-23`), which sets `errno`
  at a thread-local offset of the executable's own, where the host's `__errno_location` reads
  another. A path that does not exist is reported with whatever error was left last, so the
  build warns `-Wshadow-header` of headers that are not there and stops at `src/fft_fixed.h:70`:
  "cannot open file ... Inappropriate ioctl for device".
- 22.1.8's hosted on musl (`..._x86_64-linux-musl.tar.zst`) links libc++ hidden into
  `libLLVM.so` and into `libclang-cpp.so`, each with its own `generic_category()` (`nm -C`), so
  header search does not know the "no such file" the file system returns and stops at the first
  include directory without the header. Its `libclang_rt.builtins-hexagon.a` is a link into
  `lib/clang/22/lib`, which it does not ship.

22.1.8's hosted on glibc (`clang+llvm-22.1.8-cross-hexagon-unknown-linux-musl.tar.zst`, SHA256
`bda9462a5eee4357d217341042b26c18b0d57d31ad21875e67e1286e7223a6c9`) ships no libc++ for its
host and runs with Ubuntu's (`apt-get install libc++1 libc++abi1 libunwind-18`, LLVM 18's), every
symbol binding (`LD_BIND_NOW=1 clang-22 --version`). The same commands with
`-DHEXAGON_TOOLCHAIN_ROOT=` naming it, and `qemu-hexagon` 8.2.2:

| | 19.1.5 | 22.1.8 |
|---|---|---|
| this test at `ce4b88e`, the ramp's start inlined | 1 q31 ramp counted as leaving its word | 0 in q15 and 0 in q31; the image's 76 tests pass |
| B32's test at `b32cc1a`, its body inlined | segmentation fault | passes; the file's 30 tests and the image's 79 pass |
| `capi/long_filters.cpp` at `-O3` with the pipeliner on, at `4acf9f4` | asserts (`MachineScheduler.cpp:1406`, "No live value at use") | compiles |
| `tests/test_fft.cpp` with its lengths past 65536, at `4acf9f4` | asserts (`SlotIndexes.cpp:218`) | compiles |

The last two rows are sources compiled by the build's own command with one thing taken away: the
`-mllvm -enable-pipeliner=false` that `capi/CMakeLists.txt` gave the C ABI's objects on Hexagon,
and the `CATENAE_TEST_MAX_FFT_N=65536` that `tests/CMakeLists.txt` gives the battery there. At `4acf9f4` the whole battery built with 22.1.8
under the leg's `-Weverything -Werror` warns of nothing, and its 1553 tests pass at boundary and
at audit.
Moving the pin is a change of its own: the leg and the ratchet's `hexagon` key install the three
libraries, and every `hexagon` record moves with it, re-recorded from the Bench run that measures
it (126 counts in `bench/baselines.json`, 338 figures of 26 probe sets in `bench/ceilings.json`,
and the guide's seven tables of Hexagon packets). Whether it moves is the maintainer's.

The maintainer chose to move it, to 22.1.8 (2026-12-07), and to build again as every other leg
does what was held back for 19.1.5: `stays_inside` and B32's `joint_holds_its_worst_case` are
ordinary functions, and the C ABI's objects take no `-enable-pipeliner=false`. The FFT test keeps
its cap on Hexagon, where the emulator stops at 65536. The ratchet's `hexagon` key counted with it
in Bench run 47820068078 (pull request 60): 124 of its 126 counts moved, the float dynamics'
furthest (the strip 107,403,921 packets to 62,317,567), and every workload printed the checksum it
printed with 19.1.5, so no output's bits moved; `bench/README.md` records them.

## R14. Hexagon's clang 22.1.8 drops the last frame of a loop it unrolls in part

Not of the ramp: it is here beside R13, the other thing Hexagon's compiler got wrong. The nightly's
audit build of `d9de769f` (CI run 52107990381) failed one test of 2371,
`steady.PassesTheGenericTestsWherePortsDiffer`, in `steady(octaves_to_frequency<float>)`: the last
frame of a call of an odd number of frames was whatever an earlier call had left there. The boundary
level's build passes. At `d9de769f`:

```sh
cmake -S . -B build-hexagon -DCMAKE_BUILD_TYPE=Release -DCATENAE_CHECKS=audit -DCMAKE_TOOLCHAIN_FILE=cmake/hexagon-linux-musl.cmake
cmake --build build-hexagon --target catenae_tests
ctest --test-dir build-hexagon -R steady.PassesTheGenericTestsWherePortsDiffer --output-on-failure
```

`tests/test_steady.cpp` compiled again by the build's own command with one option added, linked,
and its 12 tests of `steady` run:

| Added | The test |
|---|---|
| nothing (`-O3`) | fails |
| `-O2` | fails |
| `-fno-vectorize -fno-slp-vectorize` | fails |
| `-O1` | passes |
| `-fno-unroll-loops` | passes |
| `-mllvm -unroll-allow-partial=0` | passes |
| `-mllvm -disable-hexagon-hwloops` | passes |

The loop is `octaves_to_frequency`'s, over at most 64 frames, inlined into `steady`'s `run`. Its
bound n is not known but its largest value is, so LLVM unrolls it by two in part, which keeps the
exit half way through the body: it ends where i + 1 is n, or at the latch where i + 2 is n. That is
right, and the optimised intermediate code (`-S -emit-llvm`) says it. The hardware-loop pass then
counts the loop from its latch alone: `r22 = lsr(r19,#1)`, `loop0(.LBB3_3,r22)`, n over two rounded
down, so for an odd n the body that would leave half way never starts. The pass
(`HexagonHardwareLoops.cpp`, `computeCount`) rounds a count up for every comparison but one for
equality, where it takes the bound to be a multiple of the step, as it is in a loop with one exit.
On LLVM's main branch, read on 2026-12-27, that is unchanged; its later refusal of loops with
several exits (llvm/llvm-project pull request 239112) is of an exit into code that does not
return, which the latch's here is not.

In `steady` it is the audit level's check of an index against the buffer's 64 frames that goes with
the loop's shape; the boundary level's build of the same source has no loop of it.
`partial_exits.py` compiles each source of a build again to intermediate code and names each loop
that is left part way through a body unrolled by a power of two, the only unrolling the pass counts:

```sh
cmake build-hexagon -DCMAKE_EXPORT_COMPILE_COMMANDS=ON    # the boundary build with -DCATENAE_BUILD_BENCH=ON too
python3 docs/sketches/fixed-ramp/partial_exits.py build-hexagon --jobs 4
```

| Build | Compilations | Candidate loops |
|---|---|---|
| boundary, the bench's programs in it | 1266 | 1: `tests/test_iir_cascade.cpp`, by 8 |
| audit | 808 | 4: that one; `capi/edges.cpp` and `examples/edges.cpp`, by 4; `tests/test_steady.cpp`, by 2 |
| audit, with the option | 808 | 0 |

A loop it names is a candidate, not a wrong one: the pass may leave it alone, or its bound may
always be a multiple of the step. The test of the cascades passes at both levels. A chain of
`edges`' stages, its output for each call of 1 to 130 frames compared with the same source built
at `-O1`, with the option and at boundary, is the same bits in all four. So the one wrong output
found is `steady`'s, and no candidate at the shipping level is library code.

The maintainer chose (2026-12-28) to build the audit level on Hexagon with
`-mllvm -unroll-allow-partial=0` (`cmake/hexagon-linux-musl.cmake`), and the shipping level as it
was, so that its counts stand and the battery runs over the code a user's own build makes. A
user who builds the audit level for Hexagon with a toolchain file of their own needs the option too.
