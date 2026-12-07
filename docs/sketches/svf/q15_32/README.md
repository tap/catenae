# A q15 state-variable filter on 32-bit states (P1)

Throwaway evidence for P1 of `docs/design/svf.md` section 15: what a q15 kernel whose two states
are an `int32` gives, at H = 4 to 8 bits above full scale, beside the 64-bit q15 kernel that is
built. Nothing in the library includes it, and nothing here is copied into the library unread. It
goes when P1 is decided.

The kernel is section 10.3's with the word 2^31 in place of 2^63: words Q5.26, `a1` and `a2`
Q1.30, every rounding half up, the states saturating at 180/256 of the word and the joint at
64/256 of it, `v2` clamped to the word. A state holds 16 - H bits below the sample's last, so the
limits are 180 2^H / 256 and 64 2^H / 256 full scales. The limits are the same words at every H:
H moves only the shifts of the input and the output.

| File | What it is |
|---|---|
| `kernel32.h` | The kernel and a stage of it (`sketch::stage<Ch, Sections, H>`), its ramp the library's own (`svf_ramp_row`, the two Newton steps) |
| `battery.cpp` | On a host: the 64-bit battery's procedures (`tests/test_svf_fixed.cpp`) at each H, and short runs for the model's cross-check |
| `q15_32.py` | The model: `model.py`'s `Fixed` on the 32-bit word, and what `model.py` measured for the 64-bit kernel, measured again by `model.py`'s own code |
| `icount_main.cpp` | `bench/icount/svf_main.cpp`'s q15 scenarios with the 32-bit stage in place of the library's |
| `CMakeLists.txt` | The workloads beside catenae as a subdirectory: the 32-bit kernel at each H and section count, steady and ramping, `svf_main.cpp` itself in q15, `recursive_main.cpp`'s `butterworth<q15, 2, 4>`, and the harness alone |
| `tables.py` | The counts `scripts/icount.py --record` wrote, a frame, a channel and a section |
| `../measure_q15_32.sh` | Builds and runs all of it |

## The commands

```sh
# The four cores: each key built Release with the repository's toolchain file, counted under QEMU
# (PLUGIN: libinsncount.so, built as bench.yml builds it), then tables.py's tables.
docs/sketches/svf/measure_q15_32.sh cores PLUGIN /tmp/catenae-sketch-q15-32

# The host: the cross-check, the battery's tables, then the model's.
docs/sketches/svf/measure_q15_32.sh host /tmp/catenae-sketch-q15-32
```

Each part alone, once `host` has built `sketch_battery`:

```sh
B=/tmp/catenae-sketch-q15-32/host/sketch_battery
$B vectors /tmp/catenae-sketch-q15-32/vectors.json          # then, in docs/sketches/svf/q15_32:
python3 q15_32.py check /tmp/catenae-sketch-q15-32/vectors.json   # the C++ kernel is the model's, bit for bit
$B steps          # AStepSettlesOnItsInputExactly's grid
$B lowest         # per response, the lowest corner at which steps and zero input behave
$B zero           # zero input after full-scale noise: the residue test's grid, and Q 64 and 100
$B saturation     # ASaturatedStageComesBackToRest's grid, and every int64 sum's widest value
$B rest           # at H 6, svf.md 10.11's residue bound, exact and as a product, against the rest seen
python3 q15_32.py accepted   # 10.5's tables at each H
python3 q15_32.py residue    # 10.6's bound over its 114 designs
python3 q15_32.py error      # 10.3's error against the double model of the words
```

`q15_32.py` takes about thirty seconds, the battery a few, and the cores about an hour (each
key's build of catenae's core, then 38 workloads under QEMU).
