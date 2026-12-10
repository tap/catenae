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
