<!-- Copyright 2026 Timothy Place -->

# The control sketch

Throwaway evidence for `docs/design/control.md`, as `docs/sketches/config-state/` is for the
plan: nothing here is library code, nothing builds on it, and nothing is copied from it unread.
Each number the design document quotes is printed by one of the commands below.

| File | What it is |
|---|---|
| `svf_model.py` | The state-variable filter's numpy model, which was `docs/sketches/svf/model.py`: its `double` code is now the cells of `design/svf.md`, and it stays here for the two models below, which import it. `python3 docs/sketches/control/svf_model.py SECTION`, the sections `responses words tails stall latency ramp float fixed`. |
| `model.py` | A numpy model over `svf_model.py`: the units' steps, the octave conversion, `g` from a frequency three ways, the filter's states while `g` moves every frame, `make()`'s count over a range, a search for a range the count accepts and should not, when the reciprocal takes its Newton steps, a shelf's range and a ramp's clamp. `python3 docs/sketches/control/model.py SECTION`, the sections `check units octaves tangent double states range promise newton shelf ramp tables`. It needs mpmath for `octaves`, `double` and `tables`; `tables` alone writes a file; `range` and `promise` each run four processes, for about 25 and 19 minutes, `states` takes four, and the rest together under one. |
| `control_tables.h` | The fit's coefficients and the octave stage's `double` quotient, written by `model.py tables`. |
| `control_sketch.h` | A skeleton in C++ over the library's kernel (`catenae/detail/svf_kernel.h`) and its log domain: `g` by `tan` and by the fit in `float` and `double`, the fit and the octave conversion in integers, and `controlled<S, Ch, Sections>`, a state-variable filter whose `g` a control sets every frame. |
| `host_check.cpp` | The skeleton against the model's words and against the library's own filter, on the host. |
| `exhaust.cpp` | The fit and the octave conversion over every word or every `float` of their ranges, and over samples of doubles, on four threads: `build-control/exhaust SECTION`, the sections `fit_float fit_degrees fit_double fit_fixed fit_words one_point octaves_fixed octaves_float octaves_double`, or all nine with no argument in about three minutes. |
| `limit.cpp` | A control that does not move against the library's designed stage, in q31, q15 and `float`, each difference against the output's peak and against the input's, and by response; a control that goes away and comes back; and two Newton steps from a neighbouring divisor against the quotient. |
| `report_range.cpp` | What a controlled design would report over its range (the tails, the residue, the latency's deviation) against 4,001 corners of the range, a design resting at either end: 3,336 rows of `float` designs by the library's own `make()`, cascades and shelves among them, the shelves with the extra point as it was audited and as S65 has it. |
| `promise_witness.cpp` | The range the model's `promise` found, through the library: `make()` in q15 at the count's points and at 20,001 corners inside, and the kernel held at a corner `make()` refuses, on that corner's worst input. Its arguments are a morph's resonance and position and the range's two ends, the model's witness by default. |
| `control_main.cpp` | The workloads that are counted, one image a scenario, built as the ratchet's are. Kinds 3, 4, 15 and 16, the fit against `tan`, hold their step in `catenae_host_counted()` and declare their 200 brackets, so that `bench.yml` counts them on its six keys, the host's by callgrind, in a run on demand whose input `control_sketch` is set (the design's S71). |
| `count.py` | Counts them under QEMU with the ratchet's plugin, between the call markers. It runs four emulators at once. |
| `counts_<key>.json` | What `count.py` wrote on each key, of the skeleton as revised: 53 scenarios, eight of them added after the second audit (one long ramp of the library's stage at 1, 2 and 8 channels, and its steady filter with `run` called bare), the other 45 counting what they counted at `2f10df8`. The counts the first audit read are these files at `b30334f`. |
| `table.py` | Prints those records as the document's tables. |
| `audit_checks.py`, `audit/` | The lead's checks for the audit of the design (`docs/audits/2026-12-09-control-design.md`), whose record quotes their output: one-file programs against the library and against the sketch as it was audited. `python3 docs/sketches/control/audit_checks.py SECTION`, the sections `lookup holders entry facts held shelf table margin states forms range latency shelf_ramp`; `forms` counts on the M4F and wants `CATENAE_INSN_PLUGIN` set to the plugin. |
| `audit2_checks.py`, `audit2/` | The lead's checks for the second audit (`docs/audits/2026-12-09-control-design-second.md`), over the design and this sketch at `2f10df8`, whose record quotes their output: `reports`, `shelf`, `moving`, `group`, `nan`, `nocost` and `damping`. `python3 docs/sketches/control/audit2_checks.py` runs them all in about three minutes. They run over `model.py` as it is now, whose functions they call were left as they were, so they still print what the record quotes. Four files of `audit2/` are the contract reviewer's and not the lead's, kept as they were run: `prototype.patch` (3.1 to 3.8 and 8.3 written into a copy of the library's headers, applied to a temporary copy by `group` and `nocost`), `prototype_stages.h`, `nocost.cpp` and `group_rule.cpp`. |
| `model_as_audited.py`, `control_sketch_as_audited.h`, `control_main_as_audited.cpp` | The model, the skeleton and the workloads as they were audited (`b30334f`), which the audit's checks run over, so that they still print what the record quotes. |

The design was revised after its audit, and the sketch with it
(`docs/audits/2026-12-09-control-design-response.md`): the fit's quotient is rounded, a frame
keeps the frame before's `a1` where the divisor did not move, the octave conversion has its
ends in `float` and `double`, the port and the extra channel do the same work, and the model's
`range`, `states` and `newton` search what the audit found they stepped over.

It was revised again after the second audit
(`docs/audits/2026-12-09-control-design-second-response.md`). The model counts a design where
its row's `g` is at a fraction of the rate, has shelves among its designs, and has `promise`,
the search S69 asked for; its `ramp` has a design set while a ramp runs and two ranges that do
not meet; its `states` has eight more ranges; its `tables` writes every degree `exhaust` reads
and checks numpy's interpolation against mpmath's. `report_range` rests at either end and takes
the extra point where the row's `g` is 1. `limit` gives each difference against the input.
`exhaust` has the fit by degree and the ranges of one point. And the counts have a ramp that is
like a control, and two images of one filter. `promise` tests the margin of 1/32; the design's
margin is 1/16 since, chosen on what it found (the design's S75), and the section is left as it
ran.


## The commands

```sh
python3 docs/sketches/control/model.py units      # or any other section; all of them with no argument

cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j 4
build-control/host_check
build-control/exhaust fit_float                   # or any other section; all nine with no argument
build-control/limit
build-control/report_range

build-control/promise_witness

# The plugin, as bench.yml builds it. It needs QEMU v8.2.2's qemu-plugin.h in /tmp first: that workflow's
# QEMU_PLUGIN_HEADER_URL and its digest, fetched and checked as its step "curl -sfLo /tmp/qemu-plugin.h" does.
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
workloads are. `count.py` runs each emulator in `/tmp/catenae-icount-control`, which it makes,
and on Hexagon writes there.


## Where it was run

On 2026-12-08, and twice on 2026-12-09, after each revision, in one container:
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
- **Of the ramp's two workloads, the long one is like a control.** `svf_ramp` is the ratchet's
  own scenario, a new design before every call, so a ramp starts in every call of 64 frames.
  `svf_ramp_long` is one design with a ramp of 16,384 frames, set once, so no counted frame
  starts a ramp.
- **Two images of one filter differ.** `svf_bare` is the library's steady filter with `run`
  called bare, where `svf_steady` goes through a chain. One checksum, and in q31 up to 29.9
  instructions a frame apart on the M4F (`table.py`, 9).
- **The extra-channel form's count includes interleaving the control with the audio**, which is
  what a host does to use it (`trial/README.md`, T2).
