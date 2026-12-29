#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The resting loop each way on a board: instructions a frame of the static form and of the moving form
at rest, over the counted shapes.

    python3 crossover/rest_board.py [KEY]     run from docs/sketches/multiband; m4f by default

Throwaway (docs/sketches/multiband). It builds the crossover's rows once a way, each in a tree of its
own under the build directory, by SKETCH_CROSSOVER_SHARED_REST (include/sketch/crossover.h): 1, a
function of each form; the same with GCC told to specialise no function for a call's constants
(-fno-ipa-cp), so that nothing is copied; 2, one function of both; 0, inlined into each form. It counts
them with scripts/icount.py and writes what it prints to crossover/out/rest-board-KEY.txt. `folded` is
the static form whose design the compiler sees, a constant, and `hidden` the same form with its design
hidden from it. Every way must print one checksum a shape, or it returns 1.

    PLUGIN                                          the counting plugin, as count.sh reads it (not for host)
    SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, JOBS  as build.sh reads them
"""

import json
import os
import pathlib
import subprocess
import sys
import tempfile

FRAMES = 64000
TOOLCHAINS = {"m4f": "arm-cortex-m4-mps2.cmake", "m4-softfp": "arm-cortex-m4-mps2.cmake", "m33": "arm-cortex-m33-mps2.cmake",
              "m55": "arm-cortex-m55-mps3.cmake"}
WAYS = [("each form's", "1", ""), ("not copied", "1", " -fno-ipa-cp"), ("one of both", "2", ""), ("inlined", "0", "")]
SHAPES = [("2_f32", "2 bands, LR4"), ("3_f32", "3 bands, LR4"), ("4_f32", "4 bands, LR4"), ("8_f32", "8 bands, LR4"),
          ("10_f32", "10 bands, LR4"), ("4_mono_f32", "4 bands, LR4, mono"), ("4_lr2_f32", "4 bands, LR2"),
          ("4_lr8_f32", "4 bands, LR8"), ("4_f64", "4 bands, LR4, double")]
FORMS = [("steps", "folded"), ("hidden", "hidden"), ("rest", "moving, at rest")]


def main():
    key = sys.argv[1] if len(sys.argv) > 1 else "m4f"
    here = pathlib.Path(__file__).resolve().parent
    sketch = here.parent
    root = pathlib.Path(os.environ.get("CATENAE_ROOT", sketch.parents[2]))
    build = pathlib.Path(os.environ.get("SKETCH_BUILD", pathlib.Path(tempfile.gettempdir()) / "catenae-sketch-multiband"))
    counted = []
    for number, (_, shared, more) in enumerate(WAYS):
        tree = build / f"rest-board-{key}-{number}"
        flags = f"-DSKETCH_CROSSOVER_SHARED_REST={shared}{more}"
        configure = ["cmake", "-G", "Ninja", "-S", str(sketch), "-B", str(tree), "-DCMAKE_BUILD_TYPE=Release",
                     "-DCATENAE_CHECKS=boundary", f"-DSKETCH_CATENAE_ROOT={root}", "-DSKETCH_PARTS=crossover"]
        if key in TOOLCHAINS:
            configure += [f"-DCMAKE_TOOLCHAIN_FILE={root}/cmake/{TOOLCHAINS[key]}"]
            configure += ["-DCATENAE_M4_FPU=" + ("ON" if key == "m4f" else "OFF")] if key.startswith("m4") else []
        if "GTEST_SOURCE" in os.environ:
            configure.append("-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=" + os.environ["GTEST_SOURCE"])
        subprocess.run(configure, env=dict(os.environ, CXXFLAGS=flags), check=True, stdout=subprocess.DEVNULL)
        targets = [f"sketch_icount_crossover_{form}_{tail}" for tail, _ in SHAPES for form, _ in FORMS]
        subprocess.run(["cmake", "--build", str(tree), "-j", os.environ.get("JOBS", "4"), "--target", *targets], check=True,
                       stdout=subprocess.DEVNULL)
        record = tree / "rest-board.json"
        plugin = [] if key == "host" else ["--plugin", os.environ["PLUGIN"]]
        subprocess.run([sys.executable, "-B", str(root / "scripts/icount.py"), "--key", key, "--build-dir",
                        f"{tree}/icount/crossover", "--prefix", "sketch_icount_crossover_", "--report-only", "--record",
                        str(record), *plugin], check=True, stdout=subprocess.DEVNULL)
        rows = json.loads(record.read_text())
        rows = rows.get(key, rows)
        counted.append({name.replace("crossover_", "", 1): row for name, row in rows.items()})

    lines = [f"The resting loop each way on {key}: instructions a frame, stereo and float where nothing else is said",
             "(rest_board.py). In brackets, over the one function of both.", "",
             f"{'':38}" + "".join(f"{name:>20}" for name, _, _ in WAYS)]
    bad = 0
    for tail, words in SHAPES:
        for form, said in FORMS:
            cells = [rows[f"{form}_{tail}"] for rows in counted]
            bad += len({row["checksum"] for row in cells}) != 1
            base = cells[2]["insns"]
            lines.append(f"{words if form == 'steps' else '':23}{said:15}"
                         + "".join(f"{row['insns'] / FRAMES:11.1f} ({100 * (row['insns'] / base - 1):+5.1f}%)"
                                   for row in cells))
    lines += ["", f"every way prints one checksum a row: {'yes' if bad == 0 else f'no, in {bad} rows'}"]
    text = "\n".join(lines) + "\n"
    sys.stdout.write(text)
    (here / "out" / f"rest-board-{key}.txt").write_text(text)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
