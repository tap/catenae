<!-- Copyright 2026 Timothy Place -->

# The cancellers' sketches

Throwaway evidence for `docs/design/cancellers.md`, as `docs/sketches/svf/` is for `svf.md`:
nothing here is library code, nothing in the library builds on it, and it goes when milestone CX's
last pull request lands.

## `oracle/`

The premise of the design's section 9.3, run before anything is built: MuTap's own fingerprint
harness, compiled against MuTap's headers with only its real FFT replaced by catenae's
(`oracle/mutap/fft.h` conjugates at the edges, moves the Nyquist value and scales the inverse by
`2 / N`), prints MuTap's committed x86-64 lines for its ten components that are not learned.

```sh
docs/sketches/cancellers/oracle/run.sh /path/to/MuTap /path/to/DspTap [build-dir]
```

MuTap at `c6ce7a7`. DspTap is read only for the learned suppressor's headers, whose two lines are
printed and not compared. On 2026-12-08, on x86-64 Linux with GCC 13.3.0 and glibc 2.39, catenae
at `36a11b5`, it printed `oracle: the 10 lines are MuTap's linux-gcc row`.

What it shows and what it does not: that catenae's transform carries MuTap's arithmetic bit for
bit on that host, so a port can be held to MuTap's committed lines as they are. It says nothing of
what the harness's corpus does not reach (the design's section 9.3 lists it), nor of any other
host: MuTap's rows differ by leg, and catenae pins one.

## `bisect/`

The design's 11.5 and 9.3: why MuTap's `pem_afc` `double` line differs on the Cortex-M33.
`pem_afc_trace.cpp` prints a hash of each stage's output for each block, `levinson_trace.cpp` each
operation of the first block that differs, `dsub_sweep.c` and `fsub_sweep.c` subtractions by
exponent difference, and `libgcc_adddf3.py` is a model of libgcc's soft-float `double` addition as
its source writes it, checked against the targets' subtractions.

```sh
docs/sketches/cancellers/bisect/run.sh /path/to/MuTap [work-dir]
```

MuTap at `c6ce7a7` with its submodule; Ubuntu 24.04's GCC 13.3.0, arm-none-eabi-gcc 13.2.1 and
qemu-system-arm 8.2.2. On 2026-12-10 it printed, in about two minutes: the two lines
`e67db00b2fcdb383` (x86-64) and `8be29a607cd6e387` (the M33); block 166 first; in it the 13th step,
`1 - k * k`, `0x3fefffffffe0c3e8` against `0x3fefffffffe0c3e7`; 58 `double` subtractions that differ
at an exponent difference of 33 and none at another, on the M4 without its FPU and the M33, none on
the M0 and none in `float`; and the model giving the targets' bits for all 21,200 subtractions from
difference 2 to 54.

`gcc_case.c` is the case alone, for GCC: 1 - `0x1.f3c18515724a1p-33`, which prints `misrounded`
built with `-mfloat-abi=soft` for an ARM or Thumb-2 core and `ok` on x86-64 and the M0.
`gcc_report.md` is a draft of the report choice P sends (the design's section 14), not yet filed.

```sh
arm-none-eabi-gcc -marm -mcpu=arm926ej-s -mfloat-abi=soft -O2 --specs=rdimon.specs \
  docs/sketches/cancellers/bisect/gcc_case.c && qemu-arm a.out
```

On 2026-12-10, with the tools above and qemu-user 8.2.2, it printed `0x3fefffffffe0c3e7` against
`0x3fefffffffe0c3e8`, and so it did for the Cortex-A9 in Thumb-2 and, under qemu-system-arm, the
Cortex-M4 without its FPU.

## `measure/`

The design's 11.5, the two numbers taken on the hosted runner. `mutap-workflow.yml` is run as
`.github/workflows/cx-measure.yml` on MuTap's branch `ccr-9a58574d-i0s8qp`, MuTap at `c6ce7a7` with
that file added and its own CI and Style held to `main`, so a push runs it and nothing else. It
times MuTap's default battery, serially as MuTap's Linux GCC job runs it, and its bare-metal
selection built for the Cortex-M4 without its FPU (`arm-cortex-m4-soft-mps2.cmake`, over catenae's
`platform/`), each line timed by the host (`time_lines.py`); `summarize.py` totals both. The
scripts are read from the catenae commit the workflow names.

```sh
gh api -X POST repos/tap/MuTap/actions/workflows/cx-measure.yml/dispatches \
  -f ref=ccr-9a58574d-i0s8qp
python3 docs/sketches/cancellers/measure/summarize.py ctest ctest.log    # the artifact "battery"
python3 docs/sketches/cancellers/measure/summarize.py gtest qemu.log     # "m4-soft-float"
```

MuTap's run 48452292495, on 2026-12-10, with the scripts at `c0f447c`, on `ubuntu-24.04` (image
20261129.29.1, four processors of an AMD EPYC 7763), printed: the battery 445 tests, 28 of them
skipped, in 3,818 s, none over 300 s; the selection 136 tests in 2,764 s, its longest 434 s. The
design's 11.5 gives the rest and what it means.

## `feeds/`

The design's 12.6: the rules for the novelty discount and the narrowband guard over several
references. `rules.cpp` runs a Kalman canceller of two references and one microphone (the echo
preset in `float` at 16 kHz, a hop of 128 frames and eight partitions) open loop for 30 s on five far
ends: one talker's speech, held note or white noise through two far-room paths of 96 taps, the
talker moving at 15 s; and a held note and speech on the two references, in either order. Each runs
with neither statistic, the discount alone, the guard alone and both (`stats 0` to `3`), and prints
each echo path's misalignment and the suppression each half second. `rules.patch` adds the two other
rules to a copy of `canceller.h`: `CATENAE_EXPLORE_REF0`, reference 0's discount and guard for every
reference; and `CATENAE_EXPLORE_PERREF`, a guard of each reference's own, which holds its
reference's partitions by setting their discount to 0 and so acts only where the discount runs (its
`stats 2` is `stats 0`). `run.sh` builds `rules.cpp` against the library and against the patched
copy under each.

```sh
docs/sketches/cancellers/feeds/run.sh [build-dir] [work-dir]
```

On 2026-12-12, on x86-64 Linux with GCC 13.3.0 and a Release tree of this checkout, it took 2 min
49 s and printed, of what the choice turned on:

- The guard over two far ends (`stats 3`, the note on reference 0 and then on 1): speech's path at
  -13.1 and -13.4 dB under the library's rules, and the suppression over the last 15 s 35 to 36 and
  30 to 31 dB; under reference 0's, -13.4 and -32.7, the order deciding; under each reference's own,
  -20.1 and -21.9, the note's path at +5.3 with the note on reference 0, and the suppression 17 to 22
  dB, and 35 falling to 22.
- The moving talker's note (`stats 3`): the library's suppression 15 dB in the half second after the
  move and 40 from the next; reference 0's, 4 and then 3 for the 15 s left.
- The discount alone (`stats 1`): speech's path at -30.2 and -30.8 dB under the library's rule and
  -29.3 and -32.7 under reference 0's.
- A stereo far end, under every rule: the paths at -4.0 and -6.4 dB on speech and -3.2 and -5.1 on
  white noise.

They are CAT-CANCELLER-051 to 055, to which `tests/test_canceller_references.cpp` holds the library;
the design's 12.6 says what was chosen and why.

## `joint/`

The coupled update across references (`docs/design/joint_update.md`), the design's U and O7: each
microphone's Kalman covariance coupled between its references in each partition and bin.
`joint.patch` adds it to a copy of `canceller.h` under `CATENAE_EXPLORE_JOINT`, a covariance for
each pair of references in the state and an update that predicts, uses and downdates it (the
submatrix-diagonal form of Malik and Enzner as Zhu, Yang, Li and Shang write it, in MuTap's
convention), with these switches:

- `CATENAE_EXPLORE_JOINT_CLAMP`, each covariance held to the product of its two variances after its
  downdate, and `CATENAE_EXPLORE_JOINT_FLOOR`, the innovation's power held to its floor, formed again
  as `src/canceller.cpp`'s `innovation_floor` forms it: the design's two holds (its 3.5);
- `CATENAE_EXPLORE_JOINT_DISCOUNT_MEAN`, the discounts' mean weighted by the references' powers in
  place of the least (its section 4);
- `CATENAE_EXPLORE_JOINT_FULL_PROCESS`, the process noise coupled too (its 3.4);
- `CATENAE_EXPLORE_JOINT_UNCOUPLED`, no covariance, the diagonal form in the patch's order of
  arithmetic, downdated by the least discount, by the mean or, with
  `CATENAE_EXPLORE_JOINT_DISCOUNT_OWN`, by each reference's own (the controls of its 5.3);
- `CATENAE_EXPLORE_JOINT_CHECKS`, which counts, inside the update and before the holds, the
  covariances past the product of their variances, not a number, or beside a variance below 0, and
  the innovations' powers below their floor; the counted images leave it out.

For the NLMS core (the design's section 7) it adds at two references a cross-power between them in
the state and an update normalized by it: under `CATENAE_EXPLORE_NLMS_COUPLED` each bin's 2 by 2
cross-power matrix, with the core's regularization on its diagonal, inverted (Buchner, Benesty and
Kellermann's multichannel FDAF as Buchner and Spors review it), and under `CATENAE_EXPLORE_NLMS_OWN`
each reference's own power; either smoothed as the core's power is or, under
`CATENAE_EXPLORE_NLMS_SMOOTHED`, over three filter lengths with a third of the step, and under
`CATENAE_EXPLORE_NLMS_FLOORED` as well the smoothed matrix, three times over, with this hop's added at
the whole step. `arm.h` names each arm from its switches. Four drivers run over it, the first two
over the Kalman core or, under `CATENAE_EXPLORE_CORE_NLMS`, the NLMS core:

- `loop.cpp`, the design's 7.7 as `tests/test_feedback_feeds.cpp` runs it: the core's feedback
  preset behind the speech cascade at 48 kHz, hop 64 and 16 partitions, both of MuTap's rooms, the
  three materials, one feed against two alike at +2 Hz and two apart at +2 and -2 Hz, five seed sets;
- `stereo.cpp`, open loop in `float` at 16 kHz, hop 128 and eight partitions, as
  `tests/test_canceller_references.cpp` runs it, on the Kalman core's echo preset or the NLMS core's
  defaults: one talker through two far-room paths, moving at 15 s, as it is and through Benesty,
  Morgan and Sondhi's half-wave nonlinearity at a factor of 0.1 to 0.5; the two far ends of their
  own; and each preset's state and workspace in bytes (the scenes of the Kalman core's statistics
  are its alone);
- `alike.cpp`, the Kalman core open loop with two alike references, both the one source and the
  microphone that source through two paths summed, six seed sets: the feedback preset with paths of
  64 taps and of 1,024, and the echo preset with paths of 128, in `float` and `double`, each with no
  near-end noise and with noise at 1e-4 (the design's 3.5; the audit's finding 9);
- `count_main.cpp`, the cost: a canceller of one or two references in `float` at each preset, 400
  hops counted under QEMU between `tools/probe/call_marker.h`'s markers, built by `CMakeLists.txt`,
  for each core and for each core's coupled form at two references, the Kalman form with its two
  holds.

`run.sh` builds the first three against the library (the arms `diagonal` and `nlms`) and against the
patched copy (over the Kalman core `coupled`, the design's update with its holds, `coupled-mean`,
`bare`, `clamp`, `floor`, `full`, `uncoupled`, `uncoupled-least` and `uncoupled-mean`; over the
NLMS core `nlms-own`, `nlms-coupled`, `nlms-own-s`, `nlms-coupled-s` and `nlms-coupled-f`; its
opening comment says what each is), and `table.py` prints, from what they print and from the counts,
every number the design's tables lay out:

```sh
W=$(mktemp -d)
docs/sketches/cancellers/joint/run.sh build $W "diagonal coupled" loop > $W/loop.txt              # 9 min 27 s
docs/sketches/cancellers/joint/run.sh build $W full loop > $W/loop_full.txt                      # 4 min 41 s
docs/sketches/cancellers/joint/run.sh build $W \
    "diagonal coupled coupled-mean bare full uncoupled uncoupled-least uncoupled-mean" stereo > $W/stereo.txt  # 5 min 5 s
docs/sketches/cancellers/joint/run.sh build $W "diagonal bare clamp floor coupled" alike > $W/alike.txt       # 5 min 47 s
python3 docs/sketches/cancellers/joint/table.py $W/loop.txt $W/loop_full.txt $W/stereo.txt $W/alike.txt

docs/sketches/cancellers/joint/run.sh build $W "nlms nlms-own nlms-coupled" loop > $W/loop_nlms.txt  # 17 min 57 s
docs/sketches/cancellers/joint/run.sh build $W "nlms-own-s nlms-coupled-s" loop > $W/loop_nlms_s.txt # 13 min 11 s
docs/sketches/cancellers/joint/run.sh build $W "nlms-coupled-f" loop > $W/loop_nlms_f.txt              # 5 min 48 s
docs/sketches/cancellers/joint/run.sh build $W "nlms nlms-own nlms-coupled nlms-own-s nlms-coupled-s nlms-coupled-f" \
    stereo > $W/stereo_nlms.txt                                                                         # 2 min 45 s
python3 docs/sketches/cancellers/joint/table.py $W/loop_nlms.txt $W/loop_nlms_s.txt $W/loop_nlms_f.txt \
    $W/stereo_nlms.txt

gcc -shared -fPIC $(pkg-config --cflags glib-2.0) -I/tmp -o /tmp/libinsncount.so tools/qemu_insn_plugin/insn_count.c
cmake -S docs/sketches/cancellers/joint -B build-joint-m55 -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m55-mps3.cmake -DJOINT_PATCHED_INCLUDE=$W/patched/include
cmake --build build-joint-m55 -j 4
python3 scripts/icount.py --key m55 --build-dir build-joint-m55 --plugin /tmp/libinsncount.so \
        --prefix catenae_joint_ --report-only --record docs/sketches/cancellers/joint/counts_m55.json
python3 docs/sketches/cancellers/joint/table.py docs/sketches/cancellers/joint/audit/counts_*_as_audited.json \
    docs/sketches/cancellers/joint/counts_*.json

docs/sketches/cancellers/joint/run.sh build $W "diagonal coupled" audit/lead_reading                  # 54 s
```

`build` is a Release tree of this checkout with its tests built (`run.sh` links the feedback image's
handler objects, and compiles each driver as the claims images do, `CATENAE_TEST_CLAIMS=1`); the M4F's
tree takes `cmake/arm-cortex-m4-mps2.cmake` and `-DCATENAE_M4_FPU=ON`; and the plugin is the
ratchet's, built as `bench.yml`'s step "Build the counting plugin" builds it, over QEMU's
`qemu-plugin.h` in `/tmp`. On 2026-12-16, on x86-64 Linux with GCC 13.3.0, and for the counts
arm-none-eabi-gcc 13.2.1 and QEMU 8.2.2, each command took the time beside it on four threads, and the
counts 41 s on the M55 and 27 s on the M4F, after builds of 24 and 25 s; every image printed the
audited records again to the last digit, checksums and counts, but for the coupled Kalman form's
counts, which now pay for its holds. The NLMS core's loops were not run again after the audit: the
patch did not change its arms. `counts_m55.json` and `counts_m4f.json` are what `icount.py` recorded,
and `audit/counts_m55_as_audited.json` and `audit/counts_m4f_as_audited.json` what it recorded of the
sketch as audited, whose coupled form had no holds: `table.py` reads them beside the others and prints
what the holds cost; their checksums are each key's own, the diagonal form's differing between the
keys as the coupled form's do, since the designs are made by `from_spec()` and not given as tables.
What they printed, and what was chosen of it, is the design's section 6.

`audit/` holds the audit's lead's checks (`docs/audits/2026-12-16-joint-update-design.md`), over the
sketch as it was audited, which `audit/joint_as_audited.patch` keeps: `audit/run.sh` applies that
patch, whose arms are named `joint` where the revised patch's are `coupled`. The check of the readings
runs over the revised patch too, by the last command above, and labels its coupled arm `joint`; it
prints what it printed as audited, since the holds do not act there.

## `pitch/`

The design's 12.8, the pitch search by transform (its 10.1): what the change does to the loop.
`paired.py` pairs two runs of the feedback claims image on one host, its five seed sets the same
in each, as MuTap's audit asks a change to the loop to be compared: every stable gain it prints,
seed by seed, then the guard's A' on a held note and D's largest before a swap.

```sh
cmake -S . -B build-claims -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_CLAIMS=ON
cmake --build build-claims -j 4 --target catenae_tests_feedback_claims
for i in 0 1 2 3; do
  GTEST_TOTAL_SHARDS=4 GTEST_SHARD_INDEX=$i build-claims/tests/catenae_tests_feedback_claims > after.$i.txt &
done; wait; cat after.?.txt > after.txt
python3 docs/sketches/cancellers/pitch/paired.py before.txt after.txt
```

`before.txt` is the same run at the change's parent, `afd4027`. On 2026-12-16, on x86-64 Linux with
GCC 13.3.0, the run took 22 min 35 s on four threads before the change (82 min 38 s of processor
time) and 9 min 56 s after it (35 min 37 s), and the script printed what the design's 12.8 quotes.

## `subband/`

The design's 10.2, recorded in its 12.8: a subband canceller over catenae's `stft` and `istft`,
measured against the library's chain. Each hop of 256 frames at 16 kHz the reference and the
microphone pass one `stft<double, N, 256, 2>`, N of 512, 1,024 or 2,048 (`sub512` to `sub2048`); in
each bin alone a canceller of ceil((1024 + N - 1) / 256) taps, Avargel and Cohen's band-to-band filter
with no crossband filter, updated by the library's Kalman rule in its diagonal form at the echo
preset's numbers for this hop, and the residual suppressor's rule on the same frames, each bin's gain
applied before the inverse. The library's chain is `canceller<double, 1, 1, 256, 4>` into
`residual_suppressor<double, 1, 1, 256, 8>` at their echo presets (`library`), and the same with the
canceller's rescues off (`norescue`). The sketch has no comfort noise, receive guard, latch or rescue.
It prints each processor's latency; single talk on the bare canceller over MuTap's cabin and studio at
16 kHz (their first 1,024 taps, G.168's path), on white noise and on P.501's shaped composite source
at -16 dBm0, the suppression at 2 to 5 s and 25 to 30 s and the misalignment frozen after 30 s; the
chain converged on the composite source and then 8 s of P.501's AM-FM pair as
`tests/test_itu_doubletalk.cpp` runs it, the send's attenuation with the near end at -1.7 dBPa, the
echo loss with it at -25.7 and the canceller's suppression in each; the canceller under the
double-talk composite source of another seed at -1.7 dBPa; and, under callgrind, each processor's
instructions a hop.

```sh
docs/sketches/cancellers/subband/run.sh build [work-dir]
```

`build` is a Release tree of this checkout. On 2026-12-16, on x86-64 Linux with GCC 13.3.0 and
valgrind 3.22, it printed what the design's 12.8 quotes.

## `pauses/`

The design's 12.9: a talker who pauses, in the closed loop of the feedback example's geometry (one
microphone at 48 kHz in hops of 64 frames, a room of 1,100 frames through the battery's loudspeaker
band), under each core's feedback preset, MuTap's `pem_afc_preset`, and with its protection against
a jump in the near end on: the Kalman core's transient floor at 4, the NLMS core's IPC step scaling
and transient gate at 4. A white talker at -26 dBFS RMS in syllables of 250 ms and gaps of 150 ms,
or without the gaps, over the microphone's noise at -70 dBFS RMS or none, the loop 20 dB under the
room's limit from reset for 8 s, or 6 dB under it and then 6 dB over it; each line is the feed's
power over its last 3 s against the talker's times the gain, near 0 dB where the loop holds.

```sh
docs/sketches/cancellers/pauses/run.sh [build-dir]
```

`build-dir` is a Release tree of this checkout (`build` by default). On 2026-12-17, on x86-64 Linux
with GCC 13.3.0, it printed what the design's 12.9 quotes over three rooms and two gains.

## `rescue/`

The design's 12.9: the guide's echo example, its canceller alone traced hop by hop, then again with
the shadow rescue held off (its hold past the call). `patch.py` writes the two copies of
`examples/echo.cpp` into a directory of the script's own; each prints, at every 16th hop and around
the latch and the lift, the last hop's explained ratio, the latch, the two rescues' counts, the lifts
and the main filter's smoothed residual power over the shadow's, and then the example's own lines,
whose residual below the echo over 2 to 4 s is the canceller alone's.

```sh
docs/sketches/cancellers/rescue/run.sh [build-dir]
```

On 2026-12-17, on x86-64 Linux with GCC 13.3.0, catenae at `4db2712`, it printed the latch at hop
45 (0.72 s, the explained ratio 21.43), the main residual 53.81 times the shadow's at 1.02 s, the
shadow rescue's lift at hop 77 (1.23 s) with the drop rescue's count at 0 while the far end talks alone, the main filter
under the shadow from 1.54 s either way, and the residual 36.7 dB below the echo with the lift and
38.1 without it.
