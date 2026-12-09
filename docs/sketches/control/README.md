<!-- Copyright 2026 Timothy Place -->

# The control sketch

Throwaway evidence for `docs/design/control.md`, as `docs/sketches/config-state/` is for the
plan: nothing here is library code, nothing builds on it, and nothing is copied from it unread.
Each number the design document quotes is printed by one of the commands below.

| File | What it is |
|---|---|
| `model.py` | A numpy model over `docs/sketches/svf/model.py`: the units' steps, the octave conversion, `g` from a frequency three ways, the filter's states while `g` moves every frame, `make()`'s count over a range, when the reciprocal takes its Newton steps, a shelf's range and a ramp's clamp. `python3 docs/sketches/control/model.py SECTION`, the sections `check units octaves tangent double states range newton shelf ramp tables`. It needs mpmath for `double` and `tables`; `tables` alone writes a file; `range` runs four processes for about nineteen minutes, and the rest together take three. |
| `control_tables.h` | The fit's coefficients and the octave stage's `double` quotient, written by `model.py tables`. |
| `control_sketch.h` | A skeleton in C++ over the library's kernel (`catenae/detail/svf_kernel.h`) and its log domain: `g` by `tan` and by the fit in `float` and `double`, the fit and the octave conversion in integers, and `controlled<S, Ch, Sections>`, a state-variable filter whose `g` a control sets every frame. |
| `host_check.cpp` | The skeleton against the model's words and against the library's own filter, on the host. |
| `exhaust.cpp` | The fit and the octave conversion over every word or every `float` of their ranges, and over 40 million doubles, on four threads: `build-control/exhaust SECTION`, the sections `fit_float fit_double fit_fixed fit_words octaves_fixed octaves_float octaves_double`, or all seven with no argument in about two minutes. |
| `limit.cpp` | A control that does not move against the library's designed stage, in q31, q15 and `float`; a control that goes away and comes back; and two Newton steps from a neighbouring divisor against the quotient. |
| `report_range.cpp` | What a controlled design would report over its range (the tails, the residue, the latency's deviation) against 4,001 corners of the range, for 35 `float` designs, by the library's own `make()`. |
| `control_main.cpp` | The workloads that are counted, one image a scenario, built as the ratchet's are. |
| `count.py` | Counts them under QEMU with the ratchet's plugin, between the call markers. It runs four emulators at once. |
| `counts_<key>.json` | What `count.py` wrote on each key, of the skeleton as revised. The counts the audit read are these files at `b30334f`. |
| `table.py` | Prints those records as the document's tables. |
| `audit_checks.py`, `audit/` | The lead's checks for the audit of the design (`docs/audits/2026-12-09-control-design.md`), whose record quotes their output: one-file programs against the library and against the sketch as it was audited. `python3 docs/sketches/control/audit_checks.py SECTION`, the sections `lookup holders entry facts held shelf table margin states forms range latency shelf_ramp`; `forms` counts on the M4F and wants `CATENAE_INSN_PLUGIN` set to the plugin. |
| `audit2_checks.py`, `audit2/` | The lead's checks for the second audit (`docs/audits/2026-12-09-control-design-second.md`), over the design and this sketch at `2f10df8`, whose record quotes their output: `reports`, `shelf`, `moving`, `group`, `nan`, `nocost` and `damping`. `python3 docs/sketches/control/audit2_checks.py` runs them all in about three minutes. Four files of `audit2/` are the contract reviewer's and not the lead's, kept as they were run: `prototype.patch` (3.1 to 3.8 and 8.3 written into a copy of the library's headers, applied to a temporary copy by `group` and `nocost`), `prototype_stages.h`, `nocost.cpp` and `group_rule.cpp`. |
| `model_as_audited.py`, `control_sketch_as_audited.h`, `control_main_as_audited.cpp` | The model, the skeleton and the workloads as they were audited (`b30334f`), which the audit's checks run over, so that they still print what the record quotes. |

The design was revised after its audit, and the sketch with it
(`docs/audits/2026-12-09-control-design-response.md`): the fit's quotient is rounded, a frame
keeps the frame before's `a1` where the divisor did not move, the octave conversion has its
ends in `float` and `double`, the port and the extra channel do the same work, and the model's
`range`, `states` and `newton` search what the audit found they stepped over.


## The commands

```sh
python3 docs/sketches/control/model.py units      # or any other section; all of them with no argument

cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j 4
build-control/host_check
build-control/exhaust fit_float                   # or any other section; all seven with no argument
build-control/limit
build-control/report_range

# The plugin, as bench.yml builds it (the header is QEMU v8.2.2's, the URL and digest in that workflow):
gcc -shared -fPIC $(pkg-config --cflags glib-2.0) -I/tmp -o /tmp/libinsncount.so tools/qemu_insn_plugin/insn_count.c

# One key (m4f here), then its counts:
cmake -S docs/sketches/control -B build-control-m4f -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake --build build-control-m4f -j 4
python3 docs/sketches/control/count.py m4f build-control-m4f /tmp/libinsncount.so docs/sketches/control/counts_m4f.json

python3 docs/sketches/control/table.py
```

The other keys take `-DCATENAE_M4_FPU=OFF` (`m4-softfp`), `cmake/arm-cortex-m33-mps2.cmake`
(`m33`), `cmake/arm-cortex-m55-mps3.cmake` (`m55`) and `cmake/hexagon-linux-musl.cmake`
(`hexagon`, with `HEXAGON_TOOLCHAIN_ROOT` set as `scripts/fetch_hexagon_toolchain.sh` leaves it
and a `qemu-hexagon` built with plugins on `PATH`). Every build is `Release`, as the ratchet's
workloads are.


## Where it was run

On 2026-12-08, and again on 2026-12-09 after the revision, in one container:
`arm-none-eabi-gcc` 13.2.1 and `qemu-system-arm` 8.2.2 from Ubuntu 24.04, CodeLinaro's clang
22.1.8 for Hexagon and a `qemu-hexagon` 8.2.2 built from QEMU's source with plugins, numpy 2.5.3
and mpmath 1.3.0 under Python 3.13, the host's programs by GCC 13 on x86-64. The counts are
instructions (packets on Hexagon) between `tools/probe/call_marker.h`'s markers, the mean over
200 calls of 64 frames.


## What to know when reading the counts

- **They are this sketch's, not the ratchet's.** No baseline is made from them. The library's
  stage will be measured by CI when it is written, and its numbers copied from that run.
- **The float checksums differ between the M4 without an FPU and the cores with one.** A
  workload is built without the library's contraction flag, as the ratchet's are, so a core with
  an FPU fuses a multiply and an add where the soft-float M4 does not. The fixed-point checksums
  are the same on all five keys.
- **The M4 without an FPU runs `float` in software**, so its float rows count the soft-float
  library and say little about the method.
- **`octaves_libm_f32` is the C library's `exp2f`**, which this newlib builds on `powf` for the
  M4F and the M33 (`arm-none-eabi-objdump -d` shows `exp2f` calling `powf`), and which costs a
  seventh of that on the M55.
- **The controlled filter's steady comparison is not like for like at eight channels.** The
  library's steady filter runs a channel at a time, its coefficients in registers; a filter whose
  coefficients move runs a frame at a time over the channels, as the library's ramp does. The
  ramp is the like-for-like comparison, and `table.py` prints both.
- **The extra-channel form's count includes interleaving the control with the audio**, which is
  what a host does to use it (`trial/README.md`, T2).
