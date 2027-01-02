# The harness

What catenae's cost is, measured and gated (PLAN.md sections 8 and 10). Every number here
comes from a CI run named below and is reproduced by the command beside it.

The harness is built at the shipping check level, `boundary`, and at no other: most of its
images link no check handler, since at `boundary` no check is left in them, and at `audit`
every one would want a handler and would count what no baseline records. A configure with
`-DCATENAE_BUILD_BENCH=ON -DCATENAE_CHECKS=audit` stops with a message that says so.

## The instruction-count ratchet

Wall clock on a shared runner is noise; executed instructions under QEMU's counting plugin
(`tools/qemu_insn_plugin/`) and under callgrind are exact, so the gate can be hard.

| Key | Target | Counted by |
|---|---|---|
| `m4-softfp` | Cortex-M4, no FPU (`mps2-an386`) | `qemu-system-arm` and the plugin |
| `m4f` | Cortex-M4F, single-precision FPU (`mps2-an386`) | the same |
| `m33` | Cortex-M33, single-precision FPU (`mps2-an505`) | the same |
| `m55` | Cortex-M55, Helium (`mps3-an547`) | the same |
| `hexagon` | Hexagon v68 + HVX-128, CodeLinaro clang 22 | `qemu-hexagon` built with plugins (it counts packets) |
| `host` | x86-64, GCC 13 | callgrind, only inside `catenae_host_counted()`, glibc's dispatch pinned |

Since 2026-12-07 the `hexagon` key is compiled by CodeLinaro clang 22.1.8, and every `hexagon`
count and figure in this file is Bench run [47820068078](https://github.com/tap/catenae/actions/runs/47820068078)'s, whichever run a
section names for the other keys, but the fixed-point state-variable filter's and `svf_ramp_2`,
which are Bench run [47861319082](https://github.com/tap/catenae/actions/runs/47861319082)'s, the
generators' five workloads and the probe set `generators`, which are Bench run
[47980779055](https://github.com/tap/catenae/actions/runs/47980779055)'s, and the probe sets
`designers`, `designers_fixed` and `gain_fixed` and the codec path's two workloads, which are Bench run
[50377860390](https://github.com/tap/catenae/actions/runs/50377860390)'s; the layout benchmark's tables keep clang 19.1.5's, and
say what 22.1.8 moves.

A scenario is one binary, `catenae_icount_<scenario>` (`bench/icount/`). Its count is the
whole run under QEMU, start-up included; a `callmax_` scenario's count is its worst single
call, between `tools/probe/call_marker.h`'s markers (QEMU keys only). The rules
(`.github/workflows/bench.yml`):

- The C++17 counts are gated two-sided at ±3 % against `baselines.json`: a regression fails,
  and so does an improvement, which must be re-recorded so the gate stays tight.
- The C++20 and C++23 counts must equal the C++17 counts exactly, checksums included (D2).
- A scenario with no baseline fails, and so does a baseline with no binary.
- A number is never typed in. Each run uploads what it measured (`measured-<key>`); a change
  that moves a count re-records it from that run in the same change, with the reason.

```sh
# A QEMU key (the plugin is built as the workflow builds it):
cmake -S . -B build-17 -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-17
scripts/icount.py --key m33 --build-dir build-17 --plugin /tmp/libinsncount.so
# The host key:
scripts/icount.py --key host --build-dir build-host
```

## The size probes and their ceilings

A probe set is two images of one workload (`bench/probe/`), built MinSizeRel as the QEMU
test legs build: `catenae_probe_<set>`, linked with a map, and `catenae_stack_<set>`, which
paints the stack below each call and reads how deep it went. Each call an application makes
is rooted at a noinline `catenae_probe::probe_<call>`. The sets and their calls are
`workshop.toml`'s `[ceilings.probes]`, which `scripts/ceilings.py` reads; a second tree's are its own
`workshop.toml`'s (`ceilings.py measure --root DIR`). The sets:

| Set | What it is | Calls |
|---|---|---|
| `version` | `catenae::version()`, the first compiled unit | `version` |
| `strip` | The example chain, `examples/strip.h`: its memory, start-up and stack are C1's pinned numbers | `reset`, `process` |
| `strip_object` | The same strip as a desktop program writes it, one object with its delay line on the heap: the guide's "Where memory lives" measures it against `strip` | `process` |
| `c1` | Every C1 stage once, in one float path: the link-stage gate's first probe image | `reset`, `process` |
| `c2` | Every C2 stage in one path, 24-bit packed stereo in and out with `sanitize`, `mix` and `dither` in float between: the compiled wire loops (`src/wire.cpp`) and the gate's image for the family | `reset`, `process` |
| `fft` | A float transform of 512 both ways from the constant tables, and a plan of 512 made at run time (`include/catenae/fft.h`): the FFT family's image for the link-stage gate | `forward`, `inverse`, `make` |
| `fft_set` | A float transform of 960 = 2^6 x 15 both ways from the constant tables (`include/catenae/fft.h`, `src/fft_mixed.h`): the radix-15 pass, the transpose and the split-radix kernel they run on, and not the power of two's transform, which no constant plan of 960 reaches | `forward`, `inverse` |
| `fft_fir` | The long filter of `examples/long_filter.h`: the 255-tap low-pass by `fft_fir` in blocks of 256, in `steady<>`, stereo, from its spectrum in ROM; the FFT FIR's image for the link-stage gate | `reset`, `process` (the deepest of four callbacks of 64 stereo frames, the fourth completing a block) |
| `meters` | The stereo bus's meters, `examples/meters.h`: peak and RMS over 100 ms every 10 ms, the EBU's peak programme meter from its table in ROM, and the cross-correlation of the two channels at up to 16 frames either way, four taps in one chain; the analyzers' image for the link-stage gate | `reset`, `process` (one callback of 64 stereo frames) |
| `loudness` | The programme meters, `examples/loudness.h`: loudness, its K-weighting BS.1770-4's 48 kHz table in ROM, a result every 20 ms, and true peak over the last second, two taps in one chain; loudness's and true peak's image for the link-stage gate | `reset`, `process` (one callback of 64 stereo frames) |
| `denoise` | PLAN.md 9.5's region, `examples/spectral_gate.h`: an STFT of 512 every 128 with the periodic Hann window, the spectral gate and the inverse, mono, inside `steady`; the transform domain's image for the link-stage gate | `reset`, `process` (the larger of two callbacks of 64 frames, the second of which completes a hop) |
| `overdrive` | PLAN.md 9.4's chain, `examples/overdrive.h`: a tanh soft clip at four times the rate between `up2` and `down2`, two voices of state and one workspace they share; the rate family's image for the link-stage gate | `reset` (both voices), `process` (one callback of 64 stereo frames) |
| `async` | The asynchronous converter, `include/catenae/async.h`: a stereo float converter on the balanced bank from its table in ROM, a target of 200 frames and pushes of 64, its servo compiled in float (`src/async_servo.cpp`); the converter's image for the link-stage gate | `push`, `pull` (64 frames each) |
| `rational` | rational's three rate changes from 48 kHz, `examples/rate_within_a_family.h`: up by 2, 2/3 in one stage and up by 4 as a chain, stereo, in float, at economy, their designs' tables in ROM; the FIR converters' image for the link-stage gate | `reset` (all three), `up2` (64 frames in), `two_thirds` (96 frames in), `up_by4` (64 frames in) |
| `iir` | The monitor path of `examples/rate_within_a_family.h`: the recursive half-band down, nonlinear in phase, and its guard band filter, stereo, in float, at economy, their coefficients constants; the recursive converters' image for the link-stage gate | `reset`, `process` (128 frames in at 96 kHz) |
| `iir_thirdband` | The codec path of `examples/rate_within_a_family.h`: the recursive stage down by 3, nonlinear in phase, and its guard band filter, stereo, in float, at economy, their coefficients constants; the stage by 3's image for the link-stage gate, apart from `iir`'s so that probe's figures stay what they were | `reset`, `process` (192 frames in at 48 kHz) |
| `bridge` | bridge each way, `examples/between_44k1_and_48k.h`: 44.1 kHz to 48 kHz and back, stereo, in float, at economy, their tables in ROM; bridge's image for the link-stage gate | `reset` (both), `up` (147 frames into 160), `down` (160 frames into 147) |
| `crossover` | The crossover, `include/catenae/crossover.h`: a static one of three bands of order 4 from its table in ROM (`examples/three_bands_tables.h`) with the band sum behind it, and a moving one of the same shape whose design is made on the target, stereo, in float; the crossover's image for the link-stage gate | `reset` (both), `process` (the static one, 64 stereo frames), `make` (the designer, and the design set), `process_moving` (the ramp to it, 64 stereo frames) |
| `crossover_fixed` | The crossover in fixed point: the same two in Q4.27, the static one from the table's words (`three_bands_design_q4_27`) and the moving one's design made on the target by the float designer, stereo; its image for the link-stage gate | `reset` (both), `process` (the static one, 64 stereo frames), `make` (the designer, and the design set), `process_moving` (the ramp to it, 64 stereo frames) |
| `multiband` | The holder of bands, `include/catenae/multiband.h`: a static multiband of three stereo bands of order 4, its crossover the table in ROM (`examples/three_bands_tables.h`) and a gain in each band, in float; the holder's image for the link-stage gate | `reset`, `process` (64 stereo frames) |
| `filter_bank` | The filter bank, `include/catenae/filter_bank.h`: the 31 third-octave bands of three sections of its table in ROM (`examples/third_octaves_tables.h`), as a static bank, as one that ramps and as a real-time analyzer, the band meter (`include/catenae/band_meter.h`) in a `tap`, one channel, in float, with no designer in the image; the bank's and the meter's image for the link-stage gate | `reset` (the three), `process` (the static one, 64 frames), `process_moving` (a design taken from a table in RAM, set, and the ramp to it, 64 frames), `analyze` (the meter over 64 frames, a result at the last) |
| `response` | The reading of a design, `include/catenae/response.h` and `fft_fir_response.h`: one point of each kind of design, each a constant in ROM, in float; the reader's image for the link-stage gate | `biquad` (a section in float and one in q31, the response and the delay of each), `svf` (the same of a state-variable section), `controlled` (the guide's low-pass of `examples/lfo_sweep.h` at a control, both), `fir` (63 taps that do not mirror, both), `spectrum` (an FFT FIR's 65 bins, the response) |
| `svf_rows` | A caller's own sections of the state-variable filter, `include/catenae/svf_rows.h`: two bells in `float`, their design's latency, tails and residue worked out on the target, and a stereo stage that ramps to it; its image for the link-stage gate | `reset`, `make` (`from_rows()`, and the design set), `make_stated` (the same with the latency stated), `process` (64 stereo frames) |

`scripts/ceilings.py` reads, per key:

- the image's `.text`, `.rodata`, `.data` and `.bss`, apart (`size -A`);
- the same four for the compiled core (`core.*`, its archive members) and for the probe's own
  unit (`unit.*`, where the header templates it instantiates land), from the link map;
- the start-up functions catenae's own objects add (none, by D34), and the static worst-case
  stack of every start-up function in the image, the runtime's included;
- each call's static worst-case stack down its path, from GCC's `-fcallgraph-info` with the
  runtime's routines bounded from their disassembly, and the high-water it actually painted
  (Arm keys). GCC's frame on Arm leaves out the area a prologue reserves before its register
  save, where an argument split between r3 and the stack (a `span` by value) is spilled, so the
  bound adds that area back from the disassembly: without it the overdrive's `process` was
  bounded 16 bytes below what it painted;
- each call's code (`code.<call>`): the bytes of every function the call can reach by a direct
  call in the linked image, the root and the runtime's routines included (Arm keys);
- where the stack probe prints them, a chain's state and workspace as the target lays them out
  (`sizeof.state`, `sizeof.workspace`) and what the heap holds after start-up (`heap.used`),
  which no section of the image shows (Arm keys).

`strip_object`'s start-up has no static stack bound, since `operator new` calls the
new-handler through a pointer; `workshop.toml` says so for that set alone
(`[ceilings.unbounded_startup]`) and the script records no start-up stack for it. Any other probe whose start-up cannot be bounded fails.

Each figure has a ceiling, one-sided: the recorded figure plus 3 %, rounded up to 64 bytes for
sizes and 8 for stack (SampleRateTap's rule); a count of start-up functions, and any figure of
0, is its own ceiling. The table below is generated from `ceilings.json`
(`scripts/ceilings.py docs`; CI checks it is current).

```sh
cmake -S . -B build-size -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-size
scripts/ceilings.py measure --key m33 --build-dir build-size
```

<!-- ceilings:begin (scripts/ceilings.py docs; do not edit by hand) -->
Probe `version`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,020 / 1,088 | 1,020 / 1,088 | 1,020 / 1,088 | 1,020 / 1,088 | 292 / 320 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 88 / 128 | 88 / 128 | 88 / 128 | 88 / 128 | 11 / 64 |
| `image.text` | 7,384 / 7,616 | 7,448 / 7,680 | 7,296 / 7,552 | 7,300 / 7,552 | 7,092 / 7,360 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 4 / 64 | 4 / 64 | 4 / 64 | 4 / 64 | 4 / 64 |
| `unit.bss` | 4 / 64 | 4 / 64 | 4 / 64 | 4 / 64 | 4 / 64 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.text` | 26 / 64 | 26 / 64 | 26 / 64 | 26 / 64 | 36 / 64 |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.version.measured` | 8 / 16 | 8 / 16 | 8 / 16 | 8 / 16 |  |
| `stack.version.static` | 8 / 16 | 8 / 16 | 8 / 16 | 8 / 16 |  |
| `code.version` | 20 / 64 | 20 / 64 | 20 / 64 | 20 / 64 |  |

Probe `strip`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,820 / 1,920 | 1,820 / 1,920 | 1,820 / 1,920 | 1,820 / 1,920 | 1,092 / 1,152 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 100 / 128 | 100 / 128 | 100 / 128 | 100 / 128 | 23 / 64 |
| `image.text` | 9,496 / 9,792 | 8,024 / 8,320 | 7,924 / 8,192 | 7,996 / 8,256 | 8,300 / 8,576 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 804 / 832 | 804 / 832 | 804 / 832 | 804 / 832 | 804 / 832 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 12 / 64 | 12 / 64 | 12 / 64 | 12 / 64 | 12 / 64 |
| `unit.text` | 578 / 640 | 566 / 640 | 566 / 640 | 636 / 704 | 1,144 / 1,216 |
| `sizeof.state` | 288 / 320 | 288 / 320 | 288 / 320 | 288 / 320 |  |
| `sizeof.workspace` | 516 / 576 | 516 / 576 | 516 / 576 | 516 / 576 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 64 / 72 | 40 / 48 | 40 / 48 | 40 / 48 |  |
| `stack.process.static` | 88 / 96 | 40 / 48 | 40 / 48 | 40 / 48 |  |
| `stack.reset.measured` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `stack.reset.static` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `code.process` | 1,776 / 1,856 | 532 / 576 | 532 / 576 | 600 / 640 |  |
| `code.reset` | 218 / 256 | 218 / 256 | 218 / 256 | 218 / 256 |  |

Probe `strip_object`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,092 / 1,152 | 1,092 / 1,152 | 1,092 / 1,152 | 1,092 / 1,152 | 2,760 / 2,880 |
| `image.data` | 1,380 / 1,472 | 1,380 / 1,472 | 1,380 / 1,472 | 1,380 / 1,472 | 184 / 192 |
| `image.rodata` | 861 / 896 | 861 / 896 | 861 / 896 | 861 / 896 | 22,108 / 22,784 |
| `image.text` | 19,608 / 20,224 | 18,712 / 19,328 | 18,100 / 18,688 | 18,108 / 18,688 | 191,268 / 197,056 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 32 / 64 | 32 / 64 | 32 / 64 | 32 / 64 | 32 / 64 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.text` | 320 / 384 | 292 / 320 | 292 / 320 | 294 / 320 | 372 / 384 |
| `startup.functions` | 1 / 1 | 1 / 1 | 1 / 1 | 1 / 1 | 1 / 1 |
| `heap.used` | 1,360 / 1,408 | 1,360 / 1,408 | 1,360 / 1,408 | 1,360 / 1,408 |  |
| `stack.process.measured` | 52 / 56 | 16 / 24 | 16 / 24 | 16 / 24 |  |
| `stack.process.static` | 56 / 64 | 16 / 24 | 16 / 24 | 16 / 24 |  |
| `code.process` | 876 / 960 | 136 / 192 | 136 / 192 | 136 / 192 |  |

Probe `c1`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 5,576 / 5,760 | 5,576 / 5,760 | 5,576 / 5,760 | 5,576 / 5,760 | 4,844 / 4,992 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 124 / 128 | 124 / 128 | 124 / 128 | 124 / 128 | 47 / 64 |
| `image.text` | 10,584 / 10,944 | 9,048 / 9,344 | 8,912 / 9,216 | 9,072 / 9,408 | 10,604 / 10,944 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 4,560 / 4,736 | 4,560 / 4,736 | 4,560 / 4,736 | 4,560 / 4,736 | 4,560 / 4,736 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 36 / 64 | 36 / 64 | 36 / 64 | 36 / 64 | 36 / 64 |
| `unit.text` | 1,596 / 1,664 | 1,556 / 1,664 | 1,556 / 1,664 | 1,710 / 1,792 | 3,392 / 3,520 |
| `sizeof.state` | 696 / 768 | 696 / 768 | 696 / 768 | 696 / 768 |  |
| `sizeof.workspace` | 3,864 / 4,032 | 3,864 / 4,032 | 3,864 / 4,032 | 3,864 / 4,032 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 96 / 104 | 40 / 48 | 40 / 48 | 40 / 48 |  |
| `stack.process.static` | 96 / 104 | 40 / 48 | 40 / 48 | 40 / 48 |  |
| `stack.reset.measured` | 44 / 48 | 44 / 48 | 48 / 56 | 48 / 56 |  |
| `stack.reset.static` | 44 / 48 | 44 / 48 | 48 / 56 | 48 / 56 |  |
| `code.process` | 3,216 / 3,328 | 1,452 / 1,536 | 1,452 / 1,536 | 1,604 / 1,664 |  |
| `code.reset` | 324 / 384 | 324 / 384 | 324 / 384 | 324 / 384 |  |

Probe `c2`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 3,540 / 3,648 | 3,540 / 3,648 | 3,540 / 3,648 | 3,540 / 3,648 | 2,812 / 2,944 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 128 / 192 | 128 / 192 | 128 / 192 | 128 / 192 | 51 / 64 |
| `image.text` | 9,560 / 9,856 | 8,344 / 8,640 | 8,240 / 8,512 | 8,260 / 8,512 | 9,452 / 9,792 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 112 / 128 | 112 / 128 | 112 / 128 | 118 / 128 | 136 / 192 |
| `unit.bss` | 2,524 / 2,624 | 2,524 / 2,624 | 2,524 / 2,624 | 2,524 / 2,624 | 2,524 / 2,624 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 40 / 64 | 40 / 64 | 40 / 64 | 40 / 64 | 40 / 64 |
| `unit.text` | 790 / 832 | 774 / 832 | 770 / 832 | 778 / 832 | 1,804 / 1,920 |
| `sizeof.state` | 84 / 128 | 84 / 128 | 84 / 128 | 84 / 128 |  |
| `sizeof.workspace` | 2,440 / 2,560 | 2,440 / 2,560 | 2,440 / 2,560 | 2,440 / 2,560 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 80 / 88 | 32 / 40 | 32 / 40 | 32 / 40 |  |
| `stack.process.static` | 80 / 88 | 32 / 40 | 32 / 40 | 40 / 48 |  |
| `stack.reset.measured` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `stack.reset.static` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `code.process` | 2,258 / 2,368 | 828 / 896 | 824 / 896 | 834 / 896 |  |
| `code.reset` | 258 / 320 | 258 / 320 | 258 / 320 | 262 / 320 |  |

Probe `fft`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 5,012 / 5,184 | 5,012 / 5,184 | 5,012 / 5,184 | 5,012 / 5,184 | 4,284 / 4,416 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 2,156 / 2,240 | 2,156 / 2,240 | 2,156 / 2,240 | 2,156 / 2,240 | 2,163 / 2,240 |
| `image.text` | 21,080 / 21,760 | 19,096 / 19,712 | 18,992 / 19,584 | 18,936 / 19,520 | 22,300 / 22,976 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 2,048 / 2,112 | 2,048 / 2,112 | 2,048 / 2,112 | 2,048 / 2,112 | 2,152 / 2,240 |
| `core.text` | 12,282 / 12,672 | 10,976 / 11,328 | 10,976 / 11,328 | 10,906 / 11,264 | 14,648 / 15,104 |
| `unit.bss` | 3,996 / 4,160 | 3,996 / 4,160 | 3,996 / 4,160 | 3,996 / 4,160 | 3,996 / 4,160 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 16 / 64 | 16 / 64 | 16 / 64 | 16 / 64 | 0 / 0 |
| `unit.text` | 184 / 192 | 184 / 192 | 184 / 192 | 196 / 256 | 232 / 256 |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.forward.measured` | 568 / 592 | 464 / 480 | 464 / 480 | 464 / 480 |  |
| `stack.forward.static` | 568 / 592 | 480 / 496 | 480 / 496 | 480 / 496 |  |
| `stack.inverse.measured` | 568 / 592 | 464 / 480 | 464 / 480 | 464 / 480 |  |
| `stack.inverse.static` | 568 / 592 | 480 / 496 | 480 / 496 | 480 / 496 |  |
| `stack.make.measured` | 588 / 608 | 588 / 608 | 588 / 608 | 588 / 608 |  |
| `stack.make.static` | 828 / 856 | 828 / 856 | 828 / 856 | 844 / 872 |  |
| `code.forward` | 5,634 / 5,824 | 3,874 / 4,032 | 3,874 / 4,032 | 3,898 / 4,032 |  |
| `code.inverse` | 5,636 / 5,824 | 3,890 / 4,032 | 3,890 / 4,032 | 3,914 / 4,032 |  |
| `code.make` | 4,968 / 5,120 | 3,968 / 4,096 | 3,968 / 4,096 | 3,854 / 4,032 |  |

Probe `fft_set`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 4,868 / 5,056 | 4,868 / 5,056 | 4,868 / 5,056 | 4,868 / 5,056 | 4,140 / 4,288 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 2,160 / 2,240 | 2,160 / 2,240 | 2,160 / 2,240 | 2,160 / 2,240 | 2,119 / 2,240 |
| `image.text` | 22,552 / 23,232 | 18,584 / 19,200 | 18,452 / 19,008 | 18,624 / 19,200 | 23,072 / 23,808 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 2,056 / 2,176 | 2,056 / 2,176 | 2,056 / 2,176 | 2,056 / 2,176 | 2,104 / 2,176 |
| `core.text` | 13,770 / 14,208 | 11,044 / 11,392 | 11,044 / 11,392 | 11,204 / 11,584 | 15,700 / 16,192 |
| `unit.bss` | 3,852 / 3,968 | 3,852 / 3,968 | 3,852 / 3,968 | 3,852 / 3,968 | 3,852 / 3,968 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 16 / 64 | 16 / 64 | 16 / 64 | 16 / 64 | 0 / 0 |
| `unit.text` | 128 / 192 | 128 / 192 | 128 / 192 | 136 / 192 | 168 / 192 |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.forward.measured` | 592 / 616 | 488 / 504 | 488 / 504 | 488 / 504 |  |
| `stack.forward.static` | 616 / 640 | 528 / 544 | 528 / 544 | 528 / 544 |  |
| `stack.inverse.measured` | 592 / 616 | 488 / 504 | 488 / 504 | 488 / 504 |  |
| `stack.inverse.static` | 616 / 640 | 528 / 544 | 528 / 544 | 528 / 544 |  |
| `code.forward` | 8,364 / 8,640 | 5,872 / 6,080 | 5,872 / 6,080 | 5,952 / 6,144 |  |
| `code.inverse` | 8,374 / 8,640 | 5,888 / 6,080 | 5,888 / 6,080 | 5,968 / 6,208 |  |

Probe `fft_fixed`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 8,712 / 9,024 | 8,712 / 9,024 | 8,712 / 9,024 | 8,712 / 9,024 | 7,988 / 8,256 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 5,284 / 5,504 | 5,284 / 5,504 | 5,284 / 5,504 | 5,284 / 5,504 | 5,299 / 5,504 |
| `image.text` | 16,152 / 16,640 | 16,152 / 16,640 | 15,992 / 16,512 | 16,000 / 16,512 | 16,896 / 17,408 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 5,184 / 5,376 | 5,184 / 5,376 | 5,184 / 5,376 | 5,184 / 5,376 | 5,288 / 5,504 |
| `core.text` | 8,520 / 8,832 | 8,532 / 8,832 | 8,484 / 8,768 | 8,474 / 8,768 | 9,364 / 9,664 |
| `unit.bss` | 7,696 / 7,936 | 7,696 / 7,936 | 7,696 / 7,936 | 7,696 / 7,936 | 7,696 / 7,936 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 12 / 64 | 12 / 64 | 12 / 64 | 12 / 64 | 0 / 0 |
| `unit.text` | 240 / 256 | 240 / 256 | 240 / 256 | 252 / 320 | 332 / 384 |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.forward_q15.measured` | 272 / 288 | 272 / 288 | 272 / 288 | 276 / 288 |  |
| `stack.forward_q15.static` | 272 / 288 | 272 / 288 | 272 / 288 | 276 / 288 |  |
| `stack.forward_q31.measured` | 288 / 304 | 280 / 296 | 280 / 296 | 284 / 296 |  |
| `stack.forward_q31.static` | 288 / 304 | 280 / 296 | 280 / 296 | 284 / 296 |  |
| `stack.inverse_q31.measured` | 304 / 320 | 304 / 320 | 304 / 320 | 308 / 320 |  |
| `stack.inverse_q31.static` | 304 / 320 | 304 / 320 | 304 / 320 | 308 / 320 |  |
| `stack.make_q31.measured` | 588 / 608 | 588 / 608 | 588 / 608 | 588 / 608 |  |
| `stack.make_q31.static` | 588 / 608 | 588 / 608 | 588 / 608 | 588 / 608 |  |
| `code.forward_q15` | 2,914 / 3,008 | 2,914 / 3,008 | 2,894 / 3,008 | 2,868 / 3,008 |  |
| `code.forward_q31` | 2,736 / 2,880 | 2,732 / 2,816 | 2,718 / 2,816 | 2,688 / 2,816 |  |
| `code.inverse_q31` | 3,000 / 3,136 | 3,016 / 3,136 | 3,002 / 3,136 | 2,968 / 3,072 |  |
| `code.make_q31` | 1,972 / 2,048 | 1,974 / 2,048 | 1,970 / 2,048 | 1,980 / 2,048 |  |

Probe `recursive`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,588 / 1,664 | 1,588 / 1,664 | 1,588 / 1,664 | 1,588 / 1,664 | 860 / 896 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 156 / 192 | 156 / 192 | 156 / 192 | 156 / 192 | 79 / 128 |
| `image.text` | 9,688 / 9,984 | 8,216 / 8,512 | 8,104 / 8,384 | 8,128 / 8,384 | 8,428 / 8,704 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 572 / 640 | 572 / 640 | 572 / 640 | 572 / 640 | 572 / 640 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 68 / 128 | 68 / 128 | 68 / 128 | 68 / 128 | 68 / 128 |
| `unit.text` | 770 / 832 | 744 / 768 | 744 / 768 | 766 / 832 | 1,284 / 1,344 |
| `sizeof.state` | 56 / 64 | 56 / 64 | 56 / 64 | 56 / 64 |  |
| `sizeof.workspace` | 516 / 576 | 516 / 576 | 516 / 576 | 516 / 576 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 180 / 192 | 128 / 136 | 128 / 136 | 128 / 136 |  |
| `stack.process.static` | 184 / 192 | 128 / 136 | 128 / 136 | 128 / 136 |  |
| `stack.reset.measured` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `stack.reset.static` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `code.process` | 2,328 / 2,432 | 718 / 768 | 718 / 768 | 738 / 768 |  |
| `code.reset` | 210 / 256 | 210 / 256 | 210 / 256 | 210 / 256 |  |

Probe `recursive_fixed`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 5,928 / 6,144 | 5,928 / 6,144 | 5,928 / 6,144 | 5,928 / 6,144 | 5,196 / 5,376 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 292 / 320 | 292 / 320 | 292 / 320 | 584 / 640 | 219 / 256 |
| `image.text` | 12,632 / 13,056 | 11,480 / 11,840 | 11,340 / 11,712 | 11,220 / 11,584 | 12,140 / 12,544 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 20 / 64 | 16 / 64 | 16 / 64 | 16 / 64 | 24 / 64 |
| `unit.bss` | 4,912 / 5,120 | 4,912 / 5,120 | 4,912 / 5,120 | 4,912 / 5,120 | 4,912 / 5,120 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 200 / 256 | 200 / 256 | 200 / 256 | 200 / 256 | 208 / 256 |
| `unit.text` | 2,676 / 2,816 | 2,600 / 2,688 | 2,604 / 2,688 | 2,622 / 2,752 | 3,364 / 3,520 |
| `sizeof.state` | 4,912 / 5,120 | 4,912 / 5,120 | 4,912 / 5,120 | 4,912 / 5,120 |  |
| `sizeof.workspace` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.loudness_q31.measured` | 308 / 320 | 308 / 320 | 308 / 320 | 308 / 320 |  |
| `stack.loudness_q31.static` | 428 / 448 | 344 / 360 | 348 / 360 | 368 / 384 |  |
| `stack.ppm_q31.measured` | 48 / 56 | 48 / 56 | 48 / 56 | 56 / 64 |  |
| `stack.ppm_q31.static` | 48 / 56 | 48 / 56 | 48 / 56 | 56 / 64 |  |
| `stack.process_q15.measured` | 140 / 152 | 144 / 152 | 144 / 152 | 152 / 160 |  |
| `stack.process_q15.static` | 144 / 152 | 144 / 152 | 144 / 152 | 152 / 160 |  |
| `stack.process_q31.measured` | 276 / 288 | 276 / 288 | 276 / 288 | 276 / 288 |  |
| `stack.process_q31.static` | 276 / 288 | 276 / 288 | 276 / 288 | 276 / 288 |  |
| `stack.reset.measured` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `stack.reset.static` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `code.loudness_q31` | 4,238 / 4,416 | 2,330 / 2,432 | 2,332 / 2,432 | 2,160 / 2,240 |  |
| `code.ppm_q31` | 204 / 256 | 204 / 256 | 204 / 256 | 236 / 256 |  |
| `code.process_q15` | 460 / 512 | 456 / 512 | 460 / 512 | 436 / 512 |  |
| `code.process_q31` | 662 / 704 | 662 / 704 | 662 / 704 | 646 / 704 |  |
| `code.reset` | 226 / 256 | 226 / 256 | 226 / 256 | 226 / 256 |  |

Probe `designers_fixed`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,016 / 1,088 | 1,016 / 1,088 | 1,016 / 1,088 | 1,016 / 1,088 | 284 / 320 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 1,256 / 1,344 | 1,256 / 1,344 | 1,256 / 1,344 | 9,712 / 10,048 | 11,752 / 12,160 |
| `image.text` | 48,280 / 49,792 | 48,408 / 49,920 | 48,192 / 49,664 | 32,724 / 33,728 | 65,088 / 67,072 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 496 / 512 | 496 / 512 | 496 / 512 | 496 / 512 | 460 / 512 |
| `core.text` | 14,828 / 15,296 | 15,370 / 15,872 | 15,370 / 15,872 | 10,084 / 10,432 | 19,436 / 20,032 |
| `unit.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 64 / 128 | 64 / 128 | 64 / 128 | 64 / 128 | 0 / 0 |
| `unit.text` | 5,468 / 5,696 | 5,436 / 5,632 | 5,436 / 5,632 | 4,730 / 4,928 | 7,796 / 8,064 |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.butterworth_16_q31.measured` | 22,024 / 22,688 | 22,016 / 22,680 | 22,016 / 22,680 | 21,840 / 22,496 |  |
| `stack.butterworth_16_q31.static` | 22,040 / 22,704 | 22,032 / 22,696 | 22,032 / 22,696 | 21,864 / 22,520 |  |
| `stack.cookbook_q31.measured` | 2,472 / 2,552 | 2,568 / 2,648 | 2,568 / 2,648 | 2,400 / 2,472 |  |
| `stack.cookbook_q31.static` | 2,584 / 2,664 | 2,656 / 2,736 | 2,656 / 2,736 | 2,520 / 2,600 |  |
| `stack.k_weighting_q31.measured` | 2,504 / 2,584 | 2,584 / 2,664 | 2,584 / 2,664 | 2,392 / 2,464 |  |
| `stack.k_weighting_q31.static` | 2,544 / 2,624 | 2,608 / 2,688 | 2,608 / 2,688 | 2,472 / 2,552 |  |
| `stack.ppm_q31.measured` | 408 / 424 | 416 / 432 | 424 / 440 | 296 / 312 |  |
| `stack.ppm_q31.static` | 1,108 / 1,144 | 1,100 / 1,136 | 1,100 / 1,136 | 948 / 984 |  |
| `code.butterworth_16_q31` | 26,732 / 27,584 | 26,322 / 27,136 | 26,248 / 27,072 | 15,412 / 15,936 |  |
| `code.cookbook_q31` | 29,860 / 30,784 | 29,724 / 30,656 | 29,684 / 30,592 | 16,712 / 17,216 |  |
| `code.k_weighting_q31` | 27,784 / 28,672 | 27,422 / 28,288 | 27,340 / 28,224 | 15,996 / 16,512 |  |
| `code.ppm_q31` | 12,856 / 13,248 | 13,388 / 13,824 | 13,412 / 13,824 | 6,730 / 6,976 |  |

Probe `gain_fixed`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,112 / 1,152 | 1,112 / 1,152 | 1,112 / 1,152 | 1,112 / 1,152 | 380 / 448 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 116 / 128 | 116 / 128 | 116 / 128 | 116 / 128 | 39 / 64 |
| `image.text` | 8,280 / 8,576 | 8,344 / 8,640 | 8,192 / 8,448 | 8,192 / 8,448 | 8,944 / 9,216 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 96 / 128 | 96 / 128 | 96 / 128 | 96 / 128 | 96 / 128 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 28 / 64 | 28 / 64 | 28 / 64 | 28 / 64 | 28 / 64 |
| `unit.text` | 832 / 896 | 832 / 896 | 832 / 896 | 830 / 896 | 1,420 / 1,472 |
| `sizeof.state` | 96 / 128 | 96 / 128 | 96 / 128 | 96 / 128 |  |
| `sizeof.workspace` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.gain_q31.measured` | 56 / 64 | 56 / 64 | 56 / 64 | 60 / 64 |  |
| `stack.gain_q31.static` | 56 / 64 | 56 / 64 | 56 / 64 | 60 / 64 |  |
| `stack.mix_q31.measured` | 40 / 48 | 40 / 48 | 40 / 48 | 40 / 48 |  |
| `stack.mix_q31.static` | 40 / 48 | 40 / 48 | 40 / 48 | 40 / 48 |  |
| `stack.reset.measured` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `stack.reset.static` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `code.gain_q31` | 470 / 512 | 470 / 512 | 470 / 512 | 470 / 512 |  |
| `code.mix_q31` | 388 / 448 | 388 / 448 | 388 / 448 | 380 / 448 |  |
| `code.reset` | 242 / 256 | 242 / 256 | 242 / 256 | 246 / 256 |  |

Probe `fir`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 2,568 / 2,688 | 2,568 / 2,688 | 2,568 / 2,688 | 2,568 / 2,688 | 1,836 / 1,920 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 348 / 384 | 348 / 384 | 348 / 384 | 348 / 384 | 271 / 320 |
| `image.text` | 9,688 / 9,984 | 8,152 / 8,448 | 8,036 / 8,320 | 8,056 / 8,320 | 8,428 / 8,704 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 1,552 / 1,600 | 1,552 / 1,600 | 1,552 / 1,600 | 1,552 / 1,600 | 1,552 / 1,600 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 260 / 320 | 260 / 320 | 260 / 320 | 260 / 320 | 260 / 320 |
| `unit.text` | 748 / 832 | 674 / 704 | 678 / 704 | 696 / 768 | 1,264 / 1,344 |
| `sizeof.state` | 1,036 / 1,088 | 1,036 / 1,088 | 1,036 / 1,088 | 1,036 / 1,088 |  |
| `sizeof.workspace` | 516 / 576 | 516 / 576 | 516 / 576 | 516 / 576 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 104 / 112 | 64 / 72 | 64 / 72 | 64 / 72 |  |
| `stack.process.static` | 104 / 112 | 64 / 72 | 64 / 72 | 64 / 72 |  |
| `stack.reset.measured` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `stack.reset.static` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `code.process` | 2,294 / 2,368 | 636 / 704 | 640 / 704 | 656 / 704 |  |
| `code.reset` | 222 / 256 | 222 / 256 | 222 / 256 | 222 / 256 |  |

Probe `overdrive`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 13,408 / 13,824 | 13,408 / 13,824 | 13,408 / 13,824 | 13,408 / 13,824 | 12,676 / 13,120 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 676 / 704 | 676 / 704 | 676 / 704 | 676 / 704 | 587 / 640 |
| `image.text` | 12,760 / 13,184 | 11,096 / 11,456 | 10,864 / 11,200 | 10,916 / 11,264 | 14,356 / 14,848 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 12,392 / 12,800 | 12,392 / 12,800 | 12,392 / 12,800 | 12,392 / 12,800 | 12,392 / 12,800 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 576 / 640 | 576 / 640 | 576 / 640 | 576 / 640 | 576 / 640 |
| `unit.text` | 2,104 / 2,176 | 2,090 / 2,176 | 2,086 / 2,176 | 2,124 / 2,240 | 4,268 / 4,416 |
| `sizeof.state` | 3,888 / 4,032 | 3,888 / 4,032 | 3,888 / 4,032 | 3,888 / 4,032 |  |
| `sizeof.workspace` | 4,616 / 4,800 | 4,616 / 4,800 | 4,616 / 4,800 | 4,616 / 4,800 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 368 / 384 | 352 / 368 | 352 / 368 | 356 / 368 |  |
| `stack.process.static` | 376 / 392 | 352 / 368 | 352 / 368 | 356 / 368 |  |
| `stack.reset.measured` | 52 / 56 | 52 / 56 | 56 / 64 | 56 / 64 |  |
| `stack.reset.static` | 52 / 56 | 52 / 56 | 56 / 64 | 56 / 64 |  |
| `code.process` | 5,220 / 5,440 | 3,492 / 3,648 | 3,416 / 3,520 | 3,452 / 3,584 |  |
| `code.reset` | 366 / 384 | 366 / 384 | 366 / 384 | 366 / 384 |  |

Probe `designers`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 15,372 / 15,872 | 15,372 / 15,872 | 15,372 / 15,872 | 15,372 / 15,872 | 14,644 / 15,104 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 7,632 / 7,872 | 7,624 / 7,872 | 7,624 / 7,872 | 16,672 / 17,216 | 17,616 / 18,176 |
| `image.text` | 82,648 / 85,184 | 81,112 / 83,584 | 80,744 / 83,200 | 59,836 / 61,632 | 104,768 / 107,968 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 4,712 / 4,864 | 4,712 / 4,864 | 4,712 / 4,864 | 4,712 / 4,864 | 4,644 / 4,800 |
| `core.text` | 34,562 / 35,648 | 34,476 / 35,520 | 34,450 / 35,520 | 26,162 / 27,008 | 45,060 / 46,464 |
| `unit.bss` | 14,356 / 14,848 | 14,356 / 14,848 | 14,356 / 14,848 | 14,356 / 14,848 | 14,356 / 14,848 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 4 / 64 |
| `unit.rodata` | 1,220 / 1,280 | 1,220 / 1,280 | 1,220 / 1,280 | 1,220 / 1,280 | 1,020 / 1,088 |
| `unit.text` | 9,786 / 10,112 | 9,814 / 10,112 | 9,814 / 10,112 | 8,708 / 9,024 | 13,396 / 13,824 |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.butterworth_16.measured` | 22,448 / 23,128 | 22,448 / 23,128 | 22,448 / 23,128 | 22,256 / 22,928 |  |
| `stack.butterworth_16.static` | 22,464 / 23,144 | 22,464 / 23,144 | 22,464 / 23,144 | 22,280 / 22,952 |  |
| `stack.butterworth_2.measured` | 2,456 / 2,536 | 2,536 / 2,616 | 2,536 / 2,616 | 2,352 / 2,424 |  |
| `stack.butterworth_2.static` | 2,496 / 2,576 | 2,560 / 2,640 | 2,560 / 2,640 | 2,432 / 2,512 |  |
| `stack.butterworth_4.measured` | 2,592 / 2,672 | 2,680 / 2,768 | 2,680 / 2,768 | 2,480 / 2,560 |  |
| `stack.butterworth_4.static` | 2,632 / 2,712 | 2,704 / 2,792 | 2,704 / 2,792 | 2,560 / 2,640 |  |
| `stack.butterworth_8.measured` | 6,400 / 6,592 | 6,400 / 6,592 | 6,400 / 6,592 | 6,200 / 6,392 |  |
| `stack.butterworth_8.static` | 6,416 / 6,616 | 6,416 / 6,616 | 6,416 / 6,616 | 6,224 / 6,416 |  |
| `stack.cookbook.measured` | 2,456 / 2,536 | 2,552 / 2,632 | 2,552 / 2,632 | 2,392 / 2,464 |  |
| `stack.cookbook.static` | 2,568 / 2,648 | 2,640 / 2,720 | 2,640 / 2,720 | 2,512 / 2,592 |  |
| `stack.fft_fir_255.measured` | 832 / 864 | 872 / 904 | 872 / 904 | 680 / 704 |  |
| `stack.fft_fir_255.static` | 832 / 864 | 872 / 904 | 872 / 904 | 712 / 736 |  |
| `stack.fir_1023.measured` | 376 / 392 | 376 / 392 | 376 / 392 | 280 / 296 |  |
| `stack.fir_1023.static` | 1,060 / 1,096 | 1,052 / 1,088 | 1,052 / 1,088 | 972 / 1,008 |  |
| `stack.fir_63.measured` | 1,384 / 1,432 | 1,384 / 1,432 | 1,384 / 1,432 | 1,288 / 1,328 |  |
| `stack.fir_63.static` | 2,068 / 2,136 | 2,060 / 2,128 | 2,060 / 2,128 | 1,980 / 2,040 |  |
| `stack.fir_q15_255.measured` | 3,008 / 3,104 | 3,008 / 3,104 | 3,008 / 3,104 | 2,896 / 2,984 |  |
| `stack.fir_q15_255.static` | 3,692 / 3,808 | 3,684 / 3,800 | 3,684 / 3,800 | 3,588 / 3,696 |  |
| `stack.k_weighting.measured` | 2,664 / 2,744 | 2,760 / 2,848 | 2,760 / 2,848 | 2,560 / 2,640 |  |
| `stack.k_weighting.static` | 2,704 / 2,792 | 2,784 / 2,872 | 2,784 / 2,872 | 2,640 / 2,720 |  |
| `stack.pink_noise.measured` | 288 / 304 | 280 / 296 | 280 / 296 | 212 / 224 |  |
| `stack.pink_noise.static` | 304 / 320 | 296 / 312 | 296 / 312 | 256 / 264 |  |
| `stack.ppm.measured` | 400 / 416 | 416 / 432 | 424 / 440 | 296 / 312 |  |
| `stack.ppm.static` | 1,100 / 1,136 | 1,100 / 1,136 | 1,100 / 1,136 | 948 / 984 |  |
| `stack.svf.measured` | 1,848 / 1,904 | 1,840 / 1,896 | 1,840 / 1,896 | 1,840 / 1,896 |  |
| `stack.svf.static` | 1,888 / 1,952 | 1,880 / 1,944 | 1,880 / 1,944 | 1,880 / 1,944 |  |
| `stack.svf_double.measured` | 2,816 / 2,904 | 2,896 / 2,984 | 2,896 / 2,984 | 2,696 / 2,784 |  |
| `stack.svf_double.static` | 2,856 / 2,944 | 2,920 / 3,008 | 2,920 / 3,008 | 2,784 / 2,872 |  |
| `code.butterworth_16` | 24,320 / 25,088 | 23,354 / 24,064 | 23,280 / 24,000 | 13,804 / 14,272 |  |
| `code.butterworth_2` | 23,974 / 24,704 | 22,992 / 23,744 | 22,990 / 23,680 | 13,356 / 13,760 |  |
| `code.butterworth_4` | 24,164 / 24,896 | 23,162 / 23,872 | 23,088 / 23,808 | 13,644 / 14,080 |  |
| `code.butterworth_8` | 24,276 / 25,024 | 23,280 / 24,000 | 23,206 / 23,936 | 13,726 / 14,144 |  |
| `code.cookbook` | 27,480 / 28,352 | 26,768 / 27,584 | 26,752 / 27,584 | 15,152 / 15,616 |  |
| `code.fft_fir_255` | 7,806 / 8,064 | 7,480 / 7,744 | 7,480 / 7,744 | 4,302 / 4,480 |  |
| `code.fir_1023` | 12,856 / 13,248 | 13,388 / 13,824 | 13,360 / 13,824 | 6,106 / 6,336 |  |
| `code.fir_63` | 13,398 / 13,824 | 13,930 / 14,400 | 13,830 / 14,272 | 6,568 / 6,784 |  |
| `code.fir_q15_255` | 14,144 / 14,592 | 14,692 / 15,168 | 14,592 / 15,040 | 7,274 / 7,552 |  |
| `code.k_weighting` | 24,280 / 25,024 | 23,286 / 24,000 | 23,180 / 23,936 | 13,788 / 14,208 |  |
| `code.pink_noise` | 6,942 / 7,168 | 7,250 / 7,488 | 7,230 / 7,488 | 2,382 / 2,496 |  |
| `code.ppm` | 13,138 / 13,568 | 13,502 / 13,952 | 13,526 / 13,952 | 6,686 / 6,912 |  |
| `code.svf` | 17,628 / 18,176 | 14,242 / 14,720 | 14,024 / 14,464 | 13,304 / 13,760 |  |
| `code.svf_double` | 26,268 / 27,072 | 25,712 / 26,496 | 25,624 / 26,432 | 15,034 / 15,488 |  |

Probe `generators`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 2,696 / 2,816 | 2,696 / 2,816 | 2,696 / 2,816 | 2,696 / 2,816 | 1,964 / 2,048 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 236 / 256 | 236 / 256 | 236 / 256 | 236 / 256 | 159 / 192 |
| `image.text` | 10,328 / 10,688 | 8,792 / 9,088 | 8,684 / 8,960 | 8,768 / 9,088 | 9,164 / 9,472 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 1,680 / 1,792 | 1,680 / 1,792 | 1,680 / 1,792 | 1,680 / 1,792 | 1,680 / 1,792 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 148 / 192 | 148 / 192 | 148 / 192 | 148 / 192 | 148 / 192 |
| `unit.text` | 1,380 / 1,472 | 1,324 / 1,408 | 1,324 / 1,408 | 1,406 / 1,472 | 1,952 / 2,048 |
| `sizeof.pilot_state` | 28 / 64 | 28 / 64 | 28 / 64 | 28 / 64 |  |
| `sizeof.pilot_workspace` | 1,032 / 1,088 | 1,032 / 1,088 | 1,032 / 1,088 | 1,032 / 1,088 |  |
| `sizeof.source_state` | 104 / 128 | 104 / 128 | 104 / 128 | 104 / 128 |  |
| `sizeof.source_workspace` | 516 / 576 | 516 / 576 | 516 / 576 | 516 / 576 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.pilot.measured` | 216 / 224 | 176 / 184 | 176 / 184 | 176 / 184 |  |
| `stack.pilot.static` | 240 / 248 | 176 / 184 | 176 / 184 | 176 / 184 |  |
| `stack.reset.measured` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `stack.reset.static` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `stack.source.measured` | 264 / 272 | 176 / 184 | 176 / 184 | 176 / 184 |  |
| `stack.source.static` | 264 / 272 | 176 / 184 | 176 / 184 | 176 / 184 |  |
| `code.pilot` | 2,448 / 2,560 | 826 / 896 | 826 / 896 | 898 / 960 |  |
| `code.reset` | 266 / 320 | 266 / 320 | 266 / 320 | 266 / 320 |  |
| `code.source` | 2,570 / 2,688 | 874 / 960 | 874 / 960 | 930 / 960 |  |

Probe `fft_fir`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 13,840 / 14,272 | 13,840 / 14,272 | 13,840 / 14,272 | 13,840 / 14,272 | 13,108 / 13,504 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 4,084 / 4,224 | 4,084 / 4,224 | 4,084 / 4,224 | 4,084 / 4,224 | 4,051 / 4,224 |
| `image.text` | 18,264 / 18,816 | 15,640 / 16,128 | 15,528 / 16,000 | 15,608 / 16,128 | 19,488 / 20,096 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 1,936 / 2,048 | 1,936 / 2,048 | 1,936 / 2,048 | 1,936 / 2,048 | 1,984 / 2,048 |
| `core.text` | 8,842 / 9,152 | 7,426 / 7,680 | 7,426 / 7,680 | 7,472 / 7,744 | 10,240 / 10,560 |
| `unit.bss` | 12,824 / 13,248 | 12,824 / 13,248 | 12,824 / 13,248 | 12,824 / 13,248 | 12,824 / 13,248 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 4 / 64 |
| `unit.rodata` | 2,060 / 2,176 | 2,060 / 2,176 | 2,060 / 2,176 | 2,060 / 2,176 | 2,056 / 2,176 |
| `unit.text` | 594 / 640 | 574 / 640 | 574 / 640 | 606 / 640 | 1,276 / 1,344 |
| `sizeof.state` | 8,204 / 8,512 | 8,204 / 8,512 | 8,204 / 8,512 | 8,204 / 8,512 |  |
| `sizeof.workspace` | 4,620 / 4,800 | 4,620 / 4,800 | 4,620 / 4,800 | 4,620 / 4,800 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 656 / 680 | 544 / 568 | 544 / 568 | 552 / 576 |  |
| `stack.process.static` | 656 / 680 | 560 / 584 | 560 / 584 | 568 / 592 |  |
| `stack.reset.measured` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `stack.reset.static` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `code.process` | 10,628 / 11,008 | 8,124 / 8,384 | 8,124 / 8,384 | 8,202 / 8,512 |  |
| `code.reset` | 230 / 256 | 230 / 256 | 230 / 256 | 230 / 256 |  |

Probe `meters`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 3,736 / 3,904 | 3,736 / 3,904 | 3,736 / 3,904 | 3,736 / 3,904 | 3,004 / 3,136 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 88 / 128 | 88 / 128 | 88 / 128 | 88 / 128 | 31 / 64 |
| `image.text` | 10,648 / 11,008 | 9,368 / 9,664 | 9,188 / 9,472 | 9,248 / 9,536 | 9,252 / 9,536 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 2,720 / 2,816 | 2,720 / 2,816 | 2,720 / 2,816 | 2,720 / 2,816 | 2,720 / 2,816 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 20 / 64 |
| `unit.text` | 1,764 / 1,856 | 1,680 / 1,792 | 1,684 / 1,792 | 1,742 / 1,856 | 2,152 / 2,240 |
| `sizeof.state` | 2,200 / 2,304 | 2,200 / 2,304 | 2,200 / 2,304 | 2,200 / 2,304 |  |
| `sizeof.workspace` | 520 / 576 | 520 / 576 | 520 / 576 | 520 / 576 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 360 / 376 | 312 / 328 | 312 / 328 | 320 / 336 |  |
| `stack.process.static` | 360 / 376 | 312 / 328 | 312 / 328 | 320 / 336 |  |
| `stack.reset.measured` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `stack.reset.static` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `code.process` | 3,328 / 3,456 | 2,004 / 2,112 | 1,936 / 2,048 | 1,992 / 2,112 |  |
| `code.reset` | 238 / 256 | 238 / 256 | 238 / 256 | 238 / 256 |  |

Probe `loudness`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 6,836 / 7,104 | 6,836 / 7,104 | 6,836 / 7,104 | 6,836 / 7,104 | 6,108 / 6,336 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 356 / 384 | 356 / 384 | 356 / 384 | 648 / 704 | 275 / 320 |
| `image.text` | 11,864 / 12,224 | 10,008 / 10,368 | 9,828 / 10,176 | 9,732 / 10,048 | 10,700 / 11,072 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 20 / 64 | 16 / 64 | 16 / 64 | 16 / 64 | 24 / 64 |
| `unit.bss` | 5,820 / 6,016 | 5,820 / 6,016 | 5,820 / 6,016 | 5,820 / 6,016 | 5,820 / 6,016 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 264 / 320 | 264 / 320 | 264 / 320 | 264 / 320 | 264 / 320 |
| `unit.text` | 1,606 / 1,664 | 1,398 / 1,472 | 1,398 / 1,472 | 1,440 / 1,536 | 1,948 / 2,048 |
| `sizeof.state` | 5,304 / 5,504 | 5,304 / 5,504 | 5,304 / 5,504 | 5,304 / 5,504 |  |
| `sizeof.workspace` | 516 / 576 | 516 / 576 | 516 / 576 | 516 / 576 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 272 / 288 | 172 / 184 | 172 / 184 | 180 / 192 |  |
| `stack.process.static` | 396 / 408 | 216 / 224 | 220 / 232 | 248 / 256 |  |
| `stack.reset.measured` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `stack.reset.static` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `code.process` | 4,542 / 4,736 | 2,516 / 2,624 | 2,446 / 2,560 | 2,282 / 2,368 |  |
| `code.reset` | 218 / 256 | 218 / 256 | 218 / 256 | 218 / 256 |  |

Probe `denoise`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 12,848 / 13,248 | 12,848 / 13,248 | 12,848 / 13,248 | 12,848 / 13,248 | 12,116 / 12,480 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 3,076 / 3,200 | 3,076 / 3,200 | 3,076 / 3,200 | 3,076 / 3,200 | 3,023 / 3,136 |
| `image.text` | 19,160 / 19,776 | 16,280 / 16,832 | 16,152 / 16,640 | 16,276 / 16,768 | 20,480 / 21,120 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 2,964 / 3,072 | 2,964 / 3,072 | 2,964 / 3,072 | 2,964 / 3,072 | 3,012 / 3,136 |
| `core.text` | 8,726 / 9,024 | 7,362 / 7,616 | 7,362 / 7,616 | 7,410 / 7,680 | 10,168 / 10,496 |
| `unit.bss` | 11,832 / 12,224 | 11,832 / 12,224 | 11,832 / 12,224 | 11,832 / 12,224 | 11,832 / 12,224 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 24 / 64 |
| `unit.rodata` | 24 / 64 | 24 / 64 | 24 / 64 | 24 / 64 | 0 / 0 |
| `unit.text` | 1,336 / 1,408 | 1,256 / 1,344 | 1,264 / 1,344 | 1,334 / 1,408 | 2,240 / 2,368 |
| `sizeof.state` | 6,684 / 6,912 | 6,684 / 6,912 | 6,684 / 6,912 | 6,684 / 6,912 |  |
| `sizeof.workspace` | 5,148 / 5,312 | 5,148 / 5,312 | 5,148 / 5,312 | 5,148 / 5,312 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 760 / 784 | 632 / 656 | 632 / 656 | 632 / 656 |  |
| `stack.process.static` | 760 / 784 | 648 / 672 | 648 / 672 | 648 / 672 |  |
| `stack.reset.measured` | 68 / 72 | 44 / 48 | 48 / 56 | 56 / 64 |  |
| `stack.reset.static` | 68 / 72 | 44 / 48 | 48 / 56 | 56 / 64 |  |
| `code.process` | 11,454 / 11,840 | 8,766 / 9,088 | 8,774 / 9,088 | 8,862 / 9,152 |  |
| `code.reset` | 1,400 / 1,472 | 366 / 384 | 366 / 384 | 394 / 448 |  |

Probe `async`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 10,144 / 10,496 | 10,144 / 10,496 | 10,144 / 10,496 | 10,144 / 10,496 | 9,412 / 9,728 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 49,496 / 51,008 | 49,496 / 51,008 | 49,496 / 51,008 | 152 / 192 | 49,419 / 50,944 |
| `image.text` | 11,608 / 11,968 | 10,008 / 10,368 | 9,868 / 10,176 | 9,896 / 10,240 | 11,020 / 11,392 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 49,344 / 50,880 | 49,344 / 50,880 | 49,344 / 50,880 | 49,344 / 50,880 | 49,344 / 50,880 |
| `core.text` | 788 / 832 | 684 / 768 | 682 / 704 | 678 / 704 | 796 / 832 |
| `unit.bss` | 9,128 / 9,408 | 9,128 / 9,408 | 9,128 / 9,408 | 9,128 / 9,408 | 9,128 / 9,408 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 64 / 128 | 64 / 128 | 64 / 128 | 64 / 128 | 64 / 128 |
| `unit.text` | 1,726 / 1,792 | 1,658 / 1,728 | 1,660 / 1,728 | 1,688 / 1,792 | 2,340 / 2,432 |
| `sizeof.state` | 9,128 / 9,408 | 9,128 / 9,408 | 9,128 / 9,408 | 9,128 / 9,408 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.pull.measured` | 184 / 192 | 160 / 168 | 160 / 168 | 160 / 168 |  |
| `stack.pull.static` | 184 / 192 | 160 / 168 | 160 / 168 | 160 / 168 |  |
| `stack.push.measured` | 48 / 56 | 48 / 56 | 48 / 56 | 48 / 56 |  |
| `stack.push.static` | 48 / 56 | 48 / 56 | 48 / 56 | 48 / 56 |  |
| `code.pull` | 4,290 / 4,480 | 2,516 / 2,624 | 2,524 / 2,624 | 2,546 / 2,624 |  |
| `code.push` | 406 / 448 | 406 / 448 | 398 / 448 | 398 / 448 |  |

Probe `rational`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 8,412 / 8,704 | 8,412 / 8,704 | 8,412 / 8,704 | 8,412 / 8,704 | 7,684 / 7,936 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 648 / 704 | 648 / 704 | 648 / 704 | 648 / 704 | 575 / 640 |
| `image.text` | 10,328 / 10,688 | 9,432 / 9,728 | 9,212 / 9,536 | 9,248 / 9,536 | 10,772 / 11,136 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 7,396 / 7,680 | 7,396 / 7,680 | 7,396 / 7,680 | 7,396 / 7,680 | 7,396 / 7,680 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 560 / 640 | 560 / 640 | 560 / 640 | 560 / 640 | 564 / 640 |
| `unit.text` | 1,730 / 1,792 | 1,710 / 1,792 | 1,706 / 1,792 | 1,738 / 1,792 | 3,664 / 3,776 |
| `sizeof.state` | 1,304 / 1,344 | 1,304 / 1,344 | 1,304 / 1,344 | 1,304 / 1,344 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.reset.measured` | 44 / 48 | 44 / 48 | 48 / 56 | 48 / 56 |  |
| `stack.reset.static` | 44 / 48 | 44 / 48 | 48 / 56 | 48 / 56 |  |
| `stack.two_thirds.measured` | 128 / 136 | 104 / 112 | 104 / 112 | 108 / 112 |  |
| `stack.two_thirds.static` | 128 / 136 | 104 / 112 | 104 / 112 | 108 / 112 |  |
| `stack.up2.measured` | 120 / 128 | 96 / 104 | 96 / 104 | 100 / 104 |  |
| `stack.up2.static` | 128 / 136 | 104 / 112 | 104 / 112 | 108 / 112 |  |
| `stack.up_by4.measured` | 208 / 216 | 176 / 184 | 176 / 184 | 180 / 192 |  |
| `stack.up_by4.static` | 208 / 216 | 176 / 184 | 176 / 184 | 180 / 192 |  |
| `code.reset` | 314 / 384 | 314 / 384 | 314 / 384 | 314 / 384 |  |
| `code.two_thirds` | 1,802 / 1,920 | 1,066 / 1,152 | 990 / 1,024 | 1,014 / 1,088 |  |
| `code.up2` | 1,766 / 1,856 | 1,034 / 1,088 | 962 / 1,024 | 982 / 1,024 |  |
| `code.up_by4` | 2,156 / 2,240 | 1,426 / 1,472 | 1,354 / 1,408 | 1,386 / 1,472 |  |

Probe `iir`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,680 / 1,792 | 1,680 / 1,792 | 1,680 / 1,792 | 1,680 / 1,792 | 948 / 1,024 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 184 / 192 | 184 / 192 | 184 / 192 | 184 / 192 | 95 / 128 |
| `image.text` | 9,432 / 9,728 | 8,408 / 8,704 | 8,232 / 8,512 | 8,244 / 8,512 | 8,360 / 8,640 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 664 / 704 | 664 / 704 | 664 / 704 | 664 / 704 | 664 / 704 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 96 / 128 | 96 / 128 | 96 / 128 | 96 / 128 | 82 / 128 |
| `unit.text` | 828 / 896 | 732 / 768 | 728 / 768 | 740 / 768 | 1,184 / 1,280 |
| `sizeof.state` | 148 / 192 | 148 / 192 | 148 / 192 | 148 / 192 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 244 / 256 | 216 / 224 | 216 / 224 | 216 / 224 |  |
| `stack.process.static` | 248 / 256 | 216 / 224 | 216 / 224 | 216 / 224 |  |
| `stack.reset.measured` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `stack.reset.static` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `code.process` | 2,090 / 2,176 | 926 / 960 | 850 / 896 | 860 / 896 |  |
| `code.reset` | 206 / 256 | 206 / 256 | 206 / 256 | 206 / 256 |  |

Probe `bridge`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 6,336 / 6,528 | 6,336 / 6,528 | 6,336 / 6,528 | 6,336 / 6,528 | 5,604 / 5,824 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 31,872 / 32,832 | 31,872 / 32,832 | 31,872 / 32,832 | 2,544 / 2,624 | 31,799 / 32,768 |
| `image.text` | 10,008 / 10,368 | 9,112 / 9,408 | 8,884 / 9,152 | 8,928 / 9,216 | 9,332 / 9,664 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 5,320 / 5,504 | 5,320 / 5,504 | 5,320 / 5,504 | 5,320 / 5,504 | 5,320 / 5,504 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 31,784 / 32,768 | 31,784 / 32,768 | 31,784 / 32,768 | 31,784 / 32,768 | 31,786 / 32,768 |
| `unit.text` | 1,430 / 1,536 | 1,380 / 1,472 | 1,380 / 1,472 | 1,418 / 1,472 | 2,272 / 2,368 |
| `sizeof.state` | 836 / 896 | 836 / 896 | 836 / 896 | 836 / 896 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.down.measured` | 152 / 160 | 136 / 144 | 136 / 144 | 140 / 152 |  |
| `stack.down.static` | 152 / 160 | 136 / 144 | 136 / 144 | 140 / 152 |  |
| `stack.reset.measured` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `stack.reset.static` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `stack.up.measured` | 152 / 160 | 136 / 144 | 136 / 144 | 140 / 152 |  |
| `stack.up.static` | 152 / 160 | 136 / 144 | 136 / 144 | 140 / 152 |  |
| `code.down` | 2,000 / 2,112 | 1,240 / 1,280 | 1,168 / 1,216 | 1,210 / 1,280 |  |
| `code.reset` | 242 / 256 | 242 / 256 | 242 / 256 | 242 / 256 |  |
| `code.up` | 2,000 / 2,112 | 1,240 / 1,280 | 1,168 / 1,216 | 1,210 / 1,280 |  |

Probe `iir_thirdband`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,728 / 1,792 | 1,728 / 1,792 | 1,728 / 1,792 | 1,728 / 1,792 | 996 / 1,088 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 196 / 256 | 196 / 256 | 196 / 256 | 196 / 256 | 123 / 128 |
| `image.text` | 9,560 / 9,856 | 8,600 / 8,896 | 8,388 / 8,640 | 8,400 / 8,704 | 8,488 / 8,768 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 712 / 768 | 712 / 768 | 712 / 768 | 712 / 768 | 712 / 768 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 108 / 128 | 108 / 128 | 108 / 128 | 108 / 128 | 110 / 128 |
| `unit.text` | 952 / 1,024 | 884 / 960 | 884 / 960 | 896 / 960 | 1,296 / 1,344 |
| `sizeof.state` | 196 / 256 | 196 / 256 | 196 / 256 | 196 / 256 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 244 / 256 | 192 / 200 | 192 / 200 | 192 / 200 |  |
| `stack.process.static` | 248 / 256 | 192 / 200 | 192 / 200 | 192 / 200 |  |
| `stack.reset.measured` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `stack.reset.static` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `code.process` | 2,214 / 2,304 | 1,078 / 1,152 | 1,006 / 1,088 | 1,016 / 1,088 |  |
| `code.reset` | 206 / 256 | 206 / 256 | 206 / 256 | 206 / 256 |  |

Probe `svf_float_designer`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,308 / 1,408 | 1,308 / 1,408 | 1,308 / 1,408 | 1,308 / 1,408 | 580 / 640 |
| `image.data` | 1,508 / 1,600 | 1,508 / 1,600 | 1,508 / 1,600 | 1,508 / 1,600 | 140 / 192 |
| `image.rodata` | 1,532 / 1,600 | 1,524 / 1,600 | 1,524 / 1,600 | 2,116 / 2,240 | 1,472 / 1,536 |
| `image.text` | 26,008 / 26,816 | 22,808 / 23,552 | 22,452 / 23,168 | 21,756 / 22,464 | 31,348 / 32,320 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 400 / 448 | 400 / 448 | 400 / 448 | 400 / 448 | 420 / 448 |
| `core.text` | 8,954 / 9,280 | 8,370 / 8,640 | 8,344 / 8,640 | 8,392 / 8,704 | 10,608 / 10,944 |
| `unit.bss` | 292 / 320 | 292 / 320 | 292 / 320 | 292 / 320 | 292 / 320 |
| `unit.data` | 136 / 192 | 136 / 192 | 136 / 192 | 136 / 192 | 136 / 192 |
| `unit.rodata` | 32 / 64 | 32 / 64 | 32 / 64 | 32 / 64 | 0 / 0 |
| `unit.text` | 1,546 / 1,600 | 1,486 / 1,536 | 1,486 / 1,536 | 1,506 / 1,600 | 1,848 / 1,920 |
| `sizeof.design` | 136 / 192 | 136 / 192 | 136 / 192 | 136 / 192 |  |
| `sizeof.state` | 292 / 320 | 292 / 320 | 292 / 320 | 292 / 320 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.make.measured` | 1,848 / 1,904 | 1,840 / 1,896 | 1,840 / 1,896 | 1,840 / 1,896 |  |
| `stack.make.static` | 1,888 / 1,952 | 1,880 / 1,944 | 1,880 / 1,944 | 1,880 / 1,944 |  |
| `stack.process.measured` | 348 / 360 | 340 / 352 | 340 / 352 | 332 / 344 |  |
| `stack.process.static` | 408 / 424 | 380 / 392 | 384 / 400 | 376 / 392 |  |
| `stack.reset.measured` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `stack.reset.static` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `code.make` | 17,652 / 18,240 | 14,266 / 14,720 | 14,048 / 14,528 | 13,328 / 13,760 |  |
| `code.process` | 3,276 / 3,392 | 1,592 / 1,664 | 1,520 / 1,600 | 1,540 / 1,600 |  |
| `code.reset` | 554 / 576 | 554 / 576 | 482 / 512 | 482 / 512 |  |

Probe `svf`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,784 / 1,856 | 1,784 / 1,856 | 1,784 / 1,856 | 1,784 / 1,856 | 1,052 / 1,088 |
| `image.data` | 1,420 / 1,472 | 1,420 / 1,472 | 1,420 / 1,472 | 1,420 / 1,472 | 56 / 64 |
| `image.rodata` | 140 / 192 | 140 / 192 | 140 / 192 | 140 / 192 | 63 / 128 |
| `image.text` | 10,200 / 10,560 | 8,728 / 9,024 | 8,592 / 8,896 | 8,608 / 8,896 | 9,036 / 9,344 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 768 / 832 | 768 / 832 | 768 / 832 | 768 / 832 | 768 / 832 |
| `unit.data` | 52 / 64 | 52 / 64 | 52 / 64 | 52 / 64 | 52 / 64 |
| `unit.rodata` | 52 / 64 | 52 / 64 | 52 / 64 | 52 / 64 | 52 / 64 |
| `unit.text` | 1,262 / 1,344 | 1,250 / 1,344 | 1,234 / 1,280 | 1,248 / 1,344 | 1,600 / 1,664 |
| `sizeof.design` | 52 / 64 | 52 / 64 | 52 / 64 | 52 / 64 |  |
| `sizeof.state` | 84 / 128 | 84 / 128 | 84 / 128 | 84 / 128 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.post.measured` | 16 / 24 | 16 / 24 | 16 / 24 | 16 / 24 |  |
| `stack.post.static` | 16 / 24 | 16 / 24 | 16 / 24 | 16 / 24 |  |
| `stack.process.measured` | 196 / 208 | 180 / 192 | 180 / 192 | 180 / 192 |  |
| `stack.process.static` | 256 / 264 | 220 / 232 | 224 / 232 | 224 / 232 |  |
| `stack.reset.measured` | 36 / 40 | 36 / 40 | 40 / 48 | 40 / 48 |  |
| `stack.reset.static` | 36 / 40 | 36 / 40 | 40 / 48 | 40 / 48 |  |
| `code.post` | 100 / 128 | 100 / 128 | 92 / 128 | 92 / 128 |  |
| `code.process` | 2,864 / 3,008 | 1,250 / 1,344 | 1,242 / 1,280 | 1,254 / 1,344 |  |
| `code.reset` | 242 / 256 | 242 / 256 | 242 / 256 | 242 / 256 |  |

Probe `octaves`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,564 / 1,664 | 1,564 / 1,664 | 1,564 / 1,664 | 1,564 / 1,664 | 836 / 896 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 168 / 192 | 168 / 192 | 168 / 192 | 168 / 192 | 91 / 128 |
| `image.text` | 9,304 / 9,600 | 8,088 / 8,384 | 7,968 / 8,256 | 8,008 / 8,256 | 8,492 / 8,768 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 548 / 576 | 548 / 576 | 548 / 576 | 548 / 576 | 548 / 576 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 80 / 128 | 80 / 128 | 80 / 128 | 80 / 128 | 80 / 128 |
| `unit.text` | 620 / 640 | 612 / 640 | 612 / 640 | 648 / 704 | 1,328 / 1,408 |
| `sizeof.state` | 32 / 64 | 32 / 64 | 32 / 64 | 32 / 64 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 120 / 128 | 96 / 104 | 96 / 104 | 88 / 96 |  |
| `stack.process.static` | 120 / 128 | 96 / 104 | 96 / 104 | 88 / 96 |  |
| `stack.reset.measured` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |  |
| `stack.reset.static` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |  |
| `code.process` | 2,022 / 2,112 | 636 / 704 | 636 / 704 | 672 / 704 |  |
| `code.reset` | 40 / 64 | 40 / 64 | 40 / 64 | 40 / 64 |  |

Probe `svf_control`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 2,204 / 2,304 | 2,204 / 2,304 | 2,204 / 2,304 | 2,204 / 2,304 | 1,476 / 1,536 |
| `image.data` | 1,484 / 1,536 | 1,484 / 1,536 | 1,484 / 1,536 | 1,484 / 1,536 | 120 / 128 |
| `image.rodata` | 164 / 192 | 164 / 192 | 164 / 192 | 164 / 192 | 87 / 128 |
| `image.text` | 11,096 / 11,456 | 9,496 / 9,792 | 9,368 / 9,664 | 9,412 / 9,728 | 10,508 / 10,880 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 1,188 / 1,280 | 1,188 / 1,280 | 1,188 / 1,280 | 1,188 / 1,280 | 1,188 / 1,280 |
| `unit.data` | 116 / 128 | 116 / 128 | 116 / 128 | 116 / 128 | 116 / 128 |
| `unit.rodata` | 76 / 128 | 76 / 128 | 76 / 128 | 76 / 128 | 76 / 128 |
| `unit.text` | 2,100 / 2,176 | 2,020 / 2,112 | 2,012 / 2,112 | 2,050 / 2,112 | 3,068 / 3,200 |
| `sizeof.design` | 88 / 128 | 88 / 128 | 88 / 128 | 88 / 128 |  |
| `sizeof.state` | 120 / 128 | 120 / 128 | 120 / 128 | 120 / 128 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 408 / 424 | 400 / 416 | 400 / 416 | 392 / 408 |  |
| `stack.process.static` | 552 / 576 | 516 / 536 | 520 / 536 | 520 / 536 |  |
| `stack.reset.measured` | 56 / 64 | 52 / 56 | 56 / 64 | 56 / 64 |  |
| `stack.reset.static` | 56 / 64 | 52 / 56 | 56 / 64 | 56 / 64 |  |
| `code.process` | 3,806 / 3,968 | 2,000 / 2,112 | 1,992 / 2,112 | 2,030 / 2,112 |  |
| `code.reset` | 1,852 / 1,920 | 442 / 512 | 442 / 512 | 450 / 512 |  |

Probe `oscillator`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 2,384 / 2,496 | 2,384 / 2,496 | 2,384 / 2,496 | 2,384 / 2,496 | 1,652 / 1,728 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 216 / 256 | 216 / 256 | 216 / 256 | 216 / 256 | 179 / 192 |
| `image.text` | 11,992 / 12,352 | 10,200 / 10,560 | 10,036 / 10,368 | 10,032 / 10,368 | 14,496 / 14,976 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 1,368 / 1,472 | 1,368 / 1,472 | 1,368 / 1,472 | 1,368 / 1,472 | 1,368 / 1,472 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 128 / 192 | 128 / 192 | 128 / 192 | 128 / 192 | 168 / 192 |
| `unit.text` | 3,026 / 3,136 | 2,782 / 2,880 | 2,770 / 2,880 | 2,762 / 2,880 | 7,228 / 7,488 |
| `sizeof.free_state` | 28 / 64 | 28 / 64 | 28 / 64 | 28 / 64 |  |
| `sizeof.voice_state` | 28 / 64 | 28 / 64 | 28 / 64 | 28 / 64 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.free.measured` | 168 / 176 | 124 / 128 | 124 / 128 | 116 / 120 |  |
| `stack.free.static` | 248 / 256 | 224 / 232 | 224 / 232 | 216 / 224 |  |
| `stack.reset.measured` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.reset.static` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.voice.measured` | 312 / 328 | 216 / 224 | 216 / 224 | 216 / 224 |  |
| `stack.voice.static` | 312 / 328 | 248 / 256 | 248 / 256 | 248 / 256 |  |
| `code.free` | 3,040 / 3,136 | 1,310 / 1,408 | 1,298 / 1,344 | 1,298 / 1,344 |  |
| `code.reset` | 92 / 128 | 92 / 128 | 92 / 128 | 92 / 128 |  |
| `code.voice` | 3,986 / 4,160 | 1,988 / 2,048 | 1,976 / 2,048 | 1,968 / 2,048 |  |

Probe `key`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 2,952 / 3,072 | 2,952 / 3,072 | 2,952 / 3,072 | 2,952 / 3,072 | 2,228 / 2,304 |
| `image.data` | 1,628 / 1,728 | 1,628 / 1,728 | 1,628 / 1,728 | 1,628 / 1,728 | 260 / 320 |
| `image.rodata` | 88 / 128 | 88 / 128 | 88 / 128 | 88 / 128 | 11 / 64 |
| `image.text` | 8,920 / 9,216 | 7,960 / 8,256 | 7,836 / 8,128 | 7,840 / 8,128 | 8,324 / 8,576 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 1,936 / 2,048 | 1,936 / 2,048 | 1,936 / 2,048 | 1,936 / 2,048 | 1,937 / 2,048 |
| `unit.data` | 256 / 320 | 256 / 320 | 256 / 320 | 256 / 320 | 256 / 320 |
| `unit.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.text` | 622 / 704 | 568 / 640 | 572 / 640 | 570 / 640 | 1,264 / 1,344 |
| `sizeof.configuration` | 256 / 320 | 256 / 320 | 256 / 320 | 256 / 320 |  |
| `sizeof.state` | 1,024 / 1,088 | 1,024 / 1,088 | 1,024 / 1,088 | 1,024 / 1,088 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 360 / 376 | 324 / 336 | 328 / 344 | 328 / 344 |  |
| `stack.process.static` | 360 / 376 | 324 / 336 | 328 / 344 | 328 / 344 |  |
| `stack.reset.measured` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `stack.reset.static` | 28 / 32 | 28 / 32 | 32 / 40 | 32 / 40 |  |
| `code.process` | 1,336 / 1,408 | 570 / 640 | 574 / 640 | 570 / 640 |  |
| `code.reset` | 222 / 256 | 222 / 256 | 222 / 256 | 222 / 256 |  |

Probe `midi`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 4,280 / 4,416 | 4,280 / 4,416 | 4,280 / 4,416 | 4,280 / 4,416 | 3,548 / 3,712 |
| `image.data` | 2,596 / 2,688 | 2,596 / 2,688 | 2,596 / 2,688 | 2,596 / 2,688 | 1,228 / 1,280 |
| `image.rodata` | 212 / 256 | 212 / 256 | 212 / 256 | 212 / 256 | 675 / 704 |
| `image.text` | 16,216 / 16,704 | 14,424 / 14,912 | 14,244 / 14,720 | 14,356 / 14,848 | 18,112 / 18,688 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 24 / 64 | 24 / 64 | 24 / 64 | 24 / 64 | 52 / 64 |
| `core.text` | 1,288 / 1,344 | 1,288 / 1,344 | 1,282 / 1,344 | 1,298 / 1,344 | 1,860 / 1,920 |
| `unit.bss` | 3,258 / 3,392 | 3,258 / 3,392 | 3,258 / 3,392 | 3,258 / 3,392 | 3,258 / 3,392 |
| `unit.data` | 1,224 / 1,280 | 1,224 / 1,280 | 1,224 / 1,280 | 1,224 / 1,280 | 1,224 / 1,280 |
| `unit.rodata` | 100 / 128 | 100 / 128 | 100 / 128 | 100 / 128 | 612 / 640 |
| `unit.text` | 5,932 / 6,144 | 5,620 / 5,824 | 5,596 / 5,824 | 5,690 / 5,888 | 8,688 / 8,960 |
| `sizeof.configuration` | 160 / 192 | 160 / 192 | 160 / 192 | 160 / 192 |  |
| `sizeof.state` | 160 / 192 | 160 / 192 | 160 / 192 | 160 / 192 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 368 / 384 | 344 / 360 | 344 / 360 | 336 / 352 |  |
| `stack.process.static` | 416 / 432 | 392 / 408 | 392 / 408 | 392 / 408 |  |
| `stack.receive.measured` | 168 / 176 | 168 / 176 | 168 / 176 | 168 / 176 |  |
| `stack.receive.static` | 216 / 224 | 216 / 224 | 216 / 224 | 216 / 224 |  |
| `stack.reset.measured` | 48 / 56 | 44 / 48 | 48 / 56 | 48 / 56 |  |
| `stack.reset.static` | 48 / 56 | 44 / 48 | 48 / 56 | 48 / 56 |  |
| `code.process` | 7,436 / 7,680 | 5,400 / 5,568 | 5,384 / 5,568 | 5,478 / 5,696 |  |
| `code.receive` | 1,416 / 1,472 | 1,416 / 1,472 | 1,404 / 1,472 | 1,420 / 1,472 |  |
| `code.reset` | 1,916 / 1,984 | 506 / 576 | 506 / 576 | 514 / 576 |  |

Probe `delay_line`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 97,668 / 100,608 | 97,668 / 100,608 | 97,668 / 100,608 | 97,668 / 100,608 | 96,940 / 99,904 |
| `image.data` | 1,420 / 1,472 | 1,420 / 1,472 | 1,420 / 1,472 | 1,420 / 1,472 | 52 / 64 |
| `image.rodata` | 296 / 320 | 296 / 320 | 296 / 320 | 296 / 320 | 215 / 256 |
| `image.text` | 12,248 / 12,672 | 10,456 / 10,816 | 10,284 / 10,624 | 10,256 / 10,624 | 11,084 / 11,456 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 96,652 / 99,584 | 96,652 / 99,584 | 96,652 / 99,584 | 96,652 / 99,584 | 96,652 / 99,584 |
| `unit.data` | 48 / 64 | 48 / 64 | 48 / 64 | 48 / 64 | 48 / 64 |
| `unit.rodata` | 208 / 256 | 208 / 256 | 208 / 256 | 208 / 256 | 200 / 256 |
| `unit.text` | 3,298 / 3,456 | 2,954 / 3,072 | 2,922 / 3,072 | 2,890 / 3,008 | 3,784 / 3,904 |
| `sizeof.state` | 112 / 128 | 112 / 128 | 112 / 128 | 112 / 128 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.make.measured` | 264 / 272 | 176 / 184 | 176 / 184 | 180 / 192 |  |
| `stack.make.static` | 264 / 272 | 176 / 184 | 176 / 184 | 180 / 192 |  |
| `stack.process.measured` | 200 / 208 | 172 / 184 | 172 / 184 | 172 / 184 |  |
| `stack.process.static` | 248 / 256 | 216 / 224 | 216 / 224 | 216 / 224 |  |
| `stack.reset.measured` | 124 / 128 | 124 / 128 | 120 / 128 | 120 / 128 |  |
| `stack.reset.static` | 124 / 128 | 124 / 128 | 120 / 128 | 120 / 128 |  |
| `code.make` | 2,238 / 2,368 | 488 / 512 | 488 / 512 | 492 / 512 |  |
| `code.process` | 3,548 / 3,712 | 2,248 / 2,368 | 2,228 / 2,304 | 2,188 / 2,304 |  |
| `code.reset` | 386 / 448 | 386 / 448 | 374 / 448 | 374 / 448 |  |

Probe `feedback_delay`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 98,192 / 101,184 | 98,192 / 101,184 | 98,192 / 101,184 | 98,192 / 101,184 | 97,460 / 100,416 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 100 / 128 | 100 / 128 | 124 / 128 | 412 / 448 | 304 / 320 |
| `image.text` | 15,000 / 15,488 | 13,272 / 13,696 | 12,768 / 13,184 | 12,400 / 12,800 | 15,756 / 16,256 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 460 / 512 | 380 / 448 | 376 / 448 | 376 / 448 | 420 / 448 |
| `unit.bss` | 97,176 / 100,096 | 97,176 / 100,096 | 97,176 / 100,096 | 97,176 / 100,096 | 97,176 / 100,096 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 8 / 64 | 8 / 64 | 32 / 64 | 32 / 64 | 0 / 0 |
| `unit.text` | 3,122 / 3,264 | 2,792 / 2,880 | 2,756 / 2,880 | 2,772 / 2,880 | 3,796 / 3,968 |
| `sizeof.state` | 128 / 192 | 128 / 192 | 128 / 192 | 128 / 192 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.make.measured` | 384 / 400 | 332 / 344 | 324 / 336 | 324 / 336 |  |
| `stack.make.static` | 392 / 408 | 368 / 384 | 360 / 376 | 360 / 376 |  |
| `stack.process.measured` | 352 / 368 | 240 / 248 | 240 / 248 | 244 / 256 |  |
| `stack.process.static` | 352 / 368 | 240 / 248 | 240 / 248 | 248 / 256 |  |
| `stack.reset.measured` | 84 / 88 | 84 / 88 | 80 / 88 | 80 / 88 |  |
| `stack.reset.static` | 84 / 88 | 84 / 88 | 80 / 88 | 80 / 88 |  |
| `code.make` | 5,192 / 5,376 | 2,986 / 3,136 | 2,630 / 2,752 | 2,290 / 2,368 |  |
| `code.process` | 3,778 / 3,904 | 2,100 / 2,176 | 2,064 / 2,176 | 2,078 / 2,176 |  |
| `code.reset` | 1,224 / 1,280 | 432 / 448 | 412 / 448 | 412 / 448 |  |

Probe `feedback_delay_fixed`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 98,240 / 101,248 | 98,240 / 101,248 | 98,240 / 101,248 | 98,240 / 101,248 | 97,508 / 100,480 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 116 / 128 | 116 / 128 | 116 / 128 | 116 / 128 | 31 / 64 |
| `image.text` | 14,552 / 15,040 | 14,616 / 15,104 | 14,460 / 14,912 | 14,268 / 14,720 | 14,132 / 14,592 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 1,568 / 1,664 | 1,568 / 1,664 | 1,566 / 1,664 | 1,330 / 1,408 | 1,352 / 1,408 |
| `unit.bss` | 97,224 / 100,160 | 97,224 / 100,160 | 97,224 / 100,160 | 97,224 / 100,160 | 97,224 / 100,160 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 28 / 64 | 28 / 64 | 28 / 64 | 28 / 64 | 20 / 64 |
| `unit.text` | 4,294 / 4,480 | 4,314 / 4,480 | 4,314 / 4,480 | 4,358 / 4,544 | 5,300 / 5,504 |
| `sizeof.state` | 176 / 192 | 176 / 192 | 176 / 192 | 176 / 192 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.make.measured` | 420 / 440 | 420 / 440 | 420 / 440 | 412 / 432 |  |
| `stack.make.static` | 420 / 440 | 420 / 440 | 420 / 440 | 412 / 432 |  |
| `stack.process.measured` | 292 / 304 | 308 / 320 | 312 / 328 | 336 / 352 |  |
| `stack.process.static` | 292 / 304 | 308 / 320 | 312 / 328 | 336 / 352 |  |
| `stack.reset.measured` | 84 / 88 | 84 / 88 | 88 / 96 | 88 / 96 |  |
| `stack.reset.static` | 84 / 88 | 84 / 88 | 88 / 96 | 88 / 96 |  |
| `code.make` | 3,396 / 3,520 | 3,396 / 3,520 | 3,388 / 3,520 | 3,178 / 3,328 |  |
| `code.process` | 4,388 / 4,544 | 4,408 / 4,544 | 4,470 / 4,608 | 4,510 / 4,672 |  |
| `code.reset` | 400 / 448 | 400 / 448 | 402 / 448 | 404 / 448 |  |

Probe `multitap`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 98,320 / 101,312 | 98,320 / 101,312 | 98,320 / 101,312 | 98,320 / 101,312 | 97,588 / 100,544 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 160 / 192 | 160 / 192 | 160 / 192 | 160 / 192 | 11 / 64 |
| `image.text` | 13,080 / 13,504 | 11,544 / 11,904 | 11,400 / 11,776 | 11,432 / 11,776 | 13,164 / 13,568 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 312 / 384 | 220 / 256 | 220 / 256 | 220 / 256 | 244 / 256 |
| `unit.bss` | 97,304 / 100,224 | 97,304 / 100,224 | 97,304 / 100,224 | 97,304 / 100,224 | 97,304 / 100,224 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 72 / 128 | 72 / 128 | 72 / 128 | 72 / 128 | 0 / 0 |
| `unit.text` | 2,592 / 2,688 | 2,398 / 2,496 | 2,390 / 2,496 | 2,406 / 2,496 | 3,200 / 3,328 |
| `sizeof.state` | 256 / 320 | 256 / 320 | 256 / 320 | 256 / 320 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.make.measured` | 320 / 336 | 268 / 280 | 268 / 280 | 268 / 280 |  |
| `stack.make.static` | 352 / 368 | 304 / 320 | 304 / 320 | 304 / 320 |  |
| `stack.process.measured` | 280 / 296 | 216 / 224 | 216 / 224 | 216 / 224 |  |
| `stack.process.static` | 280 / 296 | 216 / 224 | 216 / 224 | 216 / 224 |  |
| `stack.reset.measured` | 168 / 176 | 132 / 136 | 136 / 144 | 128 / 136 |  |
| `stack.reset.static` | 168 / 176 | 132 / 136 | 136 / 144 | 128 / 136 |  |
| `code.make` | 3,404 / 3,520 | 1,440 / 1,536 | 1,436 / 1,536 | 1,440 / 1,536 |  |
| `code.process` | 3,260 / 3,392 | 1,712 / 1,792 | 1,704 / 1,792 | 1,712 / 1,792 |  |
| `code.reset` | 1,900 / 1,984 | 576 / 640 | 572 / 640 | 576 / 640 |  |

Probe `multitap_fixed`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 98,352 / 101,312 | 98,352 / 101,312 | 98,352 / 101,312 | 98,352 / 101,312 | 97,620 / 100,608 |
| `image.data` | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 1,372 / 1,472 | 4 / 64 |
| `image.rodata` | 160 / 192 | 160 / 192 | 160 / 192 | 160 / 192 | 11 / 64 |
| `image.text` | 11,800 / 12,160 | 11,928 / 12,288 | 11,824 / 12,224 | 11,688 / 12,096 | 11,092 / 11,456 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 550 / 576 | 550 / 576 | 548 / 576 | 460 / 512 | 544 / 576 |
| `unit.bss` | 97,336 / 100,288 | 97,336 / 100,288 | 97,336 / 100,288 | 97,336 / 100,288 | 97,336 / 100,288 |
| `unit.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.rodata` | 72 / 128 | 72 / 128 | 72 / 128 | 72 / 128 | 0 / 0 |
| `unit.text` | 3,048 / 3,200 | 3,102 / 3,200 | 3,090 / 3,200 | 3,042 / 3,136 | 3,260 / 3,392 |
| `sizeof.state` | 288 / 320 | 288 / 320 | 288 / 320 | 288 / 320 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.make.measured` | 336 / 352 | 336 / 352 | 340 / 352 | 340 / 352 |  |
| `stack.make.static` | 336 / 352 | 336 / 352 | 340 / 352 | 340 / 352 |  |
| `stack.process.measured` | 204 / 216 | 212 / 224 | 216 / 224 | 232 / 240 |  |
| `stack.process.static` | 204 / 216 | 212 / 224 | 216 / 224 | 232 / 240 |  |
| `stack.reset.measured` | 180 / 192 | 180 / 192 | 184 / 192 | 184 / 192 |  |
| `stack.reset.static` | 180 / 192 | 180 / 192 | 184 / 192 | 184 / 192 |  |
| `code.make` | 1,578 / 1,664 | 1,578 / 1,664 | 1,642 / 1,728 | 1,554 / 1,664 |  |
| `code.process` | 2,518 / 2,624 | 2,572 / 2,688 | 2,558 / 2,688 | 2,510 / 2,624 |  |
| `code.reset` | 638 / 704 | 638 / 704 | 640 / 704 | 662 / 704 |  |

Probe `crossover`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 3,856 / 4,032 | 3,856 / 4,032 | 3,856 / 4,032 | 3,856 / 4,032 | 3,124 / 3,264 |
| `image.data` | 1,420 / 1,472 | 1,420 / 1,472 | 1,420 / 1,472 | 1,420 / 1,472 | 52 / 64 |
| `image.rodata` | 1,152 / 1,216 | 1,144 / 1,216 | 1,144 / 1,216 | 1,732 / 1,792 | 1,072 / 1,152 |
| `image.text` | 22,680 / 23,424 | 18,200 / 18,752 | 17,952 / 18,496 | 17,208 / 17,728 | 26,460 / 27,264 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 3,766 / 3,904 | 3,150 / 3,264 | 3,130 / 3,264 | 3,150 / 3,264 | 4,148 / 4,288 |
| `unit.bss` | 2,840 / 2,944 | 2,840 / 2,944 | 2,840 / 2,944 | 2,840 / 2,944 | 2,840 / 2,944 |
| `unit.data` | 48 / 64 | 48 / 64 | 48 / 64 | 48 / 64 | 48 / 64 |
| `unit.rodata` | 52 / 64 | 52 / 64 | 52 / 64 | 52 / 64 | 52 / 64 |
| `unit.text` | 3,804 / 3,968 | 2,538 / 2,624 | 2,538 / 2,624 | 2,538 / 2,624 | 3,720 / 3,840 |
| `sizeof.design` | 48 / 64 | 48 / 64 | 48 / 64 | 48 / 64 |  |
| `sizeof.state` | 140 / 192 | 140 / 192 | 140 / 192 | 140 / 192 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.make.measured` | 1,040 / 1,072 | 1,052 / 1,088 | 1,052 / 1,088 | 1,052 / 1,088 |  |
| `stack.make.static` | 1,240 / 1,280 | 1,192 / 1,232 | 1,192 / 1,232 | 1,200 / 1,240 |  |
| `stack.process.measured` | 160 / 168 | 92 / 96 | 92 / 96 | 92 / 96 |  |
| `stack.process.static` | 160 / 168 | 92 / 96 | 92 / 96 | 92 / 96 |  |
| `stack.process_moving.measured` | 240 / 248 | 156 / 168 | 156 / 168 | 156 / 168 |  |
| `stack.process_moving.static` | 240 / 248 | 156 / 168 | 156 / 168 | 156 / 168 |  |
| `stack.reset.measured` | 44 / 48 | 36 / 40 | 40 / 48 | 40 / 48 |  |
| `stack.reset.static` | 44 / 48 | 40 / 48 | 40 / 48 | 40 / 48 |  |
| `code.make` | 12,240 / 12,608 | 8,826 / 9,152 | 8,688 / 8,960 | 7,944 / 8,192 |  |
| `code.process` | 2,072 / 2,176 | 568 / 640 | 568 / 640 | 564 / 640 |  |
| `code.process_moving` | 3,848 / 3,968 | 1,402 / 1,472 | 1,402 / 1,472 | 1,398 / 1,472 |  |
| `code.reset` | 276 / 320 | 272 / 320 | 272 / 320 | 272 / 320 |  |

Probe `crossover_fixed`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 4,096 / 4,224 | 4,096 / 4,224 | 4,096 / 4,224 | 4,096 / 4,224 | 3,364 / 3,520 |
| `image.data` | 1,420 / 1,472 | 1,420 / 1,472 | 1,420 / 1,472 | 1,420 / 1,472 | 52 / 64 |
| `image.rodata` | 1,152 / 1,216 | 1,144 / 1,216 | 1,144 / 1,216 | 1,732 / 1,792 | 1,072 / 1,152 |
| `image.text` | 26,008 / 26,816 | 23,256 / 24,000 | 23,048 / 23,744 | 22,472 / 23,168 | 39,004 / 40,192 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 3,860 / 4,032 | 3,346 / 3,456 | 3,332 / 3,456 | 3,400 / 3,520 | 4,300 / 4,480 |
| `unit.bss` | 3,080 / 3,200 | 3,080 / 3,200 | 3,080 / 3,200 | 3,080 / 3,200 | 3,080 / 3,200 |
| `unit.data` | 48 / 64 | 48 / 64 | 48 / 64 | 48 / 64 | 48 / 64 |
| `unit.rodata` | 52 / 64 | 52 / 64 | 52 / 64 | 52 / 64 | 52 / 64 |
| `unit.text` | 6,116 / 6,336 | 5,914 / 6,144 | 5,910 / 6,144 | 6,034 / 6,272 | 15,436 / 15,936 |
| `sizeof.design` | 48 / 64 | 48 / 64 | 48 / 64 | 48 / 64 |  |
| `sizeof.state` | 256 / 320 | 256 / 320 | 256 / 320 | 256 / 320 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.make.measured` | 1,032 / 1,064 | 1,024 / 1,056 | 1,024 / 1,056 | 1,008 / 1,040 |  |
| `stack.make.static` | 1,240 / 1,280 | 1,168 / 1,208 | 1,168 / 1,208 | 1,168 / 1,208 |  |
| `stack.process.measured` | 436 / 456 | 452 / 472 | 452 / 472 | 424 / 440 |  |
| `stack.process.static` | 436 / 456 | 452 / 472 | 452 / 472 | 424 / 440 |  |
| `stack.process_moving.measured` | 652 / 672 | 676 / 704 | 676 / 704 | 648 / 672 |  |
| `stack.process_moving.static` | 652 / 672 | 676 / 704 | 676 / 704 | 648 / 672 |  |
| `stack.reset.measured` | 44 / 48 | 44 / 48 | 48 / 56 | 48 / 56 |  |
| `stack.reset.static` | 44 / 48 | 44 / 48 | 48 / 56 | 48 / 56 |  |
| `code.make` | 13,144 / 13,568 | 9,832 / 10,176 | 9,766 / 10,112 | 9,066 / 9,344 |  |
| `code.process` | 2,294 / 2,368 | 2,196 / 2,304 | 2,192 / 2,304 | 2,212 / 2,304 |  |
| `code.process_moving` | 4,820 / 4,992 | 4,722 / 4,864 | 4,788 / 4,992 | 4,796 / 4,992 |  |
| `code.reset` | 276 / 320 | 276 / 320 | 276 / 320 | 276 / 320 |  |

Probe `multiband`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 3,764 / 3,904 | 3,764 / 3,904 | 3,764 / 3,904 | 3,764 / 3,904 | 3,036 / 3,136 |
| `image.data` | 1,444 / 1,536 | 1,444 / 1,536 | 1,444 / 1,536 | 1,444 / 1,536 | 76 / 128 |
| `image.rodata` | 88 / 128 | 88 / 128 | 88 / 128 | 88 / 128 | 11 / 64 |
| `image.text` | 10,712 / 11,072 | 8,856 / 9,152 | 8,728 / 9,024 | 8,792 / 9,088 | 9,708 / 10,048 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 2,748 / 2,880 | 2,748 / 2,880 | 2,748 / 2,880 | 2,748 / 2,880 | 2,748 / 2,880 |
| `unit.data` | 72 / 128 | 72 / 128 | 72 / 128 | 72 / 128 | 72 / 128 |
| `unit.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.text` | 1,816 / 1,920 | 1,372 / 1,472 | 1,372 / 1,472 | 1,430 / 1,536 | 2,528 / 2,624 |
| `sizeof.configuration` | 72 / 128 | 72 / 128 | 72 / 128 | 72 / 128 |  |
| `sizeof.state` | 176 / 192 | 176 / 192 | 176 / 192 | 176 / 192 |  |
| `sizeof.workspace` | 2,572 / 2,688 | 2,572 / 2,688 | 2,572 / 2,688 | 2,572 / 2,688 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.process.measured` | 176 / 184 | 108 / 112 | 108 / 112 | 108 / 112 |  |
| `stack.process.static` | 176 / 184 | 108 / 112 | 108 / 112 | 108 / 112 |  |
| `stack.reset.measured` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `stack.reset.static` | 20 / 24 | 20 / 24 | 24 / 32 | 24 / 32 |  |
| `code.process` | 3,344 / 3,456 | 1,316 / 1,408 | 1,316 / 1,408 | 1,372 / 1,472 |  |
| `code.reset` | 254 / 320 | 254 / 320 | 254 / 320 | 254 / 320 |  |

Probe `filter_bank`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 15,224 / 15,744 | 15,224 / 15,744 | 15,224 / 15,744 | 15,224 / 15,744 | 14,492 / 14,976 |
| `image.data` | 3,260 / 3,392 | 3,260 / 3,392 | 3,260 / 3,392 | 3,260 / 3,392 | 1,892 / 1,984 |
| `image.rodata` | 1,996 / 2,112 | 1,996 / 2,112 | 1,996 / 2,112 | 1,996 / 2,112 | 1,891 / 1,984 |
| `image.text` | 12,632 / 13,056 | 10,776 / 11,136 | 10,588 / 10,944 | 10,612 / 10,944 | 11,596 / 11,968 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 14,208 / 14,656 | 14,208 / 14,656 | 14,208 / 14,656 | 14,208 / 14,656 | 14,208 / 14,656 |
| `unit.data` | 1,888 / 1,984 | 1,888 / 1,984 | 1,888 / 1,984 | 1,888 / 1,984 | 1,940 / 2,048 |
| `unit.rodata` | 1,908 / 1,984 | 1,908 / 1,984 | 1,908 / 1,984 | 1,908 / 1,984 | 1,880 / 1,984 |
| `unit.text` | 3,474 / 3,584 | 3,088 / 3,200 | 3,076 / 3,200 | 3,096 / 3,200 | 4,320 / 4,480 |
| `sizeof.design` | 28 / 64 | 28 / 64 | 28 / 64 | 28 / 64 |  |
| `sizeof.state` | 3,724 / 3,840 | 3,724 / 3,840 | 3,724 / 3,840 | 3,724 / 3,840 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.analyze.measured` | 220 / 232 | 180 / 192 | 184 / 192 | 184 / 192 |  |
| `stack.analyze.static` | 220 / 232 | 180 / 192 | 184 / 192 | 184 / 192 |  |
| `stack.process.measured` | 188 / 200 | 156 / 168 | 160 / 168 | 160 / 168 |  |
| `stack.process.static` | 188 / 200 | 156 / 168 | 160 / 168 | 160 / 168 |  |
| `stack.process_moving.measured` | 392 / 408 | 348 / 360 | 352 / 368 | 352 / 368 |  |
| `stack.process_moving.static` | 392 / 408 | 348 / 360 | 352 / 368 | 352 / 368 |  |
| `stack.reset.measured` | 100 / 104 | 100 / 104 | 104 / 112 | 104 / 112 |  |
| `stack.reset.static` | 100 / 104 | 100 / 104 | 104 / 112 | 104 / 112 |  |
| `code.analyze` | 2,144 / 2,240 | 912 / 960 | 840 / 896 | 852 / 896 |  |
| `code.process` | 1,554 / 1,664 | 448 / 512 | 448 / 512 | 452 / 512 |  |
| `code.process_moving` | 4,576 / 4,736 | 2,644 / 2,752 | 2,560 / 2,688 | 2,564 / 2,688 |  |
| `code.reset` | 364 / 384 | 364 / 384 | 364 / 384 | 364 / 384 |  |

Probe `response`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,016 / 1,088 | 1,016 / 1,088 | 1,016 / 1,088 | 1,016 / 1,088 | 284 / 320 |
| `image.data` | 1,404 / 1,472 | 1,404 / 1,472 | 1,404 / 1,472 | 1,404 / 1,472 | 36 / 64 |
| `image.rodata` | 1,256 / 1,344 | 1,256 / 1,344 | 1,256 / 1,344 | 1,256 / 1,344 | 1,179 / 1,216 |
| `image.text` | 19,544 / 20,160 | 16,920 / 17,472 | 16,736 / 17,280 | 16,716 / 17,280 | 18,508 / 19,072 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.text` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.data` | 32 / 64 | 32 / 64 | 32 / 64 | 32 / 64 | 44 / 64 |
| `unit.rodata` | 1,168 / 1,216 | 1,168 / 1,216 | 1,168 / 1,216 | 1,168 / 1,216 | 1,168 / 1,216 |
| `unit.text` | 10,340 / 10,688 | 8,694 / 8,960 | 8,686 / 8,960 | 8,662 / 8,960 | 11,324 / 11,712 |
| `sizeof.design` | 260 / 320 | 260 / 320 | 260 / 320 | 260 / 320 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.biquad.measured` | 232 / 240 | 184 / 192 | 184 / 192 | 192 / 200 |  |
| `stack.biquad.static` | 288 / 304 | 224 / 232 | 224 / 232 | 232 / 240 |  |
| `stack.controlled.measured` | 284 / 296 | 220 / 232 | 220 / 232 | 220 / 232 |  |
| `stack.controlled.static` | 288 / 304 | 224 / 232 | 224 / 232 | 224 / 232 |  |
| `stack.fir.measured` | 824 / 856 | 820 / 848 | 820 / 848 | 820 / 848 |  |
| `stack.fir.static` | 864 / 896 | 912 / 944 | 912 / 944 | 912 / 944 |  |
| `stack.spectrum.measured` | 232 / 240 | 192 / 200 | 192 / 200 | 192 / 200 |  |
| `stack.spectrum.static` | 232 / 240 | 192 / 200 | 192 / 200 | 192 / 200 |  |
| `stack.svf.measured` | 252 / 264 | 212 / 224 | 212 / 224 | 212 / 224 |  |
| `stack.svf.static` | 288 / 304 | 240 / 248 | 240 / 248 | 248 / 256 |  |
| `code.biquad` | 3,980 / 4,160 | 2,018 / 2,112 | 2,010 / 2,112 | 1,998 / 2,112 |  |
| `code.controlled` | 3,870 / 4,032 | 1,764 / 1,856 | 1,756 / 1,856 | 1,764 / 1,856 |  |
| `code.fir` | 8,182 / 8,448 | 5,598 / 5,824 | 5,522 / 5,696 | 5,506 / 5,696 |  |
| `code.spectrum` | 2,718 / 2,816 | 784 / 832 | 780 / 832 | 800 / 832 |  |
| `code.svf` | 4,314 / 4,480 | 2,170 / 2,240 | 2,162 / 2,240 | 2,150 / 2,240 |  |

Probe `svf_rows`: each cell is the recorded figure / its ceiling, in bytes (start-up functions: a count).

| figure | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `image.bss` | 1,164 / 1,216 | 1,164 / 1,216 | 1,164 / 1,216 | 1,164 / 1,216 | 436 / 512 |
| `image.data` | 1,452 / 1,536 | 1,452 / 1,536 | 1,452 / 1,536 | 1,452 / 1,536 | 84 / 128 |
| `image.rodata` | 460 / 512 | 452 / 512 | 452 / 512 | 1,044 / 1,088 | 952 / 1,024 |
| `image.text` | 22,296 / 22,976 | 19,672 / 20,288 | 19,388 / 20,032 | 18,700 / 19,264 | 23,156 / 23,872 |
| `core.bss` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.data` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `core.rodata` | 336 / 384 | 336 / 384 | 336 / 384 | 336 / 384 | 320 / 384 |
| `core.text` | 8,376 / 8,640 | 7,788 / 8,064 | 7,748 / 8,000 | 7,802 / 8,064 | 9,296 / 9,600 |
| `unit.bss` | 148 / 192 | 148 / 192 | 148 / 192 | 148 / 192 | 148 / 192 |
| `unit.data` | 80 / 128 | 80 / 128 | 80 / 128 | 80 / 128 | 80 / 128 |
| `unit.rodata` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `unit.text` | 1,676 / 1,728 | 1,626 / 1,728 | 1,626 / 1,728 | 1,630 / 1,728 | 2,212 / 2,304 |
| `sizeof.design` | 80 / 128 | 80 / 128 | 80 / 128 | 80 / 128 |  |
| `sizeof.state` | 148 / 192 | 148 / 192 | 148 / 192 | 148 / 192 |  |
| `startup.functions` | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| `startup.stack` | 12 / 16 | 12 / 16 | 12 / 16 | 12 / 16 |  |
| `stack.make.measured` | 1,592 / 1,640 | 1,504 / 1,552 | 1,504 / 1,552 | 1,504 / 1,552 |  |
| `stack.make.static` | 1,648 / 1,704 | 1,528 / 1,576 | 1,528 / 1,576 | 1,528 / 1,576 |  |
| `stack.make_stated.measured` | 880 / 912 | 832 / 864 | 832 / 864 | 824 / 856 |  |
| `stack.make_stated.static` | 1,648 / 1,704 | 1,528 / 1,576 | 1,528 / 1,576 | 1,528 / 1,576 |  |
| `stack.process.measured` | 268 / 280 | 260 / 272 | 260 / 272 | 260 / 272 |  |
| `stack.process.static` | 328 / 344 | 300 / 312 | 304 / 320 | 304 / 320 |  |
| `stack.reset.measured` | 36 / 40 | 36 / 40 | 40 / 48 | 40 / 48 |  |
| `stack.reset.static` | 36 / 40 | 36 / 40 | 40 / 48 | 40 / 48 |  |
| `code.make` | 13,844 / 14,272 | 10,994 / 11,328 | 10,868 / 11,200 | 10,174 / 10,496 |  |
| `code.make_stated` | 13,840 / 14,272 | 10,990 / 11,328 | 10,864 / 11,200 | 10,170 / 10,496 |  |
| `code.process` | 2,966 / 3,072 | 1,296 / 1,344 | 1,296 / 1,344 | 1,300 / 1,344 |  |
| `code.reset` | 250 / 320 | 250 / 320 | 250 / 320 | 250 / 320 |  |
<!-- ceilings:end -->

## The layout benchmark (informational, never a gate)

`bench/layout/` (carried from DspTap's) counts C1's stages in both channel layouts on every
ratchet key, so the layout a stage prefers (PLAN.md section 5.1: interleaved is the default
for every stage with state) has a number per core. It is informational by decision: no
baselines, no tolerance, no failure.

- **Binaries:** `catenae_layout_<kind>_f32_ch<C>_<i|p>`, kind `gain` (0.5, ramping over 96
  frames, set to 0.75 once after reset), `delay` (32 frames), `map` (a halving) or `strip`
  (the three as one chain); C = 1, 2, 6, 12; `i` = one configuration of C channels over
  interleaved frames, `p` = C mono configurations, each with its own state, each over its own
  contiguous channel buffer, `s` = the mono configuration in `planar_section` over the
  interleaved frames, so `p` with the copies out and back in. One channel builds `_i` only.
  16,384 frames per channel in calls of 128, float.
- **What a count is:** the sum over the 128 steps (one call interleaved, C calls planar), each
  inside `catenae_host_counted()` between the call markers: under QEMU the plugin's sum over
  the brackets, on the host callgrind's count inside that function. The input, the checksum
  and start-up are outside it.
- **Agreement:** both layouts of a pair print one checksum when their outputs are
  bit-identical; the job prints `bit-identical` or `DIFFERENT` per pair, and on the host CTest
  pins it (`bench.layout.<pair>_layouts_agree`).
- **The job:** `bench.yml`'s `Layout counts (informational, never a gate)` step, after the
  ratchet's count, `continue-on-error`: `icount.py --prefix catenae_layout_ --report-only`
  prints every count and the table and uploads `layout-<key>.json` in `measured-<key>`.

Every `hexagon` figure of this section is CodeLinaro clang 19.1.5's, in the run each table names.
Bench run [47820068078](https://github.com/tap/catenae/actions/runs/47820068078)'s `layout-hexagon.json`, with 22.1.8, turns no
comparison below: every pair is bit-identical again; planar over interleaved, the gain costs
1.12 to 1.28, the strip 1.38 to 1.47, the biquad 1.24 where it cost 1.28, the FIR 0.68 to 0.98
where it cost 0.79 to 0.99, and the delay, the map, the overdrive and the FFT FIR within 0.06
of the tables; `planar_section` costs from 1.00 to 3.75 times the interleaved form, the biquad's
1.55 to 1.56 where it cost 1.63 to 1.66; and the split form is the dearer, by 4 to 7 % for the
product and 0 to 8 % for the gain, where it was within 4 % either way and from 5 % cheaper to
17 % dearer.

Planar over interleaved (below 1, the mono configurations are cheaper), from Bench run
[45715344934](https://github.com/tap/catenae/actions/runs/45715344934) at `0de8a2b`,
2026-11-25, its `layout-<key>.json` artifacts; every pair bit-identical on every key; `hexagon`
counts packets:

| key | `gain` 2 | `gain` 6 | `gain` 12 | `delay` 2 | `delay` 6 | `delay` 12 | `map` 2 | `map` 6 | `map` 12 | `strip` 2 | `strip` 6 | `strip` 12 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `m4-softfp` | 1.020 | 1.036 | 1.040 | 1.187 | 1.559 | 1.766 | 1.004 | 1.006 | 1.006 | 1.004 | 1.070 | 1.082 |
| `m4f` | 1.103 | 1.189 | 1.212 | 1.306 | 1.486 | 1.653 | 1.018 | 1.026 | 1.028 | 1.023 | 1.282 | 1.344 |
| `m33` | 1.100 | 1.185 | 1.208 | 1.233 | 1.486 | 1.653 | 1.018 | 1.026 | 1.028 | 0.997 | 1.281 | 1.344 |
| `m55` | 1.129 | 1.400 | 1.520 | 1.145 | 2.204 | 4.988 | 1.085 | 1.132 | 1.144 | 1.182 | 1.909 | 2.971 |
| `hexagon` | 1.093 | 1.185 | 1.219 | 1.534 | 1.494 | 1.506 | 0.981 | 0.915 | 0.980 | 1.331 | 1.428 | 1.425 |
| host (x86-64) | 1.316 | 1.626 | 1.749 | 1.827 | 3.490 | 5.792 | 1.076 | 1.110 | 1.121 | 1.614 | 2.553 | 3.215 |

From 6 channels up, interleaved is the cheaper layout for every stage with state (the gain,
the delay and the strip) on every key, by 1.04 to 5.8 times. Stereo is where it is close: the
gain is 2 to 32 % cheaper interleaved on every key, and the mono strip is within 3 % of the
interleaved one on the M4, M4F and M33. The stateless map is within 3 % on the M4, M4F and
M33, up to 14 % in interleaved's favour on the M55 and 12 % on the host, and 2 to 9 % in the
mono maps' favour on Hexagon. The host's ranking is not a Cortex-M's: it puts the 12-channel
delay's mono form at 5.8 times, the M33 at 1.65.

The gain and the strip columns were measured again when `gain`'s steady level moved into a
local and its loop into runs of 16 samples. Before that, in run
[45704804502](https://github.com/tap/catenae/actions/runs/45704804502), the mono gain was 5 %
the cheaper for stereo on the M4F and M33 (0.948, 0.947) and from 1.44 to 1.95 times the
dearer at 6 and 12 channels on every key but the soft-float M4. The delay and the map columns
did not move.

The recursive stage, `butterworth` of order 4 at 0.1 from its table (kind `biquad`), planar over
interleaved from Bench run [45837885047](https://github.com/tap/catenae/actions/runs/45837885047)
at `79b6ad7`, 2026-11-26, every pair bit-identical on every key:

| key | `biquad` 2 | `biquad` 6 | `biquad` 12 |
|---|---:|---:|---:|
| `m4-softfp` | 1.002 | 1.003 | 1.003 |
| `m4f` | 1.017 | 1.019 | 1.020 |
| `m33` | 1.017 | 1.018 | 1.019 |
| `m55` | 1.006 | 1.008 | 1.008 |
| `hexagon` | 1.285 | 1.286 | 1.284 |
| host (x86-64) | 1.027 | 0.998 | 0.999 |

Unlike the stages above, the recursion costs nearly the same in either layout on the Cortex-M
and the host (within 3 %): its block kernel already runs one channel's history at a time in
registers, interleaved or not. Hexagon pays 28 % more for the mono configurations.

The direct-form FIR, `fir` of 63 taps, the low-pass at 0.1 from its table (kind `fir`), planar
over interleaved from Bench run [45866666441](https://github.com/tap/catenae/actions/runs/45866666441)
at `7e711bf`, 2026-11-26, every pair bit-identical on every key:

| key | `fir` 2 | `fir` 6 | `fir` 12 |
|---|---:|---:|---:|
| `m4-softfp` | 0.996 | 1.000 | 1.002 |
| `m4f` | 0.996 | 0.990 | 0.990 |
| `m33` | 0.993 | 0.986 | 0.986 |
| `m55` | 1.000 | 0.989 | 0.990 |
| `hexagon` | 0.989 | 0.791 | 0.800 |
| host (x86-64) | 0.990 | 0.981 | 0.994 |

The FIR runs each channel's history through the whole block before the next channel's, so it
too costs the same in either layout on the Cortex-M and the host (within 2 %); on Hexagon the
mono configurations are about a fifth cheaper at 6 and 12 channels.

The overdrive, `examples/overdrive.h` at C channels (kind `overdrive`), planar over interleaved
from Bench run [45922339828](https://github.com/tap/catenae/actions/runs/45922339828) at
`3d5df56`, 2026-11-27, every pair bit-identical on every key:

| key | `overdrive` 2 | `overdrive` 6 | `overdrive` 12 |
|---|---:|---:|---:|
| `m4-softfp` | 1.007 | 1.017 | 1.019 |
| `m4f` | 1.010 | 1.171 | 1.200 |
| `m33` | 1.002 | 1.157 | 1.205 |
| `m55` | 1.004 | 1.130 | 1.152 |
| `hexagon` | 1.102 | 1.069 | 1.074 |
| host (x86-64) | 0.991 | 1.185 | 1.227 |

For stereo the two layouts cost within 1 % of each other on the Cortex-M and the host, and the
mono configurations 10 % more on Hexagon. From 6 channels up interleaved is the cheaper on every
key: by 13 to 23 % on the M4F, M33, M55 and the host, 7 % on Hexagon and 2 % on the soft-float
M4.

The FFT FIR, `fft_fir` of 255 taps in blocks of 256 in `steady<>` at C channels, from its
spectrum in ROM (kind `fft_fir`), planar over interleaved from Bench run
[46028066821](https://github.com/tap/catenae/actions/runs/46028066821) at `7c0c5ec`,
2026-11-27, every pair bit-identical on every key:

| key | `fft_fir` 2 | `fft_fir` 6 | `fft_fir` 12 |
|---|---:|---:|---:|
| `m4-softfp` | 1.002 | 1.003 | 1.004 |
| `m4f` | 1.037 | 1.076 | 1.078 |
| `m33` | 1.028 | 1.071 | 1.074 |
| `m55` | 0.996 | 1.011 | 1.016 |
| `hexagon` | 1.107 | 1.138 | 1.142 |
| host (x86-64) | 1.022 | 1.029 | 1.039 |

The transforms are the same work in either layout, so the two are close: interleaved is the
cheaper by 3 to 8 % on the M4F and M33, 2 to 4 % on the host, 11 to 14 % on Hexagon, and within
2 % on the soft-float M4 and the M55, where the mono configurations are 0.4 % the cheaper for
stereo. DspTap's spike measured 1.04 to 1.16 for its FFT FIR (PLAN.md section 5.1).

`planar_section` over interleaved (above 1, the section is the dearer), the mono configuration
of each kind over C channels with its copies out and back in, from Bench run
[46037804664](https://github.com/tap/catenae/actions/runs/46037804664) at `b8b01ce`,
2026-11-27, its `layout-<key>.json` artifacts; each cell is C = 2 / 6 / 12, and every section's
output is bit-identical to the interleaved one's on every key:

| kind | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | host (x86-64) |
|---|---:|---:|---:|---:|---:|---:|
| `gain` | 1.30 / 1.32 / 1.32 | 3.59 / 3.62 / 3.69 | 3.59 / 3.62 / 3.69 | 4.01 / 5.88 / 6.44 | 2.69 / 2.82 / 2.86 | 3.82 / 5.76 / 6.28 |
| `delay` | 2.36 / 3.13 / 3.54 | 2.37 / 2.58 / 2.87 | 2.24 / 2.58 / 2.87 | 1.78 / 3.71 / 8.36 | 3.07 / 3.03 / 2.92 | 2.47 / 5.09 / 8.45 |
| `map` | 1.34 / 1.35 / 1.35 | 2.81 / 3.06 / 3.07 | 2.81 / 3.06 / 3.07 | 5.70 / 7.17 / 7.26 | 2.65 / 3.64 / 3.68 | 3.49 / 4.42 / 4.47 |
| `strip` | 1.15 / 1.22 / 1.24 | 1.53 / 1.87 / 1.96 | 1.50 / 1.87 / 1.96 | 1.75 / 3.01 / 4.70 | 1.84 / 1.94 / 1.92 | 2.05 / 3.45 / 4.34 |
| `biquad` | 1.01 / 1.02 / 1.02 | 1.46 / 1.42 / 1.42 | 1.44 / 1.40 / 1.40 | 1.27 / 1.32 / 1.32 | 1.66 / 1.64 / 1.63 | 1.12 / 1.12 / 1.12 |
| `fir` | 1.00 / 1.00 / 1.00 | 1.03 / 1.09 / 1.02 | 1.03 / 1.02 / 1.02 | 1.01 / 1.01 / 1.01 | 1.03 / 1.03 / 1.03 | 1.08 / 1.04 / 1.06 |
| `overdrive` | 1.01 / 1.02 / 1.02 | 1.05 / 1.17 / 1.20 | 1.05 / 1.16 / 1.21 | 1.02 / 1.13 / 1.16 | 1.05 / 1.01 / 1.02 | 1.02 / 1.24 / 1.25 |
| `fft_fir` | 1.00 / 1.01 / 1.01 | 1.09 / 1.12 / 1.13 | 1.08 / 1.11 / 1.12 | 1.03 / 1.04 / 1.05 | 1.09 / 1.11 / 1.12 | 1.05 / 1.06 / 1.07 |

Where a stage's own work is small, the copies are most of what the section does: a gain, a
delay or a map costs 1.3 to 8.5 times its interleaved form, and the strip of the three 1.1 to
4.7 times. Where it is large they are a few per cent: the FIR 1.00 to 1.09, the FFT FIR 1.00 to
1.13, the overdrive 1.01 to 1.25; the biquad sits between, 1.01 to 1.66. So `planar_section`
is for stages written for one channel; a stage written for C channels is the cheaper on every
key, or within 0.4 % (the FIR for stereo on the soft-float M4).

### The split-complex measurement (D25)

`bench/layout/spectrum_main.cpp` counts two loops over a frame of bins: `product`, each bin
times a filter's, (a + ib)(c + id), as the FFT FIR's product writes it; and `gain`, each bin
times a real gain from its power, as a spectral gate's. Each runs over D25's frame, real and
imaginary parts adjacent (`_i`), and over split arrays, each channel's real parts then its
imaginary parts, vDSP's form (`_p`), 128 frames, plain loops compiled under the workload's
flags. Split over D25 (below 1, split is the cheaper), from Bench run
[46037804664](https://github.com/tap/catenae/actions/runs/46037804664), its `layout-<key>.json`
artifacts; `*` marks a pair whose outputs differ:

| loop | bins | channels | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | host (x86-64) |
|---|--:|--:|---:|---:|---:|---:|---:|---:|
| product | 257 | 1 | 0.996 | 0.801 | 0.801 | 1.086 * | 1.036 | 0.403 |
| product | 257 | 2 | 0.985 | 0.801 | 0.801 | 1.084 * | 1.036 | 0.424 |
| product | 1025 | 1 | 0.996 | 0.800 | 0.800 | 1.084 * | 1.001 | 0.397 |
| product | 1025 | 2 | 0.985 | 0.800 | 0.800 | 1.084 * | 1.000 | 0.418 |
| gain | 257 | 1 | 0.989 | 0.963 | 0.963 | 0.963 | 1.065 | 1.033 |
| gain | 257 | 2 | 0.989 | 0.965 | 0.965 | 0.965 | 0.953 | 1.032 |
| gain | 1025 | 1 | 0.989 | 0.965 | 0.965 | 0.965 | 1.165 | 1.031 |
| gain | 1025 | 2 | 0.989 | 0.965 | 0.965 | 0.965 | 0.999 | 1.031 |

The product is 20 % cheaper split on the M4F and M33 (15.0 instructions a bin against 12.0) and
2.4 times on the host, within 4 % either way on the soft-float M4 and Hexagon, and 8 % dearer split
on the M55, where GCC compiles D25's form into MVE's complex multiply-accumulate (VCMLA, fused,
hence the differing outputs) and the split form into separate vector operations. The gain
loop is within 4 % on every Cortex-M and the host, and from 5 % cheaper to 17 % dearer split on
Hexagon. On this measurement the maintainer froze D25 at C4 as it stands (PLAN.md 5.2).

```sh
cmake -S . -B build-17 -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-17
scripts/icount.py --key m33 --build-dir build-17 --plugin /tmp/libinsncount.so --prefix catenae_layout_ --report-only
```

## The link-stage gate

`scripts/link_gate.py` refuses an image that links a software-double or double-`libm` symbol
(D36). It runs on named probe images, one per `float` stage family; the first is C1's,
`catenae_probe_c1`, every C1 stage in one float path (`link_gate.C1ImageHasNoSoftwareDouble`);
then C2's edges (`catenae_probe_c2`, `link_gate.C2ImageHasNoSoftwareDouble`) and the recursive
family, a biquad cascade whose design is a table in ROM with a gain after it
(`catenae_probe_recursive`, `link_gate.RecursiveImageHasNoSoftwareDouble`), and the FIR
family, a 63-tap low-pass from its table with a gain after it (`catenae_probe_fir`,
`link_gate.FirImageHasNoSoftwareDouble`), and the rate family, the overdrive at four times the
rate, whose half-bands are generated constants and whose soft clip is `tanhf`
(`catenae_probe_overdrive`, `link_gate.OverdriveImageHasNoSoftwareDouble`), and the FFT FIR, whose
spectrum is a table in ROM and whose transforms and product are the core's float ones
(`catenae_probe_fft_fir`, `link_gate.FftFirImageHasNoSoftwareDouble`), and the analyzers, the
bus's four meters with the programme meter's design a table in ROM and no reading converted to
decibels on the audio path (`catenae_probe_meters`, `link_gate.MetersImageHasNoSoftwareDouble`), and loudness
and true peak, the K-weighting a table in ROM and the gating's log10 float's
(`catenae_probe_loudness`, `link_gate.LoudnessImageHasNoSoftwareDouble`), and the transform domain, whose
window and transforms are the core's float constants and plan and whose gate's design is a constant
(`catenae_probe_denoise`, `link_gate.DenoiseImageHasNoSoftwareDouble`), and the state-variable filter,
the guide's low-pass from its table and a design posted through a mailbox
(`catenae_probe_svf`, `link_gate.SvfImageHasNoSoftwareDouble`), and the crossover, a static one from
its table and a moving one whose design is made there in float
(`catenae_probe_crossover`, `link_gate.CrossoverImageHasNoSoftwareDouble`), and the same two in Q4.27,
the design made by the same designer in float
(`catenae_probe_crossover_fixed`, `link_gate.CrossoverFixedImageHasNoSoftwareDouble`); an image of both
forms' audio path alone, in `float`, an order with a real pole among it, and in Q4.27, links no function
of the maths library either (`link_gate.CrossoverAudioPathLinksNoMathsLibrary`), and one of two crossovers whose orders have a real
pole, designed there in float, no software double
(`link_gate.CrossoverWithARealPoleHasNoSoftwareDouble`), and the holder of bands, a static multiband of
gains whose crossover is the same table
(`catenae_probe_multiband`, `link_gate.MultibandImageHasNoSoftwareDouble`), and the filter bank, a
static one from its table, a bank that ramps and a third-octave analyzer over the same table
(`catenae_probe_filter_bank`, `link_gate.FilterBankImageHasNoSoftwareDouble`); an image of its two
forms' audio path and the band meter's links no function of the maths library, in `float` or in
`double`, and one of their float designers no software double
(`link_gate.FilterBankAudioPathLinksNoMathsLibrary`, `link_gate.FilterBankDoublePathLinksNoMathsLibrary`,
`link_gate.FilterBankDesignerHasNoSoftwareDouble`), and the reading of a design at a frequency, a point of
each kind in float (`catenae_probe_response`, `link_gate.ResponseImageHasNoSoftwareDouble`), which links
no function of the maths library either (`link_gate.ResponseImageLinksNoMathsLibrary`). The `designers`
probe links `make()` and so its software double on purpose, and the gate does not read it.
It also proves itself on two fixtures on every Arm key (`bench/link_gate/`, CTest label
`link_gate`). On the M55, GCC's default FPU has double precision, so a double product is an
instruction and no symbol: the gate cannot see it there, and a test pins that limit.

Its first run refused the `c1` image on the M4, M4F and M33: `convert`'s rounding truncated
the scaled value to `int64_t`, which on the Cortex-M is libgcc's `__aeabi_f2lz`, written in
software double (19 routines came with it on each of the three; the M55 passed, for the reason
above). The value is below 2^31 in magnitude, so `convert` now truncates to `int32_t`, one FPU
instruction each way, with the same results.

A second gate holds the library to no heap (D22): `link_gate.CoreAndProbesReferenceNoAllocator`
reads the symbols that the compiled core, the handler and every probe's translation unit leave
undefined, and refuses `malloc`, `calloc`, `realloc`, `free`, `aligned_alloc` and every
`operator new` and `delete` (`scripts/link_gate.py --allocators`). It reads objects and not the
linked image, so the C library's own start-up does not count. The `strip_object` probe, the
guide's strawman, puts its strip on the heap on purpose, and `link_gate.TheHeapStrawmanIsRefused`
holds it to being refused, the gate's proof that it sees an allocator where there is one. The
link tests run the same scan over the core and the handler at both check levels on every CMake
leg (`link.no_heap`, `tests/link/CMakeLists.txt`).

```sh
cmake -S . -B build-size -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-size
ctest --test-dir build-size -L link_gate
```

## Recorded

| What | From |
|---|---|
| `baselines.json`, every key; `ceilings.json`, every key but `host` | Bench run [45614209215](https://github.com/tap/catenae/actions/runs/45614209215) at `1cd47fa` (the run names `c4d0c87`, the same tree before the C0a pull request was rebased onto `main`), 2026-11-25: its `measured-<key>` artifacts, copied unchanged, the ceilings computed by `scripts/ceilings.py`'s rule |
| `baselines.json`: `strip_chain` and `strip_graph`, every key | Bench run [45706225434](https://github.com/tap/catenae/actions/runs/45706225434) at `f344455`, 2026-11-25: the counts its six jobs printed, copied unchanged; every other count in that run equal to its baseline. Re-recorded because `gain` now applies its steady level from a local in runs of 16 samples, and the graph's gain node was given the same loops: both strips moved on every key, beyond tolerance on four (`m33`, `m4f`, `hexagon`, and `strip_graph` on `host`). They were first recorded from run [45653902512](https://github.com/tap/catenae/actions/runs/45653902512) at `66debaa` |
| `ceilings.json`: the probe sets `strip`, `strip_object` and `c1`, and `code.version`, every key but `host`; the layout table above | Bench run [45704804502](https://github.com/tap/catenae/actions/runs/45704804502) at `fed09b6`, 2026-11-25 (`workflow_dispatch` on the C1 branch): each figure as its "Sizes, start-up and stack" step printed it, the ceilings computed by `scripts/ceilings.py`'s rule; every figure recorded before it measured equal, every ratchet count equal to its baseline, the link-stage gate's three tests passing on each Arm key; the same toolchain packages as the first run |
| `ceilings.json`: 50 figures of the probe sets `strip` and `c1`, every key but `host`; the layout table above | Bench run [45715344934](https://github.com/tap/catenae/actions/runs/45715344934) at `0de8a2b`, 2026-11-25: its `ceilings-measured-<key>.json` and `layout-<key>.json` artifacts, each figure that differed from its record copied and its ceiling computed by `scripts/ceilings.py`'s rule. Re-recorded because `gain`'s new loops cost code: the strip's `process` reaches 168 more bytes on the M4F and M33 (320 to 488), 208 on the M55 and 196 on the soft-float M4, and its stack is 8 bytes deeper (24 on the soft-float M4), for the counts in the row above. `c1`'s `reset` figures fell in the same run and are recorded as measured. Every ratchet count in that run equal to its baseline |
| `baselines.json`: `edges`, every key; `ceilings.json`: the probe set `c2`, every key but `host` | Bench run [45754937497](https://github.com/tap/catenae/actions/runs/45754937497) at `a1ac08b`, 2026-11-26 (`workflow_dispatch` on the C2 branch `claude/catenae-c2-pack`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied unchanged and the ceilings computed by `scripts/ceilings.py`'s rule. Every other count and figure in that run equal to its record, C++20 and C++23 equal to C++17 on every key, and the link-stage gate's four tests passing on each Arm key, `C2ImageHasNoSoftwareDouble` among them |
| `baselines.json`: `edges`, every key; `ceilings.json`: the probe set `c2`, every key but `host` | Bench run [45759547555](https://github.com/tap/catenae/actions/runs/45759547555) at `316cbfd`, 2026-11-26 (`workflow_dispatch` on `claude/catenae-c2-edges`): its artifacts, copied and computed as in the row above. Re-recorded because C2's second part puts `sanitize`, `mix` and `dither` in the path where the gain was: `edges` costs 41 % more on the M33 (9,195,445 to 12,963,516) and the checksum is now `e4697eabbeb92f5c`. Every other count and figure in that run equal to its record, C++20 and C++23 equal to C++17 on every key, and the link-stage gate passing on each Arm key |
| `baselines.json`: `recursive`, every key, and the five `callmax_design_` workloads, every key but `host`; `ceilings.json`: the probe sets `recursive` and `designers`, every key but `host`; the biquad layout table below | Bench run [45837885047](https://github.com/tap/catenae/actions/runs/45837885047) at `79b6ad7`, 2026-11-26 (`workflow_dispatch` on `claude/catenae-c3-recursive`): its `measured-<key>.json`, `ceilings-measured-<key>.json` and `layout-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The recursive filters' first figures. Every other count and figure in that run equal to its record, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.RecursiveImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `fir_f32`, `fir_f64`, `fir_q15` and `fir_q31`, every key, and the three `callmax_design_fir_` workloads, every key but `host`; `ceilings.json`: the probe set `fir`, and the `designers` probe's figures, every key but `host`; the FIR layout table above | Bench run [45866666441](https://github.com/tap/catenae/actions/runs/45866666441) at `7e711bf`, 2026-11-26 (`workflow_dispatch` on `claude/catenae-c3-fir`): its `measured-<key>.json`, `ceilings-measured-<key>.json` and `layout-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The FIR's first figures; the `designers` probe gained its three FIR calls, so its image, core and unit figures rose (on the M33 `core.text` from 3,968 to 5,500 B, and `unit.bss` from 0 to 8,188 B, the 1,023-tap table and its workspace) and are recorded as measured. Every other count and figure in that run equal to its record, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.FirImageHasNoSoftwareDouble` among its tests |

| `baselines.json`: `fft_f32_512`, `fft_f32_2048`, `fft_f64_512` and `callmax_fft_f32_512`, every key | Bench run [45834933446](https://github.com/tap/catenae/actions/runs/45834933446) at `a23f18f`, 2026-11-26 (`workflow_dispatch` on the C4 FFT branch, the merge of `main` at `10b6fd9`): its `measured-<key>` artifacts, copied unchanged; each FFT workload's checksum the same on all six keys, C++20 and C++23 equal to C++17, and every other count in that run equal to its baseline (C2's `edges` among them). The counts recorded first, from run [45762911188](https://github.com/tap/catenae/actions/runs/45762911188) at `1525e89`, came before the kernel's recursion became a loop (`e7bf0d2`) and before the run-time plans to 2^20 and the static-extent frames (`4989d0e`); this run counted them from 1.33 % below to 2.88 % above those (the M55's `fft_f64_512`), inside the gate, and replaces them |
| `baselines.json`: `overdrive`, `up2_f32`, `down2_f32`, `up2_q15`, `down2_q15`, `up2_q31` and `down2_q31`, every key; `ceilings.json`: the probe set `overdrive`, every key but `host`; the overdrive layout table above | Bench run [45922339828](https://github.com/tap/catenae/actions/runs/45922339828) at `3d5df56`, 2026-11-27 (`workflow_dispatch` on `claude/catenae-c3-rate`): its `measured-<key>.json`, `ceilings-measured-<key>.json` and `layout-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The rate family's first figures, measured with the stack bound's pretend-argument area counted (the overdrive's `process` 352 bytes static and painted on the M33). Every other count and figure in that run equal to its record, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.OverdriveImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `compressor_f32`, `expander_f32`, `limiter_f32` and `dynamics`, every key, and the three `callmax_design_` workloads of the family, every key but `host`; `ceilings.json`: the probe set `dynamics`, and the `designers` probe's figures, every key but `host` | Bench run [46001165800](https://github.com/tap/catenae/actions/runs/46001165800) at `617087a`, 2026-11-27 (`workflow_dispatch` on `claude/catenae-c3-dynamics`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The dynamics family's first figures; the `designers` probe gained its three dynamics calls, so its image, core and unit figures rose (on the M33 `core.text` from 5,500 to 6,876 B) and are recorded as measured. The fixes after it, at `87808ee`, change no code the bench builds. Every other count and figure in that run equal to its record, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.DynamicsImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `fft_fir_f32`, `fir_f32_255`, every key, and `callmax_fft_fir_f32` and `callmax_design_fft_fir_f32_255`, every key but `host`; `ceilings.json`: the probe set `fft_fir`, and the `designers` probe's figures, every key but `host`; the FFT FIR layout table above | Bench run [46028066821](https://github.com/tap/catenae/actions/runs/46028066821) at `7c0c5ec`, 2026-11-27 (`workflow_dispatch` on `claude/catenae-c4-fft-fir`): its `measured-<key>.json`, `ceilings-measured-<key>.json` and `layout-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The FFT FIR's first figures; the `designers` probe gained the spectrum's `make()`, so its image, core and unit figures rose (on the M33 `core.text` from 6,876 to 11,996 B, `unit.bss` from 8,188 to 14,356 B, the spectrum's table and workspace) and are recorded as measured. The run before, [46021806011](https://github.com/tap/catenae/actions/runs/46021806011) at `21b68cb`, printed another checksum for `fft_fir_f32` on the M55 alone: GCC vectorized the product into MVE's fused VCMLA, and the loop is kept scalar under GCC since `7c0c5ec`: no longer vectorized, `fft_fir_f32` rose by 7.4 % on the M55 (22,476,964 to 24,136,464) and 4.3 % on the host (26,811,708 to 27,960,708), by under 0.01 % on the other Arm keys, and its code by 4 B. Every other count and figure in both runs equal to its record, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.FftFirImageHasNoSoftwareDouble` among its tests |
| The `planar_section` and split-complex tables above (no record file moved) | Bench run [46037804664](https://github.com/tap/catenae/actions/runs/46037804664) at `b8b01ce`, 2026-11-27 (`workflow_dispatch` on `claude/catenae-c4-planar`): its `layout-<key>.json` artifacts, the ratios computed from their counts; every section's output and every split pair's but the M55's product bit-identical to its interleaved form, and every count and figure in that run equal to its record |
| `baselines.json`: `meters_f32`, `meters_q15` and `meters_q31`, every key, and `callmax_design_ppm`, every key but `host`; `ceilings.json`: the probe set `meters`, and the `designers` probe's figures, every key but `host` | Bench run [46060474080](https://github.com/tap/catenae/actions/runs/46060474080) at `9831428`, 2026-11-27 (`workflow_dispatch` on `claude/catenae-c5-meters`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The analyzers' first figures; the `designers` probe gained the programme meter's `make()`, so its image, core and unit figures rose (on the M33 `core.text` from 11,996 to 13,428 B) and are recorded as measured. Every other count and figure in that run equal to its record. The `tap` after it gained its own `reset`, the analyzer's or zero, where the run's tap was reset by the traits' zero; Bench run [46065764387](https://github.com/tap/catenae/actions/runs/46065764387) at `aaf4259`, with it, is green against these records, the link-stage gate passing on each Arm key, `link_gate.MetersImageHasNoSoftwareDouble` among its tests. `meters_f32`, every key, and the probe set `meters` are recorded again from Bench run [46072902024](https://github.com/tap/catenae/actions/runs/46072902024) at `17765b9`: the peak meter compares its magnitudes by their bits since (Hexagon's maximum dropped a NaN), 3.9 to 6.2 % fewer instructions for the bus and 32 to 80 B less code in its image, every checksum the same |
| `baselines.json`: `loudness_f32`, `true_peak_q15` and `true_peak_q31`, every key, and `callmax_design_k_weighting`, every key but `host`; `ceilings.json`: the probe set `loudness`, and the `designers` probe's figures, every key but `host` | Bench run [46089381559](https://github.com/tap/catenae/actions/runs/46089381559) at `685c4d6`, 2026-11-28 (`workflow_dispatch` on `claude/catenae-c5-loudness`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. Loudness's and true peak's first figures; the `designers` probe gained the K-weighting's `make()`, so its image, core and unit figures rose (on the M33 `core.text` from 13,428 to 14,712 B) and are recorded as measured, and with them the order-4 Butterworth's `make()`, whose stack rose by 160 B on the M33 (2,008 to 2,168 static): the K-weighting is a second caller of `biquad_design<float, 2>`'s rounding, which GCC then keeps out of line in this image. Every other count and figure in that run equal to its record but the host's `meters_q31`, within the tolerance (21,644,983 recorded, 21,778,545 counted, +0.6 %), and its record kept. The commit after it changes a card's comment only. The link-stage gate passing on each Arm key, `link_gate.LoudnessImageHasNoSoftwareDouble` among its tests |
| `ceilings.json`: the probe set `denoise`, and the `designers` probe's FIR figures, every key but `host` | Bench run [46100237925](https://github.com/tap/catenae/actions/runs/46100237925) at `33b7808`, 2026-11-28 (`workflow_dispatch` on `claude/catenae-c5-stft`): its `ceilings-measured-<key>.json` artifacts, the ceilings computed by `scripts/ceilings.py`'s rule. The transform domain's first figures. The `designers` probe's three FIR `make()` calls fell on every Arm key and are recorded as measured: their I0 series moved into `src/bessel_i0.h`, inline, which the window's Kaiser design shares, and each image is 80 to 208 B smaller (on the M33 `core.text` from 14,712 to 14,520 B) and its stack 8 to 16 B shallower. Every other figure in that run equal to its record, every count but the host's `meters_q31`, within the tolerance as in the run before (+0.6 %), its record kept, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.DenoiseImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `denoise_f32`, every key, and `callmax_denoise_f32`, every key but `host` | Bench run [46102211148](https://github.com/tap/catenae/actions/runs/46102211148) at `08b2f63`, 2026-11-28: its `measured-<key>.json` artifacts, copied unchanged. The run before counted the workload with its tone from `sinf` at start-up, each target's libm shaping its input and checksum; with the tone a table of constants it counted within the tolerance of that run (at most 0.23 %, Hexagon's `denoise_f32`), and these counts are this workload's. The run green against every other record |
| `baselines.json`: `fft_q15_512`, `fft_q31_512`, `stft_q31` and `fft_fir_q31`, every key, and `callmax_fft_q31_512`, `callmax_stft_q31` and `callmax_fft_fir_q31`, every key but `host`; `ceilings.json`: the probe set `fft_fixed`, and the probe set `denoise` re-recorded, every key but `host` | Bench run [46154668754](https://github.com/tap/catenae/actions/runs/46154668754) at `63c40bd`, 2026-11-28 (`workflow_dispatch` on `claude/catenae-c6-profiles`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The fixed-point profiles' first figures. The `denoise` probe's code moved by a few bytes on four keys as the STFT's floating code was restructured beside its fixed-point arithmetic (on the M33 `code.process` from 8,798 to 8,774 B; on Hexagon `image.text` from 20,404 to 20,436 B), every figure below its ceiling, and is recorded as measured; its state is 6,684 B as before, and `denoise_f32` counted and printed as its record on every key. Every other count and figure in that run equal to its record, but the host's `meters_q31` at +0.6 %, within the tolerance as in C5's runs, its record kept; C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.FftFixedImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `recursive_q15`, `recursive_q31`, `ppm_q31` and `loudness_q31`, every key, and the five `callmax_design_q31_` workloads and `callmax_design_k_weighting_q31`, every key but `host`; `ceilings.json`: the probe sets `recursive_fixed` and `designers_fixed`, and the probe set `meters` re-recorded, every key but `host` | Bench run [46172876014](https://github.com/tap/catenae/actions/runs/46172876014) at `0c7b177`, 2026-11-28 (`workflow_dispatch` on `claude/catenae-c6-recursive`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The fixed-point recursion's first figures. The `meters` probe's code moved by a few bytes on two keys as the programme meter's `analyze` came to run one step function a frame (on the M55 `code.process` from 1,992 to 1,996 B; on the soft-float M4 from 3,370 to 3,320 B), every figure below its ceiling, and is recorded as measured; its state is 2,200 B as before. Every other count and figure in that run equal to its record, but the host's `meters_q31` at +0.6 %, within the tolerance as in the runs before it, its record kept; C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.RecursiveFixedImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `dynamics_q31` and `gain_mix_q31`, every key, and the three `callmax_design_q31_` workloads of the dynamics family, every key but `host`; `ceilings.json`: the probe set `dynamics_fixed`, and the probe sets `designers_fixed`, `c2` and `dynamics` re-recorded, every key but `host` | Bench run [46196851470](https://github.com/tap/catenae/actions/runs/46196851470) at `a442d07`, 2026-11-28 (`workflow_dispatch` on `claude/catenae-c6-dynamics`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The fixed-point gain, mix and dynamics' first figures; the `designers_fixed` probe gained the three dynamics `make()` calls, so its image, core and unit figures rose (on the M33 `core.text` from 9,460 to 11,580 B) and are recorded as measured. `c2`'s code moved by 4 B on each Arm key and 8 B on Hexagon as `gain` and `mix` took their fixed-point ramps beside the float ones (on the M33 `code.process` from 780 to 776 B; on Hexagon `unit.text` from 1,744 to 1,752 B), and `dynamics`'s on Hexagon alone as the limiter's frame was split for its fixed-point arithmetic (`image.text` from 12,644 to 12,676 B), every figure below its ceiling, and both are recorded as measured. The run before, [46194972890](https://github.com/tap/catenae/actions/runs/46194972890) at `f38b2cb`, counted the float `limiter_f32` 1.2 % and the strip 0.6 % above their records on the M33 and M4F; `a442d07` restored the frame's order and the workload's per-block level, and this run counts both equal to their records on the M33, M4F and M55 and within 0.03 % on the other keys, the records kept. Every other count and figure in that run equal to its record, but the float designs' `make()`, within 3 instructions, and the host's `meters_q31` at +0.6 %, within the tolerance as in the runs before it, their records kept; C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.DynamicsFixedImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `async_f32`, `async_q15` and `async_q31`, every key, and `callmax_async_pull`, every key but `host` | Bench run [46501240530](https://github.com/tap/catenae/actions/runs/46501240530) at `94c5128`, 2026-11-30 (`workflow_dispatch` on `claude/catenae-c8-junction`): its `measured-<key>.json` artifacts, the counts copied unchanged. The converter's first counts; `async_q15` and `async_q31` print one checksum on all six keys, `async_f32` one on the host and the soft-float M4 and another on the four keys with a float unit or Hexagon's, as `fir_f32` does. Every other count in that run within the tolerance of its record, the records kept, and C++20 and C++23 counted equal to C++17 on every key |
| `baselines.json`: the 21 converter workloads `two_thirds_` to `bridge_down_`, in float, Q15 and Q31, every key, and the four `callmax_` converter workloads, every key but `host`; `ceilings.json`: the probe sets `rational`, `iir` and `bridge`, every key but `host` | Bench run [46637913972](https://github.com/tap/catenae/actions/runs/46637913972) at `df225ba`, 2026-12-01 (`workflow_dispatch` on `claude/catenae-c7-capi`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The synchronous converters' first counts and figures. Run [46629143406](https://github.com/tap/catenae/actions/runs/46629143406) at `7991ddc` counted the same on the five other keys and failed to build Hexagon's, whose clang checks the conversions of every `if constexpr` branch outside a template (`4081f70`). Every other count and figure in that run equal to its record or within the tolerance of it as in the runs before it (the M55's `callmax_design_compressor` and `_expander` at +0.17 %, the host's `meters_q31` at +0.6 %), the records kept; C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.RationalImageHasNoSoftwareDouble`, `link_gate.IirImageHasNoSoftwareDouble` and `link_gate.BridgeImageHasNoSoftwareDouble` among its tests |
| `ceilings.json`: the probe set `async`, every key but `host` | Bench run [46506627307](https://github.com/tap/catenae/actions/runs/46506627307) at `c033ac6`, 2026-11-30 (`workflow_dispatch` on `claude/catenae-c8-junction`): its `ceilings-measured-<key>.json` artifacts, the ceilings computed by `scripts/ceilings.py`'s rule. The converter's first figures. Every other figure in that run equal to its record, every count equal to the row above, and the link-stage gate passing on each Arm key, `link_gate.AsyncImageHasNoSoftwareDouble` among its tests |
| `ceilings.json`: the probe set `fft`, every key but `host` | Bench run [45821938097](https://github.com/tap/catenae/actions/runs/45821938097) at `4989d0e`, 2026-11-26: its `ceilings-measured-<key>.json` artifacts, the ceilings computed by `scripts/ceilings.py`'s rule. Plans made at run time to 2^20 (Q1) widened the kernel's 29 pending entries from 16 to 32 bits, so `forward` and `inverse` reach 56 B more stack on each Arm key (480 B static on the M33, M4F and M55, 568 B on the soft-float M4), and the code figures moved by under 70 B, inside their ceilings, recorded too; every other figure in that run equal to its record (C2's `c2` probe among them), and the link-stage gate's tests passing on each Arm key. The run before, [45771572341](https://github.com/tap/catenae/actions/runs/45771572341) at `e7bf0d2`, recorded the 16-bit list. Run [45834933446](https://github.com/tap/catenae/actions/runs/45834933446) at `a23f18f`, after the merge of `main`, measured every figure of every probe set equal to its record, `c2` among them: the two `scripts/ceilings.py` fixes leave C2's bounds where they were recorded |
| `ceilings.json`: the probe sets `strip`, `c1`, `c2`, `fir` and `recursive`, every key but `host` | Bench run [47425828763](https://github.com/tap/catenae/actions/runs/47425828763) at `76703aa`, 2026-12-04 (`workflow_dispatch` on `claude/catenae-five`): its `ceilings-measured-<key>.json` artifacts, each figure of the five probe sets copied and its ceiling computed by `scripts/ceilings.py`'s rule. Re-recorded because a float `gain` or `mix` now tests whether the level or coefficient it applies is finite when a new one is set, and jumps to the new one if not: each of the five sets holds one, and their code grew (on the M33 the strip's `process` from 488 to 532 B, `c2`'s from 776 to 824 B; on the soft-float M4, whose compares are calls, the strip's from 1,566 to 1,776 B and its stack from 64 to 88 B). `c1`'s `reset` reaches 22 B more code and 16 B more stack on every Arm key (302 to 324 B, and 32 to 48 B on the M33 and M55), as GCC places its callees differently beside the larger `run`. Against `main`'s Bench run [47417577298](https://github.com/tap/catenae/actions/runs/47417577298) at `edd7346`, no figure of another probe set moved, and every count moved by under 0.05 % with every checksum the same, the records kept |
| `ceilings.json`: the probe sets `designers`, `designers_fixed`, `async` and `meters`, every key but `host`, and `dynamics` on `hexagon` | Bench run [47524795174](https://github.com/tap/catenae/actions/runs/47524795174) at `e83d3ba`, 2026-12-05 (`workflow_dispatch` on `claude/catenae-five`): its `ceilings-measured-<key>.json` artifacts, each figure that differed from its record copied and its ceiling computed by `scripts/ceilings.py`'s rule. Re-recorded because the dynamics designers now refuse a compressor whose knee begins, or a limiter whose threshold lies, below -192 dB, in `make()` and `from_table()` and in every format (`a9dc7b0`): the `designers` probe's compressor `make()` reaches 32 B more stack on the M33, M4F and M55 and 40 B more on the soft-float M4 (452 to 484 B static on the M33, 436 to 476 B on the soft-float M4), and its code grew (on the M33 from 6,792 to 6,836 B, on the M55 from 2,700 to 2,808 B, on the soft-float M4 from 6,770 to 7,178 B, where the limiter's stack fell from 364 to 284 B static); `designers_fixed`'s compressor and limiter grew by 8 to 16 B; and on Hexagon the `dynamics` probe's unit grew by 28 B (1,916 to 1,944 B), as the floating detector takes its target itself at a time of 0 and the compressor's reduction is 0 at a ratio of 1. The other figures that differed from their records, `async`, `designers_fixed`'s Butterworth, cookbook and K-weighting `make()`, and `meters` on the soft-float M4 and M55, measured the same in `main`'s Bench run [47507975901](https://github.com/tap/catenae/actions/runs/47507975901) at `fdcbfb0`, below their ceilings, and are recorded as measured. Against that run only the dynamics workloads counted differently, by at most 1.44 % (the M55's `callmax_design_limiter`, 278 to 282) and 0.52 % for `compressor_f32` on Hexagon, every checksum the same; every count within the tolerance of its record (the largest the host's `async_f32` at +2.29 %, counted the same on `main`), the records kept. C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key. The commits after it change tests and these records only |
| `baselines.json`: `iir_up3_f32`, `iir_up3_q15`, `iir_up3_q31`, `iir_down3_f32`, `iir_down3_q15` and `iir_down3_q31`, every key; `ceilings.json`: the probe set `iir_thirdband`, every key but `host` | Bench run [47521691455](https://github.com/tap/catenae/actions/runs/47521691455) at `740b7c8`, 2026-12-05 (the pull request of the recursive stages by 3, merged with `main` at `fdcbfb0`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The stage by 3's first counts and figures. Every other count, checksum and figure in that run equal to `main`'s own Bench run [47507975901](https://github.com/tap/catenae/actions/runs/47507975901) at `fdcbfb0`, so within the tolerance of its record as there, the records kept; C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.IirThirdbandImageHasNoSoftwareDouble` among its 21 tests |
| `baselines.json`: `ramped_biquad_rest` and `ramped_biquad_ramp`, every key | Bench run [47484262634](https://github.com/tap/catenae/actions/runs/47484262634) at `2e7e271`, 2026-12-05 (the run of pull request 43): the counts its six jobs printed, copied unchanged. The ramped biquad's first counts; at rest it prints `recursive`'s checksum on every key. Every other count in that run within the tolerance of its record, `recursive` equal on every key, the records kept, and C++20 and C++23 counted equal to C++17 on every key; the toolchains' versions those of the first run. The run before it, [47471800983](https://github.com/tap/catenae/actions/runs/47471800983) at `ee39788`, counted `ramped_biquad_rest` at 2,620,100 packets on `hexagon`, 1.91 times `recursive`, and within 3.1 % of it on the other five keys: the stage compared its design's rows with the state's through `memcmp`, and that toolchain's C library compares a byte at a time. It now compares them a coefficient at a time (`2e7e271`), and the count there is 1,403,100 |
| `baselines.json`: `svf_1`, `svf_2`, `svf_4`, `svf_ramp_1`, `svf_ramp_2` and `svf_ramp_4`, every key, and `callmax_design_svf` and `callmax_design_svf_double`, every key but `host`; `ceilings.json`: the probe set `svf_float_designer`, and the `designers` probe's figures, every key but `host` | Bench run [47618714793](https://github.com/tap/catenae/actions/runs/47618714793) at `665d97d`, 2026-12-06 (the run of pull request 52): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The state-variable filter's first figures; the `designers` probe gained its two `svf` calls, so its image, core and unit figures rose (on the M33 `core.text` from 14,520 to 27,472 B, the designer in float and in double, and `image.text` from 53,124 to 72,556 B, the maths library's float functions among it) and are recorded as measured. Every other count within the tolerance of its record, the records kept, every figure of another probe set equal to its record, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.SvfFloatDesignerHasNoSoftwareDouble` among its tests |
| `baselines.json`: `recursive_q15_saturating`, `recursive_q31_saturating`, `ramped_biquad_rest_q15`, `ramped_biquad_ramp_q15`, `ramped_biquad_rest_q31` and `ramped_biquad_ramp_q31`, every key | Bench run [47661591160](https://github.com/tap/catenae/actions/runs/47661591160) at `300e354`, 2026-12-06 (the run of pull request 55): its `measured-<key>.json` artifacts, the counts copied unchanged. The first counts of the saturating cascade and of the ramped stage in fixed point; the four that do not ramp print `recursive_q15`'s and `recursive_q31`'s checksums on every key, and each ramp one checksum on every key. Every other count in that run within the tolerance of its record, the records kept, every probe's figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key |
| `baselines.json`: `agc_f32` and `agc_k_f32`, every key, and `callmax_design_agc`, every key but `host`; `ceilings.json`: the probe set `agc`, and the `designers` probe's figures, every key but `host` | Bench run [47717061163](https://github.com/tap/catenae/actions/runs/47717061163) at `70cb6ec`, 2026-12-06 (`workflow_dispatch` on `ccr-f114aaa4-u97zcf`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The leveler's first figures; the `designers` probe gained the leveler's `make()`, so its image, core and unit figures rose (on the M33 `core.text` from 27,472 to 28,212 B and `unit.text` from 9,836 to 10,516 B) and are recorded as measured. Every other count within the tolerance of its record, the records kept (the largest the host's `async_f32` at +2.29 %, as on `main`), every figure of another probe set equal to its record, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.AgcImageHasNoSoftwareDouble` among its tests. The commits after it change the C ABI, the battery, the notebook, the guide and these records, nothing the bench builds |
| `baselines.json`: the fixed-point state-variable filter's 21 workloads, `svf_q15_`, `svf_q31_`, `svf_q4_27_`, `svf_ramp_q15_`, `svf_ramp_q31_`, `svf_ramp_q4_27_` and `svf_jump_q31_` at one, two and four sections, every key, and `callmax_design_svf_q31` and the three `callmax_design_svf_count_` workloads, every key but `host`; `svf_4` and `svf_ramp_2` re-recorded on `m55` | Bench run [47727083376](https://github.com/tap/catenae/actions/runs/47727083376) at `c8da4c9`, 2026-12-07 (`workflow_dispatch` on `claude/svf-fixed-point`): its `measured-<key>.json` artifacts, the counts copied unchanged. The fixed-point stage's first counts, its checksums the same on every key and Q4.27's counts q31's. The M55's two `float` rows had fallen 12.9 % and 13.7 % below their records, past the tolerance, once the stage gained its fixed-point path, their checksums unchanged (Bench run [47651622555](https://github.com/tap/catenae/actions/runs/47651622555) at `9b0e08a` counted the same). Every other count within the tolerance of its record, the records kept, every probe's figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key |
| `baselines.json`: `svf_q15_1`, `svf_q15_2`, `svf_q15_4`, `svf_ramp_q15_1`, `svf_ramp_q15_2` and `svf_ramp_q15_4`, every key, and `callmax_design_svf_q31` and the three `callmax_design_svf_count_` workloads, every key but `host` | Bench run [47764007144](https://github.com/tap/catenae/actions/runs/47764007144) at `5bc387b`, 2026-12-07 (`workflow_dispatch` on `claude/svf-fixed-point`): its `measured-<key>.json` artifacts, the counts copied unchanged. q15 on 32-bit states: its stage 42 to 61 % below its records steady and 28 to 42 % ramping, its checksums new but for four sections steady, which is the 64-bit kernel's to the bit. The q31 designer's counts are 1.5 to 7.3 times their records: `make()` bounds the residue by the output's response to each rounding (`docs/design/svf.md` 10.11), two responses for one section and 26 section-frames a frame for four, beside the count's 1 and 4. Bench run [47748930047](https://github.com/tap/catenae/actions/runs/47748930047) at `d8527a6`, before main was merged, counted the same. Every other count within the tolerance of its record, the records kept, every probe's figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key |
| `baselines.json`: `agc_q31`, every key, and `callmax_design_q31_agc`, every key but `host`; `ceilings.json`: the probe set `agc_fixed`, and the `designers_fixed` probe's figures, every key but `host` | Bench run [47747251111](https://github.com/tap/catenae/actions/runs/47747251111) at `d780b6f`, 2026-12-07 (`workflow_dispatch` on `claude/agc-fixed-point-179661306311973`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The leveler's first fixed-point figures, its checksum and its `make()`'s the same on every key; the `designers_fixed` probe gained the leveler's q31 `make()`, so its image, core and unit figures rose (on the M33 `core.text` from 11,792 to 12,888 B and `unit.text` from 6,084 to 6,520 B) and are recorded as measured. Every other count within the tolerance of its record, the records kept (the largest the host's `async_f32` at +2.29 %, as on `main`), and equal to Bench run 47717061163's but `ramped_biquad`'s, which `main`'s fixed-point ramp, merged between them, moved by at most 1.6 % with the same checksums; every figure of another probe set equal to its record, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.AgcFixedImageHasNoSoftwareDouble` among its tests. The commits after it change the battery, the notebook, the glossary, the guide, the plan and these records and remove the design, nothing the bench builds |
| `baselines.json`: every count of `hexagon`; `ceilings.json`: every figure of `hexagon`; the `hexagon` rows of this file's tables and of the guide's | Bench run [47820068078](https://github.com/tap/catenae/actions/runs/47820068078) at `44b0726`, 2026-12-07 (the run of pull request 60): its `measured-hexagon.json` and `ceilings-measured-hexagon.json`, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. Re-recorded because the key's compiler moved from CodeLinaro clang 19.1.5 to 22.1.8 (`docs/sketches/fixed-ramp/findings.md`, R13). 124 of the 126 counts moved, most of them down: the dynamics designers' `make()` by 46 to 49 % (`callmax_design_limiter` 1,447 to 743 packets), the float dynamics by 37 to 46 % (the strip by 42 %, 107,403,921 to 62,317,567) and `recursive_q15` by 44 %; the most up `guard_band_f32`, 2,271,111 to 2,767,113 (+21.8 %), and `recursive`, `ramped_biquad_rest` and `down2_f32` by 10 to 12 %. Every workload printed the checksum it printed with 19.1.5, the 123 it shares with Bench run [47661591160](https://github.com/tap/catenae/actions/runs/47661591160) and the leveler's three with Bench run [47717061163](https://github.com/tap/catenae/actions/runs/47717061163), so no output's bits moved, and C++20 and C++23 counted equal to C++17. The other keys' counts and figures are not re-recorded: the pull request changes no source the bench builds |
| `baselines.json`: `hexagon`'s 25 fixed-point state-variable filter workloads, `svf_q15_`, `svf_q31_`, `svf_q4_27_`, `svf_ramp_q15_`, `svf_ramp_q31_`, `svf_ramp_q4_27_` and `svf_jump_q31_` at one, two and four sections, `callmax_design_svf_q31` and the three `callmax_design_svf_count_` workloads, and `svf_ramp_2`; the `hexagon` rows of the state-variable filter's tables | Bench run [47861319082](https://github.com/tap/catenae/actions/runs/47861319082) at `925fbe3`, 2026-12-07 (the run of pull request 60 after main's merge): its `measured-hexagon.json`, the counts copied. Main brought the 25 as clang 19.1.5 had counted them (Bench runs 47727083376 and 47764007144); with 22.1.8 they moved by -12.8 % (`svf_q15_2`) to +3.6 % (`callmax_design_svf_count_lowest`), six of them past the tolerance, and `svf_ramp_2`, counted by 22.1.8 at `44b0726` before the stage gained its fixed-point path, rose 5.3 %. Every checksum is the one the other keys print, the 126 shared with Bench run 47820068078 its own, and C++20 and C++23 counted equal to C++17; the ceilings held at every figure |
| `baselines.json`: `hexagon`'s `agc_q31` and `callmax_design_q31_agc`; `ceilings.json`: `hexagon`'s probe sets `agc_fixed` and `designers_fixed`; the `hexagon` cells of the leveler's fixed-point tables | Bench run [47907675227](https://github.com/tap/catenae/actions/runs/47907675227) at `eb25edc`, 2026-12-07 (the run of pull request 60 after main's second merge): its `measured-hexagon.json` and `ceilings-measured-hexagon.json`, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. Main brought them as clang 19.1.5 had measured them (Bench run 47747251111); with 22.1.8 `agc_q31` is 0.6 % lower and `callmax_design_q31_agc` 44 % lower (5,041 to 2,824 packets), and of `designers_fixed`, which gained the leveler's designer, `image.text` is 69,560 bytes against 72,308. Every checksum is the one the other keys print, the 151 shared with Bench run 47861319082 its own, and C++20 and C++23 counted equal to C++17; `designers` and `svf_float_designer` moved by at most 160 bytes a figure, inside their ceilings, and keep their records |
| `ceilings.json`: the probe set `svf`, every key but `host` | Bench run [47857373010](https://github.com/tap/catenae/actions/runs/47857373010) at `3b74a90`, 2026-12-07 (`workflow_dispatch` on `ccr-8b95b4d0-qn12ro`): its `ceilings-measured-<key>.json` artifacts, the ceilings computed by `scripts/ceilings.py`'s rule. The state-variable filter's probe from a table, its first figures, which failed that run's gate for want of a record and are recorded as measured. Every count within the tolerance of its record, the records kept, every figure of another probe set within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.SvfImageHasNoSoftwareDouble` among its tests. The commits after it change the example, the battery, the C ABI and the notebook, nothing the probe builds |
| `baselines.json`: the seven `delay_line_*_f32` scenarios, every key, and `callmax_design_delay_line`, every key but `host`; `ceilings.json`: the probe set `delay_line`, every key but `host` | Bench run [49925911262](https://github.com/tap/catenae/actions/runs/49925911262) at `3c418d5`, 2026-12-16 (the run of pull request 122): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The delay line's first counts and figures, which failed that run's gate for want of a record and are recorded as measured. Every other count within the tolerance of its record, the records kept (the largest the host's `dynamics` at -2.66 %), every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.DelayLineImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `delay_line_hermite_q31`, `_fade_q31`, `_three_q31`, `delay_line_hermite_q15` and `_fade_q15`, every key, and `callmax_design_delay_line_q31`, every key but `host`; `hexagon`'s `delay_line_truncated_f32` and `delay_line_truncated_fade_f32` | Bench run [50058974174](https://github.com/tap/catenae/actions/runs/50058974174) at `9f067d9`, 2026-12-17 (the run of pull request 126): its `measured-<key>.json` artifacts, the counts copied. The delay line's first fixed-point counts, which failed that run's gate for want of a record and are recorded as measured, and Hexagon's two truncated rows, which the read's length taken from its caller improved by 21.67 % and 22.83 % beyond the tolerance and are recorded again. Every other count within the tolerance of its record, the records kept (the largest the host's `dynamics` at -2.66 %), every figure within its ceiling, and C++20 and C++23 counted equal to C++17 on every key |
| `baselines.json`: the seven `feedback_delay_*_f32` scenarios, every key, and `callmax_design_feedback_delay`, every key but `host`; `ceilings.json`: the probe set `feedback_delay`, every key but `host` | Bench run [50179671259](https://github.com/tap/catenae/actions/runs/50179671259) at `be13447`, 2026-12-17 (the run of pull request 141): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The feedback delay's first counts and figures, which failed that run's gate for want of a record and are recorded as measured. Every other count within the tolerance of its record, the records kept (the largest the host's `dynamics` at -2.66 %), every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.FeedbackDelayImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `feedback_delay_hermite_q31`, `_glide_q31`, `_ramp_q31`, `_control_q31`, `feedback_delay_hermite_q15` and `_glide_q15`, every key, and `callmax_design_feedback_delay_q31`, every key but `host`; `hexagon`'s `feedback_delay_truncated_f32`, `_linear_f32`, `_hermite_f32`, `_glide_f32`, `_ramp_f32` and `_control_f32`, and the host's `feedback_delay_control_f32`; `ceilings.json`: the probe set `feedback_delay_fixed`, every key but `host` | Bench run [50288154457](https://github.com/tap/catenae/actions/runs/50288154457) at `1504dd7`, 2026-12-18 (the run of pull request 146): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The feedback delay's first fixed-point counts and figures, which failed that run's gate for want of a record and are recorded as measured, and the float rows that the reads' helpers improved beyond the tolerance, every checksum as before, recorded again: Hexagon's by 4.39 % (the glide) to 10.85 % (truncated), the host's control by 5.39 %. Every other count within the tolerance of its record, the records kept (the largest the host's `dynamics` at -2.66 %), every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.FeedbackDelayFixedImageHasNoSoftwareDouble` among its tests |
| `ceilings.json`: the probe set `feedback_delay_fixed`, every key but `host` | Bench run [50335598205](https://github.com/tap/catenae/actions/runs/50335598205) at `9f0203a`, 2026-12-18 (the run of pull request 146): its `ceilings-measured-<key>.json` artifacts, the figures copied and the ceilings computed by `scripts/ceilings.py`'s rule. That commit takes a running glide's speed to the new glide's scale where a fixed-point design is taken up, outside the frame's loop, which adds 142 to 146 bytes to the call's code on the four Cortex-M keys and 100 to the unit's `.text` on `hexagon`. It took `code.process` past its ceiling on `m4-softfp` (4,226 against 4,224) and on `m55` (4,360 against 4,352), and `unit.text` on `m4-softfp` (4,114 against 4,096), which failed that run's gate on those two keys; the set's `code.process`, `unit.text` and `image.text` are recorded again on every key (`hexagon` has no `code.process`), its other figures as they were. Every count within the tolerance of its record on every key, the records kept (the largest the host's `dynamics` at -2.66 % and `hexagon`'s `feedback_delay_svf_f32` at -2.65 %), and every other figure within its ceiling |
| `baselines.json`: the host's `delay_line_linear_f32`, `delay_line_hermite_f32`, `delay_line_hermite_fade_f32` and `delay_line_hermite_q31`; `m4f`'s `feedback_delay_glide_f32` and `feedback_delay_truncated_f32`; `m33`'s `feedback_delay_glide_f32`; `m55`'s `delay_line_hermite_q15`; `hexagon`'s `delay_line_hermite_fade_f32`, `delay_line_hermite_fade_q15`, `delay_line_hermite_q31`, `delay_line_hermite_three_f32` and `feedback_delay_truncated_f32`; `ceilings.json`: the probe sets `delay_line`, `feedback_delay` and `feedback_delay_fixed` on `m4-softfp` and `m4f` | Bench run [50467760194](https://github.com/tap/catenae/actions/runs/50467760194) at `b512398`, 2026-12-19 (the run of pull request 152): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The pull request holds the feedback delay's read point to its word in `float` and `double`, which raised the glide by 4.42 % on `m4f` and 3.99 % on `m33`, and moves both delays onto the public line, which lowered the other rows by 3.22 % (the host's Hermite fade) to 13.92 % (`hexagon`'s Hermite read in q31), every checksum on every key that of main's Bench run [50453807827](https://github.com/tap/catenae/actions/runs/50453807827); the rows are recorded again. On the two M4 keys the line took the reset's stack past its ceiling in the three probe sets (124 bytes against 120 for `delay_line`, 84 against 80 for the other two) and `delay_line`'s `code.reset` past its own (386 against 384), which failed that run's gate on those keys; the three sets are recorded again there, every figure. Every other count within the tolerance of its record, the records kept (the largest the host's `feedback_delay_glide_f32` at +2.88 % and `m55`'s at +2.86 %), every other figure within its ceiling, and C++20 and C++23 counted equal to C++17 on every key |
| `baselines.json`: the seven `multitap_*_f32` scenarios, every key, and `callmax_design_multitap`, every key but `host`; `ceilings.json`: the probe set `multitap`, every key but `host` | Bench run [50843385032](https://github.com/tap/catenae/actions/runs/50843385032) at `292f993`, 2026-12-21 (the run of pull request 154): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The multitap's first counts and figures, which failed that run's gate for want of a record and are recorded as measured. Every other count within the tolerance of its record, the records kept (the largest the host's `feedback_delay_glide_f32` at +2.88 % and `m55`'s at +2.86 %), every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.MultitapImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `multitap_linear_q31`, `multitap_hermite_q31`, `multitap_glide_linear_q31`, `multitap_glide_hermite_q31`, `multitap_retime_q31`, `multitap_hermite_q15` and `multitap_glide_hermite_q15`, every key, and `callmax_design_multitap_q31`, every key but `host`; `ceilings.json`: the probe set `multitap_fixed`, every key but `host` | Bench run [51475970650](https://github.com/tap/catenae/actions/runs/51475970650) at `8365f76`, 2026-12-24 (the first run of pull request 172): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The multitap's first counts and figures in fixed point, which failed that run's gates for want of a record and are recorded as measured; nothing else failed. Each row prints one checksum on every key that runs it. Every other count within the tolerance of its record, the records kept (the largest the host's `feedback_delay_glide_f32` at +2.88 % and `m55`'s at +2.86 %), every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.MultitapFixedImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `feedback_delay_glide_q31` and `feedback_delay_glide_q15`, every key; `ceilings.json`: the probe set `feedback_delay_fixed` on the four Arm keys and `hexagon` | Bench run [51403090592](https://github.com/tap/catenae/actions/runs/51403090592) at `e4824f3`, 2026-12-23 (pull request 165, with the mend): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The mend makes a speed of 0 that would stay 0 short of the time one unit toward it, a test on every gliding frame in fixed point. Against the run in the row below, which counted the hold alone, the two rows that glide in fixed point moved by -0.52 % (`m4f`'s q31) to +0.43 % (`m33`'s q15) on the four Arm keys and by +1.21 % (q31) and +2.01 % (q15) on the host, inside the tolerance, and are recorded so that each key's record is of the step as it stands; on `hexagon`, whose records were still those of before the hold, they are 6.77 % (q31) and 8.24 % (q15) above them and failed this run's gate, as nothing else did; the mend's part of that is 2.15 % and 4.26 %, against run [51394555029](https://github.com/tap/catenae/actions/runs/51394555029), which counted the hold there. Every checksum is the one it was. The probe's call is 30 to 62 bytes larger with the mend on the Arm keys (on the M33 `code.process` from 4,416 to 4,470 B) and `hexagon`'s unit 132 bytes larger than before the hold, each under its ceiling, and the set is recorded as measured. Every other count within the tolerance of its record, the records kept (the largest the host's `feedback_delay_glide_f32` at +2.88 %, a row neither change touches; between this run and the pull request's earlier ones no other row moved by more than 0.94 %, the host's `feedback_delay_hermite_q15`), every other figure within its ceiling, and C++20 and C++23 counted equal to C++17 on each of the six keys |
| `baselines.json`: `feedback_delay_glide_q31` and `feedback_delay_glide_q15`, every key but `hexagon`; `ceilings.json`: the probe set `feedback_delay_fixed` on the four Arm keys | Bench run [51376635260](https://github.com/tap/catenae/actions/runs/51376635260) at `c747245`, 2026-12-23 (the first run of pull request 165): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The pull request holds the fixed-point glide's step to its words (the point by `glide_moved`, the error by `glide_error`, the new speed to 2^61), which raised the two rows that glide in fixed point by 7.18 % (q31) and 7.53 % (q15) on the host and lowered them by 7.62 % (`m55`'s q31) to 11.69 % (`m33`'s q15) on the four Arm keys, every checksum the one it was; they failed that run's gate and nothing else did, and are recorded again. The probe's call is 98 to 120 bytes larger with the hold (on the M33 `code.process` from 4,314 to 4,416 B), under its ceiling on every key, and the set is recorded as measured, with it the M33's and the M55's reset, 18 and 20 bytes and 8 bytes of stack above its record in this run, as the float probe `feedback_delay`'s reset is, which this change does not touch. Every other count within the tolerance of its record, the records kept (the largest the host's `feedback_delay_glide_f32` at +2.88 %), every other figure within its ceiling, and C++20 and C++23 counted equal to C++17 on each of the five keys. `hexagon`'s job was still building when the next commit was pushed, which ended it; its two rows and its probe set kept their records until the run in the row above counted them |
| `ceilings.json`: the probe set `midi`, every key but `host` | Bench run [50293038462](https://github.com/tap/catenae/actions/runs/50293038462) at `96b3cc0`, 2026-12-18 (`workflow_dispatch` on `cc-midi-pages`): its `ceilings-measured-<key>.json` artifacts, the ceilings computed by `scripts/ceilings.py`'s rule. The voice played from a MIDI queue and the producer's side, its first figures, which failed that run's gate for want of a record and nothing else, and are recorded as measured. Every count within the tolerance of its record, the records kept, every figure of another probe set within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.MidiImageHasNoSoftwareDouble` among its tests. The commits after it change the notebook, the guide, the plan, the example's name for its callback's length and the UART test, nothing the probe builds. Its `stack.process.measured` is of a callback in which no packet falls due, the probe's Note On being due in the buffer after the one it runs; `stack.process.static` bounds the handler too |
| `ceilings.json`: `hexagon`'s probe set `svf` | Bench run [47960778983](https://github.com/tap/catenae/actions/runs/47960778983) at `d5cf264`, 2026-12-08 (the run of pull request 61 after main's merge): its `ceilings-measured-hexagon.json`, the figures copied and the ceilings computed by `scripts/ceilings.py`'s rule. The probe set came measured with clang 19.1.5 (Bench run 47857373010); main's merge moved the key to clang 22.1.8 (pull request 60), with which `image.text` is 9,036 B where it was 9,028 and `image.rodata` 63 B where it was 88, the set's other figures and both ceilings unchanged. Every count within the tolerance of its record, the records kept, every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key |
| `baselines.json`: `tone_f32`, `noise_f32`, `pink_noise_f32` and `pilot_f32`, every key, and `callmax_design_pink_noise`, every key but `host`; `ceilings.json`: the probe set `generators`, and the `designers` probe's figures, every key but `host` | Bench run [47980779055](https://github.com/tap/catenae/actions/runs/47980779055) at `61494f1`, 2026-12-08 (`workflow_dispatch` on `ccr-ccd245b7-spjknc`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The generators' first figures; the `designers` probe gained pink noise's `make()`, so its image, core and unit figures rose (on the M33 `core.text` from 28,212 to 28,876 B and `image.text` from 73,980 to 78,708 B) and are recorded as measured, its other calls' figures moving by at most 44 B. Every other count within the tolerance of its record, the records kept (the largest the host's `async_f32` at +2.29 %, as on `main`); every figure of another probe set within its ceiling, `svf_float_designer`'s moving by at most 160 B and its records kept; C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.GeneratorsImageHasNoSoftwareDouble` among its tests. The commits after it change the guide, the notebooks' style and font, CI's notebooks job and these records, nothing the bench builds |
| `baselines.json`: `fft_f32_960` and `fft_f32_1024`, every key; `ceilings.json`: the probe set `fft_set`, and the `fft` probe's figures, every key but `host` | Bench run [47986160689](https://github.com/tap/catenae/actions/runs/47986160689) at `e7662e3`, 2026-12-08 (the run of pull request 62): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The first counts at 960 and 1024, each with one checksum on every key, 960 at 1.13 (`m4-softfp`) to 1.49 (`hexagon`) times 1024 per N log2 N; the `fft` probe's `make()` builds the mixed lengths' tables too, so its code, core, image and stack figures rose (on the M33 `code.make` from 2,388 to 3,968 B and its static stack from 540 to 828 B) and are recorded as measured. Every other count within the tolerance of its record, the records kept (the largest the host's `async_f32` at +2.29 %, as on `main`); every figure of another probe set within its ceiling, the `fft_fixed` probe's `make_q31` among them once `ba34f7f` took the division out of a power of two's trigonometry (Bench run 47961073548 had counted it at 2,762 B of code and 620 B of stack on the M4F, against ceilings of 2,048 and 608); C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key. The commits after it change these records, the pages that quote them and the coverage job's time limit, nothing the bench builds |
| `baselines.json`: `stft_f32_960`, every key | Bench run [48054125781](https://github.com/tap/catenae/actions/runs/48054125781) at `da20a61`, 2026-12-08 (the run of pull request 64): its `measured-<key>.json` artifacts, the counts copied. The first counts of the STFT pair at 960 by 480, three checksums among the six keys as `denoise_f32` has. Every other count within the tolerance of its record, the records kept (the largest the host's `async_f32` at +2.29 %, as on `main`); every figure within its ceiling; C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key. The commits after it change these records and the pages that quote them, nothing the bench builds |
| `baselines.json`: `control_bare_f32`, `control_chain_f32`, `control_split_1_f32`, `control_split_16_f32` and `control_split_48_f32`, every key | Bench run [48463408036](https://github.com/tap/catenae/actions/runs/48463408036) at `53ed87d`, 2026-12-10 (`workflow_dispatch` on `cc-contract`): its `measured-<key>.json` artifacts, the counts copied. The first counts of a chain with a control, one checksum on every key. Every other count and checksum equal on every key to Bench run [48462528821](https://github.com/tap/catenae/actions/runs/48462528821)'s at `main`'s `f62e3ce`, the same day, so the entries with controls cost a chain that takes none no instruction (an earlier run at `d47a39a`, [48449915529](https://github.com/tap/catenae/actions/runs/48449915529), counted the M55's `svf_4` 23.8 % and `svf_ramp_2` 15.9 % higher, a fixed block's call one inline layer deeper, which `53ed87d` undid); the records kept, each within the tolerance of its record (the largest the host's `async_f32` at +2.29 %, as on `main`). Every figure within its ceiling and equal to that run's, but the `c1` probe's `reset`, 22 B of code smaller and 16 B of stack on every Arm key, the ceilings kept; no state or workspace changed size. C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key. The commits after it change these records, nothing the bench builds |
| `baselines.json`: `octaves_f32`, `octaves_q7_24` and `offset_q7_24`, every key; `ceilings.json`: the probe set `octaves`, every key but `host` | Bench run [48581606621](https://github.com/tap/catenae/actions/runs/48581606621) at `bc2bd09`, 2026-12-10 (`workflow_dispatch` on `cc-units`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The units' stages' first figures. Every other count, checksum and figure equal on every key to Bench run [48571712375](https://github.com/tap/catenae/actions/runs/48571712375)'s at `main`'s `cf8b624`, the same day, so `q7_24` and the stages cost nothing they do not build; C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.OctavesImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `callmax_design_svf_ranged`, `_ranged_double`, `_ranged_q31` and the three `callmax_design_svf_ranged_count_` workloads, every key but `host`; `ceilings.json`: the probe set `svf_control`, every key but `host` | Bench run [48650692988](https://github.com/tap/catenae/actions/runs/48650692988) at `bac143f`, 2026-12-10 (`workflow_dispatch` on `cc-svf-control`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The controlled design's `make()` and the controlled filter's probe, their first figures, each `make()` with one checksum on every key. Its counts of the controlled filter's workloads were not recorded: they made their designs and their controls in the region QEMU counts, which `eb34bb0` took out. Every other count within the tolerance of its record, the records kept (the largest the host's `async_f32` at +2.29 %, as on `main`); every other figure within its ceiling; C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.SvfControlImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: the controlled filter's 27 workloads, `svf_ctl_rest_`, `svf_ctl_slow_` and `svf_ctl_fast_` in `f32`, `q31` and `q15` at one, two and eight channels, and `svf_long_ramp_f32_` and `svf_long_ramp_q31_` at the same, every key | Bench run [48659255941](https://github.com/tap/catenae/actions/runs/48659255941) at `eb34bb0`, 2026-12-10 (`workflow_dispatch` on `cc-svf-control`): its `measured-<key>.json` artifacts, the counts copied. Their first counts, with the stage alone in the counted region; in fixed point each with one checksum on every key, and in `float` two, one where the compiler fuses a multiply-add (the M4F, the M33, the M55 and Hexagon) and one where it does not. Every other count within the tolerance of its record, the records kept (the largest the host's `async_f32` at +2.29 %, as on `main`); every figure within its ceiling, the probe set `svf_control` equal to the run before's; C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key. The commits after it change these records, the pages that quote them and the example's and the C ABI tests' flush-to-zero, nothing the bench builds |
| `baselines.json`: the 25 `oscillator_*_f32` scenarios, every key; `ceilings.json`: the probe set `oscillator`, every key but `host` | Bench run [48702973388](https://github.com/tap/catenae/actions/runs/48702973388) at `20420b4`, 2026-12-11 (the run of pull request 91): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The oscillator's first figures. Every other count, checksum and figure in that run equal to main's Bench run [48688874180](https://github.com/tap/catenae/actions/runs/48688874180) at `1404ed1`, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.OscillatorImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: `deesser_f32` and `deesser_q31`, every key | Bench run [48897040871](https://github.com/tap/catenae/actions/runs/48897040871) at `3d5e153`, 2026-12-11 (`workflow_dispatch` on `cc-key-detector`): its `measured-<key>.json` artifacts, the counts copied. The de-esser's first counts, its q31 checksum one on every key. Every other count within the tolerance of its record, the records kept, every figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key. Bench run [48916820706](https://github.com/tap/catenae/actions/runs/48916820706) at `6245cd6`, the dynamics stages' run split by the detector, counted the de-esser the same on every key but the M55's `deesser_q31` (2,000 fewer), and every other count within the tolerance of its record (Hexagon's `dynamics_q31` 2.05 % fewer), the records kept. The commits after it change tests and these records, nothing the bench builds |
| `baselines.json`: `compressor_key1_f32`, `compressor_key2_f32`, `expander_key1_f32`, `compressor_key1_q31`, `compressor_key2_q31`, `expander_q31`, `expander_key1_q31`, `compressor_key1_q15`, `dynamics_keyed`, `agc_key1_f32` and `agc_key1_q31`, every key, and the counts of `compressor_f32`, `expander_f32`, `dynamics`, `dynamics_q31` and `deesser_q31` named here; `ceilings.json`: `hexagon`'s `dynamics` figures `image.text` and `unit.text` | Bench run [49009343411](https://github.com/tap/catenae/actions/runs/49009343411) at `31c7745`, 2026-12-12 (`workflow_dispatch` on `cc-keyed-stages`): its `measured-<key>.json` and `ceilings-measured-hexagon.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The keyed stages' first counts, each fixed-point checksum one on every key, and `compressor_key2_q31`'s and `expander_key1_q31`'s the same as `compressor_key1_q31`'s and `expander_q31`'s. Counts that moved past the tolerance all fell, their checksums the ones they printed before: `dynamics_q31` by 9.9 % (`host`) to 13.8 % (`m55`) on every key, `hexagon`'s `expander_f32` by 44.4 %, `dynamics` by 13.4 %, `deesser_q31` by 5.7 % and `dynamics_q31` by 4.1 %, and `host`'s `compressor_f32` by 5.4 % and `expander_f32` by 5.3 %: the expander now copies its input open and at rest, and a chunk's filtered detection is held inline. On `hexagon` the `dynamics` probe's `unit.text` rose from 2,096 to 2,284 B, past its ceiling of 2,176, and `image.text` from 11,604 to 11,796 B, and both are recorded as measured; on the Arm keys its figures rose by 4 to 32 B, inside their ceilings, and keep their records. Every other count within the tolerance of its record, the records kept (the largest the host's `async_f32` at +2.29 %, as on `main`), every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key |
| `ceilings.json`: the probe set `key`, every key but `host` | Bench run [49667298123](https://github.com/tap/catenae/actions/runs/49667298123) at `24a3428`, 2026-12-15 (`workflow_dispatch` on `cc-key-pages`): its `ceilings-measured-<key>.json` artifacts, the ceilings computed by `scripts/ceilings.py`'s rule. The probe of the voice-over's two chains, the voice and the music it ducks, its first figures, which failed that run's gate for want of a record and are recorded as measured. Figures of other probe sets that differed from their records, by a few bytes each (the largest Hexagon's `svf_float_designer` `unit.text`, 2,000 to 1,852 B, and `svf_control`'s, 3,068 to 3,196 B), all stood within their ceilings and keep their records. Every count within the tolerance of its record, the records kept, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.KeyImageHasNoSoftwareDouble` among its tests. The commits after it change the notebook, the guide, the plan and these records, nothing the probe builds |
| `ceilings.json`: the probe set `key`, every key but `host` | Bench run [49879716563](https://github.com/tap/catenae/actions/runs/49879716563) at `c18851d`, 2026-12-16 (`workflow_dispatch` on `claude/intelligent-cerf-d0lgxi`): its `ceilings-measured-<key>.json` artifacts, the ceilings computed by `scripts/ceilings.py`'s rule. The probe taken over to the ring modulator's two chains, the low-pass ahead of it and the key's delay, which failed that run's gate on the voice-over's records and are recorded as measured, `sizeof.configuration` in place of `sizeof.design`. Figures of other probe sets that differed from their records, by a few bytes each (the largest Hexagon's `svf_float_designer` `unit.text`, 2,000 to 1,852 B, and `svf_control`'s, 3,068 to 3,196 B, as in the run before), all stood within their ceilings and keep their records. Every count within the tolerance of its record, the records kept, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.KeyImageHasNoSoftwareDouble` among its tests. The commit after it changes the notebook, the guide and the plan, nothing the probe builds |
| `baselines.json`: `queue_push_take`, every key | Bench run [49922774191](https://github.com/tap/catenae/actions/runs/49922774191) at `85fb6b2`, 2026-12-16 (`workflow_dispatch` on `cc-queue`): its `measured-<key>.json` artifacts, the counts copied. The queue's first figures. Every other count and checksum equal on every key to Bench run [49901763417](https://github.com/tap/catenae/actions/runs/49901763417)'s at `main`'s `66bfcfc`, the same day, so the queue costs nothing where it is not built. Each key's gate failed for want of this row's baseline alone; every key counted C++20 and C++23 equal to C++17, the ceilings held, and the link-stage gate passed on each Arm key |
| `baselines.json`: `midi_isr_f32`, `midi_isr_two_f32`, `midi_translate`, `midi_stamp` and `midi_stamp_behind`, every key | Bench run [50065026959](https://github.com/tap/catenae/actions/runs/50065026959) at `4493918`, 2026-12-17 (`workflow_dispatch` on `cc-frame-clock`): its `measured-<key>.json` artifacts, the counts copied. The MIDI queue's producer side, its first figures. Every other count and checksum equal on every key to Bench run [50032410150](https://github.com/tap/catenae/actions/runs/50032410150)'s at `main`'s `f80764e`, the same day. Each key's gate failed for want of these rows' baselines alone; every key counted C++20 and C++23 equal to C++17, the ceilings held, and the link-stage gate passed on each Arm key |
| `baselines.json`: `midi_play_process_f32`, `midi_play_none_f32`, `midi_play_1_f32`, `midi_play_split_1_f32`, `midi_play_16_f32` and `midi_play_split_16_f32`, every key | Bench run [50158465272](https://github.com/tap/catenae/actions/runs/50158465272) at `e5a6db3`, 2026-12-17 (`workflow_dispatch` on `cc-midi-play`): its `measured-<key>.json` artifacts, the counts copied. The helper, its first figures. Every other count and checksum equal on every key to Bench run [50136047379](https://github.com/tap/catenae/actions/runs/50136047379)'s at `main`'s `681de78`, the same day. Each key's gate failed for want of these rows' baselines alone; every key counted C++20 and C++23 equal to C++17, the ceilings held, and the link-stage gate passed on each Arm key |
| `baselines.json`: `midi_play_none_f32`, `midi_play_1_f32` and `midi_play_16_f32`, every key | Bench run [51348446614](https://github.com/tap/catenae/actions/runs/51348446614) at `d2b9e2b8`, 2026-12-23 (`workflow_dispatch` on `audit-midi-response`): its `measured-<key>.json` artifacts, the counts copied. `play` making the chain's whole entry once and its pieces run without the entry's checks. Every other count, and every checksum, these rows' among them, equal on every key to Bench run [51347515081](https://github.com/tap/catenae/actions/runs/51347515081)'s at `main`'s `66129596`, which that commit holds. The gate passed on every key against the earlier records. The probe `midi` differed from that run's by at most 128 bytes a figure, its receiving code 18 to 24 bytes longer on the Cortex-M keys, each within its ceiling, and its records are kept |
| `baselines.json`: `codec_path_f32` and `codec_path_q31`, every key; `ceilings.json`: the probe set `gain_fixed`, and the probe sets `designers` and `designers_fixed` measured again, every key but `host` | Bench run [50377860390](https://github.com/tap/catenae/actions/runs/50377860390) at `2ad2c5d`, 2026-12-18 (`workflow_dispatch` on `claude/intelligent-cerf-d0lgxi`): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The removal of the dynamics: the codec path's first figures, the q31 gain and mix's probe that the dynamics' fixed-point probe left, and the designers' probes without the dynamics' designers. Every other count is within its baseline's margin, as at `fdbd0bb` before it. |
| `ceilings.json`: the probe set `designers`, every key but `host` | Bench run [50440547929](https://github.com/tap/catenae/actions/runs/50440547929) at `883b0b4`, 2026-12-19 (the run of pull request 150): its `ceilings-measured-<key>.json` artifacts, each figure of the set that differed from its record copied and its ceiling computed by `scripts/ceilings.py`'s rule. That change gives `svf_spec`'s members defaults, and with them, whatever their values, GCC at `-Os` keeps `svf_design<S, 4>::from_spec` out of line in the probe where it inlined it before. The probe asks only whether a design was made, so inlined, the design's copy was dropped; out of line it is made. The designer is as it was (`svf_designed` is 1,404 B on the soft-float M4 before and after, by `arm-none-eabi-nm -S -C` over `catenae_stack_designers` built at `294a956` and at `883b0b4`), and the probe's `svf` and `svf_double` calls take 328 to 584 B more stack painted (on the M33 800 to 1,128 B in float and 1,456 to 2,040 B in double) and reach 368 to 460 B more code, the unit's `.rodata` 88 B more, the two specs. The run's gate failed on those figures on the four Cortex-M keys; Hexagon's two figures moved by 32 B and passed. A caller that keeps its design pays less than the probe's figures moved by: the `svf_float_designer` probe, which sets the design it makes, measured 60 B more code for `make` on the M33 in the same run (10,584 to 10,644) and 4 B less stack static, inside its ceilings and not recorded again. Every count within its baseline's margin |
| `baselines.json`: `hexagon`'s 15 workloads of the state-variable filter in q15: `svf_q15_` and `svf_ramp_q15_` at one, two and four sections, and `svf_ctl_rest_q15_`, `svf_ctl_slow_q15_` and `svf_ctl_fast_q15_` at one, two and eight channels | Bench run [52279055194](https://github.com/tap/catenae/actions/runs/52279055194) at `97ef4254`, 2026-12-28 (the first run of pull request 179): its `measured-hexagon.json`, the counts copied. The kernel's frame is split into an advance and a mix, and with it the 15 fell by 0.63 % to 11.53 %, ten of them past the tolerance, every checksum the one it was. The same run counted 14 of `hexagon`'s q31 and Q4.27 workloads of the filter 3.02 % to 5.31 % higher, past the tolerance, and `svf_float_designer`'s `core.rodata` at 132 B against its ceiling of 128: clang 22.1.8 had left the 64-bit advance out of line, and kept two tables of Qs that a header now shares. Neither is recorded. The commit after it has Clang inline that advance and gives the designer its own copies, and with the same toolchain and emulator in a development container every q31 and Q4.27 workload of the filter then counts its record exactly, the q15 ones this run's, and the two tables are gone from the probe's map. On the other five keys every workload was within the tolerance of its record and every figure within its ceiling, the records kept |
| `baselines.json`: the 21 `crossover_*_f32` scenarios, every key, and `callmax_design_crossover`, every key but `host`; `ceilings.json`: the probe set `crossover`, every key but `host` | Bench run [52453364036](https://github.com/tap/catenae/actions/runs/52453364036) at `35ad496f`, 2026-12-29 (the second run of pull request 180): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The crossover's first counts and figures, which failed that run's gates for want of a record and are recorded as measured; nothing else failed. Every other count within the tolerance of its record, the records kept (the largest the host's `feedback_delay_glide_f32` at +2.88 % and `m55`'s at +2.86 %), every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.CrossoverImageHasNoSoftwareDouble` and `link_gate.CrossoverAudioPathLinksNoMathsLibrary` among its tests |
| `baselines.json`: `each_band_4_f32`, `each_band_8_f32`, `multiband_3_f32` and `multiband_5_f32`, every key; `ceilings.json`: the probe set `multiband`, every key but `host` | Bench run [52512098913](https://github.com/tap/catenae/actions/runs/52512098913) at `e6e2f4b5`, 2026-12-29 (pull request 181): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The holder's first counts and figures, which failed that run's gates for want of a record and are recorded as measured; nothing else failed. Every other count within the tolerance of its record, the records kept (the largest `host`'s `feedback_delay_glide_f32` at +2.88 % and `m55`'s `feedback_delay_glide_f32` at +2.86 %), every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.MultibandImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: the eight `filter_bank_*_f32` scenarios, every key, and `callmax_design_filter_bank`, every key but `host`; `ceilings.json`: the probe set `filter_bank`, every key but `host` | Bench run [52677943089](https://github.com/tap/catenae/actions/runs/52677943089) at `bc4cc93a`, 2026-12-30 (pull request 185): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The filter bank's first counts and figures, which failed that run's gates for want of a record and are recorded as measured; nothing else failed. Every other count is what main's last run counted, [52674128324](https://github.com/tap/catenae/actions/runs/52674128324), and within the tolerance of its record, the records kept; every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.FilterBankImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: the four `band_meter_*_f32` scenarios, every key; `ceilings.json`: the probe set `filter_bank` again, every key but `host` | Bench run [52704125502](https://github.com/tap/catenae/actions/runs/52704125502) at `805f0eb4`, 2026-12-30 (pull request 186): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The band meter's first counts, which failed that run's gates for want of a record and are recorded as measured, and the probe's image with the analyzer as a fourth call; nothing else failed. Every other count is the last run's above, and every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.FilterBankImageHasNoSoftwareDouble` and `link_gate.FilterBankDoublePathLinksNoMathsLibrary` among its tests |
| `baselines.json`: `exchange_turns`, every key, and the five `callmax_exchange_*` scenarios, every key but `host` | Bench run [52761743734](https://github.com/tap/catenae/actions/runs/52761743734) at `64a24574`, 2026-12-30 (on demand on the exchange's branch): its `measured-<key>.json` artifacts, the counts copied. The exchange's first counts, which failed that run's gates for want of a record and are recorded as measured; nothing else failed |
| `baselines.json`: the 16 `crossover_*_q4_27` scenarios and `multiband_3_q4_27`, every key, and `callmax_design_crossover_q4_27` and `callmax_design_crossover` again, every key but `host`; `ceilings.json`: the probe set `crossover_fixed`, and the probe set `crossover` again, every key but `host` | Bench run [52806836737](https://github.com/tap/catenae/actions/runs/52806836737) at `dcd66ea5`, 2026-12-30 (pull request 189): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The crossover's first counts and figures in Q4.27, which failed that run's gates for want of a record and are recorded as measured; nothing else failed. The designer, in float still, now makes either format's words, and `callmax_design_crossover` moved by -0.12 % to +1.23 % and the probe `crossover`'s designer by at most 64 bytes a figure, each within its margin, recorded so that the two formats' figures are one run's. Every other count within the tolerance of its record, the records kept (the largest `host`'s `feedback_delay_glide_f32` at +2.88 % and `m55`'s at +2.86 %), every other figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key, `link_gate.CrossoverFixedImageHasNoSoftwareDouble` among its tests |
| `baselines.json`: the nine `crossover_*_f32` scenarios of orders 2, 3 and 16, `crossover_steps_lr8_4_f32` and the three `crossover_*_lr16_4_q4_27`, every key, and `callmax_design_crossover_pole` and `callmax_design_crossover_lr16`, every key but `host` | Bench run [52916046627](https://github.com/tap/catenae/actions/runs/52916046627) at `5d4582a7`, 2026-12-31 (pull request 191): its `measured-<key>.json` artifacts, the counts copied. The crossover's other orders, their first counts, which failed that run's gates for want of a record and are recorded as measured; nothing else failed. Every other count within the tolerance of its record, the records kept (the largest `host`'s `feedback_delay_glide_f32` at +2.88 % and `m55`'s at +2.86 %), every figure within its ceiling, C++20 and C++23 counted equal to C++17 on every key, and the link-stage gate passing on each Arm key |
| `baselines.json`: the biquad's, the K-weighting's, the state-variable filter's and the filter bank's `callmax_design_` scenarios, every key but `host`; `ceilings.json`: the probe sets `designers`, `designers_fixed` and `svf_float_designer`, every key but `host` | Bench run [53116255737](https://github.com/tap/catenae/actions/runs/53116255737) at `2b6035d0`, 2027-01-01 (pull request 200): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The designers read a latency from the words a design holds, by one scan they share, and the floating biquad's residue from its rows: most of their counts fell past the tolerance, and their code and stack rose past their ceilings, which failed that run's gates and are recorded as measured. No checksum moved. Every other count within the tolerance of its record, the records kept (the largest `host`'s `feedback_delay_glide_f32` at +2.88 %, `m4-softfp`'s `feedback_delay_hermite_q31` at -2.48 %; `m4f`'s `feedback_delay_hermite_q15` at -2.82 %; `m33`'s `feedback_delay_control_f32` at -2.48 %; `m55`'s `feedback_delay_glide_f32` at +2.86 %; `hexagon`'s `feedback_delay_svf_f32` at -2.68 %), every other figure within its ceiling, C++20 and C++23 counted equal to C++17, and the link-stage gate passing on each Arm key. |
| `baselines.json`: `ramped_biquad_rest` and `ramped_biquad_ramp`, every key | Bench run [53138221618](https://github.com/tap/catenae/actions/runs/53138221618) at `f154124f`, 2027-01-01 (pull request 201): its `measured-<key>.json` artifacts. In `float` and `double` the ramp reads each coefficient in the frame its product is used and keeps the second frame's rows from before a new filter is taken up, so the ramp's output and count both moved and are recorded as measured; at rest the checksum is `recursive`'s as it was and the count within the tolerance of its record. Every other count within the tolerance of its record, the records kept |
| `baselines.json`: the nine `response_*` and `group_delay_*` scenarios, every key; `ceilings.json`: the probe set `response`, new, and `designers`, `designers_fixed` and `svf_float_designer` again, every key but `host` | Bench run [53174750517](https://github.com/tap/catenae/actions/runs/53174750517) at `b4c68092`, 2027-01-01 (pull request 202): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The rows and the set are new, so that run's gates failed on them, and on the `core.text` of the designers' sets, whose scan now reads the response through the kernel the reading shares: each is recorded as measured. Every other count within the tolerance of its record, the records kept (the largest `m4-softfp`'s `feedback_delay_hermite_q31` at -2.48 %; `m4f`'s `feedback_delay_hermite_q15` at -2.82 %; `m33`'s `feedback_delay_control_f32` at -2.48 %; `m55`'s `feedback_delay_glide_f32` at +2.86 %; `hexagon`'s `feedback_delay_svf_f32` at -2.68 %; `host`'s `feedback_delay_glide_f32` at +2.88 %), every other figure within its ceiling, and the link-stage gate passing on each Arm key. |
| `baselines.json`: the seven `callmax_design_biquad_rows_*` and `callmax_design_svf_rows_*` scenarios, every key but `host`; `ceilings.json`: the probe set `svf_rows`, new, every key but `host` | Bench run [53179439336](https://github.com/tap/catenae/actions/runs/53179439336) at `18cf528c`, 2027-01-01 (pull request 203): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The rows and the set are new, so that run's gates failed on them. Every other count within the tolerance of its record, the records kept (the largest `m4-softfp`'s `feedback_delay_hermite_q31` at -2.48 %; `m4f`'s `feedback_delay_hermite_q15` at -2.82 %; `m33`'s `feedback_delay_control_f32` at -2.48 %; `m55`'s `feedback_delay_glide_f32` at +2.86 %; `hexagon`'s `feedback_delay_svf_f32` at -2.68 %; `host`'s `feedback_delay_glide_f32` at +2.88 %), and the link-stage gate passing on each Arm key. |
| `baselines.json`: `cut_f32`, `cut_ramp_f32`, `cut_q31` and `cut_ramp_q31`, every key, and `callmax_design_cut`, `callmax_design_cut_16` and `callmax_design_q31_cut`, every key but `host`; `ceilings.json`: the probe sets `designers` and `designers_fixed` again, every key but `host` | Bench run [53216168823](https://github.com/tap/catenae/actions/runs/53216168823) at `31e01dca`, 2027-01-01 (pull request 204): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The rows are new, so that run's gates failed on them, and on three figures of `hexagon`'s designers, which now make the odd orders and the high-passes: the `unit.text` of both sets and the `core.rodata` of `designers_fixed`. Every other count within the tolerance of its record, the records kept (the largest `m4-softfp`'s `feedback_delay_hermite_q31` at -2.48 %; `m4f`'s `feedback_delay_hermite_q15` at -2.82 %; `m33`'s `feedback_delay_control_f32` at -2.48 %; `m55`'s `feedback_delay_glide_f32` at +2.86 %; `hexagon`'s `feedback_delay_svf_f32` at -2.68 %; `host`'s `feedback_delay_glide_f32` at +2.88 %), and the link-stage gate passing on each Arm key. |
| `baselines.json`: `svf_3`, `svf_ramp_3`, `svf_q15_3`, `svf_ramp_q15_3`, `svf_q31_3`, `svf_ramp_q31_3`, `svf_idle_f32` and `svf_idle_q31`, every key, and `callmax_design_svf_cut`, `callmax_design_svf_cut_q31`, `callmax_design_q31_cut_100hz`, `callmax_design_q31_cut_20hz`, `callmax_design_svf_cut_q31_100hz` and `callmax_design_svf_cut_q31_20hz`, every key but `host`, with the twelve other `callmax_design_svf` rows again; `ceilings.json`: the probe sets `designers` and `svf_float_designer` again, every key but `host` | Bench run [53228322880](https://github.com/tap/catenae/actions/runs/53228322880) at `5f8113ef`, 2027-01-02 (pull request 205): its `measured-<key>.json` and `ceilings-measured-<key>.json` artifacts, the counts copied and the ceilings computed by `scripts/ceilings.py`'s rule. The rows are new, so that run's gates failed on them, and on sizes of the designer, which now makes a cut of an order its spec states: `svf_float_designer`'s `core.rodata` on every key and its `core.text` on `m4f`, `m33` and `m55`, and `hexagon`'s `core.rodata` of `designers`. The twelve rows recorded again moved by at most 0.61 %, their checksums unchanged. Every other count within the tolerance of its record, the records kept (the largest `m4-softfp`'s `feedback_delay_hermite_q31` at -2.48 %; `m4f`'s `feedback_delay_hermite_q15` at -2.82 %; `m33`'s `feedback_delay_control_f32` at -2.48 %; `m55`'s `feedback_delay_glide_f32` at +2.86 %; `hexagon`'s `feedback_delay_svf_f32` at -2.68 %; `host`'s `feedback_delay_glide_f32` at +2.88 %), and the link-stage gate passing on each Arm key. |

That run's toolchains, from its "Toolchain versions" steps: `arm-none-eabi-gcc` 13.2.1
(Ubuntu's `gcc-arm-none-eabi` 15:13.2.rel1-2) and `qemu-system-arm` 8.2.2 for the Arm keys;
CodeLinaro clang 19.1.5 and `qemu-hexagon` 8.2.2, built with plugins, for `hexagon`; GCC 13.3.0
and valgrind's callgrind for `host`. Every key counted C++20 and C++23 equal to C++17, every
workload's checksum is `94eb5aa73e186ba5`, and the counts equal those measured beforehand in a
development container with the same packages.

| Key | `version` (whole run) | `callmax_version` (worst call) |
|---|--:|--:|
| `m4-softfp` | 31,871 | 9 |
| `m4f` | 31,887 | 9 |
| `m33` | 31,916 | 9 |
| `m55` | 31,921 | 9 |
| `hexagon` | 20,887 packets | 5 |
| `host` | 21,013 (inside `catenae_host_counted()`) | (QEMU keys only) |

The whole-run counts are almost all start-up and the semihosted `printf`: the thousand calls
to `catenae::version()` cost 9 instructions each, a call and a return. They are the harness
proving itself on the first compiled unit, not a cost of the library.

### The strip, as a chain and as a graph

`strip_chain` runs the examples' strip (`examples/strip.h`: a ramping gain, a 32-frame delay
and a halving map, stereo) as a chain over 1000 blocks of 64 frames. `strip_graph` runs the
same arithmetic as three virtual nodes joined at run time (`examples/run_time_graph.h`), the
shape a framework without compile-time joints takes. Both feed the same pseudo-random input and
fold the same two samples of each block into a checksum, and on every key both print
`9edaac15a16f6c7f`: the same output, bit for bit, which `bench/icount/agree.cmake` also pins on
the host. Every key counted C++20 and C++23 equal to C++17. The compilers are those of the
first run above (GCC 13.2.1 for the Arm keys and 13.3.0 for `host`, as the run's configure
steps print them; for `hexagon` CodeLinaro clang 22.1.8, pinned by its SHA256, in Bench run
[47820068078](https://github.com/tap/catenae/actions/runs/47820068078)).

| Key | `strip_chain` | `strip_graph` | chain less graph |
|---|--:|--:|--:|
| `m4-softfp` | 23,888,126 | 23,446,864 | +441,262 (+1.9 %) |
| `m4f` | 3,592,666 | 3,453,400 | +139,266 (+4.0 %) |
| `m33` | 3,656,695 | 3,453,430 | +203,265 (+5.9 %) |
| `m55` | 2,339,702 | 2,440,434 | -100,732 (-4.1 %) |
| `hexagon` | 993,152 packets | 1,096,889 packets | -103,737 (-9.5 %) |
| `host` | 2,711,175 | 3,051,166 | -339,991 (-11.1 %) |

A QEMU key's count is the whole run, start-up, input, checksum and `printf` included; the
`host` count is the loop alone (`catenae_host_counted()`). Those parts are the same in both
binaries, so the difference is the strip's alone. On the Cortex-M cores the two cost about
the same, within 6 % either way; on Hexagon and the host the chain is the cheaper. What the
graph gives up is not speed: a node whose channel count differs from the one before it is
found when it is connected, as the program runs (`graph::connect` returns false), where the
chain refuses it when its type is formed, before the program exists.

### The edges

`edges` runs C2's path, the `c2` probe's (`bench/probe/c2_probe.cpp`), over 1000 blocks of 64
frames: 24-bit packed stereo unpacked to `q31` and converted to `float`; sanitized, mixed
through a crossfeed matrix and dithered at 24 bits; and converted back and packed. It folds the first and last bytes of each block into a checksum,
`e4697eabbeb92f5c` on every key. The compiled loops it calls are two of `src/wire.cpp`'s twenty
(`core.text` in the `c2` table above). Every key counted C++20 and C++23 equal to C++17.

| Key | `edges` |
|---|--:|
| `m4-softfp` | 83,590,529 |
| `m4f` | 13,090,510 |
| `m33` | 12,963,516 |
| `m55` | 11,819,295 |
| `hexagon` | 6,251,590 packets |
| `host` | 13,072,650 (inside `catenae_host_counted()`) |

### The recursive filters

`recursive` runs the `recursive` probe's path (`bench/probe/recursive_probe.cpp`) over 1000
blocks of 64 stereo frames: the order-4 Butterworth at 0.1 from its table
(`examples/lowpass_table.h`) and a gain. It folds the first and last samples of each block into
a checksum: `9c50ad246f351745` where the compiler fuses no multiply-add (the soft-float M4,
x86-64), `adc3c78fb10efbd9` where it does (the M4F, M33, M55 and Hexagon), the header kernel
compiled under the workload's flags as the stage's card says. Every key counted C++20 and C++23
equal to C++17.

| Key | `recursive` |
|---|--:|
| `m4-softfp` | 121,018,351 |
| `m4f` | 4,198,120 |
| `m33` | 4,325,126 |
| `m55` | 3,698,128 |
| `hexagon` | 1,507,908 packets |
| `host` | 5,887,167 (inside `catenae_host_counted()`) |

### The ramped biquad

`ramped_biquad_rest` and `ramped_biquad_ramp` run the `recursive` workload's path with
`ramped_butterworth<float, 2, 4>` where its `butterworth` is (`bench/icount/recursive_main.cpp`):
the same table at 0.1, a ramp of 64 frames, the gain, and 1000 blocks of 64 stereo frames. At
rest the filter is never changed, and the checksum is `recursive`'s on every key (hosted,
`bench.ramped_biquad_at_rest_is_recursive` runs the two and compares what they print). The ramp
gives the stage a new filter before every block, the Butterworth at 0.05 and the one at 0.1 in
turn, both constant tables, so every frame is a ramp's and a ramp starts with every block. Its
checksum is `dcba29aadcc7b474` where the compiler fuses no multiply-add (the soft-float M4,
x86-64) and `639db09df9a43d89` where it does (the M4F, M33, M55 and Hexagon). Every key counted
C++20 and C++23 equal to C++17.

| Key | `recursive` | `ramped_biquad_rest` | `ramped_biquad_ramp` |
|---|--:|--:|--:|
| `m4-softfp` | 121,017,351 | 121,194,440 | 181,831,909 |
| `m4f` | 4,197,123 | 4,259,209 | 6,617,246 |
| `m33` | 4,325,129 | 4,390,214 | 6,926,249 |
| `m55` | 3,698,135 | 3,759,217 | 6,519,239 |
| `hexagon` | 1,507,908 packets | 1,544,076 packets | 2,794,087 packets |
| `host` | 5,887,167 | 5,932,167 | 9,499,679 |

At rest a call costs 45 instructions more than `biquad`'s on x86-64, 61 to 65 on the three keys
with a float unit (1.5 % of the M33's block), 177 on the soft-float M4 and 36 packets on
Hexagon: what it takes to see that the design's ten coefficients are the state's. In a ramp a
stereo frame costs 108.2 instructions on the M33 where it costs 68.6 at rest, the gain and the
block's new design among them; the whole workload costs 1.50 to 1.73 times the one at rest on
the Arm keys, 1.8 times on Hexagon and 1.6 on x86-64. The counts are Bench run
[53138221618](https://github.com/tap/catenae/actions/runs/53138221618)'s, the ramp reading each coefficient
in the frame its product is used.

### A cut of an odd order

`cut_f32` runs `butterworth<float, 2, 3>` over the `recursive` workload's 1,000 buffers of 64 stereo
frames, a high-pass at 0.1 whose first section has one pole and runs as the other does; `cut_ramp_f32`
is the same filter as `ramped_butterworth` with a ramp of 64 frames and a new filter before every
buffer, 0.05 and 0.1 by turns, so that every frame is a ramp's; `cut_q31` and `cut_ramp_q31` are both in
q31 (`bench/icount/cuts_main.cpp`, its designs constants). `callmax_design_cut` and
`callmax_design_q31_cut` count the worst of twenty `from_spec()` calls of `butterworth_design<S, 8>`, a
high-pass of order 1, 3, 5, 7 and 8 by the spec's `order` at 0.45 / 2, 4, 8 and 16, and
`callmax_design_cut_16` the worst of the same of `butterworth_design<float, 16>` at orders 9, 11, 13, 15
and 16 (`bench/icount/design_main.cpp`, QEMU keys only): an odd order's designs cost more than an even
one's, which `callmax_design_butterworth_8` and `_16` count.
The designs' checksums are the same on every key, `63c2723af406db06`, `6f646660014c58bf` and
`a16723efb8111130` in that order, and so are the q31 rows', `aa50c37ddd7e07f0` and, in a ramp,
`566aa079b4ea1bc3`; the `float` rows' are `748f6b687ac1b086` and `112d3ae0dd9defda` where the compiler
fuses a multiply and an add, and `bb15e25bf2ebc30f` and `bb5d4a32d4bdd289` on `m4-softfp` and `host`.

The counts, from Bench run [53216168823](https://github.com/tap/catenae/actions/runs/53216168823), C++20 and C++23 counted equal to C++17:

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `cut_f32` | 107,374,610 | 3,760,108 | 3,890,114 | 3,550,116 | 1,327,903 packets | 5,719,166 |
| `cut_ramp_f32` | 162,474,768 | 6,348,229 | 6,548,234 | 6,429,237 | 2,609,085 packets | 9,552,182 |
| `cut_q31` | 37,103,277 | 37,230,288 | 37,871,293 | 37,241,295 | 7,321,107 packets | 16,515,412 |
| `cut_ramp_q31` | 51,083,244 | 53,011,255 | 54,260,255 | 55,546,762 | 10,991,735 packets | 30,977,656 |
| `callmax_design_cut` | 6,994,511 | 6,864,334 | 6,845,188 | 304,296 | 437,156 packets |  |
| `callmax_design_cut_16` | 25,702,865 | 25,451,737 | 25,459,939 | 1,123,818 | 1,742,267 packets |  |
| `callmax_design_q31_cut` | 25,184,613 | 25,011,568 | 24,951,396 | 795,221 | 2,931,859 packets |  |

### The state-variable filter

`svf_1`, `svf_2` and `svf_4` run 1000 blocks of 64 stereo frames through
`svf<float, 2, Sections>` at one, two and four sections (`bench/icount/svf_main.cpp`): the
Butterworth low-pass at 0.1 of the rate, from a table of `make()`'s rows in float, its design
never changing. `svf_ramp_1` to `svf_ramp_4` set the low-pass at 0.05 and the one at 0.1 by turns
before each block, over a ramp of 128 frames, so every frame ramps and a ramp starts with every
block. The checksums are, for one, two and four sections steady, `7e6cae045f254d95`,
`b6b01a262e4bb5fa` and `f0c7f6c094fd3aa7` where the compiler fuses no multiply-add (the
soft-float M4, x86-64), and `4c09bae033c88f76`, `62a4ee3a4138d4c5` and `5d0da8dc0391b9f0` where it
does (the M4F, M33, M55 and Hexagon); ramping, `90211ba65b511518`, `940428e068648321` and
`efeae0948f7c7351`, and `443497c0e903be10`, `bdb4803c2f3aaadb` and `df803272fcffa496`. Every key
counted C++20 and C++23 equal to C++17.

| Key | `svf_1` | `svf_2` | `svf_4` | `svf_ramp_1` | `svf_ramp_2` | `svf_ramp_4` |
|---|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 87,652,438 | 159,433,963 | 302,866,087 | 134,237,178 | 249,833,809 | 487,321,758 |
| `m4f` | 3,763,106 | 5,239,227 | 8,554,477 | 5,732,077 | 9,246,162 | 21,941,279 |
| `m33` | 3,765,110 | 5,245,232 | 8,685,518 | 5,601,083 | 9,379,166 | 19,898,296 |
| `m55` | 3,501,113 | 5,785,236 | 8,509,510 | 5,591,087 | 9,720,170 | 22,427,286 |
| `hexagon` | 2,053,916 packets | 3,593,254 packets | 6,995,531 packets | 3,478,916 packets | 5,077,249 packets | 8,927,306 packets |
| `host` | 5,338,176 | 7,945,174 | 13,553,183 | 8,549,139 | 13,226,127 | 25,201,063 |

On the M33 a stereo frame costs 58.8, 82.0 and 135.7 instructions steady at one, two and four
sections, where `recursive`'s two biquad sections and its gain cost 67.6; ramping it costs 87.5,
146.5 and 310.9, 1.49, 1.79 and 2.29 times steady. A section's ramp costs 28.7 instructions a
frame alone and 43.8 at four sections there, and on the M4F and M55 it grows the same way (to
2.56 and 2.29 times steady at four); on the soft-float M4 it is 706 to 728 a section at each
count, 1.53 to 1.61 times steady. The M55's `svf_4` and `svf_ramp_2` are Bench run
[47727083376](https://github.com/tap/catenae/actions/runs/47727083376)'s, 12.9 % and 13.7 % below
the first records once the stage gained its fixed-point path, their checksums unchanged; its
other four within the tolerance of theirs. Hexagon's `svf_ramp_2` is Bench run
[47861319082](https://github.com/tap/catenae/actions/runs/47861319082)'s, 5.3 % above clang 22.1.8's first record, at `44b0726`, for
the same reason, its checksum unchanged; its other five within the tolerance of theirs.

#### Three sections, and an order below the type's

`svf_3` and `svf_ramp_3` are the two scenarios above at three sections, a Butterworth of order 6, and
`svf_q15_3`, `svf_ramp_q15_3`, `svf_q31_3` and `svf_ramp_q31_3` the same in q15 and q31, Q4.27's counts
being q31's. `svf_idle_f32` and `svf_idle_q31` run the steady filter of order 4 in a type of three sections,
by its spec's `order`: the third section passes its input and is run as the others are, so the row costs
what three sections do and, in float where no multiply and add are fused, prints `svf_2`'s checksum.
`callmax_design_svf_cut` and `callmax_design_svf_cut_q31` count the worst of sixteen `from_spec()` calls of
`svf_design<S, 4>`, `callmax_design_cut`'s high-passes (`bench/icount/design_main.cpp`, QEMU keys only).

Those cuts stop at 0.45 / 16 of the rate, 1,350 Hz of 48 kHz, where the q31 designer of `svf` runs its count of
sums over few frames. `callmax_design_q31_cut_100hz` and `callmax_design_q31_cut_20hz` count one q31 `from_spec()` of
`butterworth_design<q31, 8>`, a high-pass of order 8 at 100 Hz and at 20 Hz of 48 kHz, and
`callmax_design_svf_cut_q31_100hz` and `callmax_design_svf_cut_q31_20hz` the same filter of `svf_design<q31, 4>`: the
first family's cost is near the same at each corner and is set by whether the core has a `double` unit, and the
second's grows as the corner falls.

The counts, from Bench run [53228322880](https://github.com/tap/catenae/actions/runs/53228322880), C++20 and C++23 counted equal to C++17:

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `svf_3` | 231,500,739 | 6,501,271 | 6,505,276 | 7,439,277 | 5,268,418 packets | 10,694,178 |
| `svf_ramp_3` | 364,877,525 | 13,185,176 | 13,433,185 | 16,931,184 | 7,161,409 packets | 18,562,096 |
| `svf_q15_3` | 42,729,965 | 43,565,134 | 43,432,140 | 47,745,216 | 10,347,914 packets | 29,108,119 |
| `svf_ramp_q15_3` | 83,881,156 | 85,484,722 | 85,894,554 | 88,917,056 | 23,151,142 packets | 62,413,179 |
| `svf_q31_3` | 87,194,374 | 92,186,388 | 92,191,395 | 96,926,394 | 30,104,519 packets | 74,319,197 |
| `svf_ramp_q31_3` | 124,731,039 | 129,345,054 | 129,544,060 | 136,667,059 | 40,826,532 packets | 108,244,530 |
| `svf_idle_f32` | 230,959,009 | 6,501,271 | 6,505,276 | 7,439,277 | 5,268,418 packets | 10,694,178 |
| `svf_idle_q31` | 87,193,720 | 92,185,734 | 92,190,741 | 96,925,740 | 30,104,519 packets | 74,318,870 |

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `callmax_design_svf_cut` | 742,960 | 45,883 | 45,351 | 45,537 | 32,790 packets |
| `callmax_design_svf_cut_q31` | 19,246,406 | 1,348,758 | 1,350,186 | 1,350,739 | 617,483 packets |
| `callmax_design_q31_cut_100hz` | 22,743,824 | 22,689,904 | 22,625,983 | 644,528 | 2,396,235 packets |
| `callmax_design_q31_cut_20hz` | 24,477,072 | 24,422,251 | 24,360,225 | 719,660 | 2,488,157 packets |
| `callmax_design_svf_cut_q31_100hz` | 239,744,058 | 16,394,947 | 16,413,954 | 16,450,370 | 7,334,525 packets |
| `callmax_design_svf_cut_q31_20hz` | 1,199,517,167 | 81,800,077 | 81,885,256 | 82,076,494 | 36,518,220 packets |

#### In fixed point

`svf_q15_<N>`, `svf_q31_<N>` and `svf_q4_27_<N>` are `svf_1` to `svf_4` in q15, q31 and Q4.27, the
input half the format's full scale and the words q31's `make()` gives, any fixed format's;
`svf_ramp_<T>_<N>` are `svf_ramp_1` to `svf_ramp_4` in the same formats. `svf_jump_q31_<N>` ramp in
q31 toward the low-pass at 0.02 and at 0.2 by turns, each ramp redirected half way, so that a
section whose `k` is above 1 takes the quotient and one Newton step for its `a1` where the others
take two steps from the frame before's (`bench/icount/svf_main.cpp` says which). All from Bench run
[47727083376](https://github.com/tap/catenae/actions/runs/47727083376) at `c8da4c9` but q15's, on
its 32-bit states, which are Bench run
[47764007144](https://github.com/tap/catenae/actions/runs/47764007144)'s at `5bc387b`, and
Hexagon's, clang 22.1.8's, which are Bench run [47861319082](https://github.com/tap/catenae/actions/runs/47861319082)'s at `925fbe3`; each checksum
the same on every key: steady `577f7eca9807c2f9`, `305c5af0b8bcff33` and `77975236cebbe89b` in
q15, `a401e45ea2d147f9`, `7f25aa803c1f60ad` and `1e9f55579f204a04` in q31; ramping
`1562fc79b35a04b0`, `884f423d4760063f` and `d1b119eff3a92e05`, and `f70a63bf9a49d642`,
`8c2768a3307cf53d` and `9c6e08b148bb310a`; the jumps `80bb4ed7a4921b7f`, `8125f0861f5620dd` and
`7e4c1bbc40b9d246`. Q4.27's counts and checksums are q31's on every key, the kernel being one and
the two formats' shifts the same, so its rows are not repeated here. Every key counted C++20 and
C++23 equal to C++17.

| Key | `svf_q15_1` | `svf_q15_2` | `svf_q15_4` | `svf_q31_1` | `svf_q31_2` | `svf_q31_4` |
|---|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 14,931,544 | 28,548,398 | 57,349,863 | 28,398,771 | 55,095,652 | 116,238,003 |
| `m4f` | 15,185,558 | 28,804,411 | 57,735,876 | 28,261,782 | 55,735,666 | 122,894,017 |
| `m33` | 15,185,564 | 29,053,416 | 57,605,885 | 29,418,787 | 56,504,671 | 125,321,026 |
| `m55` | 15,959,567 | 31,822,499 | 62,249,336 | 30,316,789 | 57,534,674 | 128,008,026 |
| `hexagon` | 3,513,512 packets | 6,836,722 packets | 16,253,987 packets | 9,680,917 packets | 19,737,128 packets | 40,046,441 packets |
| `host` | 11,398,761 | 20,029,813 | 38,243,957 | 23,180,747 | 45,739,770 | 97,768,942 |

| Key | `svf_ramp_q15_1` | `svf_ramp_q15_2` | `svf_ramp_q15_4` | `svf_ramp_q31_1` | `svf_ramp_q31_2` | `svf_ramp_q31_4` |
|---|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 26,022,314 | 58,456,406 | 108,213,270 | 38,398,300 | 88,397,247 | 162,968,567 |
| `m4f` | 26,023,327 | 58,835,220 | 110,454,051 | 38,846,311 | 87,950,261 | 169,753,582 |
| `m33` | 26,340,896 | 58,509,421 | 110,252,292 | 38,845,315 | 89,989,266 | 170,337,591 |
| `m55` | 27,272,296 | 60,369,347 | 117,341,696 | 39,840,319 | 91,210,269 | 183,698,592 |
| `hexagon` | 7,712,517 packets | 15,028,731 packets | 40,150,003 packets | 13,557,921 packets | 26,755,136 packets | 64,182,458 packets |
| `host` | 20,724,589 | 42,716,000 | 82,412,799 | 33,111,345 | 71,835,501 | 142,459,578 |

| Key | `svf_jump_q31_1` | `svf_jump_q31_2` | `svf_jump_q31_4` |
|---|--:|--:|--:|
| `m4-softfp` | 40,295,630 | 90,322,725 | 168,706,567 |
| `m4f` | 40,679,705 | 89,875,739 | 175,491,582 |
| `m33` | 40,661,655 | 91,894,616 | 175,990,823 |
| `m55` | 41,720,595 | 92,795,299 | 188,009,168 |
| `hexagon` | 21,110,161 packets | 34,188,312 packets | 86,131,926 packets |
| `host` | 31,002,719 | 69,657,869 | 135,938,526 |

`hexagon`'s q15 cells are Bench run
[52279055194](https://github.com/tap/catenae/actions/runs/52279055194)'s, the kernel's frame split into
an advance and a mix.

`docs/design/svf.md` 10.9 gives these a frame, a channel and a section, beside `biquad` and the
`float` stage, and what the jumps' quotient costs against the two steps; 10.11 gives q15's on its
32-bit states.

The probe set `svf` is the guide's filter, `examples/filter_sweep.h`'s low-pass on a stereo bus
from its table in ROM, with a design posted through a mailbox and taken at the top of the callback
(`bench/probe/svf_probe.cpp`). On the M33 its state is 84 bytes and its design 52, the callback
that takes a design and processes reaches 1,242 bytes of code and 224 bytes of stack static, 180
painted, and the image links nothing of the core and no software double
(`link_gate.SvfImageHasNoSoftwareDouble`): the ramp's divide by the frames left is float's.

### What a recursive design's make() costs

Each `callmax_design_` workload brackets every `make()` it calls and counts the worst single
call (`bench/icount/design_main.cpp`, QEMU keys only): the cookbook's nine at 0.05 and 0.2, and
each Butterworth at 0.45 / 2, 4, 8 and 16, in float. The stack is the `designers` probe's
(`bench/probe/designers_probe.cpp`): the static worst path, then the painted high-water, in
bytes. Both from Bench run [53116255737](https://github.com/tap/catenae/actions/runs/53116255737), the designers reading
their latency from the words they hold by one scan (in Bench run
[45837885047](https://github.com/tap/catenae/actions/runs/45837885047), before it, the cookbook's
section took 28,189,561 instructions on the M33 and 1,380 B of stack);
the checksums of what `make()` returned are the same on every key. The M4F and M33 pay for
software double, as the soft-float M4 does; the M55 has it in hardware.

| `make()` | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | stack, `m33` |
|---|--:|--:|--:|--:|--:|--:|
| cookbook, one section | 935,902 | 909,594 | 909,244 | 32,442 | 84,920 packets | 2,600 / 2,536 |
| Butterworth, order 2 | 687,235 | 665,252 | 665,040 | 25,728 | 60,776 packets | 2,520 / 2,520 |
| Butterworth, order 4 | 1,759,565 | 1,729,742 | 1,730,097 | 68,164 | 117,518 packets | 2,656 / 2,656 |
| Butterworth, order 8 | 5,801,878 | 5,749,819 | 5,731,134 | 254,804 | 360,007 packets | 6,400 / 6,384 |
| Butterworth, order 16 | 23,945,336 | 23,799,011 | 23,807,555 | 1,078,601 | 1,649,637 packets | 22,448 / 22,432 |

### What a state-variable design's make() costs

`callmax_design_svf` and `callmax_design_svf_double` bracket each of fifteen `make()` calls and
count the worst (`bench/icount/design_main.cpp`, QEMU keys only): at 0.001, 0.05 and 0.2 of the
rate, a low-pass of one section at Q 0.7071, a peak of two at resonance 0.5, a low-pass of four
at resonance 0.9, and a bell and a morph of one. The worst is the low-pass of four sections, at
0.2 on the Arm keys and, with clang 19.1.5, at 0.05 on Hexagon. Each checks that every low-pass's `g` is
tan(pi f) within 1e-5 of it, and folds what `make()` returned into its checksum,
`b7572bb5e60f1ccf` in float and `29ca2edea842d874` in double on every key: the Arm keys'
newlib and Hexagon's musl made the same words. The stack is the `designers` probe's, four
sections at 0.05 (`bench/probe/designers_probe.cpp`), static then painted, in bytes. The counts
and the stack are Bench run [53228322880](https://github.com/tap/catenae/actions/runs/53228322880)'s. The M4F and
M33 compute double in software, as the soft-float M4 computes both; the M55 has both in
hardware.

| `make()` | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | stack, `m33` |
|---|--:|--:|--:|--:|--:|--:|
| float | 657,691 | 41,843 | 41,666 | 42,003 | 28,687 packets | 1,880 / 1,840 |
| double | 1,279,839 | 1,232,056 | 1,231,167 | 41,900 | 110,112 packets | 2,920 / 2,896 |

On the M33 the mean of the fifteen is 27,531 instructions in float and 587,710 in double. The
worst in float is 22 times fewer than `biquad_design`'s cookbook section (909,244, the table
above), which works in double; in double, at four sections, it is 1.35 times that section's. The
`svf_float_designer` probe holds the float designer to no software double on the four Arm keys
(`link_gate.SvfFloatDesignerHasNoSoftwareDouble`); a float stage that makes its designs there
costs 14,048 B of code for `make()` on the M33 and 1,880 B of stack static, the design and the
stage's `set_design()` with it.

A caller's own rows are `rows_design_main.cpp`'s, bells an octave apart up from 0.001 and up from
0.002 of the rate, their Qs 1 to 8, read over every frequency they pass; each row brackets its
`from_rows()` calls alone and counts the worst:

| Scenario | What it makes |
|---|---|
| `callmax_design_biquad_rows_1`, `_4`, `_8` | A `biquad_design<float, K>` of that many bells, +6 and -6 dB in turn. Its rows, its scan and its tails are in `double`, in software on a core with no double unit |
| `callmax_design_biquad_rows_4_q31` | Four bells of -6 dB in q31, the L-infinity scaling and the gain shift among it. A boost of 6 dB ahead of another section does not fit Q2.30 |
| `callmax_design_svf_rows_1`, `_4` | The bells in the state-variable form, an `svf_design<float, K>`, in `float` throughout |
| `callmax_design_svf_rows_1_q31` | One in q31, its sums counted |

The counts, from Bench run [53179439336](https://github.com/tap/catenae/actions/runs/53179439336), C++20 and C++23 counted equal to C++17:

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `callmax_design_biquad_rows_1` | 1,383,197 | 1,334,828 | 1,334,877 | 48,186 | 98,863 packets |
| `callmax_design_biquad_rows_4` | 14,476,363 | 13,869,148 | 13,840,780 | 620,683 | 859,030 packets |
| `callmax_design_biquad_rows_4_q31` | 36,943,386 | 35,678,816 | 35,619,485 | 1,250,547 | 3,483,821 packets |
| `callmax_design_biquad_rows_8` | 56,998,247 | 54,880,867 | 54,891,469 | 2,322,024 | 3,593,219 packets |
| `callmax_design_svf_rows_1` | 337,265 | 32,824 | 32,650 | 33,505 | 20,829 packets |
| `callmax_design_svf_rows_4` | 4,419,127 | 310,023 | 305,688 | 307,834 | 207,271 packets |
| `callmax_design_svf_rows_1_q31` | 17,607,084 | 1,375,872 | 1,382,221 | 1,408,671 | 584,513 packets |

The biquad rows print one checksum each on every key; the state-variable rows one each on the four
Arm keys and another on `hexagon`.

More than one section is searched between the scan's points, which `from_spec()`'s sections need not
be. The probe `svf_rows` makes a `float` design from rows on the target, and the link-stage gate finds
no software `double` in it on any Arm key (`link_gate.SvfRowsImageHasNoSoftwareDouble`).

In fixed point, `callmax_design_svf_q31` brackets the same fifteen calls in q31, each the float
design rounded to the words and its sums counted, and `callmax_design_svf_count_short`, `_sharp`
and `_lowest` are each one q31 `make()` of a low-pass at 0.01 of Q 0.7071, at 0.01 of Q 20 and at
1e-4 of Q 100, whose practical tails, the frames the count and the residue's responses run, are
341, 9,049 and 4,512,891. From Bench run
[53228322880](https://github.com/tap/catenae/actions/runs/53228322880), the checksums the same on
every key (`c81b8338f57e98a0`, `201e247684343224`, `38790778e194b3dc` and `4bc52172824bc19b`):

| Key | `callmax_design_svf_count_short` | `callmax_design_svf_count_sharp` | `callmax_design_svf_count_lowest` | `callmax_design_svf_q31` |
|---|--:|--:|--:|--:|
| `m4-softfp` | 1,099,297 | 24,005,063 | 11,845,230,819 | 3,840,514,821 |
| `m4f` | 90,518 | 1,876,352 | 925,190,593 | 303,422,426 |
| `m33` | 90,755 | 1,885,353 | 929,703,780 | 304,277,190 |
| `m55` | 91,709 | 1,921,429 | 947,755,184 | 304,998,658 |
| `hexagon` | 44,136 packets | 793,924 packets | 388,143,866 packets | 136,431,758 packets |

### The FIR filters

`fir_f32`, `fir_f64`, `fir_q15` and `fir_q31` run one filter in four formats
(`bench/icount/fir_main.cpp`): the 63-tap low-pass at 0.1 of `examples/fir_tables.h`, stereo, over
1000 blocks of 64 frames of the same input scaled to the format, every design a constant. Each
folds the first and last samples of each block into a checksum. The fixed formats and `double`
print the same checksum on every key (`2c794b223684365e`, `315dd35e45c86e20`,
`8c3f64e99e63dea1`); `float` prints `a26c8c32d8c562c8` where the compiler fuses no multiply-add
(the soft-float M4, x86-64) and `92f3bc45c548056d` where it does, the header kernel compiled
under the workload's flags as the stage's card says. From Bench run
[45866666441](https://github.com/tap/catenae/actions/runs/45866666441); every key counted C++20
and C++23 equal to C++17.

| Key | `fir_f32` | `fir_f64` | `fir_q15` | `fir_q31` |
|---|--:|--:|--:|--:|
| `m4-softfp` | 705,440,641 | 1,011,192,415 | 45,501,874 | 85,963,195 |
| `m4f` | 35,779,214 | 997,753,627 | 45,501,885 | 85,963,206 |
| `m33` | 35,779,220 | 997,625,632 | 45,373,890 | 85,963,211 |
| `m55` | 33,861,216 | 33,991,851 | 37,824,889 | 69,450,210 |
| `hexagon` | 10,128,898 packets | 34,323,697 packets | 10,816,684 packets | 10,962,896 packets |
| `host` | 11,711,178 | 36,540,301 | 76,985,103 | 77,115,167 |

A run writes 128,000 outputs, so on the M33 the float filter costs 280 instructions an output,
4.4 a tap, and the double one 7,794, software double on an FPU of single precision. The scalar
Q15 kernel is dearer than float there (354 an output): one 16 by 16 multiply-accumulate into 64
bits per tap; the library has no paired SMLALD or Helium kernel for it. Q31 pre-shifts each 64-bit
product, 672 an output.

### What an FIR design's from_spec() costs

Each `callmax_design_fir_` workload brackets every `from_spec()` and counts the worst single call
(`bench/icount/fir_design_main.cpp`, QEMU keys only): a low-pass at 0.05, 0.1, 0.2 and 0.4, 80 dB
down, of 63 float taps and 255 Q15 taps by value, and of 1,023 float taps into a table through a
workspace. The stack is the `designers` probe's: the static worst path, then the painted
high-water, in bytes. From Bench run
[45866666441](https://github.com/tap/catenae/actions/runs/45866666441); the checksums of what
`make()` returned are the same on every key.

| `make()` | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | stack, `m33` |
|---|--:|--:|--:|--:|--:|--:|
| 63 float taps | 795,614 | 796,085 | 795,684 | 19,018 | 72,971 packets | 2,084 / 1,400 |
| 255 Q15 taps | 3,293,769 | 3,297,314 | 3,294,376 | 88,170 | 304,242 packets | 3,708 / 3,024 |
| 1,023 float taps, a table | 12,706,746 | 12,715,386 | 12,708,776 | 294,524 | 1,172,373 packets | 1,076 / 392 |

### The rate family

`overdrive` runs the guide's overdrive (`examples/overdrive.h`: `oversample<4, ...>` around a
tanh soft clip, stereo) a callback of 64 frames at a time, and `up2_f32`, `down2_f32`, `up2_q15`,
`down2_q15`, `up2_q31` and `down2_q31` run the half-band at divisor 1 alone, 64 stereo frames in
a call, 128 or 32 out (`bench/icount/resample_main.cpp`), each 1000 times, every design a
generated constant. Each folds the first and last value written each call into a checksum. The
fixed formats print one checksum on every key (`b4fa33dcea64831c` and `5d5b173c1b7c6c9e` in Q15,
`cdffc6290306816e` and `01485ab363c5bcaa` in Q31). The float half-bands print three: one where
the compiler fuses no multiply-add (the soft-float M4, x86-64: `6a34b58fb45bd514` up,
`fbf41613c04c15aa` down), one where the scalar code fuses (M4F, M33, Hexagon: `85a712805a4dc03e`,
`573a571ae81794cd`), and the M55's (`8cbec0cbb9244db1`, `063406a5b267751d`), whose Helium code
fuses differently; built with `-ffp-contract=off` the M55 prints the first pair. The overdrive
prints four: `709de89e007bb0c3` (soft-float M4, x86-64), `af5651ac7ac6397a` (M4F, M33),
`d541e226d25adf60` (Hexagon) and `76a1d686e73b97cc` (M55). Float carries a floor against the
golden model, not a bit pin across targets (the stage's card). From Bench run
[45922339828](https://github.com/tap/catenae/actions/runs/45922339828); every key counted C++20
and C++23 equal to C++17.

| Key | `overdrive` | `up2_f32` | `down2_f32` | `up2_q15` | `down2_q15` | `up2_q31` | `down2_q31` |
|---|--:|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 2,143,113,838 | 281,690,843 | 148,045,279 | 29,475,515 | 14,827,871 | 41,068,828 | 21,861,098 |
| `m4f` | 206,448,666 | 26,858,507 | 15,210,034 | 29,475,525 | 14,827,881 | 41,068,840 | 21,861,110 |
| `m33` | 206,284,021 | 27,050,511 | 15,498,006 | 29,219,530 | 15,147,884 | 40,752,813 | 21,863,115 |
| `m55` | 248,344,025 | 34,674,494 | 17,744,116 | 27,050,529 | 13,263,853 | 38,514,811 | 20,077,113 |
| `hexagon` | 147,754,605 packets | 14,424,783 packets | 2,915,908 packets | 11,081,795 packets | 3,619,259 packets | 12,314,996 packets | 5,813,410 packets |
| `host` | 199,631,655 | 23,740,916 | 12,563,680 | 30,133,944 | 15,489,936 | 33,659,882 | 18,001,695 |

On the M33 the float up2 costs 106 instructions a sample it writes and down2 242: up2's two
phases are its 20 even taps and the centre, a copy, so an output dots 10.5 taps on average,
where every one of down2's dots 21. Q15 costs about what float does there (8 % more up, 2 %
less down) and Q31 1.4 to 1.5 times it. The M55 runs the float half-bands 14 to 28 % dearer than
the M33 and the fixed formats 5 to 12 % cheaper. The overdrive costs 1,612 instructions a sample on the M33: four half-bands and
four `tanhf` calls a sample at four times the rate. Its state is 3,888 bytes a voice and its
workspace 4,616 (`sizeof.state`, `sizeof.workspace` in the probe table above), and its
`process` reaches 352 bytes of stack, static and painted alike.

### The dynamics

The dynamics' rows (`compressor_f32` to `dynamics_keyed`, the de-esser's, the leveler's `agc_`
rows and their `callmax_design_` rows) and their probe sets (`dynamics`, `agc`, `agc_fixed` and
the strip's half of `dynamics_fixed`) left with the stages for catedyn, whose `bench/README.md`
records them. Their runs are in the table above.

### The generators

`tone_f32`, `noise_f32`, `pink_noise_f32` and `pilot_f32` run 1000 callbacks of 64 stereo frames
in place (`bench/icount/generators_main.cpp`): `tone_f32` a tone of 1 kHz at 48 kHz and an
amplitude of 0.5 at the head of a chain, `noise_f32` white noise from its own seed,
`pink_noise_f32` the source of `examples/test_signals.h`, pink noise at its default design and a
gain, and `pilot_f32` the example's pilot, a gain of 0.5 and a tone 60 dB below full scale added
under a programme of noise that the workload makes from a linear congruential sequence in the
counted region. Each folds the first and last values written each call into a checksum. `noise_f32`
prints `210b94f8429ac18f` on every key; the tone, the pink noise and the pilot print
`fcd89edd14b5f804`, `892a24cbc13fe593` and `21fd4709cfcb265a` where the compiler fuses no
multiply-add (the soft-float M4, x86-64), `9b776355a9966f80`, `c97d6cfc6e01987b` and
`3c77fbb00dac09d5` where it does (the M4F, M33 and Hexagon), and the M55 the second set but for
its pink noise, `9619a12408f1d812`. From Bench run [47980779055](https://github.com/tap/catenae/actions/runs/47980779055); every key counted
C++20 and C++23 equal to C++17.

| Key | `tone_f32` | `noise_f32` | `pink_noise_f32` | `pilot_f32` |
|---|--:|--:|--:|--:|
| `m4-softfp` | 45,610,129 | 8,186,658 | 241,264,900 | 74,805,073 |
| `m4f` | 2,690,669 | 1,850,670 | 9,585,718 | 5,120,119 |
| `m33` | 2,626,676 | 1,852,676 | 9,335,725 | 5,189,155 |
| `m55` | 2,690,679 | 1,789,679 | 13,378,825 | 4,097,162 |
| `hexagon` | 1,234,827 packets | 982,824 packets | 3,432,647 packets | 1,628,584 packets |
| `host` | 1,610,042 | 2,279,028 | 12,478,044 | 3,623,122 |

A run writes 64,000 stereo frames, so on the M33 a frame of the tone costs 41 instructions, of
white noise 29, of pink noise 146 and of the pilot 81, its programme's noise included; on the
M55 the pink noise costs 209, and on the soft-float M4 the tone 713 and the pink noise 3,770. On
the M33 the example's source (pink noise and a gain, stereo) holds a state of 104 bytes and a
workspace of 516, the pilot (the gain and the tone) 28 and 1,032 bytes; each callback reaches 176
bytes of stack, static and painted, and its code is 874 and 826 bytes
(`bench/probe/generators_probe.cpp`, the probe set `generators`). The link-stage gate finds no
software `double` in the image (`link_gate.GeneratorsImageHasNoSoftwareDouble`), on every Arm
key.

`callmax_design_pink_noise` makes six designs, RMS levels of 0.01, 0.1 and 0.5 at crest factors
of 3 and 12 dB, and counts the worst single `make()` (QEMU keys only). The designer works in
`double`, the clip level found by bisection over a clipped Gaussian's crest factor
(`src/pink_noise_design.cpp`), so a core whose floating-point unit is single precision takes it
in software, as the soft-float M4 does. The stack is the `designers` probe's, static then
painted, in bytes. The checksum of what `make()` returned, `78f6d015e1fa761a`, is the same on
every key. From the same run:

| `make()` | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | stack, `m33` |
|---|--:|--:|--:|--:|--:|--:|
| `pink_noise_design` | 802,732 | 803,649 | 803,888 | 17,009 | 93,178 packets | 304 / 280 |

On the M33 one `make()` costs as many instructions as 5,511 frames of the pink noise, 0.11 s of
audio at 48 kHz: the example makes its design before the audio starts.

### Controls

`control_bare_f32`, `control_chain_f32` and `control_split_1_f32`, `control_split_16_f32` and
`control_split_48_f32` run 1000 blocks of 64 stereo frames in place through a level that a
control sets, in `float`: each frame's factor is its control clamped to [0, 4], once for both
channels (`bench/icount/control_main.cpp`). `control_bare_f32` calls the stage's `run` bare, with
its state, workspace and spans; `control_chain_f32` makes it a chain of one and gives `process`
the control by its stage and unit, `control<controlled_level, unit::level>(values)`; and each
`control_split_<k>_f32` splits that call at frame k of every block, two calls whose controls are
each the frames of its own, as a host that takes an event at frame k does. The audio and the
control come from linear congruential sequences in the counted region, and each block folds the
first and last value written into a checksum, `7397f80337908240` in all five on every key. From
Bench run [48463408036](https://github.com/tap/catenae/actions/runs/48463408036); every key
counted C++20 and C++23 equal to C++17.

| Key | `control_bare_f32` | `control_chain_f32` | `control_split_1_f32` | `control_split_16_f32` | `control_split_48_f32` |
|---|--:|--:|--:|--:|--:|
| `m4-softfp` | 42,087,305 | 41,703,471 | 41,819,474 | 41,745,474 | 41,746,475 |
| `m4f` | 3,388,809 | 3,388,980 | 3,319,981 | 3,276,980 | 3,324,981 |
| `m33` | 3,396,814 | 3,388,986 | 3,319,987 | 3,276,986 | 3,324,987 |
| `m55` | 3,078,816 | 3,080,991 | 3,004,989 | 2,967,991 | 3,008,988 |
| `hexagon` | 934,699 packets | 1,180,971 packets | 1,223,974 packets | 1,214,974 packets | 1,214,974 packets |
| `host` | 3,067,134 | 3,067,135 | 3,110,146 | 2,998,131 | 2,998,131 |

A run writes 64,000 stereo frames in 1000 calls. On the M4F, the M33, the M55 and the host the
chain counts what the stage's `run` called bare counts, within 8 instructions a call: finding a
control by its stage and unit and handing the stage its frames leaves nothing the compiler keeps.
On the soft-float M4 the chain is the cheaper by 383.8 instructions a call, the two images' code
differing. On the three Cortex-M keys with an FPU a call split in two counts fewer than one
call, by 64 to 113 instructions a block (112 on the M33 at frame 16), what the split's fixed work
adds for one stage being less than what two shorter loops save; on the host a split at frame 1
adds 43 and one at 16 or 48 saves 69, and on the soft-float M4 a split adds 42 to 116. On Hexagon
the chain counts 246.3 packets a call more than the bare call, 3.8 a frame, 26 % above the
stage's 14.6: Clang keeps the chain's entry for a call with a control out of line there, a
`chain_body::process` of 596 bytes whose loop over a length it does not know is not unrolled as
the bare call's over 64 frames is, and a split adds 34 to 43 packets a block to that. It is
left as measured, the maintainer's choice of 2026-12-10: forcing the entry inline would change
every caller's code on every target for one target's packets, and a call with no control counts
what it did before. A controlled stage's own work, `svf`'s cutoff at signal rate, will show what
share of a call it is.

### The units' stages

`octaves_f32`, `octaves_q7_24` and `offset_q7_24` run 1000 blocks of 64 frames of a mono control
through one stage, a chain of one (`bench/icount/octaves_main.cpp`): `octaves_to_frequency<float>`,
`octaves_to_frequency<q7_24>`, whose frequency is in q31, and `offset<q7_24, 1>` of 5 octaves down.
The octaves come from a linear congruential sequence on [-20, 2), past the end at 0 octaves and
above, made in the counted region, and each block folds the first and last value written into a
checksum: `fdd6a8b5ca9b2738` for `octaves_q7_24` and `a1a3de5194c2a69b` for `offset_q7_24` on every
key, and for `octaves_f32` `ae5d3a958d39383b` where the compiler fuses a `float` multiply-add (the
M4F, the M33, the M55 and Hexagon) and `f794fadd4a739650` where it does not (the soft-float M4 and
the host). From Bench run [48581606621](https://github.com/tap/catenae/actions/runs/48581606621);
every key counted C++20 and C++23 equal to C++17.

| Key | `octaves_f32` | `octaves_q7_24` | `offset_q7_24` |
|---|--:|--:|--:|
| `m4-softfp` | 54,158,842 | 4,148,070 | 1,208,806 |
| `m4f` | 3,155,376 | 4,148,081 | 1,208,817 |
| `m33` | 3,157,383 | 4,084,089 | 1,208,823 |
| `m55` | 3,095,385 | 4,889,672 | 1,147,824 |
| `hexagon` | 1,613,017 packets | 1,341,386 packets | 217,497 packets |
| `host` | 3,207,353 | 3,442,085 | 1,320,092 |

A run writes 64,000 frames, so on the M4F `octaves_f32` counts 49.3 instructions a frame and
`octaves_q7_24` 64.8, the input's sequence and the call's own work included; `offset_q7_24`, whose
stage is an add and a clamp, counts 18.9, most of it the input. On the soft-float M4 a `float`
frame is 846.2 instructions, each operation a routine, where `q7_24` is the M4F's 64.8 to within
11 instructions a run: it is integers alone.

### A cutoff at signal rate

The controlled filter's workloads run 200 calls of 64 frames, 12,800 frames, through a chain of one
`svf<S, Ch, 2, svf_control::frequency>`, a Butterworth low-pass of two sections from its table
whose range is 2^-7 to 2^-2 of Nyquist, resting at 2^-4 (`bench/icount/svf_control_main.cpp`).
`rest` holds the control at that corner every frame, `slow` sweeps it as a triangle from 2^-7 to
2^-2 and back in 19,200 frames, and `fast` is a sine of eight frames, an octave either side of
2^-3. Each frame's control is a constant of the image, so nothing but the stage is counted.
`svf_long_ramp_` is the designed filter, `svf<S, Ch, 2>`, every frame counted inside one ramp of
16,384 frames, the dearest a designed filter's frame can be. From Bench run
[48659255941](https://github.com/tap/catenae/actions/runs/48659255941), Hexagon's in packets;
every key counted C++20 and C++23 equal to C++17.

| Workload | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `svf_ctl_rest_f32_1` | 35,110,192 | 1,010,104 | 1,010,142 | 1,165,558 | 1,219,174 | 1,369,715 |
| `svf_ctl_rest_f32_2` | 51,022,371 | 1,481,399 | 1,480,834 | 1,728,250 | 1,421,935 | 2,280,396 |
| `svf_ctl_rest_f32_8` | 146,933,999 | 5,687,598 | 5,674,402 | 5,596,812 | 2,941,195 | 7,678,766 |
| `svf_ctl_slow_f32_1` | 35,874,939 | 1,010,025 | 1,010,031 | 1,165,447 | 1,218,958 | 1,369,715 |
| `svf_ctl_slow_f32_2` | 51,792,265 | 1,481,320 | 1,480,723 | 1,728,139 | 1,421,719 | 2,280,396 |
| `svf_ctl_slow_f32_8` | 147,737,462 | 5,687,598 | 5,674,402 | 5,596,812 | 2,941,195 | 7,678,766 |
| `svf_ctl_fast_f32_1` | 35,579,714 | 1,010,025 | 1,010,031 | 1,165,447 | 1,218,958 | 1,369,715 |
| `svf_ctl_fast_f32_2` | 51,536,428 | 1,481,320 | 1,480,723 | 1,728,139 | 1,421,719 | 2,280,396 |
| `svf_ctl_fast_f32_8` | 147,720,662 | 5,687,598 | 5,674,402 | 5,596,812 | 2,941,195 | 7,678,766 |
| `svf_ctl_rest_q31_1` | 8,264,674 | 8,264,686 | 8,315,895 | 8,699,123 | 4,230,539 | 5,878,921 |
| `svf_ctl_rest_q31_2` | 14,350,093 | 14,324,705 | 14,657,916 | 15,297,941 | 6,085,339 | 11,227,147 |
| `svf_ctl_rest_q31_8` | 48,847,933 | 49,564,747 | 50,115,758 | 51,908,183 | 17,196,474 | 39,246,572 |
| `svf_ctl_slow_q31_1` | 10,019,295 | 10,070,503 | 10,089,716 | 10,562,538 | 5,054,141 | 7,933,559 |
| `svf_ctl_slow_q31_2` | 16,005,684 | 15,980,296 | 16,310,310 | 17,142,322 | 6,908,941 | 13,281,869 |
| `svf_ctl_slow_q31_8` | 50,518,334 | 51,235,148 | 51,808,560 | 53,792,969 | 18,020,076 | 41,327,897 |
| `svf_ctl_fast_q31_1` | 10,763,112 | 10,763,124 | 10,785,533 | 11,181,561 | 8,096,139 | 7,068,940 |
| `svf_ctl_fast_q31_2` | 16,777,861 | 16,752,473 | 17,076,084 | 17,741,709 | 9,950,939 | 12,417,031 |
| `svf_ctl_fast_q31_8` | 51,288,333 | 52,005,147 | 52,546,558 | 54,326,183 | 21,062,074 | 40,436,372 |
| `svf_ctl_rest_q15_1` | 5,253,295 | 5,240,507 | 5,285,613 | 5,659,827 | 2,997,738 | 3,152,673 |
| `svf_ctl_rest_q15_2` | 8,852,440 | 9,005,663 | 8,878,357 | 9,329,451 | 3,620,738 | 5,485,629 |
| `svf_ctl_rest_q15_8` | 27,028,268 | 27,296,586 | 27,169,549 | 28,580,925 | 6,985,373 | 17,926,968 |
| `svf_ctl_slow_q15_1` | 7,014,172 | 7,039,781 | 7,097,734 | 7,546,611 | 3,821,340 | 5,233,247 |
| `svf_ctl_slow_q15_2` | 10,613,590 | 10,792,219 | 10,610,774 | 11,228,999 | 4,444,340 | 7,515,222 |
| `svf_ctl_slow_q15_8` | 28,781,035 | 29,074,362 | 28,932,442 | 30,507,662 | 7,808,975 | 19,936,163 |
| `svf_ctl_fast_q15_1` | 7,750,511 | 7,737,723 | 7,779,647 | 8,159,181 | 6,863,338 | 4,341,455 |
| `svf_ctl_fast_q15_2` | 11,349,658 | 11,503,054 | 11,352,819 | 11,840,905 | 7,486,338 | 6,648,386 |
| `svf_ctl_fast_q15_8` | 29,525,900 | 29,794,666 | 29,670,660 | 31,093,881 | 10,850,973 | 19,090,758 |
| `svf_long_ramp_f32_1` | 33,817,236 | 1,296,964 | 1,258,178 | 1,436,200 | 974,374 | 1,978,422 |
| `svf_long_ramp_f32_2` | 49,520,907 | 1,812,629 | 1,838,440 | 1,929,653 | 1,227,528 | 2,647,681 |
| `svf_long_ramp_f32_8` | 146,031,824 | 5,974,130 | 5,871,741 | 5,834,152 | 2,863,003 | 7,968,667 |
| `svf_long_ramp_q31_1` | 10,913,205 | 10,939,013 | 11,272,415 | 11,349,210 | 3,638,789 | 8,841,167 |
| `svf_long_ramp_q31_2` | 17,493,164 | 17,403,585 | 17,813,189 | 18,057,189 | 5,480,391 | 14,332,238 |
| `svf_long_ramp_q31_8` | 54,078,936 | 53,874,145 | 55,884,151 | 56,114,936 | 16,566,319 | 42,864,905 |

`hexagon`'s q15 cells are Bench run [52279055194](https://github.com/tap/catenae/actions/runs/52279055194)'s.

In `float` a frame costs the same wherever the control is, the fit and a frame's division being
the same work at any corner: on the M4F 78.9 instructions a frame at one channel and 444.3 at
eight, where the designed filter inside a ramp is 101.3 and 466.7. In fixed point the control
moving costs more than at rest: a section's reciprocal is kept while its divisor holds, followed
by two Newton steps while it moves by at most a 256th, and taken again past that. In q31 on the
M4F a frame is 645.7 at rest, 786.8 slow and 840.9 fast, and in q15 409.4 at rest and 604.5 fast. The soft-float M4 computes `float` in software, 2,743.0 a frame at rest, and its
fixed point is the M4F's within 1.8 %.

`callmax_design_svf_ranged` brackets `svf_controlled_design`'s `make()` over a range and counts
the worst call (`bench/icount/design_main.cpp`, QEMU keys only): a low-pass at one section and at
four over 0.001 to 0.2 of the rate, a peak at two, a bell, a morph and a high shelf of +12 dB at
one, each resting at 0.05; `_double` and `_q31` the same in those types, the q31 count of the
sums over the range among it. `_count_short`, `_count_sharp` and `_count_lowest` are each one q31
`make()` of a low-pass, over 0.01 to 0.4 at Q 0.7071 and at Q 20 and over 1e-4 to 0.01 at Q 100.
From Bench run [53228322880](https://github.com/tap/catenae/actions/runs/53228322880), each
with one checksum on every key:

| `make()` | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` |
|---|--:|--:|--:|--:|--:|
| `callmax_design_svf_ranged` | 13,085,403 | 837,231 | 833,596 | 841,476 | 564,928 |
| `callmax_design_svf_ranged_double` | 25,233,014 | 24,274,178 | 24,257,138 | 832,532 | 2,193,347 |
| `callmax_design_svf_ranged_q31` | 16,455,137,580 | 1,311,141,309 | 1,315,098,029 | 1,318,937,685 | 587,395,214 |
| `callmax_design_svf_ranged_count_short` | 19,288,409 | 1,679,942 | 1,685,126 | 1,657,140 | 1,196,963 |
| `callmax_design_svf_ranged_count_sharp` | 320,387,280 | 25,716,773 | 25,946,812 | 26,824,879 | 11,468,562 |
| `callmax_design_svf_ranged_count_lowest` | 67,504,474,008 | 5,258,670,146 | 5,281,536,603 | 5,372,965,576 | 2,201,431,109 |

On the M33 the worst in float is 20 times `callmax_design_svf`'s 41,666, the table above's, and
in q31 4.3 times `callmax_design_svf_q31`'s: the count runs at each of the range's points.

### The oscillator

The 25 scenarios of `bench/icount/oscillator_main.cpp` run 1000 callbacks of 64 stereo frames
through a chain of one `emit` of an `oscillator<float, 2>` at an amplitude of 0.5, its design a
constant: each shape (a saw, a pulse of width 0.3, a triangle and a sine) at 440 and 7040 Hz of
48 kHz, free (`oscillator_<shape>_<hz>_f32`), under a frequency control (`_fm_`), a triangle of a
semitone either way over 1024 frames read from a constant table, and synced (`_sync_`) to a
`phasor<float>` at the pitch over 2.37, whose own chain is counted with it.
`oscillator_twice_f32` runs the saw at 440 Hz of 96 kHz into `down2<float, 2>`, 64 frames out a
callback. Each folds the first and last values written each call into a checksum, and
`oscillator_twice_f32` each call's count of frames too, a `size_t` of 8 bytes on the host and 4
on the others. Fifteen print one checksum on every key: the free saw, pulse and triangle, the
synced ones, the pulse under a frequency control and the triangle under one at 7040 Hz. Eight
print one where the compiler fuses a `float` multiply-add (the M4F, the M33, the M55 and
Hexagon) and another where it does not (the soft-float M4 and the host): the saw under a
frequency control, the triangle under one at 440 Hz, the sine free and under a frequency control,
and the synced sine at 440 Hz. The synced sine at 7040 Hz prints a third on Hexagon, and
`oscillator_twice_f32` follows `down2_f32`, the M55's its own, the host's apart by its count. The
battery's pins, built without contraction, are one value on every key. From Bench run
[48702973388](https://github.com/tap/catenae/actions/runs/48702973388); every key counted C++20
and C++23 equal to C++17. Hexagon's column counts packets.

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `oscillator_saw_440_f32` | 8,324,800 | 879,145 | 879,149 | 824,124 | 353,927 | 658,155 |
| `oscillator_saw_7040_f32` | 19,179,642 | 2,086,081 | 2,086,085 | 2,090,590 | 1,200,758 | 2,070,579 |
| `oscillator_pulse_440_f32` | 7,983,822 | 1,026,567 | 1,027,571 | 979,527 | 453,417 | 841,787 |
| `oscillator_pulse_7040_f32` | 30,005,369 | 3,953,807 | 3,954,811 | 3,983,827 | 2,363,548 | 3,815,386 |
| `oscillator_triangle_440_f32` | 10,766,796 | 1,036,117 | 1,037,122 | 986,071 | 453,712 | 838,384 |
| `oscillator_triangle_7040_f32` | 33,705,415 | 4,019,124 | 4,020,129 | 4,088,143 | 2,454,547 | 3,873,309 |
| `oscillator_sine_440_f32` | 45,998,449 | 2,430,954 | 2,366,992 | 2,430,996 | 761,075 | 1,544,110 |
| `oscillator_sine_7040_f32` | 45,863,859 | 2,430,875 | 2,366,881 | 2,430,885 | 760,859 | 1,544,110 |
| `oscillator_saw_fm_440_f32` | 32,193,126 | 3,202,920 | 3,266,338 | 3,268,338 | 2,202,071 | 3,260,078 |
| `oscillator_saw_fm_7040_f32` | 41,247,995 | 3,924,520 | 3,979,138 | 3,981,138 | 2,633,271 | 4,025,678 |
| `oscillator_pulse_fm_440_f32` | 31,404,266 | 4,293,759 | 4,294,764 | 4,294,767 | 2,578,420 | 3,932,173 |
| `oscillator_pulse_fm_7040_f32` | 49,463,885 | 5,771,866 | 5,772,871 | 5,772,874 | 3,440,814 | 5,436,970 |
| `oscillator_triangle_fm_440_f32` | 37,377,510 | 4,541,330 | 4,481,334 | 4,483,339 | 2,552,804 | 4,207,380 |
| `oscillator_triangle_fm_7040_f32` | 56,288,745 | 6,019,510 | 5,959,514 | 5,961,519 | 3,415,242 | 5,712,180 |
| `oscillator_sine_fm_440_f32` | 48,701,591 | 2,878,874 | 2,815,882 | 2,879,886 | 1,448,360 | 2,953,093 |
| `oscillator_sine_fm_7040_f32` | 48,700,014 | 2,878,874 | 2,815,882 | 2,879,886 | 1,448,360 | 2,953,112 |
| `oscillator_saw_sync_440_f32` | 16,025,056 | 2,415,376 | 2,415,133 | 2,355,110 | 1,725,630 | 2,419,782 |
| `oscillator_saw_sync_7040_f32` | 30,264,589 | 3,726,065 | 3,722,109 | 3,691,790 | 2,417,259 | 3,737,919 |
| `oscillator_pulse_sync_440_f32` | 17,231,273 | 4,341,885 | 4,341,889 | 4,278,889 | 1,978,533 | 4,962,947 |
| `oscillator_pulse_sync_7040_f32` | 44,270,058 | 6,663,132 | 6,663,136 | 6,600,136 | 3,259,880 | 7,212,742 |
| `oscillator_triangle_sync_440_f32` | 19,752,741 | 4,292,311 | 4,292,315 | 4,229,315 | 1,939,327 | 4,901,174 |
| `oscillator_triangle_sync_7040_f32` | 44,457,707 | 6,397,350 | 6,397,354 | 6,334,354 | 3,076,520 | 6,913,626 |
| `oscillator_sine_sync_440_f32` | 53,948,902 | 4,204,442 | 4,139,956 | 4,075,220 | 2,101,937 | 3,917,869 |
| `oscillator_sine_sync_7040_f32` | 64,288,496 | 4,690,845 | 4,618,933 | 4,543,058 | 2,348,006 | 4,382,018 |
| `oscillator_twice_f32` | 281,131,474 | 29,852,636 | 29,856,547 | 34,883,343 | 5,295,727 | 24,064,868 |

A run writes 64,000 stereo frames. On the M33 a free saw costs 13.7 instructions a frame at
440 Hz and 32.6 at 7040 Hz, and a pulse and a triangle, two edges a cycle where the saw has one,
16.1 and 16.2 at 440 Hz and 61.8 and 62.8 at 7040 Hz: with no control the loop runs from edge to
edge, and each edge costs its two samples' polynomials. The free sine costs 37.0 at either pitch.
Under a frequency control, read and its turn taken each frame, a straight shape costs 51.0 to
93.1 and the sine 44.0; synced, the phasor's chain included, 37.7 to 104.1. On the soft-float M4
a free frame costs 124.7 to 718.7 instructions, the sine the most, and on Hexagon 5.5 to 38.4
packets.

On the M33 the probe set `oscillator` (`bench/probe/oscillator_probe.cpp`) holds a voice, a
synced saw under a frequency control whose sync source is a phasor, and a free pulse, each
stereo, in states of 28 bytes; a callback of the voice, the phasor's chain included, reaches 248
bytes of stack static and 216 painted, the free pulse's 224 and 124, and their code is 1,976 and
1,298 bytes. The link-stage gate finds no software `double` in the image on any Arm key
(`link_gate.OscillatorImageHasNoSoftwareDouble`), and finds it in the fixture whose design is
made at run time from a `double` where `double` is software (the soft-float M4, the M4F and the
M33, `link_gate.AnOscillatorRetunedAtRunTimeLinksSoftwareDouble`).

### The delay line

`delay_line_main.cpp` runs 1000 buffers of 64 frames of stereo float noise through a chain of one
`delay_line<float, 2, Read>`, its line a backing of 9600 frames, at a time of 4800 frames and
0.37 (a truncated read takes the whole frame): each read at rest (`delay_line_<read>_f32`), in a
fade to 4700 frames begun before the first buffer and longer than the run (`_fade_`, two reads),
and Hermite's in three reads, a second fade begun after the first buffer (`hermite_three`).
`callmax_design_delay_line` is the worst single call of `delay_line_design<float,
hermite>::from_spec()` over five fractions. Each scenario folds the first and last values written
each buffer into a checksum. The truncated read prints one checksum on every key, at rest and in
a fade. The linear and Hermite reads print one where the compiler fuses a `float` multiply-add
(the M4F, the M33, the M55 and Hexagon) and another where it does not (the soft-float M4 and the
host), and so does the designer, on the five QEMU keys. From Bench run
[49925911262](https://github.com/tap/catenae/actions/runs/49925911262); every key counted C++20
and C++23 equal to C++17. Hexagon's column counts packets. Its two truncated rows are Bench run
[50058974174](https://github.com/tap/catenae/actions/runs/50058974174)'s, 22 % fewer than the
first: a read now takes the line's length from its caller, so the frame's writes to the state no
longer make the compiler load it again, and no other key's count moved. The host's linear and
Hermite rows at rest and Hermite's in a fade, and Hexagon's two Hermite rows in a fade and in
three reads, are Bench run [50467760194](https://github.com/tap/catenae/actions/runs/50467760194)'s,
lowered beyond the tolerance with no checksum moving when the stage moved onto the public line,
its read at rest through a copy of it.

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `delay_line_truncated_f32` | 20,198,825 | 3,430,034 | 3,362,039 | 3,112,041 | 845,693 | 2,815,163 |
| `delay_line_linear_f32` | 38,785,936 | 4,115,086 | 4,115,091 | 3,991,085 | 1,366,708 | 3,867,598 |
| `delay_line_hermite_f32` | 60,605,498 | 4,636,734 | 4,636,738 | 4,513,712 | 1,753,803 | 5,013,999 |
| `delay_line_truncated_fade_f32` | 41,938,683 | 4,367,056 | 4,304,058 | 4,242,060 | 1,310,822 | 4,046,580 |
| `delay_line_linear_fade_f32` | 80,076,116 | 7,119,169 | 7,119,173 | 7,064,194 | 2,402,752 | 7,067,689 |
| `delay_line_hermite_fade_f32` | 124,885,892 | 9,048,268 | 8,983,271 | 8,986,301 | 2,986,056 | 9,619,409 |
| `delay_line_hermite_three_f32` | 184,226,314 | 13,862,837 | 13,866,900 | 13,996,651 | 4,527,599 | 15,532,275 |
| `callmax_design_delay_line` | 14,650 | 506 | 495 | 498 | 243 | |

A run writes 64,000 stereo frames. On the M33 a frame at rest costs 52.5 instructions with a
truncated read, 64.3 with a linear one and 72.4 with Hermite's; in a fade, two reads and the
blend, 67.3, 111.2 and 140.4; and Hermite's in three reads 216.7. On the soft-float M4 a frame
costs 315.6 (truncated, at rest) to 2,878.5 (three Hermite reads), and on Hexagon 13.2 to 70.7
packets.

In fixed point the same scenarios run Hermite's read in q31 (`delay_line_hermite_q31`, at rest;
`_fade_q31`; `_three_q31`) and in q15 (`delay_line_hermite_q15`, `_fade_q15`), the noise the same
values as words of the format and the fraction 0.37 a Q0.32 word, and
`callmax_design_delay_line_q31` is the q31 designer's worst call over the same five fractions, in
integers. Each prints one checksum on every key, the host's among them, at rest, in a fade, in
three reads and in the designer, its arithmetic all in integers. From Bench run
[50058974174](https://github.com/tap/catenae/actions/runs/50058974174), but for Hexagon's and the
host's q31 row at rest, the M55's q15 row at rest and Hexagon's q15 row in a fade, which the public
line lowered beyond the tolerance and which are Bench run
[50467760194](https://github.com/tap/catenae/actions/runs/50467760194)'s; every key counted C++20
and C++23 equal to C++17. Hexagon's column counts packets.

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `delay_line_hermite_q31` | 6,695,851 | 6,762,785 | 6,759,811 | 6,446,687 | 2,351,746 | 5,664,992 |
| `delay_line_hermite_fade_q31` | 15,204,090 | 15,530,100 | 15,269,275 | 14,888,277 | 4,984,264 | 13,364,674 |
| `delay_line_hermite_three_q31` | 20,456,402 | 21,223,979 | 21,415,747 | 20,714,026 | 7,806,005 | 18,429,179 |
| `delay_line_hermite_q15` | 6,147,606 | 6,214,526 | 6,211,571 | 5,954,626 | 2,290,602 | 5,844,754 |
| `delay_line_hermite_fade_q15` | 14,084,743 | 14,085,775 | 14,147,798 | 13,963,783 | 4,871,703 | 13,038,417 |
| `callmax_design_delay_line_q31` | 1,684 | 1,757 | 1,752 | 1,899 | 1,440 | |

On the M33 a frame of q31 costs 105.6 instructions at rest, 238.6 in a fade and 334.6 in three
reads, and of q15 97.1 and 221.1: 1.46 to 1.70 times Hermite's in `float` on the keys with a
floating-point unit, and on the soft-float M4, where a frame of q31 costs 104.6 at rest, a ninth
of it. On Hexagon a frame costs 36.7 packets in q31 at rest and 122.0 in three reads.

The probe `delay_line` holds a stereo Hermite line, its backing in `.bss`, its design made at run
time and faded to. On the M33 its state is 112 bytes, its call takes 216 bytes of stack static
and 172 painted, and its code is 2,228 bytes for the call, 374 for the reset and 488 for the
design. The link-stage gate finds no software `double` in the image on any Arm key
(`link_gate.DelayLineImageHasNoSoftwareDouble`).

### The feedback delay

`feedback_delay_main.cpp` runs 1000 buffers of 64 frames of stereo float noise through a chain of
one `feedback_delay<float, 2, Read>`, its line a backing of 9600 frames and its read's span, at a
time of 4800 frames and 0.37 (a truncated read takes the whole frame), a glide of 4800 frames, a
feedback of 0.5 and a mix of 0.5, over the DC blocker at a chunk of 32: each read at rest
(`feedback_delay_<read>_f32`), Hermite's in a glide from 9000 frames to 1000 over 48,000, set
before the first buffer and running at the last (`_glide_`), in a ramp of the feedback to 0.8 and
the mix to 0.9 over 100,000 frames (`_ramp_`), with its time a control, a triangle of integers from
4700 to 4900 frames (`_control_`), and with `svf`'s low-pass at 0.1 cycles a sample in the loop at
a chunk of 8 (`_svf_`). Its designs are made at run time by the compiled designer, inside the
count. `callmax_design_feedback_delay` is the worst single call of `feedback_delay_design<float,
hermite, 32>::from_spec()` over glides of 0, 1, 480, 4800 and 2^24 frames. Each scenario folds the
first and last values written each buffer into a checksum. The truncated and linear reads, the
glide and the control print one checksum where the compiler fuses a `float` multiply-add (the M4F,
the M33, the M55 and Hexagon) and another where it does not (the soft-float M4 and the host);
Hermite's read at rest, the ramp and the low-pass in the loop print a third on Hexagon; and the
designer prints one on the five QEMU keys. From Bench run
[50179671259](https://github.com/tap/catenae/actions/runs/50179671259), but for Hexagon's six rows
without the low-pass and the host's control, which the reads' helpers lowered beyond the tolerance
with no checksum moving and which are Bench run
[50288154457](https://github.com/tap/catenae/actions/runs/50288154457)'s. The M4F's and the M33's
glide, which holding the read point to its word raised beyond the tolerance, and the M4F's and
Hexagon's truncated read, which the public line lowered beyond it, each with no checksum moving,
are Bench run [50467760194](https://github.com/tap/catenae/actions/runs/50467760194)'s; every key
counted C++20 and C++23 equal to C++17. Hexagon's column counts packets.

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `feedback_delay_truncated_f32` | 69,848,558 | 5,435,862 | 5,621,817 | 5,264,786 | 1,705,617 | 6,005,916 |
| `feedback_delay_linear_f32` | 88,427,266 | 6,467,918 | 6,466,895 | 6,235,845 | 2,210,639 | 7,108,964 |
| `feedback_delay_hermite_f32` | 110,194,230 | 6,918,562 | 6,918,541 | 6,625,457 | 2,693,737 | 7,888,460 |
| `feedback_delay_glide_f32` | 191,850,875 | 15,033,078 | 14,969,026 | 14,103,863 | 5,207,454 | 13,486,790 |
| `feedback_delay_ramp_f32` | 179,084,977 | 9,481,135 | 9,481,085 | 9,195,929 | 3,589,679 | 10,824,840 |
| `feedback_delay_control_f32` | 166,971,799 | 10,424,744 | 10,488,678 | 9,681,608 | 3,773,078 | 10,556,497 |
| `feedback_delay_svf_f32` | 158,773,592 | 8,863,838 | 8,879,727 | 8,650,917 | 9,083,056 | 10,230,385 |
| `callmax_design_feedback_delay` | 5,440 | 480 | 440 | 383 | 859 | |

A run writes 64,000 stereo frames. On the M33 a frame at rest costs 87.8 instructions with a
truncated read, 101.0 with a linear one and 108.1 with Hermite's; Hermite's in a glide 233.9, in a
ramp 148.1, with its time a control 163.9, and with the low-pass in the loop at a chunk of 8 138.7.
On the soft-float M4 a frame costs 1,091.4 (truncated, at rest) to 2,997.7 (the glide), and on
Hexagon 26.7 to 141.9 packets, the low-pass's the most there.

The same scenarios run in q31 (`feedback_delay_<scenario>_q31`: Hermite's at rest, its fraction
0.37 as a Q0.32 word, the glide, the ramp and the time a control, its triangle in Q23.8) and in
q15 (Hermite's at rest and the glide), the noise, the feedback and the mix their formats' words;
`callmax_design_feedback_delay_q31` is the designer's worst call in integers over the same glides.
Each prints one checksum on every key. From Bench run
[50288154457](https://github.com/tap/catenae/actions/runs/50288154457), but for the glide's two
rows, which holding the fixed step to its words and then ending the glide that stood short of its
time moved with no checksum moving and which are Bench run
[51403090592](https://github.com/tap/catenae/actions/runs/51403090592)'s; every key counted C++20
and C++23 equal to C++17. Hexagon's column counts packets.

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `feedback_delay_hermite_q31` | 21,649,046 | 21,714,038 | 21,779,526 | 22,732,035 | 6,821,673 | 16,429,386 |
| `feedback_delay_hermite_q15` | 15,769,072 | 15,834,086 | 15,704,599 | 16,528,271 | 5,451,322 | 13,237,185 |
| `feedback_delay_glide_q31` | 42,172,899 | 42,750,851 | 43,849,662 | 44,350,443 | 12,162,872 | 32,107,052 |
| `feedback_delay_glide_q15` | 35,807,176 | 36,261,087 | 36,529,872 | 37,355,409 | 10,970,519 | 28,976,566 |
| `feedback_delay_ramp_q31` | 34,763,121 | 35,082,110 | 35,145,924 | 36,520,830 | 10,638,573 | 23,064,037 |
| `feedback_delay_control_q31` | 29,664,950 | 29,991,028 | 30,065,094 | 31,866,453 | 9,965,040 | 22,736,202 |
| `callmax_design_feedback_delay_q31` | 3,806 | 3,802 | 4,298 | 3,734 | 3,227 | |

On the M33 a frame of Hermite's read at rest costs 340.3 instructions in q31 and 245.4 in q15,
against 108.1 in `float`; in a glide 685.2 and 570.8, in a ramp 549.2 and with its time a control
469.8 in q31. The soft-float M4 counts within 3.9 % of the M33, and Hexagon 85.2 to 190.0 packets.

The probe `feedback_delay` holds a stereo Hermite feedback delay over its DC blocker, its backing
in `.bss`, its first design made at run time and a second glided to. On the M33 its state is 128
bytes, its call takes 240 bytes of stack static and painted, and its code is 2,064 bytes for the
call, 412 for the reset and 2,630 for the design. The link-stage gate finds no software `double`
in the image on any Arm key (`link_gate.FeedbackDelayImageHasNoSoftwareDouble`).

The probe `feedback_delay_fixed` is the same in q31. On the M33 its state is 176 bytes, its call
takes 312 bytes of stack static and painted, and its code is 4,470 bytes for the call, 402 for the
reset and 3,388 for the design. The link-stage gate finds no software `double` in the image on any
Arm key (`link_gate.FeedbackDelayFixedImageHasNoSoftwareDouble`).

### The multitap

`multitap_main.cpp` runs 1000 buffers of 64 frames of mono float noise through a chain of one
`multitap<float, 1, 8, Read>`, its line a backing for a longest time of 9600 frames, tap t at
560 (t + 1) frames and 0.37 (a truncated read takes the whole frame): every tap at rest in each read
(`multitap_<read>_f32`), every tap gliding to 97 frames less over 48,000 frames, set before the
first buffer and running at the last (`multitap_glide_<read>_f32`), and Hermite's with a design
before every buffer that gives every tap a new time, 97 frames less and back, at the same glide
(`multitap_retime_f32`). Its designs are made at run time by the compiled glide's designer, inside
the count. In fixed point the same shapes are counted with a linear and a Hermite read
(`multitap_linear_q31`, `multitap_hermite_q31`, `multitap_glide_linear_q31`,
`multitap_glide_hermite_q31`, `multitap_retime_q31`, and Hermite's in q15), and the designer's worst
call in q31 (`callmax_design_multitap_q31`). `callmax_design_multitap` is the worst single call of `multitap_design<float, 8,
hermite>::from_spec()` over glides of 0, 480, 4800, 48,000 and 2^20 frames. Each scenario folds the
first and last values written each buffer into a checksum. The truncated reads print one checksum
on every key, at rest and gliding. The linear and Hermite reads and the new times print one where
the compiler fuses a `float` multiply-add (the M4F, the M33, the M55 and Hexagon) and another where
it does not (the soft-float M4 and the host), and the designer prints one on the five QEMU keys.
From Bench run [50843385032](https://github.com/tap/catenae/actions/runs/50843385032); every key
counted C++20 and C++23 equal to C++17. Hexagon's column counts packets.

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `multitap_truncated_f32` | 15,020,662 | 6,379,584 | 6,399,642 | 6,780,663 | 1,171,188 | 6,773,570 |
| `multitap_linear_f32` | 91,718,026 | 12,028,826 | 12,018,851 | 11,814,885 | 4,202,125 | 12,610,163 |
| `multitap_hermite_f32` | 183,157,339 | 14,001,985 | 14,000,020 | 14,430,058 | 7,371,538 | 17,310,326 |
| `multitap_glide_truncated_f32` | 311,873,191 | 55,311,091 | 55,319,126 | 55,572,145 | 17,681,326 | 42,754,091 |
| `multitap_glide_linear_f32` | 467,687,606 | 63,361,828 | 63,368,870 | 63,229,903 | 22,308,424 | 49,819,395 |
| `multitap_glide_hermite_f32` | 860,179,364 | 73,964,962 | 73,971,014 | 73,889,067 | 27,291,950 | 67,405,854 |
| `multitap_retime_f32` | 881,476,702 | 77,890,034 | 77,900,083 | 77,832,122 | 27,428,811 | 68,191,363 |
| `callmax_design_multitap` | 2,486 | 294 | 301 | 301 | 261 | |
| `multitap_linear_q31` | 19,233,778 | 19,232,793 | 19,168,820 | 18,725,856 | 7,792,443 | 15,478,990 |
| `multitap_hermite_q31` | 23,075,826 | 23,075,843 | 23,074,084 | 23,330,985 | 9,861,325 | 23,456,871 |
| `multitap_glide_linear_q31` | 113,297,987 | 115,346,970 | 115,859,032 | 112,388,875 | 32,960,197 | 70,558,512 |
| `multitap_glide_hermite_q31` | 172,160,654 | 172,225,669 | 172,840,217 | 174,278,861 | 46,282,187 | 113,168,686 |
| `multitap_retime_q31` | 174,263,504 | 174,328,518 | 174,937,475 | 176,963,429 | 46,942,532 | 114,023,650 |
| `multitap_hermite_q15` | 22,977,265 | 22,977,281 | 22,977,490 | 23,360,391 | 8,583,276 | 23,505,614 |
| `multitap_glide_hermite_q15` | 177,186,162 | 176,199,770 | 176,711,846 | 174,698,490 | 45,772,355 | 112,700,428 |
| `callmax_design_multitap_q31` | 1,120 | 1,120 | 1,139 | 1,127 | 1,220 | |

A run reads 64,000 frames at eight taps. On the M33 a frame costs 100.0 instructions with every
tap at rest and truncated, 187.8 linear and 218.8 Hermite, the last a chunk written and then read
tap by tap through one copy of the line; with every tap gliding 864.4, 990.1 and 1,155.8; and
Hermite's taking up new times every buffer 1,217.2. On the soft-float M4 a frame costs 234.7
(truncated, at rest) to 13,773.1 (new times), and on Hexagon 18.3 to 428.6 packets.

In q31 a frame costs the M33 299.5 instructions linear and 360.5 Hermite with every tap at rest,
1,810.3 and 2,700.6 with every tap gliding and 2,733.4 taking up new times every buffer; in q15
Hermite's is 359.0 at rest and 2,761.1 gliding. The soft-float M4 costs what the M4F does within
2 %, 360.6 Hermite at rest and 2,690.0 gliding, and Hexagon 154.1 and 723.2 packets. Every
fixed-point row and the q31 designer print one checksum on every key that runs them. These eight
rows are Bench run [51475970650](https://github.com/tap/catenae/actions/runs/51475970650)'s, every
key counted C++20 and C++23 equal to C++17.

The probe `multitap` holds four stereo Hermite taps, their line a backing for a longest time of
12,000 frames in `.bss`, their design made at run time with a glide of 480 frames. On the M33 its
state is 256 bytes, its call takes 216 bytes of stack static and painted, and its code is 1,704
bytes for the call, 572 for the reset and 1,436 for the design. The link-stage gate finds no
software `double` in the image on any Arm key (`link_gate.MultitapImageHasNoSoftwareDouble`). The
probe `multitap_fixed` is the same in q31 (`link_gate.MultitapFixedImageHasNoSoftwareDouble`): on the
M33 a state of 288 bytes, 216 bytes of stack for the call, static and painted, and 2,558 bytes of
code for the call, 640 for the reset and 1,642 for the design.

### The crossover

`crossover_main.cpp` runs 1000 buffers of 64 frames of float noise through a chain of one
`crossover<float, Ch, Bands, Order, Redesign>`, its crossovers evenly spaced in the logarithm from
100 Hz to 8 kHz at 48 kHz, two bands crossing at 1 kHz, its designs constants. Each shape has a
row in each of three states: the static form (`steps`), the moving form of the same design at rest
(`rest`), and the moving form with a new design before every buffer, a third of an octave up and
back, over a ramp of the buffer's 64 frames (`ramp`), so 63 of a buffer's frames ramp and its last is
at rest. Two shapes have the ramping row alone and one the static form's. A row is named `lr` and its
order where the order is even, for Linkwitz and Riley, and `bw` where it is odd, for the Butterworth
its split is.

| Bands | Order | Channels | Scenarios |
|--:|--:|--:|---|
| 2 | 4 | 2 | `crossover_steps_lr4_2_f32`, `crossover_rest_lr4_2_f32`, `crossover_ramp_lr4_2_f32` |
| 4 | 4 | 2 | `crossover_steps_lr4_4_f32`, `crossover_rest_lr4_4_f32`, `crossover_ramp_lr4_4_f32` |
| 5 | 4 | 2 | `crossover_steps_lr4_5_f32`, `crossover_rest_lr4_5_f32`, `crossover_ramp_lr4_5_f32` |
| 3 | 8 | 2 | `crossover_steps_lr8_3_f32`, `crossover_rest_lr8_3_f32`, `crossover_ramp_lr8_3_f32` |
| 2 | 4 | 1 | `crossover_steps_lr4_2_mono_f32`, `crossover_rest_lr4_2_mono_f32`, `crossover_ramp_lr4_2_mono_f32` |
| 4 | 4 | 1 | `crossover_steps_lr4_4_mono_f32`, `crossover_rest_lr4_4_mono_f32`, `crossover_ramp_lr4_4_mono_f32` |
| 3 | 4 | 2 | `crossover_ramp_lr4_3_f32` |
| 2 | 8 | 2 | `crossover_ramp_lr8_2_f32` |
| 4 | 2 | 2 | `crossover_steps_lr2_4_f32`, `crossover_rest_lr2_4_f32`, `crossover_ramp_lr2_4_f32` |
| 4 | 3 | 2 | `crossover_steps_bw3_4_f32`, `crossover_rest_bw3_4_f32`, `crossover_ramp_bw3_4_f32` |
| 4 | 16 | 2 | `crossover_steps_lr16_4_f32`, `crossover_rest_lr16_4_f32`, `crossover_ramp_lr16_4_f32` |
| 4 | 8 | 2 | `crossover_steps_lr8_4_f32` |
| 4 | 4 | 2 | `crossover_sum_lr4_4_f32`, the static form with a `band_sum` behind it |

Orders 2, 3 and 16 stand for the ones beside 4 and 8, at order 4's four bands so that a frame is
compared by its order alone: at order 2 a split is one section of Q 1/2 and its all-pass of first
order, at 3 a split has a section of each order, and 16 has as many sections as any. Order 8 has its
static form at four bands beside them for the guide's page, which compares the five.

A shape's `rest` over its `steps` is what the comparison of a call and the ramp's memory cost, and its
`ramp` over its `rest` is what the card states a ramp's cost by, the workload's own noise and fold
counted in all three. The two forms at rest print one checksum
(`bench.crossover_at_rest_is_the_static_form_<shape>`, off the bare-metal keys). Each scenario folds the
first and last value written each buffer into a checksum.

`callmax_design_crossover` (`bench/icount/design_main.cpp`, QEMU keys only) is the worst single call of
`crossover_design<float, Bands, Order>::from_spec()` over twelve: two, four and five bands of order 4
and three of order 8, the lowest crossover at 0.001, 0.05 and 0.2 of the rate and each other 4, 2 and
1.25 times the one below it. It checks that the lowest crossover's `g` is tan(pi f) within 1e-5 of it.
`callmax_design_crossover_pole` is the same at four bands of orders 2 and 3, whose designer, the one of
every order whose Butterworth has a real pole, is a unit of its own
(`src/crossover_design_pole.cpp`), and `callmax_design_crossover_lr16` at four bands of order 16.

The counts are Bench run [52453364036](https://github.com/tap/catenae/actions/runs/52453364036)'s, `hexagon`'s in packets,
`callmax_design_crossover`'s Bench run [52806836737](https://github.com/tap/catenae/actions/runs/52806836737)'s, and orders 2, 3 and
16's, `crossover_steps_lr8_4_f32`'s and the other two designers' Bench run [52916046627](https://github.com/tap/catenae/actions/runs/52916046627)'s. A run reads 64,000 frames.

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `crossover_steps_lr4_2_f32` | 221,034,923 | 5,473,208 | 5,472,213 | 5,088,216 | 2,522,183 | 9,678,031 |
| `crossover_rest_lr4_2_f32` | 221,092,935 | 5,506,225 | 5,505,233 | 5,169,231 | 2,543,188 | 9,755,036 |
| `crossover_ramp_lr4_2_f32` | 252,018,542 | 6,318,222 | 6,253,230 | 9,829,230 | 4,260,591 | 14,292,033 |
| `crossover_steps_lr4_4_f32` | 769,693,565 | 15,930,608 | 16,205,613 | 15,821,616 | 8,021,283 | 34,669,031 |
| `crossover_rest_lr4_4_f32` | 769,729,594 | 15,958,644 | 16,234,647 | 15,860,651 | 8,048,293 | 34,708,035 |
| `crossover_ramp_lr4_4_f32` | 861,266,130 | 23,288,639 | 23,188,643 | 24,330,652 | 10,973,697 | 34,779,036 |
| `crossover_steps_lr4_5_f32` | 1,112,031,809 | 25,646,818 | 26,178,823 | 25,794,826 | 11,778,360 | 48,080,031 |
| `crossover_rest_lr4_5_f32` | 1,112,072,841 | 25,676,858 | 26,208,860 | 25,834,868 | 11,808,371 | 48,330,030 |
| `crossover_ramp_lr4_5_f32` | 1,232,993,734 | 32,505,858 | 32,728,860 | 36,389,868 | 16,664,375 | 109,329,030 |
| `crossover_steps_lr8_3_f32` | 1,086,841,288 | 24,243,498 | 24,883,503 | 24,373,506 | 11,512,360 | 48,962,031 |
| `crossover_rest_lr8_3_f32` | 1,086,873,303 | 24,270,517 | 24,908,521 | 24,399,525 | 11,539,364 | 49,191,031 |
| `crossover_ramp_lr8_3_f32` | 1,192,152,639 | 30,886,516 | 31,274,520 | 35,116,525 | 15,492,368 | 109,159,031 |
| `crossover_steps_lr4_2_mono_f32` | 110,477,118 | 2,690,838 | 2,689,843 | 2,496,846 | 1,278,028 | 4,718,031 |
| `crossover_rest_lr4_2_mono_f32` | 110,528,128 | 2,717,857 | 2,716,864 | 2,536,863 | 1,300,034 | 4,767,034 |
| `crossover_ramp_lr4_2_mono_f32` | 141,370,530 | 3,837,854 | 3,772,861 | 4,472,863 | 2,798,438 | 7,712,034 |
| `crossover_steps_lr4_4_mono_f32` | 384,589,161 | 7,926,081 | 8,063,086 | 7,927,089 | 4,155,233 | 17,159,031 |
| `crossover_rest_lr4_4_mono_f32` | 384,693,183 | 8,005,107 | 8,144,112 | 8,073,112 | 4,183,244 | 17,321,034 |
| `crossover_ramp_lr4_4_mono_f32` | 473,801,354 | 10,771,106 | 10,723,111 | 16,386,112 | 6,730,647 | 26,262,035 |
| `crossover_ramp_lr4_3_f32` | 555,990,375 | 13,209,425 | 13,462,431 | 20,333,436 | 7,891,642 | 23,133,034 |
| `crossover_ramp_lr8_2_f32` | 534,059,987 | 12,402,263 | 12,658,268 | 22,412,269 | 7,561,641 | 33,898,034 |
| `crossover_sum_lr4_4_f32` | 791,002,350 | 17,212,773 | 17,487,779 | 17,040,781 | 8,376,083 | 35,187,034 |
| `crossover_steps_lr2_4_f32` | 308,731,875 | 7,922,538 | 8,177,543 | 7,821,546 | 4,022,208 | 13,295,031 |
| `crossover_rest_lr2_4_f32` | 308,819,904 | 7,982,570 | 8,249,575 | 7,896,576 | 4,049,218 | 13,378,038 |
| `crossover_ramp_lr2_4_f32` | 423,079,407 | 11,032,570 | 11,245,575 | 11,588,576 | 7,688,622 | 19,156,038 |
| `crossover_steps_bw3_4_f32` | 621,293,164 | 13,993,680 | 14,247,717 | 13,920,720 | 7,123,283 | 27,758,031 |
| `crossover_rest_bw3_4_f32` | 621,329,186 | 14,020,711 | 14,275,743 | 13,958,749 | 7,150,293 | 27,790,032 |
| `crossover_ramp_bw3_4_f32` | 742,175,450 | 20,765,632 | 20,839,632 | 23,296,637 | 11,051,697 | 30,825,032 |
| `crossover_steps_lr16_4_f32` | 3,526,778,936 | 94,055,028 | 94,570,033 | 94,314,036 | 43,823,810 | 150,202,031 |
| `crossover_rest_lr16_4_f32` | 3,526,818,965 | 94,105,059 | 94,620,064 | 94,364,067 | 43,850,819 | 150,245,031 |
| `crossover_ramp_lr16_4_f32` | 3,815,831,844 | 96,428,059 | 102,616,064 | 102,486,067 | 49,817,823 | 154,611,031 |
| `crossover_steps_lr8_4_f32` | 1,688,302,749 | 41,936,748 | 42,200,753 | 41,944,756 | 17,987,460 | 76,761,031 |
| `callmax_design_crossover` | 1,036,741 | 46,833 | 45,814 | 44,531 | 55,813 |  |
| `callmax_design_crossover_pole` | 495,773 | 30,120 | 29,607 | 31,436 | 32,930 |  |
| `callmax_design_crossover_lr16` | 2,202,123 | 89,582 | 86,496 | 83,344 | 105,807 |  |

Each shape's two ratios, `rest` over `steps` and `ramp` over `rest`:

| Shape | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| 2 bands, order 4, stereo | 1.000, 1.14 | 1.006, 1.15 | 1.006, 1.14 | 1.016, 1.90 | 1.008, 1.68 | 1.008, 1.47 |
| 4 bands, order 4, stereo | 1.000, 1.12 | 1.002, 1.46 | 1.002, 1.43 | 1.002, 1.53 | 1.003, 1.36 | 1.001, 1.00 |
| 5 bands, order 4, stereo | 1.000, 1.11 | 1.001, 1.27 | 1.001, 1.25 | 1.002, 1.41 | 1.003, 1.41 | 1.005, 2.26 |
| 3 bands, order 8, stereo | 1.000, 1.10 | 1.001, 1.27 | 1.001, 1.26 | 1.001, 1.44 | 1.002, 1.34 | 1.005, 2.22 |
| 2 bands, order 4, mono | 1.000, 1.28 | 1.010, 1.41 | 1.010, 1.39 | 1.016, 1.76 | 1.017, 2.15 | 1.010, 1.62 |
| 4 bands, order 4, mono | 1.000, 1.23 | 1.010, 1.35 | 1.010, 1.32 | 1.018, 2.03 | 1.007, 1.61 | 1.009, 1.52 |
| 4 bands, order 2, stereo | 1.000, 1.37 | 1.008, 1.38 | 1.009, 1.36 | 1.010, 1.47 | 1.007, 1.90 | 1.006, 1.43 |
| 4 bands, order 3, stereo | 1.000, 1.19 | 1.002, 1.48 | 1.002, 1.46 | 1.003, 1.67 | 1.004, 1.55 | 1.001, 1.11 |
| 4 bands, order 16, stereo | 1.000, 1.08 | 1.001, 1.02 | 1.001, 1.08 | 1.001, 1.09 | 1.001, 1.14 | 1.000, 1.03 |

At rest the moving form costs at most 1.8 % over the static one (four mono bands on the M55), under
the 3 % the design stops at, and a ramping buffer at most 2.26 times one at rest in stereo (five bands
on the host) and 2.15 in mono (two on Hexagon), under its 2.44 and 2.25. Those are the figures of
the shapes with a row: at order 10, which has none, four stereo bands ramp at 2.76 times their rest
on the host, 258,497,030 over 93,607,030 (`crossover_main.cpp` compiled as the row of order 16 is,
with `-DCATENAE_CROSSOVER_ORDER=10`), the vectoriser's again. On the M33 a frame of four stereo bands
costs 253.2 instructions in the static form, 253.7 at rest and 362.3 ramping, and 273.2 with the band
sum behind the static one; in the static form the four cost 127.8 at order 2, 222.6 at order 3, 659.4 at
order 8 and 1,477.7 at order 16. Each row prints one checksum on `m4-softfp` and the host and one on the
four keys with a fused multiply-add, `m4f`, `m33`, `m55` and `hexagon`, but at orders 2 and 3, where
`hexagon` prints one of its own. Each of the three designers' rows prints one on `m4-softfp` and `hexagon`
and one on the other three Arm keys.

#### In Q4.27

The same workload in Q4.27 (`CATENAE_CROSSOVER_T`), its noise half of 1.0 at most and each `g` the float
row's rounded to its word, at five of the shapes and one more, eight bands, where a side of the tree that
still splits at three crossovers or more is a function of its own:

| Bands | Order | Channels | Scenarios |
|--:|--:|--:|---|
| 2 | 4 | 2 | `crossover_steps_lr4_2_q4_27`, `crossover_rest_lr4_2_q4_27`, `crossover_ramp_lr4_2_q4_27` |
| 4 | 4 | 2 | `crossover_steps_lr4_4_q4_27`, `crossover_rest_lr4_4_q4_27`, `crossover_ramp_lr4_4_q4_27` |
| 8 | 4 | 2 | `crossover_steps_lr4_8_q4_27`, `crossover_rest_lr4_8_q4_27`, `crossover_ramp_lr4_8_q4_27` |
| 3 | 8 | 2 | `crossover_steps_lr8_3_q4_27`, `crossover_rest_lr8_3_q4_27`, `crossover_ramp_lr8_3_q4_27` |
| 2 | 4 | 1 | `crossover_steps_lr4_2_mono_q4_27`, `crossover_rest_lr4_2_mono_q4_27`, `crossover_ramp_lr4_2_mono_q4_27` |
| 4 | 16 | 2 | `crossover_steps_lr16_4_q4_27`, `crossover_rest_lr16_4_q4_27`, `crossover_ramp_lr16_4_q4_27` |
| 4 | 4 | 2 | `crossover_sum_lr4_4_q4_27`, the static form with a `band_sum` behind it |

The two forms at rest print one checksum here too, and each row runs integers alone and prints one on
every key. A ramping frame forms each pair's `a1` as the static form's
words are formed, a 32-bit quotient and one Newton step.

`callmax_design_crossover_q4_27` is `callmax_design_crossover` in Q4.27: the same designer, in float, over
the words, each `g` rounded once and `a1` and `a2` derived in integers, with the fixed kernel's tail and
residue. It checks the lowest crossover's `g`, read from its Q5.26 word, by the same tolerance. It
prints one checksum on `m4f`, `m33` and `m55` and another on `m4-softfp` and `hexagon`: its numbers are
float's.

The counts are Bench run [52806836737](https://github.com/tap/catenae/actions/runs/52806836737)'s, order 16's Bench run
[52916046627](https://github.com/tap/catenae/actions/runs/52916046627)'s, `hexagon`'s in packets. A run reads 64,000 frames.

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `crossover_steps_lr4_2_q4_27` | 74,935,230 | 76,215,241 | 75,448,246 | 77,626,249 | 23,852,234 | 58,499,031 |
| `crossover_rest_lr4_2_q4_27` | 74,966,240 | 76,246,251 | 75,481,255 | 77,660,260 | 23,874,240 | 58,536,032 |
| `crossover_ramp_lr4_2_q4_27` | 83,372,318 | 84,589,332 | 83,982,368 | 92,146,032 | 34,592,859 | 65,376,031 |
| `crossover_steps_lr4_4_q4_27` | 262,213,819 | 267,588,721 | 268,038,992 | 279,886,988 | 91,506,435 | 203,196,031 |
| `crossover_rest_lr4_4_q4_27` | 262,268,846 | 267,645,748 | 268,096,020 | 279,943,017 | 91,534,441 | 203,273,031 |
| `crossover_ramp_lr4_4_q4_27` | 289,288,866 | 298,259,826 | 295,773,928 | 313,102,891 | 114,525,661 | 225,278,030 |
| `crossover_steps_lr4_8_q4_27` | 741,428,813 | 755,124,824 | 754,635,363 | 809,934,953 | 243,709,935 | 601,197,031 |
| `crossover_rest_lr4_8_q4_27` | 741,506,924 | 755,206,935 | 754,718,474 | 810,014,065 | 243,745,946 | 601,287,031 |
| `crossover_ramp_lr4_8_q4_27` | 798,078,915 | 815,680,926 | 815,315,103 | 873,080,645 | 333,007,949 | 638,798,030 |
| `crossover_steps_lr8_3_q4_27` | 356,257,997 | 363,812,008 | 361,380,013 | 378,990,500 | 122,905,560 | 287,248,031 |
| `crossover_rest_lr8_3_q4_27` | 356,308,016 | 363,862,027 | 361,431,033 | 379,039,520 | 122,932,564 | 287,313,031 |
| `crossover_ramp_lr8_3_q4_27` | 386,363,600 | 396,815,611 | 395,953,617 | 432,963,101 | 153,527,568 | 307,662,030 |
| `crossover_steps_lr4_2_mono_q4_27` | 37,163,880 | 37,676,891 | 37,676,896 | 38,507,899 | 12,585,029 | 29,772,031 |
| `crossover_rest_lr4_2_mono_q4_27` | 37,229,895 | 37,742,906 | 37,742,911 | 38,571,912 | 12,609,033 | 29,819,032 |
| `crossover_ramp_lr4_2_mono_q4_27` | 44,500,393 | 45,265,404 | 44,727,408 | 47,165,912 | 22,950,437 | 33,711,032 |
| `crossover_steps_lr16_4_q4_27` | 1,205,545,852 | 1,205,196,033 | 1,201,866,395 | 1,311,933,447 | 417,109,485 | 1,032,989,031 |
| `crossover_rest_lr16_4_q4_27` | 1,205,091,873 | 1,204,422,944 | 1,200,198,667 | 1,305,940,230 | 417,134,491 | 1,035,734,031 |
| `crossover_ramp_lr16_4_q4_27` | 1,307,638,387 | 1,314,718,425 | 1,307,525,424 | 1,428,897,436 | 490,368,495 | 1,086,791,030 |
| `crossover_sum_lr4_4_q4_27` | 265,162,058 | 270,536,962 | 270,987,265 | 282,836,260 | 91,943,456 | 205,250,034 |
| `callmax_design_crossover_q4_27` | 1,016,363 | 49,044 | 47,934 | 46,947 | 58,159 |  |

Each shape's two ratios, `rest` over `steps` and `ramp` over `rest`:

| Shape | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| 2 bands, order 4, stereo | 1.0004, 1.11 | 1.0004, 1.11 | 1.0004, 1.11 | 1.0004, 1.19 | 1.0009, 1.45 | 1.0006, 1.12 |
| 4 bands, order 4, stereo | 1.0002, 1.10 | 1.0002, 1.11 | 1.0002, 1.10 | 1.0002, 1.12 | 1.0003, 1.25 | 1.0004, 1.11 |
| 8 bands, order 4, stereo | 1.0001, 1.08 | 1.0001, 1.08 | 1.0001, 1.08 | 1.0001, 1.08 | 1.0001, 1.37 | 1.0001, 1.06 |
| 3 bands, order 8, stereo | 1.0001, 1.08 | 1.0001, 1.09 | 1.0001, 1.10 | 1.0001, 1.14 | 1.0002, 1.25 | 1.0002, 1.07 |
| 2 bands, order 4, mono | 1.0018, 1.20 | 1.0018, 1.20 | 1.0018, 1.19 | 1.0017, 1.22 | 1.0019, 1.82 | 1.0016, 1.13 |
| 4 bands, order 16, stereo | 0.9996, 1.09 | 0.9994, 1.09 | 0.9986, 1.09 | 0.9954, 1.09 | 1.0001, 1.18 | 1.0027, 1.05 |

At rest the moving form costs at most 0.27 % over the static one (four bands of order 16 on the host), and a
ramping buffer at most 1.82 times one at rest in mono and 1.45 in stereo (two bands on Hexagon). On the
M33 a frame of four stereo bands costs 4,188.1 instructions in the static form, 4,189.0 at rest and
4,621.5 ramping, at rest 16.5 times `float`'s there and 0.34 of `float`'s on the soft-float M4.

The probe `crossover` holds a static crossover of three stereo bands of order 4 from its table and a
moving one of the same shape made on the target. On the M33 the moving one's design is 48 bytes and
its state 140, the static call takes 92 bytes of stack and the ramping one 156, static and painted, and the
designer 1,192 static and 1,052 painted; the code is 568 bytes for the static call, 1,402 for the moving
one and 8,688 for the designer, the C library's part in it. The link-stage gate finds no software
`double` in the image on any Arm key (`link_gate.CrossoverImageHasNoSoftwareDouble`). The probe
`crossover_fixed` holds the same two in Q4.27, with the same four calls: on the M33 a design of 48 bytes
and a state of 256, 452 bytes of stack for the static call and 676 for the ramping one, static and
painted, 1,168 static and 1,024 painted for the designer, and 2,192, 4,788 and 9,766 bytes of code
(`link_gate.CrossoverFixedImageHasNoSoftwareDouble`). Neither probe holds an order whose Butterworth has
a real pole. An image of two moving crossovers of orders 3 and 6, their designs made on the target in
`float`, links no software `double` either (`link_gate.CrossoverWithARealPoleHasNoSoftwareDouble`), and
an image of the same two at orders 4 and 8, and both probes, hold no symbol of the designer those
orders have (`link_gate.CrossoversOfPairsLinkNoPoleDesigner`), which the same pattern finds in the first
(`link_gate.ACrossoverWithARealPoleLinksItsDesigner`).

### The filter bank

`filter_bank_main.cpp` runs 1000 buffers of 64 frames of float noise, one channel, through a chain of
one `filter_bank<float, 1, Bands, Sections, Redesign>`: ten octave bands from 31.6 Hz to 15.8 kHz, or 31
third-octaves from 20 Hz to 20 kHz, at 48 kHz, read by their centres, their words constants. The states
are the crossover's: the static form (`steps`), the moving form of the same design at rest (`rest`), and
the moving form with a new design before every buffer, a third of an octave down and back, over a ramp
of the buffer's 64 frames (`ramp`).

| Bands | Sections | Scenarios |
|--:|--:|---|
| 10 | 1 | `filter_bank_steps_10_1_f32`, `filter_bank_rest_10_1_f32`, `filter_bank_ramp_10_1_f32`, `band_meter_10_1_f32` |
| 10 | 3 | `filter_bank_steps_10_3_f32`, `band_meter_10_3_f32` |
| 31 | 1 | `filter_bank_steps_31_1_f32`, `band_meter_31_1_f32` |
| 31 | 3 | `filter_bank_steps_31_3_f32`, `filter_bank_rest_31_3_f32`, `filter_bank_ramp_31_3_f32`, `band_meter_31_3_f32` |

A `band_meter` row is the band meter of the static row's design in a `tap`, a result every 480 frames
with the time weighting F at 48 kHz: over its `steps` row it is what a level costs where the bank writes
an output, with the copy of the signal the tap passes on. Its checksum folds the latest result's first
and last level too.

A shape's `rest` over its `steps` is what the comparison of a call and the ramp's memory cost: the
design stops at 3 %. Under GCC the loop both run at rest is kept from being vectorized as straight-line
code (`detail/filter_bank_kernel.h`), which GCC 13 did to one form's copy and not to the other's. The two forms at rest print one checksum
(`bench.filter_bank_at_rest_is_the_static_form_<shape>`, off the bare-metal keys). Each scenario folds
the first and last value written each buffer into a checksum.

`callmax_design_filter_bank` (`bench/icount/design_main.cpp`, QEMU keys only) is the worst single call of
`filter_bank_design<float, Bands, Sections>::from_spec()` over four: the standard's ten octave bands and
its 31 third-octaves, by their edges, each of one section a band and of three, the 31 written into a
table. It checks that the lowest band's `g` is the geometric mean of its two edges' tangents within 1e-5
of it.

The counts are Bench run [52677943089](https://github.com/tap/catenae/actions/runs/52677943089)'s, and
the `band_meter` rows' [52704125502](https://github.com/tap/catenae/actions/runs/52704125502)'s,
`hexagon`'s in packets. A run reads 64,000 frames.

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `filter_bank_steps_10_1_f32` | 310,620,533 | 9,756,548 | 9,755,553 | 9,100,556 | 4,152,208 | 15,059,031 |
| `filter_bank_rest_10_1_f32` | 310,805,242 | 9,969,250 | 9,966,254 | 9,311,278 | 4,230,269 | 15,315,032 |
| `filter_bank_ramp_10_1_f32` | 707,423,281 | 25,435,331 | 24,193,366 | 24,241,390 | 14,383,489 | 36,819,032 |
| `filter_bank_steps_10_3_f32` | 912,106,183 | 20,158,650 | 20,157,655 | 19,512,658 | 11,609,333 | 37,672,031 |
| `filter_bank_steps_31_1_f32` | 947,022,281 | 28,931,344 | 28,930,349 | 27,037,352 | 12,426,360 | 45,005,031 |
| `filter_bank_steps_31_3_f32` | 2,805,952,919 | 61,173,733 | 61,172,770 | 59,310,773 | 35,528,737 | 115,100,031 |
| `filter_bank_rest_31_3_f32` | 2,807,559,529 | 62,596,346 | 62,595,382 | 60,732,387 | 36,195,069 | 116,324,033 |
| `filter_bank_ramp_31_3_f32` | 6,362,012,784 | 209,285,260 | 209,128,265 | 228,631,269 | 130,208,872 | 316,813,031 |
| `band_meter_10_1_f32` | 422,660,661 | 9,952,000 | 9,959,138 | 9,311,293 | 5,709,764 | 16,431,552 |
| `band_meter_10_3_f32` | 1,023,028,487 | 20,355,968 | 20,362,005 | 19,725,827 | 10,989,942 | 37,135,953 |
| `band_meter_31_1_f32` | 1,294,243,903 | 29,158,308 | 29,166,377 | 27,320,976 | 16,547,856 | 51,030,130 |
| `band_meter_31_3_f32` | 3,150,931,159 | 61,496,138 | 61,504,207 | 59,622,661 | 32,666,125 | 113,365,592 |
| `callmax_design_filter_bank` | 52,443,572 | 3,833,466 | 3,822,986 | 3,948,530 | 3,060,866 |  |

Each shape's two ratios, `rest` over `steps` and `ramp` over `rest`:

| Shape | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| 10 bands of 1 section | 1.001, 2.28 | 1.022, 2.55 | 1.022, 2.43 | 1.023, 2.60 | 1.019, 3.40 | 1.017, 2.40 |
| 31 bands of 3 | 1.001, 2.27 | 1.023, 3.34 | 1.023, 3.34 | 1.024, 3.76 | 1.019, 3.60 | 1.011, 2.72 |

At rest the moving form costs at most 2.4 % over the static one (31 bands of three sections on the M55),
under the 3 % the design stops at, and a ramping buffer 2.27 to 3.76 times one at rest. On the M4F a frame
of 31 bands of three sections costs 955.8 instructions in the static form, 978.1 at rest and 3,270.1 ramping.

A band's level over the bank's output is 0.1 to 0.3 of an instruction a frame on the three Arm keys with an
FPU, the meter over its `steps` row and divided by the 64,000 frames and the bands; 173.3 to 175.1 on
`m4-softfp`, where each operation is a call; and from 0.9 fewer to 3.0 more on the host and 1.4 fewer to 2.4
more on `hexagon`, in packets. The 31 bands of three sections are metered on the M4F for 960.9 instructions a
frame, 46.1 million a second at 48 kHz.

Each row prints one checksum on `m4-softfp` and the host, which fuse no multiply-add, and
one on `m4f`, `m33` and `m55`, which do; `hexagon` prints the Arm keys' where a band has one section and
another where it has three. `callmax_design_filter_bank` prints one on the three Arm keys with an FPU and
one of its own on each of the others.

The probe `filter_bank` holds 31 bands of three sections from the example's table as a static bank, as
one that ramps and as a real-time analyzer, no designer in the image. On the M33 the moving one's design is 28 bytes, a view
of its table and the ramp's length, and its state 3,724; the static call takes 160 bytes of stack and the
ramping one 352, static and painted; the code is 448 bytes for the static call and 2,560 for the moving one.
The analyzer's call takes 184 bytes of stack and 840 of code.
The link-stage gate finds no software `double` in the image on any Arm key
(`link_gate.FilterBankImageHasNoSoftwareDouble`).

### A design read at a frequency

`response_main.cpp` reads one design in `float` at 1000 frequencies from 0 to just under 1/2, each reading
out of line, and folds each one's bits into a checksum; a count over 1000 is what a point of a curve
costs, the loop's own dozen or so instructions with it. Each design is one of two, chosen when the program
runs.

| Scenario | What it reads |
|---|---|
| `response_biquad_f32`, `group_delay_biquad_f32` | A `biquad_design<float, 1>`'s response, and its group delay |
| `response_svf_f32`, `group_delay_svf_f32` | An `svf_design<float, 1>`'s, a low-pass |
| `response_svf_q31` | The response of the same filter in q31, its words integers |
| `response_svf_control_f32` | The response of an `svf_controlled_design<float, 1>` at a control, which moves with the frequency |
| `response_fir_63_f32`, `group_delay_fir_63_f32` | An FIR of 63 taps that do not mirror each other; taps that do have their centre's delay, which is no sum |
| `response_fft_fir_64_f32` | An FFT FIR's design of 65 bins, whose cost is in proportion to its transform, 128 |

The counts, from Bench run [53174750517](https://github.com/tap/catenae/actions/runs/53174750517), C++20 and C++23 counted equal to C++17:

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `response_biquad_f32` | 4,527,533 | 153,582 | 154,619 | 154,622 | 99,023 packets | 211,013 |
| `group_delay_biquad_f32` | 4,909,425 | 180,504 | 180,509 | 187,512 | 117,925 packets | 221,020 |
| `response_svf_f32` | 4,290,664 | 171,503 | 170,508 | 167,511 | 98,239 packets | 209,009 |
| `group_delay_svf_f32` | 4,367,663 | 186,504 | 183,509 | 190,512 | 98,925 packets | 215,020 |
| `response_svf_q31` | 2,263,664 | 235,504 | 234,509 | 237,512 | 83,023 packets | 138,015 |
| `response_svf_control_f32` | 5,477,502 | 202,493 | 201,498 | 198,501 | 150,017 packets | 253,000 |
| `response_fir_63_f32` | 305,352,613 | 7,776,407 | 7,909,913 | 7,968,925 | 3,741,635 packets | 14,528,569 |
| `group_delay_fir_63_f32` | 634,336,752 | 19,859,919 | 19,742,425 | 19,926,437 | 8,217,535 packets | 29,135,002 |
| `response_fft_fir_64_f32` | 296,765,687 | 9,518,470 | 9,517,971 | 9,519,974 | 7,904,855 packets | 11,261,393 |

The checksums fall in groups by how each key's compiler fuses a multiply-add: one for the M4F, the M33 and the
M55, another for the soft-float M4 and x86-64, which have none, and the Hexagon's own, but that its 63-tap
FIR prints the second group's and its FFT FIR the first's.

The probe `response` holds one point of each, every design a constant and no designer in the image. The
link-stage gate finds no software `double` and no function of the maths library in it on any Arm key
(`link_gate.ResponseImageHasNoSoftwareDouble`, `link_gate.ResponseImageLinksNoMathsLibrary`).

### The holder of bands

`multiband_main.cpp` runs 1000 buffers of 64 frames of noise through a chain, a stereo gain in
each band, each at a level of its own and none ramping. A run reads 64,000 frames.

| Scenario | What it runs |
|---|---|
| `each_band_4_f32` | A chain of one `each_band` of four stereo gains, its input the bands' 8 channels |
| `each_band_8_f32` | The same of eight, 16 channels |
| `multiband_3_f32` | `multiband_of()` a static crossover of three bands of order 4 and three gains, stereo in and out |
| `multiband_5_f32` | The same of five bands |
| `multiband_3_q4_27` | `multiband_3_f32`'s bands and gains in Q4.27, between a `convert` from q31 and one back to it |

The crossovers are the crossover's rows', from 100 Hz to 8 kHz evenly in the logarithm, their design a
constant. `multiband_5_f32` reads the input `crossover_steps_lr4_5_f32` reads, through a crossover of the
same corners, so what it costs over that row is the holder, its gains and the sum, to within what the two
rows fold. The `each_band` rows make 4 and 8 times a stereo signal's noise, which their counts hold. Each
scenario folds the last frame written each buffer, every channel of it, into a checksum, so a band that
stands in another's place moves it.

The counts are Bench run [52512098913](https://github.com/tap/catenae/actions/runs/52512098913)'s, `hexagon`'s in packets,
`multiband_3_q4_27`'s Bench run [52806836737](https://github.com/tap/catenae/actions/runs/52806836737)'s.

| Scenario | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | `host` |
|---|--:|--:|--:|--:|--:|--:|
| `each_band_4_f32` | 81,319,737 | 10,562,636 | 10,627,641 | 7,352,642 | 3,266,338 | 8,636,035 |
| `each_band_8_f32` | 162,564,480 | 21,097,600 | 21,146,604 | 14,666,603 | 6,489,848 | 17,326,038 |
| `multiband_3_f32` | 525,983,020 | 15,295,774 | 15,292,778 | 12,920,781 | 7,455,244 | 24,202,038 |
| `multiband_5_f32` | 1,166,779,819 | 34,529,207 | 35,059,211 | 31,236,216 | 14,837,375 | 51,864,038 |
| `multiband_3_q4_27` | 182,625,421 | 186,914,219 | 187,424,499 | 190,012,294 | 60,746,147 | 141,865,169 |

Over the crossover alone, the holder, five gains and the sum cost 138.8 instructions a frame on
both the M33 and the M4F. Twice the bands cost 1.987 to 2.006 times the count. Each `each_band` row
prints one checksum on every key, and so does `multiband_3_q4_27`; each `float` `multiband` row, as the
crossover's do, one on the four keys with a fused multiply-add and one on `m4-softfp` and the host.

The probe `multiband` holds a static multiband of three stereo bands of gains, its crossover the
example's table: its configuration, state and workspace as the target lays them out, and the stack and
the code of `reset` and `process`. On the M33 its configuration is 72 bytes, its state 176 and its
workspace 2,572; `process` is 1,316 bytes of code and takes 108 of stack, static and painted alike.
The link-stage gate finds no software `double` in the image on any Arm key
(`link_gate.MultibandImageHasNoSoftwareDouble`).

### The queue

`queue_push_take` runs 1000 rounds through a `queue<slot, 32>` whose item is a MIDI queue's slot,
four words and a stamp, 20 bytes (`bench/icount/queue_main.cpp`): each round pushes 16 items and
then takes every item the queue holds, and every 50th pushes 40, so that the queue fills and drops
8. That is 16,480 pushes, 160 of them dropped, and 16,320 items taken, each folded into a checksum,
`f682684070c84c89` on every key, with the count of drops at the end. From Bench run
[49922774191](https://github.com/tap/catenae/actions/runs/49922774191).

| Key | `queue_push_take` | A push, its take and its fold |
|---|--:|--:|
| `m4-softfp` | 1,455,231 | 88.3 |
| `m4f` | 1,455,242 | 88.3 |
| `m33` | 1,387,326 | 84.2 |
| `m55` | 1,390,652 | 84.4 |
| `hexagon` | 608,173 packets | 36.9 packets |
| `host` | 1,116,033 | 67.7 |

The last column is the count over the pushes: the item's making and the checksum's fold, eight
bytes through FNV-1a, are most of it. The soft-float M4 counts what the M4F does within 11
instructions a run, the queue being integers alone.

### The exchange

`bench/icount/exchange_main.cpp` runs 1000 turns of an exchange's two sides, the control thread
asking for a table and posting a design of it and the audio thread making its one call before a run,
and, but in the row of a stage that fades, once more after it with nothing waiting. The stage is as
small as the exchange allows, its design a pointer and six words and its state one pointer, so a row is the exchange's own cost.

- `exchange_turns`: the whole run, both sides.
- `callmax_exchange_take_none`: the largest `take_into()` with nothing waiting, what every callback
  pays.
- `callmax_exchange_take`: the largest that sets a design on a stage that steps, so the table before
  comes back in the same call.
- `callmax_exchange_take_fade`: the largest on a stage that fades, where every other design views the
  table the state already reads, so one call says that the design before is settled on, sets this one
  and says so of it too.
- `callmax_exchange_slot` and `callmax_exchange_post`: the control thread's, the largest
  `writable_slot()` with a notice waiting and the largest `post()` through the slots.

`callmax_exchange_take_fade`, whose posts are others, prints the checksum `6cf7959e7db25d59` on every
key, and the rest `26b32fcdb82c5ed5`. From Bench run
[52761743734](https://github.com/tap/catenae/actions/runs/52761743734); the largest calls are counted
on the QEMU keys only, and `hexagon` counts packets:

| Key | `exchange_turns` | Take, none waiting | Take, a step | Take, a fade | Ask for a slot | Post |
|---|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 202,884 | 10 | 73 | 112 | 61 | 46 |
| `m4f` | 202,895 | 10 | 73 | 112 | 61 | 47 |
| `m33` | 191,403 | 9 | 72 | 105 | 56 | 45 |
| `m55` | 191,404 | 9 | 69 | 102 | 57 | 45 |
| `hexagon` | 206,313 packets | 13 | 143 | 154 | 30 | 18 |
| `host` | 131,673 | — | — | — | — | — |

### The MIDI queue's producer

`bench/icount/midi_main.cpp` counts what a UART's receive interrupt and a producer on another
thread do, each a call into the compiled core (`src/midi.cpp`, `src/frame_clock.cpp`), the clock
3125 ticks in 6 frames and its latest buffer begun at tick 1,000,000:

- `midi_isr_f32`: 100 rounds of a mixed stream of 36 bytes (notes under running status, a
  controller, pitch bend, an RPN and its value, clocks inside messages and a short SysEx), each byte
  parsed and each packet it completes translated, stamped and pushed into a `midi_queue<64>`, the
  queue drained after each round and every item folded into the checksum.
- `midi_isr_two_f32`: the same over F0 01 F6, where every third byte ends a SysEx and is a message of
  its own, two packets from one byte, the interrupt's worst.
- `midi_translate`: 2,000 packets of the MIDI 1.0 protocol, the mixed stream's eleven channel voice
  messages from a table, each translated into the MIDI 2.0 protocol's.
- `midi_stamp`: 2,000 readings within the latest buffer, 16 ticks apart, each stamped.
- `midi_stamp_behind`: 2,000 readings taken before the latest buffer began, 521 ticks apart, to
  31.2 buffers back, each stamped by counting the frames back.

The checksums, the same on every key: `47ed66833650b01c`, `30030e69005f4101`, `eb1d70e67f9a5b15`,
`47d46f8101bb6abe` and `754c1b4edc64e1e5`. From Bench run
[50065026959](https://github.com/tap/catenae/actions/runs/50065026959).

| Key | `midi_isr_f32` | `midi_isr_two_f32` | `midi_translate` | `midi_stamp` | `midi_stamp_behind` | A byte, mixed | A byte, F0 01 F6 | A translation | A stamp | A stamp behind |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 361,285 | 484,958 | 148,997 | 95,582 | 107,505 | 100.4 | 134.7 | 74.5 | 47.8 | 53.8 |
| `m4f` | 361,296 | 484,971 | 149,008 | 95,595 | 107,516 | 100.4 | 134.7 | 74.5 | 47.8 | 53.8 |
| `m33` | 357,101 | 472,905 | 146,643 | 91,632 | 103,521 | 99.2 | 131.4 | 73.3 | 45.8 | 51.8 |
| `m55` | 357,903 | 480,108 | 145,191 | 91,635 | 103,524 | 99.4 | 133.4 | 72.6 | 45.8 | 51.8 |
| `hexagon` | 178,638 packets | 235,541 packets | 70,105 packets | 54,251 packets | 62,035 packets | 49.6 packets | 65.4 packets | 35.1 packets | 27.1 packets | 31.0 packets |
| `host` | 436,535 | 515,242 | 191,828 | 90,018 | 100,018 | 121.3 | 143.1 | 95.9 | 45.0 | 50.0 |

The last five columns are each count over its calls, 3,600 bytes or 2,000 packets and stamps, with
the checksum's fold, one multiply a word, in them, and on the QEMU keys the run's start-up and its
printing too, which count the whole run; on the host callgrind counts `catenae_host_counted()` alone.
A byte's figure carries its share of the queue's push, its take and the drain's fold. The two M4
keys count the same within 13 instructions a run, the path being integers alone.

### The helper

`bench/icount/midi_play_main.cpp` counts `play`, which splits a chain's call at each packet due in
it. The voice is a ramped `gain<float, 2>` then the LFO example's `svf<float, 2, 1, frequency>`,
its cutoff a control that moves each call, run for 200 calls of 64 frames of stereo float noise;
where a call has packets, each is a controller pushed into a `midi_queue<32>` before the call,
stamped a buffer before its frame, and the handler sets the gain's level from its value:

- `midi_play_process_f32`: the voice by `process()`, no queue.
- `midi_play_none_f32`: by `play()`, one queue, no packet: the entry's checks, which are the
  chain's `check_call` and then the latency's, the clock published and the call run by the chain's
  `run_call`, the same checksum as `process()`.
- `midi_play_1_f32` and `midi_play_split_1_f32`: one packet a call at frame 32, by `play()` and by
  hand, the packet taken from the queue at its frame and the call cut there: the same checksum.
- `midi_play_16_f32` and `midi_play_split_16_f32`: sixteen a call, every fourth frame from 2.

The hand split pushes and takes the same packets, so a row's excess over its split is the helper's
own: the clock, the checks, each queue's front, the frame's subtraction and the late count.

In that run each `play` row's checksum is its split's on every key, and `midi_play_none_f32`'s is
`midi_play_process_f32`'s. The ratchet does not gate the two as equal, a row's checksum being
gated against its own record alone; the battery's comparison of `play` with a split by hand does
(`tests/test_play.cpp`). The checksums: `43b75d70ef0d287b`, `756db69d98f7f499` and `0b9a99857f063e3e` (none or
no packet, 1, 16) on the host and the soft-float M4, `abe8968c73f93e7d`, `1cdd38e07459e4a2` and
`d3a141460fc005f9` on the M4F, the M33, the M55 and Hexagon, whose floating-point units fuse a
multiply and an add. From Bench run
[51348446614](https://github.com/tap/catenae/actions/runs/51348446614).

| Key | `process_f32` | `none_f32` | `1_f32` | `split_1_f32` | `16_f32` | `split_16_f32` | No packet, over `process()`, a call | 1 packet, over the split, a call | 16 packets, over the split, a call | Fitted: a call | Fitted: a packet |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 34,218,627 | 34,293,826 | 35,348,470 | 35,301,072 | 38,047,502 | 37,973,304 | 376.0 | 237.0 | 371.0 | 228.1 | 8.9 |
| `m4f` | 1,501,788 | 1,602,380 | 1,751,381 | 1,694,784 | 2,848,266 | 2,765,064 | 503.0 | 283.0 | 416.0 | 274.1 | 8.9 |
| `m33` | 1,477,794 | 1,576,585 | 1,726,585 | 1,669,587 | 2,815,703 | 2,740,299 | 494.0 | 285.0 | 377.0 | 278.9 | 6.1 |
| `m55` | 1,502,791 | 1,504,991 | 1,682,991 | 1,653,991 | 2,828,894 | 2,774,897 | 11.0 | 145.0 | 270.0 | 136.7 | 8.3 |
| `hexagon` | 1,093,878 packets | 1,100,673 packets | 1,285,473 packets | 1,273,675 packets | 3,525,691 packets | 3,495,290 packets | 34.0 packets | 59.0 packets | 152.0 packets | 52.8 packets | 6.2 packets |
| `host` | 1,812,863 | 1,871,489 | 2,024,489 | 1,966,682 | 2,898,478 | 2,877,468 | 293.1 | 289.0 | 105.0 | 301.3 | -12.3 |

Each derived column is a difference of two rows over the 200 calls. The fit takes the excess over
the split at 1 and 16 packets as a cost a call and a cost a packet, the two not to be added to the
columns before them. The split takes each packet from the queue as `play` does, so a packet's
front and pop are in both and its cost is the helper's own few instructions, where the design's
sketch (`docs/design/midi.md` 6.7) counted a split without the queue. The first derived column is
`play` with no packet against an unsplit `process()`, the clock's publishing and the entry's
checks; on the M55 the compiler inlined the two alike. On the host the fit's cost a packet is
negative, sixteen packets a call standing nearer their split than one does: it is no packet's cost.

The three `play` rows moved with the change that has `play` make the chain's whole entry once and
run its pieces without the entry's checks (CAT-CHAIN-033 and 034). They rose by up to 2.4 % on the
host, the M33 and the M4F while the code of the callback that calls `play` got shorter by 46 to 54
bytes on the four Cortex-M keys (`code.process` of the probe `midi`, its artifacts in the same run
beside those of `main`'s Bench run
[51347515081](https://github.com/tap/catenae/actions/runs/51347515081)): the compiler inlines the
helper into the workload's one function, whose own loops it then allocates otherwise.

### The FFT FIR

`fft_fir_f32` runs the long filter of `examples/long_filter.h`, the 255-tap low-pass at 0.1 by
`fft_fir` in blocks of 256 in `steady<>`, and `fir_f32_255` the same taps frame by frame
(`example::long_direct`), each stereo over 1000 callbacks of 64 frames of noise, every design a
table (`bench/icount/fft_fir_main.cpp`). `callmax_fft_fir_f32` is the FFT FIR's worst single
callback, and `callmax_design_fft_fir_f32_255` the spectrum's `make()` from the ROM taps (QEMU
keys only). From Bench run [46028066821](https://github.com/tap/catenae/actions/runs/46028066821);
every key counted C++20 and C++23 equal to C++17.

| Key | `fft_fir_f32` | `fir_f32_255` | `callmax_fft_fir_f32` | `callmax_design_fft_fir_f32_255` |
|---|--:|--:|--:|--:|
| `m4-softfp` | 483,147,552 | 2,782,681,026 | 1,870,403 | 625,297 |
| `m4f` | 24,885,679 | 134,344,042 | 89,760 | 585,944 |
| `m33` | 24,912,209 | 134,348,070 | 89,817 | 587,013 |
| `m55` | 24,136,464 | 126,281,077 | 87,603 | 30,402 |
| `hexagon` | 9,465,545 packets | 34,694,069 packets | 31,759 packets | 21,401 packets |
| `host` | 27,960,708 | 79,557,686 | (QEMU keys only) | (QEMU keys only) |

`fft_fir_f32` prints one checksum on all six keys, `87742697d2772ab4`: its transforms and its
product are the core's, at contraction off, and the product is kept scalar under GCC, whose
vectorizer would otherwise use MVE's fused VCMLA on the M55. The direct form prints
`3d07ca246d850106` where the compiler fuses no multiply-add (the soft-float M4, x86-64) and
`3dd3119859716d0e` where it does, the FIR's header kernel compiled under the workload's flags;
the spectrum's `make()` prints `22b9b754269c82dd` on every QEMU key.

A run writes 128,000 samples, so on the M33 the FFT FIR costs 195 instructions a sample and the
direct form 1,050, 5.4 times as many; 5.2 times on the M55, 5.8 on the soft-float M4, 3.7 on
Hexagon and 2.8 on the host. The work is not even: three callbacks in four only copy, and the
fourth runs the block, the worst at 89,817 instructions on the M33 against a mean of 23,350
(the plugin's line for `callmax_fft_fir_f32`), still below the direct form's 134,300 on every
callback. On the M33 a voice is 8,204 bytes and the workspace 4,620 (`sizeof.state`,
`sizeof.workspace` in the `fft_fir` probe's table), its unit's `.rodata` 2,060 bytes, the spectrum's
2,056 among them, and
`process` reaches 560 bytes of stack static, 544 painted. The spectrum's `make()` is one double
transform of 512, software double on the M4, M4F and M33, and reaches 872 bytes of stack on the
M33 (the `designers` probe, static and painted alike).

### The analyzers

`meters_f32` runs the stereo bus of `examples/meters.h`, four taps in one chain: peak and RMS over
4,800 frames every 480, the EBU's peak programme meter from its table, and the cross-correlation
of the two channels at up to 16 frames either way. `meters_q15` and `meters_q31` run peak, RMS and
the same cross-correlation in Q15 and Q31. Each runs 1000 callbacks of 64 stereo frames of noise,
the right channel half the left, and folds every result into a checksum as it completes
(`bench/icount/meters_main.cpp`). `callmax_design_ppm` is the worst of the programme meter's
`make()` at 44.1, 48 and 96 kHz (`bench/icount/ppm_design_main.cpp`, QEMU keys only). From Bench
run [46060474080](https://github.com/tap/catenae/actions/runs/46060474080), and `meters_f32` from
[46072902024](https://github.com/tap/catenae/actions/runs/46072902024), after the peak meter came to
compare its magnitudes by their bits:

| Key | `meters_f32` | `meters_q15` | `meters_q31` | `callmax_design_ppm` |
|---|--:|--:|--:|--:|
| `m4-softfp` | 245,607,427 | 17,548,182 | 42,331,027 | 81,511,185 |
| `m4f` | 18,939,536 | 17,546,339 | 45,404,771 | 81,511,156 |
| `m33` | 22,081,307 | 17,547,036 | 43,302,954 | 81,511,157 |
| `m55` | 21,802,094 | 21,653,088 | 46,833,233 | 4,533,124 |
| `hexagon` | 8,751,295 packets | 8,380,032 packets | 7,634,865 packets | 4,561,902 packets |
| `host` | 14,474,118 | 11,778,985 | 21,644,983 | (QEMU keys only) |

The fixed-point workloads print one checksum on all six keys, `f91f6eff21c5dcf3` in Q15 and
`79b7e749d7997564` in Q31: their sums are integers. The float bus prints `048fcf26e30a857c` where
no multiply-add is fused (the soft-float M4, x86-64), `1278cb8a28858df2` on the M4F and M33,
another on the M55 and another on Hexagon: the meters are header templates, compiled here under
the workload's flags, and their cards pin the bits at contraction off only. The design's `make()`
prints `5c72d1223fe4f81d` on every QEMU key.

A run reads 128,000 samples, so on the M33 the bus costs 173 instructions a sample, the four
meters together, of which the 33 lags of the cross-correlation are most; in Q15 peak, RMS and the
correlation cost 137 and in Q31 338, whose products are 64 bits rounded to the window's shift. On
the M33 the bus's state is 2,200 bytes and its workspace 520 (`sizeof.state`, `sizeof.workspace`
in the `meters` probe's table), and its `process` reaches 312 bytes of stack, static and painted
alike. The programme meter's `make()` simulates its integration's burst about ten times in
double: 81.5 M instructions on the M4, M4F and M33, whose double is software, and 4.5 M on the
M55; 1,108 bytes of stack static on the M33, 424 painted (the `designers` probe). A target that
cannot afford it holds the numbers as a table, as the example does.

### Loudness and true peak

`loudness_f32` runs the programme meters of `examples/loudness.h`, two taps in one chain: loudness,
its K-weighting BS.1770-4's 48 kHz table, a result every 960 frames with five to the 100 ms
step, and true peak over the last 48,000 frames. `true_peak_q15` and `true_peak_q31` run true
peak alone in Q15 and Q31. Each runs 1000 callbacks of 64 stereo frames of noise, the right
channel half the left, and folds every result into a checksum as it completes
(`bench/icount/loudness_main.cpp`); 64,000 frames hold 13 steps, so the integrated value's two
passes over the histogram run ten times. `callmax_design_k_weighting` is the worst of the
K-weighting's `make()` at 44.1, 48 and 96 kHz (`bench/icount/k_weighting_design_main.cpp`, QEMU keys
only). From Bench run [46089381559](https://github.com/tap/catenae/actions/runs/46089381559), the
K-weighting's column from Bench run [53116255737](https://github.com/tap/catenae/actions/runs/53116255737):

| Key | `loudness_f32` | `true_peak_q15` | `true_peak_q31` | `callmax_design_k_weighting` |
|---|--:|--:|--:|--:|
| `m4-softfp` | 659,090,464 | 25,809,265 | 27,368,452 | 2,874,346 |
| `m4f` | 20,034,608 | 26,196,610 | 27,247,185 | 2,809,931 |
| `m33` | 20,600,829 | 27,480,547 | 27,501,256 | 2,810,714 |
| `m55` | 20,416,694 | 26,476,034 | 27,494,198 | 115,365 |
| `hexagon` | 7,727,524 packets | 3,915,306 packets | 12,811,606 packets | 182,323 packets |
| `host` | 28,169,662 | 19,836,435 | 23,880,237 | (QEMU keys only) |

The fixed-point workloads print one checksum on all six keys, `df60145a648e425e` in Q15 and
`402f9e399a1376d6` in Q31: their sums are exact integers. The float meters print
`782036b920fbcb58` where no multiply-add is fused (the soft-float M4, x86-64), `ac62b2bc891974b8`
on the M4F, M33 and M55, and `a85a4d0b59ce90bc` on Hexagon: header templates, their cards pinning
the bits at contraction off only. The K-weighting's `make()` prints `ca9ed12f7d4afe66` on every
QEMU key.

A run reads 128,000 samples, so on the M33 loudness and true peak together cost 161 instructions a
sample, and true peak alone 215 in Q15 and in Q31: its 48 products a frame are one integer
multiply-add each either way, 32 bits from Q15 and 64 from Q31. On Hexagon Q15 costs 31 packets a
sample and Q31 100. On the M33 the programme
meters' state is 5,304 bytes, 4,000 of them the histogram, and their workspace 516; `process`
reaches 220 bytes of stack static and 172 painted. The K-weighting's `make()` inverts the two
sections, makes them again and searches their tails, in double: 44.3 M instructions on the M4,
M4F and M33, whose double is software, and 1.3 M on the M55; 2,240 bytes of stack static on the
M33 and 2,232 painted (the `designers` probe). The example holds its table in ROM.

### The transform domain

`denoise_f32` runs PLAN.md 9.5's region of `examples/spectral_gate.h` inside `steady`: an STFT of 512
samples every 128 with the periodic Hann window, the spectral gate over its 257 bins, and the inverse,
mono. It runs 1000 callbacks of 64 frames of a tone at bin 32's centre, its 16 values constants, in
noise, and folds the first and last value each callback writes into a checksum
(`bench/icount/denoise_main.cpp`); 64,000 frames are 500 hops, the transforms running in every second
callback. `callmax_denoise_f32` is the worst single callback, one that completes a hop (QEMU keys
only). From Bench run [46102211148](https://github.com/tap/catenae/actions/runs/46102211148):

| Key | `denoise_f32` | `callmax_denoise_f32` |
|---|--:|--:|
| `m4-softfp` | 523,166,052 | 1,021,300 |
| `m4f` | 29,519,587 | 55,913 |
| `m33` | 29,475,064 | 55,814 |
| `m55` | 27,938,592 | 53,117 |
| `hexagon` | 20,234,622 packets | 39,483 packets |
| `host` | 28,873,382 | (QEMU keys only) |

The workload prints `bf6760e9ba6b0237` where no multiply-add is fused (the soft-float M4, x86-64),
`0b55528007bae901` on the M4F, M33 and Hexagon, and `22b4c2de939d0c6e` on the M55: the transforms
are the core's, built at contraction off, and the windowing, the gate and the overlap-add are header
templates under the caller's flags, their bits pinned at contraction off only (the STFT's card).

A run reads 64,000 samples, so on the M33 the region costs 461 instructions a sample. A callback
of 64 frames costs 29,475 on average and 55,814 at worst: `steady` evens out the frames each
callback returns, not the work, and the callback that completes a hop runs both transforms, whose
cost alone is 34,302 (twice `callmax_fft_f32_512`, below). On the M33 the region's state is 6,684
bytes and its workspace 5,148 (`sizeof.state`, `sizeof.workspace` in the `denoise` probe's table),
its `process` reaches 648 bytes of stack static and 632 painted, and the image keeps 2,964 bytes of
the core's constants: the Hann window's 257 floats at 512 and the transform's tables at 512, section
garbage collection leaving the core's other windows out: 99 tables in float and double then, 491,640
bytes in all, and 339 since the windows took the FFT's set, 1,624,200 bytes (`nm -S` over
`src/window.cpp`'s object, GCC 13 on x86-64).

`stft_f32_960` runs the pair alone at a segment of the FFT's set, `stft<float, 960, 480, 1> |
istft<float, 960, 480, 1>`, 20 ms at 48 kHz by a hop of half, under Hann in `steady`, mono, in 1000
callbacks of 64 frames of noise within a quarter of full scale (`bench/icount/stft_f32_main.cpp`):
64,000 frames are 133 hops, each running the forward and the inverse at 960 (CM). It is the own float
engine's alone, no back end taking 960. Its counts are Bench run
[48054125781](https://github.com/tap/catenae/actions/runs/48054125781)'s, the first of the change
that adds it:

| Key | `stft_f32_960` |
|---|--:|
| `m4-softfp` | 295,365,429 |
| `m4f` | 18,677,071 |
| `m33` | 18,719,680 |
| `m55` | 17,503,409 |
| `hexagon` | 8,583,756 packets |
| `host` | 19,768,941 |

On the M33 that is 292 instructions a frame. The workload prints `31e6053cb5d0580b` where no
multiply-add is fused (the soft-float M4, x86-64), `895cbde0ffe843db` on the M4F, M33 and Hexagon,
and `edf0754ad64eb1d9` on the M55, grouped as `denoise_f32`'s are and for the same reason: the
transforms are the core's, and the windowing and the overlap-add header templates under the
caller's flags.

### The floating FFT

`fft_f32_512`, `fft_f32_2048` and `fft_f64_512` run a forward and an inverse transform of each
frame over 2^20 samples (`bench/icount/fft_main.cpp`, DspTap's `rfft_*` scenarios on catenae's
plan and frame); `callmax_fft_f32_512` is the worst single transform at 512 in float. Each
prints the same checksum on every key: the engine's bits do not depend on the target.

| Key | `fft_f32_512` | `fft_f32_2048` | `fft_f64_512` | `callmax_fft_f32_512` |
|---|--:|--:|--:|--:|
| `m4-softfp` | 1,830,311,721 | 2,261,476,005 | 2,445,329,815 | 432,919 |
| `m4f` | 79,981,060 | 96,163,204 | 2,436,625,831 | 17,243 |
| `m33` | 79,768,128 | 95,909,313 | 2,438,010,308 | 17,151 |
| `m55` | 82,942,533 | 98,849,221 | 89,437,278 | 18,046 |
| `hexagon` | 26,962,638 packets | 33,073,358 packets | 58,382,838 packets | 5,979 |
| `host` | 96,305,187 | 115,922,467 | 94,855,204 | (QEMU keys only) |

The double scenario is software double on the M4, M4F and M33, whose FPUs are single
precision, and an instruction per operation on the M55 and the host.

`fft_f32_960` runs the same scenario at 960 = 2^6 x 15, 20 ms at 48 kHz, a length with a factor 3
or 5 (CM, `src/fft_mixed.h`), over 1,092 frames, and `fft_f32_1024` at the power of two above it,
over 1,024: the first's count per N log2 N is read against the second's, which
`docs/design/fft_lengths.md` 5.6 holds to 1.6 times, the ratio being (`fft_f32_960` / (1,092 x 960 x
log2 960)) / (`fft_f32_1024` / (1,024 x 1,024 x 10)). Both are the own float engine's alone, no back
end taking 960, and each prints one checksum on every key, `0b00e21c7848237d` and
`e9bee7fa15ce7f48`. From Bench run [47986160689](https://github.com/tap/catenae/actions/runs/47986160689):

| Key | `fft_f32_960` | `fft_f32_1024` | 960 per N log2 N, against 1024 |
|---|--:|--:|--:|
| `m4-softfp` | 2,293,659,699 | 2,046,663,859 | 1.13 |
| `m4f` | 119,426,292 | 89,115,701 | 1.35 |
| `m33` | 119,579,233 | 88,890,450 | 1.36 |
| `m55` | 121,778,526 | 91,558,998 | 1.34 |
| `hexagon` | 45,395,706 packets | 30,754,294 packets | 1.49 |
| `host` | 143,291,185 | 106,638,371 | 1.36 |

A plan made at run time takes either kind of length, so the `fft` probe's `make()` reaches the mixed engine's table builder too: on the M33 3,968 bytes of
code against 2,388 before it, and 828 bytes of stack static against 540, while its `forward` and
`inverse`, from the constant tables of 512, did not move. The mixed engine is compiled in a unit of
its own, `src/fft_mixed.cpp`: beside the power-of-two kernel in `src/fft.cpp` it spent GCC's growth
budget for inlining, and Bench run 47961073548 counted the M55's `fft_f32_512` at 110,711,365
against its baseline's 82,942,533, the same bits.

### The fixed-point FFT and transform domain

`fft_q31_512` runs q31's fixed forward and block-floating inverse of each frame over 2^20 samples,
and `fft_q15_512` q15's forward alone, through a static scratch (a Q15 spectrum has no inverse,
D38), the floating workloads' scenario (`bench/icount/fft_main.cpp`); `callmax_fft_q31_512` is
q31's worst single transform. `stft_q31` runs `stft<q31, 512, 128, 1> | istft<q31, 512, 128, 1>`
under Hann in `steady`, in 1000 callbacks of 64 frames of noise within a quarter of full scale
(`bench/icount/stft_q31_main.cpp`), and `fft_fir_q31` the long-filter example's 255-tap low-pass
in q31, stereo, in `steady`, its ROM spectrum converted to Q2.29 while the workload compiles
(`bench/icount/fft_fir_main.cpp`); the `callmax_` forms are their worst callbacks (QEMU keys
only). Each prints one checksum on every key, the arithmetic being integer: `6228adbba4a905de`,
`aa452206c833bc43`, `2db63545effee3fd` and `4c8012bfc6fa3497`. From Bench run
[46154668754](https://github.com/tap/catenae/actions/runs/46154668754):

| Key | `fft_q15_512` | `fft_q31_512` | `callmax_fft_q31_512` | `stft_q31` | `callmax_stft_q31` | `fft_fir_q31` | `callmax_fft_fir_q31` |
|---|--:|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 325,681,896 | 742,525,361 | 185,643 | 195,991,460 | 389,831 | 205,191,542 | 820,219 |
| `m4f` | 328,049,400 | 743,898,785 | 185,763 | 196,395,976 | 390,896 | 205,414,656 | 821,559 |
| `m33` | 331,027,221 | 745,699,006 | 186,536 | 196,941,002 | 391,914 | 205,938,111 | 822,559 |
| `m55` | 319,861,530 | 701,243,502 | 176,397 | 186,023,160 | 370,327 | 187,375,390 | 745,806 |
| `hexagon` | 56,367,605 packets | 101,618,164 packets | 24,361 | 38,339,790 packets | 75,819 | 29,874,644 packets | 114,209 |
| `host` | 193,654,816 | 410,427,143 | (QEMU keys only) | 109,329,703 | (QEMU keys only) | 111,347,608 | (QEMU keys only) |

The integer engine costs what DspTap's does: on the M33 its `rfft_q31_512` scenario, fixed
scaling both ways, is 714,626,257 (DspTap's `bench/baselines.json` at `b26a7db`), against
745,699,006 here with the block-floating inverse, which reads the block's headroom before each
stage. Against the floating engine it is a trade by target. On the M33, whose FPU is single
precision, a q31 transform of 512 costs 186,536 at worst against float's 17,151, and the FFT FIR
8.3 times float's (`fft_fir_f32`, above); on the soft-float M4, which has no FPU, q31's 742,525,361
is 2.5 times cheaper than float's 1,830,311,721. The q31 STFT pair costs 3,077 instructions a
sample on the M33 (the total over 64,000), and its worst callback, one that completes a hop, 391,914.

The `fft_fixed` probe set measures q31's forward, inverse and `make()` and q15's forward at 512
from the constant tables: on the M33 the transforms reach 280, 304 and 272 bytes of stack and
`make()` 588, the image keeps 5,184 bytes of the core's constants (q15's and q31's tables at 512),
and the link-stage gate finds no software `double` in it
(`link_gate.FftFixedImageHasNoSoftwareDouble`).

### The FFT back ends (informational, never a gate)

On the M55 and M33 keys the ratchet builds the FFT workloads again over CMSIS-DSP (PLAN.md section
7.2), fetched at its pinned release by `scripts/fetch_cmsis.sh` (v1.18.0, with CMSIS_6 v6.4.0):
float, q15 and q31 on the M55, built for Helium, and q15 and q31 on the M33, its scalar build. They
are counted at C++17 as the ratchet counts its own (`scripts/icount.py --report-only`, the "CMSIS-DSP
counts" step of `bench.yml`), printed and uploaded as `cmsis-<key>.json`, and gate nothing; vDSP is
not counted. From Bench run [46277752424](https://github.com/tap/catenae/actions/runs/46277752424)
at `d197344`, 2026-11-29, beside the same run's gated counts of the own engines:

| Workload | M55, CMSIS-DSP | M55, own | M33, CMSIS-DSP | M33, own |
|---|--:|--:|--:|--:|
| `fft_f32_512` | 43,493,077 | 82,942,533 | (own) | 79,768,128 |
| `fft_f32_2048` | 45,858,645 | 98,849,221 | (own) | 95,909,313 |
| `callmax_fft_f32_512` | 8,787 | 18,046 | (own) | 17,151 |
| `fft_q15_512` | 28,367,641 | 319,861,530 | 45,982,485 | 331,027,221 |
| `fft_q31_512` | 41,628,627 | 701,243,502 | 174,910,415 | 745,699,006 |
| `callmax_fft_q31_512` | 9,084 | 176,397 | 41,283 | 186,536 |
| `stft_q31` | 26,906,586 | 186,023,160 | 61,098,059 | 196,941,002 |
| `callmax_stft_q31` | 52,090 | 370,327 | 119,967 | 391,914 |
| `fft_fir_f32` | 14,506,104 | 24,136,464 | (own) | 24,912,209 |
| `callmax_fft_fir_f32` | 49,070 | 87,603 | (own) | 89,817 |
| `fft_fir_q31` | 21,003,946 | 187,375,390 | 56,785,688 | 205,938,111 |
| `callmax_fft_fir_q31` | 77,146 | 745,806 | 218,657 | 822,559 |
| `denoise_f32` | 18,270,376 | 27,938,592 | (own) | 29,475,064 |
| `callmax_denoise_f32` | 33,781 | 53,117 | (own) | 55,814 |

On the M55, Helium's kernels take a q31 transform of 512 in about a nineteenth of the own integer
engine's instructions at worst (9,084 against 176,397) and a float one in under half (8,787 against
18,046); on the M33, without vector instructions, CMSIS-DSP's q31 is about 4.5 times cheaper at
worst (41,283 against 186,536). A count is not a time, and CMSIS-DSP's fixed-point floors are higher
than the own engines' (`tests/test_fft_backend.cpp`, PLAN.md 5.2). The M33's float and double stay
on the own engines in its CMSIS-DSP build and count as their baselines; the M55's double, on the own
engine in both builds, counts 85,548,126 in the CMSIS-DSP one against 89,437,278, GCC's inlining
choices in a unit without the float engine. CMSIS-DSP's tables are linked whole, since its inits
name every length's: 329,792 bytes of the M55 battery's image.

### The fixed-point recursion

`recursive_q15` and `recursive_q31` run the `recursive` workload's order-4 Butterworth at 0.1 in
q15 and q31 alone, without the gain, from their tables (`examples/lowpass_table.h`), over the same
1000 blocks of 64 stereo frames (`bench/icount/recursive_main.cpp`). `ppm_q31` runs the EBU's
programme meter in q31 from its table (`examples/meters.h`), the analyzers' scenario
(`bench/icount/meters_main.cpp`), and `loudness_q31` the loudness meter in q31, its K-weighting
from its q31 table (`examples/loudness.h`), the loudness scenario
(`bench/icount/loudness_main.cpp`). The `callmax_design_q31_` workloads make the floating rows'
designs in q31, the L-infinity scaling, the Q2.30 rounding and the gain shift included
(`bench/icount/design_main.cpp`), and `callmax_design_k_weighting_q31` the K-weighting
(`bench/icount/k_weighting_design_main.cpp`), QEMU keys only. Each prints one checksum on every
key: `d245c3c623ba21c3`, `ecf715b6fed96edf`, `28268e9898709d5d` and `b6481a0470085f39` for the
four streams, the designs' the same on every QEMU key. From Bench run
[46172876014](https://github.com/tap/catenae/actions/runs/46172876014):

| Key | `recursive_q15` | `recursive_q31` | `ppm_q31` | `loudness_q31` |
|---|--:|--:|--:|--:|
| `m4-softfp` | 8,718,943 | 37,099,305 | 2,895,437 | 35,780,524 |
| `m4f` | 8,976,954 | 37,226,316 | 2,895,447 | 32,990,224 |
| `m33` | 8,976,958 | 37,867,321 | 2,895,452 | 34,971,060 |
| `m55` | 9,486,960 | 37,237,323 | 3,034,058 | 34,908,369 |
| `hexagon` | 2,969,656 packets | 7,321,107 packets | 1,201,553 packets | 7,315,858 packets |
| `host` | 8,002,759 | 18,948,495 | 2,769,618 | 19,031,053 |

The designers' counts and stack in q31, from Bench run [53116255737](https://github.com/tap/catenae/actions/runs/53116255737):

| `make()` in q31 | `m4-softfp` | `m4f` | `m33` | `m55` | `hexagon` | stack, `m33` |
|---|--:|--:|--:|--:|--:|--:|
| cookbook, one section | 3,706,100 | 3,674,226 | 3,669,598 | 135,430 | 504,830 packets | 2,624 / 2,560 |
| Butterworth, order 2 | 3,504,329 | 3,473,377 | 3,466,961 | 119,473 | 470,230 packets | |
| Butterworth, order 4 | 7,839,766 | 7,776,309 | 7,766,085 | 232,952 | 997,644 packets | |
| Butterworth, order 8 | 24,240,533 | 24,126,953 | 24,067,841 | 623,856 | 2,737,081 packets | |
| Butterworth, order 16 | 97,261,400 | 97,061,724 | 96,931,488 | 2,310,556 | 9,394,581 packets | 22,608 / 22,592 |
| K-weighting, worst of three rates | 8,296,326 | 8,226,138 | 8,217,842 | 274,097 | 974,656 packets | 2,776 / 2,776 |

A run reads 128,000 samples, so on the M33 the order-4 cascade costs 296 instructions a sample in
q31 and 70 in q15, against float's 34 with its gain: the Q31 ladder's products are 96 bits, each
made from two 32 × 32 multiplies into a 64-bit joint, and the Q15 ladder's are 64. On the
soft-float M4, which has no FPU, q31 is 3.3 times cheaper than float and q15 13.9 times. The
programme meter costs 23 instructions a sample in q31 and the loudness meter 273, its two sections
on the Q31 ladder and a square a frame. On Hexagon q31's cascade costs 57 packets a sample, q15's
23 and float's 12.

In q31 `make()` adds the peak search to the floating design: a scan of each partial cascade, now
most of its cost. On the M33 the cookbook section costs 4.04 times float's, the
Butterworths of order 2, 4, 8 and 16 5.21, 4.49, 4.20 and 4.07 times, and the K-weighting 2.92
times. The stack is the `designers_fixed` probe's (`bench/probe/designers_fixed_probe.cpp`),
static then painted: the programme meter's `make()` is the floating simulation, 1,108 and 424 bytes
as in float.

The `recursive_fixed` probe set (`bench/probe/recursive_fixed_probe.cpp`) holds the q31 and q15
cascades, the q31 programme meter and the q31 loudness meter, stereo. On the M33 their state is
4,912 bytes, 4,000 of them the loudness meter's histogram, and they take no workspace; `process`
reaches 276 bytes of stack in q31, 144 in q15, 48 in the programme meter and 348 static, 308
painted, in the loudness meter. The link-stage gate finds no software `double` in the image
(`link_gate.RecursiveFixedImageHasNoSoftwareDouble`), on every Arm key.

### Saturating, and the ramp, in fixed point

`recursive_q15_saturating` and `recursive_q31_saturating` run `recursive_q15`'s and
`recursive_q31`'s cascade with `biquad_overflow::saturates`; `ramped_biquad_rest_q15` and
`ramped_biquad_rest_q31` run it as `ramped_butterworth<q15, 2, 4>` and `<q31, 2, 4>` with a ramp of
64 frames, never changed; and `ramped_biquad_ramp_q15` and `ramped_biquad_ramp_q31` give that stage
a new filter before every block, the Butterworth at 0.05 and the one at 0.1 in turn, both constant
tables, as `ramped_biquad_ramp` does in float (`bench/icount/recursive_main.cpp`). At half scale no
joint of the cascade leaves its word, so the four that do not ramp print `recursive_q15`'s and
`recursive_q31`'s checksums, `d245c3c623ba21c3` and `ecf715b6fed96edf` (hosted,
`bench.saturating_q15_is_unchecked`, `bench.saturating_q31_is_unchecked`,
`bench.ramped_biquad_at_rest_is_recursive_q15` and `_q31` compare what they print). The ramps print
`53e3cf9362fe85c7` in q15 and `4bcb86291035830f` in q31, integer arithmetic, the same on every key.
Every key counted C++20 and C++23 equal to C++17.

| Key | `recursive_q15_saturating` | `recursive_q31_saturating` | `ramped_biquad_rest_q15` | `ramped_biquad_ramp_q15` | `ramped_biquad_rest_q31` | `ramped_biquad_ramp_q31` |
|---|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 12,007,831 | 33,914,943 | 9,042,077 | 19,447,209 | 30,340,439 | 51,144,811 |
| `m4f` | 12,262,843 | 34,552,954 | 9,430,088 | 19,455,220 | 29,828,451 | 53,072,822 |
| `m33` | 12,265,848 | 35,453,959 | 9,427,093 | 19,324,225 | 31,865,454 | 54,321,568 |
| `m55` | 12,835,982 | 36,227,962 | 9,426,095 | 18,054,730 | 33,155,923 | 55,543,732 |
| `hexagon` | 6,415,656 packets | 10,584,962 packets | 3,004,990 packets | 7,145,176 packets | 7,356,573 packets | 11,380,759 packets |
| `host` | 11,558,228 | 24,971,213 | 8,051,758 | 15,968,139 | 18,993,495 | 30,796,085 |

On the M33, against `recursive_q15`'s 8,976,958 and `recursive_q31`'s 37,867,321 (their records),
saturating counts 1.37 times the unchecked cascade in q15 and 0.94 times in q31, and the ramped
stage at rest 1.05 and 0.84 times; ramping, 2.15 and 1.43 times. Where a count is below the unchecked
cascade's, the same output is computed by other code (the ramped stage reads its rows from its
state, and the saturating sections are written apart from the wrapping ones); why it counts fewer
is not examined here.

### Gain and mix in fixed point

`gain_mix_q31` runs a q31 gain into a q31 mid/side matrix over 1000 callbacks of 64 stereo frames,
both set anew every 16 callbacks and ramping over 64 frames, so a quarter of the frames ramp
(`bench/icount/gain_mix_main.cpp`). It prints one checksum on every key, `2b3bb1b7a49654ea`. From
Bench run [46196851470](https://github.com/tap/catenae/actions/runs/46196851470):

| Key | `gain_mix_q31` |
|---|--:|
| `m4-softfp` | 7,343,318 |
| `m4f` | 7,343,329 |
| `m33` | 7,266,834 |
| `m55` | 7,386,099 |
| `hexagon` | 2,510,405 packets |
| `host` | 5,250,051 |

A run writes 128,000 samples, so on the M33 the gain and the matrix cost 57 instructions a
sample, a quarter of their frames ramping, and 20 packets on Hexagon.

The `gain_fixed` probe set (`bench/probe/gain_fixed_probe.cpp`) holds the q31 gain and the q31
mid/side matrix, stereo, every design a constant. The link-stage gate finds no software `double`
in the image (`link_gate.GainFixedImageHasNoSoftwareDouble`), on every Arm key. Its ceilings are
Bench run [50377860390](https://github.com/tap/catenae/actions/runs/50377860390)'s.

### The codec path

`codec_path_q31` and `codec_path_f32` run the Fixed point example's codec path
(`examples/fixed_point.h`): stereo words of 24 bits unpacked, the 20 Hz high-pass, a trim of 0.5
and the pack, in q31 end to end and in `float` between two converts, over 1000 callbacks of 64
frames of pseudo-random words (`bench/icount/codec_path_main.cpp`). The q31 path prints one
checksum on every key, `3bdfb9f845137b45`; the `float` path prints `9cc03c65f8484a7b` on `host`
and `m4-softfp` and `d84ae7ddb7178b9c` on the keys with a floating-point unit and `hexagon`. From
Bench run [50377860390](https://github.com/tap/catenae/actions/runs/50377860390):

| Key | `codec_path_f32` | `codec_path_q31` |
|---|--:|--:|
| `m4-softfp` | 112,214,666 | 27,790,257 |
| `m4f` | 15,559,906 | 28,300,267 |
| `m33` | 15,687,911 | 29,441,273 |
| `m55` | 14,126,601 | 27,563,276 |
| `hexagon` | 6,250,135 packets | 7,946,906 packets |
| `host` | 12,937,865 | 18,664,152 |

A run writes 128,000 samples: on the M4 without an FPU the `float` path costs 4.04 times q31, and
on the M33, with one, q31 costs 1.88 times `float`, 230 instructions a sample against 123.

### The asynchronous converter

`async_f32`, `async_q15` and `async_q31` run the converter between two clocks as an audio
callback meets a device (`bench/icount/async_main.cpp`): a stereo `async<float, 2, 1024, 200, 64>` on
the balanced bank, 1000 rounds of a push of 64 pseudo-random frames and a pull of 64, in
float, Q15 and Q31, the input made inside the counted region. `callmax_async_pull` is the float
pull's worst single call (QEMU keys only).

| Key | `async_f32` | `async_q15` | `async_q31` | `callmax_async_pull` |
|---|--:|--:|--:|--:|
| `m4-softfp` | 910,058,581 | 66,875,853 | 114,368,520 | 907,255 |
| `m4f` | 54,131,692 | 65,333,094 | 112,823,767 | 54,929 |
| `m33` | 54,329,146 | 65,337,125 | 112,838,887 | 55,103 |
| `m55` | 39,908,914 | 71,585,344 | 97,786,742 | 40,645 |
| `hexagon` | 26,812,975 packets | 27,350,518 packets | 41,621,406 packets | 25,866 packets |
| `host` | 28,105,154 | 49,476,917 | 95,240,991 | (QEMU keys only) |

On the M33 a stereo frame costs 849 instructions in float, its push and its share of the input
included, and the worst pull of 64 frames 55,103, 861 a frame. Q15 costs 1.20 times float and
Q31 2.08 times. On the soft-float M4 float costs 13.6 times Q15.

The `async` probe set (`bench/probe/async_probe.cpp`) holds the float converter of the
workloads, its bank in ROM: on the M33 its state is 9,128 bytes, the ring of 1,024 stereo
frames among them, `push` reaches 48 bytes of stack and `pull` 160, static and painted, and
`pull` reaches 2,492 bytes of code, the servo's compiled update among them. The bank is 49,152
bytes of the image's read-only data; on the M55 it is placed in the board's DDR, as the battery
places it (`platform/mps3_an547.ld`), and is not counted there. The link-stage gate finds no
software `double` in the image (`link_gate.AsyncImageHasNoSoftwareDouble`), on every Arm key.

### The synchronous converters

Seven converters at economy run as a callback meets them (`bench/icount/converters_main.cpp`), each
1000 calls of 64 pseudo-random stereo frames in, the input made inside the counted region, in
float, Q15 and Q31: `two_thirds` rational's 2/3 stage (48 kHz to 32 kHz), `up_by4` the chain by 4
(up2, then up2 designed at twice the rate), `iir_up2` and `iir_down2` the recursive half-band,
nonlinear in phase, `guard_band` the Chebyshev II behind it, and `bridge_up` and `bridge_down`
bridge to 48 kHz and to 44.1 kHz. Each `callmax_` row is the float stage's worst single call (QEMU
keys only). From Bench run [46637913972](https://github.com/tap/catenae/actions/runs/46637913972);
every key counted C++20 and C++23 equal to C++17. The fixed formats print one checksum each on
every key; float prints two or three, as the half-bands above do: one where no multiply-add is
fused (the soft-float M4, x86-64) and one where the code fuses (M4F, M33, Hexagon, and the M55 for
`iir_up2_f32`, `iir_down2_f32` and `bridge_up_f32`), and for `two_thirds_f32`, `up_by4_f32`,
`guard_band_f32` and `bridge_down_f32` a third on the M55, whose Helium code fuses differently.

| Key | `two_thirds_f32` | `two_thirds_q15` | `two_thirds_q31` | `up_by4_f32` | `up_by4_q15` | `up_by4_q31` |
|---|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 218,050,400 | 19,760,191 | 31,585,772 | 587,863,135 | 73,903,049 | 93,941,729 |
| `m4f` | 18,255,521 | 19,760,201 | 31,585,782 | 70,637,385 | 73,904,060 | 94,325,740 |
| `m33` | 18,393,701 | 19,674,872 | 31,452,197 | 71,019,313 | 73,461,938 | 94,265,680 |
| `m55` | 24,627,738 | 17,078,193 | 27,357,497 | 94,630,345 | 70,963,955 | 92,800,681 |
| `hexagon` | 10,150,367 packets | 7,310,198 packets | 7,720,462 packets | 26,557,369 packets | 27,635,622 packets | 26,815,364 packets |
| `host` | 14,311,101 | 18,645,332 | 25,699,798 | 67,839,689 | 76,398,764 | 77,762,574 |

| Key | `iir_up2_f32` | `iir_up2_q15` | `iir_up2_q31` | `iir_down2_f32` | `iir_down2_q15` | `iir_down2_q31` | `guard_band_f32` | `guard_band_q15` | `guard_band_q31` |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 90,902,756 | 11,557,840 | 17,001,782 | 58,760,403 | 5,995,744 | 9,640,976 | 194,324,704 | 13,928,646 | 53,999,070 |
| `m4f` | 3,864,095 | 11,492,854 | 17,000,794 | 3,456,867 | 6,027,755 | 9,830,988 | 6,786,984 | 14,696,657 | 54,133,081 |
| `m33` | 3,864,100 | 11,685,860 | 16,799,798 | 3,456,872 | 6,121,762 | 10,211,990 | 6,915,021 | 14,442,662 | 53,168,823 |
| `m55` | 3,741,109 | 11,437,872 | 16,866,798 | 3,202,875 | 6,315,770 | 10,600,998 | 8,925,023 | 15,153,514 | 55,063,974 |
| `hexagon` | 972,323 packets | 2,811,695 packets | 3,342,295 packets | 1,281,696 packets | 1,843,395 packets | 2,439,694 packets | 2,767,113 packets | 5,466,496 packets | 13,576,895 packets |
| `host` | 5,844,276 | 8,409,159 | 9,884,256 | 3,954,174 | 4,921,142 | 6,363,186 | 10,058,162 | 11,981,798 | 32,176,180 |

The recursive stage by 3 runs the same way (`iir_up3` and `iir_down3`, nonlinear in phase, at
economy), from Bench run [47521691455](https://github.com/tap/catenae/actions/runs/47521691455);
every key counted C++20 and C++23 equal to C++17. Q15 and Q31 print one checksum each on every
key; float prints two, one on the soft-float M4 and x86-64 and one where the code fuses (M4F, M33,
M55, Hexagon).

| Key | `iir_up3_f32` | `iir_up3_q15` | `iir_up3_q31` | `iir_down3_f32` | `iir_down3_q15` | `iir_down3_q31` |
|---|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 146,753,119 | 18,221,969 | 27,941,709 | 66,068,289 | 6,942,596 | 11,005,441 |
| `m4f` | 5,983,279 | 17,648,979 | 28,197,720 | 3,607,647 | 6,749,602 | 11,154,781 |
| `m33` | 5,791,281 | 18,094,982 | 28,325,727 | 4,036,349 | 7,022,945 | 11,176,121 |
| `m55` | 5,664,295 | 18,161,997 | 28,518,727 | 3,782,352 | 6,880,962 | 12,308,840 |
| `hexagon` | 3,139,696 packets | 4,881,895 packets | 5,733,695 packets | 1,374,488 packets | 2,435,764 packets | 2,907,694 packets |
| `host` | 8,356,376 | 13,016,219 | 16,797,243 | 4,317,248 | 5,364,593 | 7,684,771 |

| Key | `bridge_up_f32` | `bridge_up_q15` | `bridge_up_q31` | `bridge_down_f32` | `bridge_down_q15` | `bridge_down_q31` |
|---|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 514,214,107 | 35,605,266 | 61,994,229 | 644,423,304 | 42,401,577 | 76,340,272 |
| `m4f` | 31,246,091 | 35,605,277 | 61,994,240 | 35,072,134 | 42,401,588 | 76,340,283 |
| `m33` | 31,432,652 | 35,978,930 | 61,853,414 | 35,214,928 | 42,594,478 | 76,297,983 |
| `m55` | 31,248,150 | 30,828,449 | 51,370,714 | 33,692,547 | 36,124,894 | 63,053,371 |
| `hexagon` | 9,516,156 packets | 11,681,804 packets | 11,847,241 packets | 10,536,454 packets | 13,967,038 packets | 14,067,251 packets |
| `host` | 36,162,633 | 42,315,469 | 55,143,021 | 13,471,654 | 50,215,841 | 68,008,974 |

| Key | `callmax_two_thirds_f32` | `callmax_iir_down2_f32` | `callmax_bridge_up_f32` | `callmax_bridge_down_f32` |
|---|--:|--:|--:|--:|
| `m4-softfp` | 204,928 | 44,100 | 502,554 | 631,163 |
| `m4f` | 17,040 | 2,085 | 30,172 | 33,647 |
| `m33` | 17,225 | 2,211 | 30,214 | 33,905 |
| `m55` | 23,815 | 2,205 | 30,091 | 32,789 |
| `hexagon` | 9,860 packets | 914 packets | 9,202 packets | 10,212 packets |

On the M33, per sample written, the float stages cost: the half-band up 105.7 instructions as an
FIR (`up2_f32`) and 15.1 as a recursion (`iir_up2_f32`); the half-band down 242.2 and 54.0
(`down2_f32`, `iir_down2_f32`); the guard band filter 54.0; the 2/3 stage 215.6; the chain by 4
138.7; bridge 225.6 up and 299.4 down. Q15 costs 1.03 to 3.02 times float there, and Q31 1.33 to
7.69 times, the most the guard band filter's, whose Q31 sections run on Q2.60 joints. On the
soft-float M4, float costs 7.87 to 15.2 times Q15.

The stage by 3 there: up, 15.1 instructions per sample written in float, 47.1 in Q15 and 73.8 in
Q31 (`iir_up3_`); down, 31.5, 54.9 and 87.3 per sample read (`iir_down3_`, three read for each
written), where the half-band down costs 27.0, 47.8 and 79.8 per sample read. On the
soft-float M4 its float costs 8.05 times Q15 up and 9.52 times down.
