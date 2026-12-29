#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The code images of one key at MinSizeRel, and the bytes of every type counted (run.sh calls it):

    python3 -B code.py COPY KEY

Throwaway (docs/sketches/multiband). For each sketchcode_* image of COPY/build-size-KEY it reads
`arm-none-eabi-size -A`'s sections, .text and .rodata less those of the image that holds no stage; how
much of the code gained is the C library's and the compiler runtime's (the symbols whose names are not
C++'s that the image has and the empty one has not, by `arm-none-eabi-nm -S`); and what catenae's
link-stage gate (scripts/link_gate.py) finds in it. The image is run under QEMU, where it returns 0 if its design was
made. sketchsizes is run on the target and its lines kept. It writes out/code-KEY.json and
out/sizeof-KEY.txt, on the host the second alone."""

import json
import pathlib
import re
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
MACHINES = {"m4-softfp": "mps2-an386", "m4f": "mps2-an386", "m33": "mps2-an505", "m55": "mps3-an547"}


def output(*cmd):
    return subprocess.run([str(c) for c in cmd], check=True, capture_output=True, text=True).stdout


def sections(image):
    rows = (line.split() for line in output("arm-none-eabi-size", "-A", image).splitlines())
    found = {r[0]: int(r[1]) for r in rows if len(r) == 3 and r[1].isdigit()}
    return {name: found.get(name, 0) for name in (".text", ".rodata", ".data", ".bss")}


def functions(image):
    """name: (address, bytes), of every function the image holds."""
    rows = (line.split() for line in output("arm-none-eabi-nm", "-S", image).splitlines())
    return {r[3]: (int(r[0], 16) & ~1, int(r[1], 16)) for r in rows if len(r) == 4 and r[2].lower() in "tw"}


def covered(ranges):
    """The bytes at least one range covers: the runtime's routines share bodies under several names."""
    total, end = 0, 0
    for start, size in sorted(ranges):
        total += max(0, start + size - max(start, end))
        end = max(end, start + size)
    return total


def callers(image, names):
    """The C++ functions of the image that branch to one of `names`."""
    found, inside = set(), ""
    for line in output("arm-none-eabi-objdump", "-dC", image).splitlines():
        head = re.match(r"[0-9a-f]+ <(.*)>:$", line)
        if head:
            inside = head.group(1)
        elif ("(" in inside or inside == "main") and any(f"<{n}>" in line for n in names):
            found.add(inside)
    return sorted(found)


def main():
    copy, key = pathlib.Path(sys.argv[1]).resolve(), sys.argv[2]
    where = copy / f"build-size-{key}" / "bench" / "sketch"
    run = [] if key == "host" else ["qemu-system-arm", "-M", MACHINES[key], "-nographic", "-semihosting", "-kernel"]
    text = output(*run, where / "sketchsizes")
    if "SIZEOF_DONE" not in text:
        raise SystemExit("sketchsizes did not finish")
    lines = [line for line in text.splitlines() if line.startswith("SIZEOF ")]
    if not lines or any(len(re.findall(r"\s\d+", line)) != 7 for line in lines):
        raise SystemExit("sketchsizes printed a line that does not hold seven numbers")
    (HERE / "out" / f"sizeof-{key}.txt").write_text("\n".join(lines) + "\n")
    print(f"out/sizeof-{key}.txt: {len(lines)} types")
    if key == "host":
        return 0

    sys.path.insert(0, str(copy / "scripts"))
    import link_gate  # catenae's own gate and its list

    images = sorted(where.glob("sketchcode_*"))
    images = [i for i in images if i.is_file() and "." not in i.name]
    none = where / "sketchcode_none"
    empty, empty_functions = sections(none), functions(none)
    record = {}
    for image in images:
        name = image.name[len("sketchcode_"):]
        ran = subprocess.run([*run, str(image)], capture_output=True, text=True, timeout=120).returncode
        here = sections(image)
        gained = {n: s for n, s in functions(image).items() if n not in empty_functions}
        runtime = {n: s for n, s in gained.items() if not n.startswith("_Z") and n != "main"}
        double = sorted(s for s in link_gate.symbols("arm-none-eabi-nm", str(image)) if link_gate.refused(s, []))
        record[name] = {"text": here[".text"], "rodata": here[".rodata"], "data": here[".data"], "bss": here[".bss"],
                        "text_over_none": here[".text"] - empty[".text"],
                        "rodata_over_none": here[".rodata"] - empty[".rodata"],
                        "runtime_text": covered(runtime.values()), "runtime": sorted(runtime),
                        "software_double": double, "called_by": callers(image, double) if double else [], "returned": ran}
        print(f"{name}: .text {here['.text']} (+{here['.text'] - empty['.text']}, runtime {covered(runtime.values())}), "
              f".rodata +{here['.rodata'] - empty['.rodata']}, "
              f"{'no software double' if not double else 'REFUSED: ' + ', '.join(double) + ', from ' + '; '.join(record[name]['called_by'])}, returned {ran}")
    (HERE / "out" / f"code-{key}.json").write_text(json.dumps(record, indent=2, sort_keys=True) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
