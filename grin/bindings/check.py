# Copyright 2026 Timothy Place
"""Two clean exports, semantic mutations and independent consumers."""
import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from emit import compare, emit

BASE = Path(__file__).resolve().parent
GRIN = BASE.parent
SOURCE = GRIN / "examples/mixer.json"


def same(a, b):
    def snapshot(root):
        return {p.name: p.read_bytes() for p in root.iterdir()}

    if snapshot(a) != snapshot(b):
        raise ValueError("Export drift")


def check_contracts(tmp):
    doc = json.loads(SOURCE.read_text())
    mutated = tmp / "mutated.json"
    for key, value in (
        ("unit", "Hz"),
        ("limits", {"MIN": -64, "MAX": 12}),
        ("default", -3.0),
    ):
        m = deepcopy(doc)
        m["parameters"][0][key] = value
        mutated.write_text(json.dumps(m))
        if compare(SOURCE, mutated) != {"/channel/1/gain": "changed"}:
            raise ValueError("Missed a semantic break")
    wrong = deepcopy(doc["parameters"][1])
    for key, value in (
        ("policy", "clamp"),
        ("path", "/channel_1/gain"),
        ("access", 1),
        ("default", 12.0),
        ("tags", "i"),
        ("path", "/grin/get"),
    ):
        m = deepcopy(doc)
        m["parameters"][1] = {**wrong, key: value}
        mutated.write_text(json.dumps(m))
        try:
            emit(mutated, tmp / "bad")
        except ValueError:
            continue
        raise ValueError("Unsupported export was accepted")


def run(directory, *args):
    subprocess.run(args, cwd=directory, check=True)


def main(tmp, require_all):
    a, b = tmp / "first", tmp / "second"
    emit(SOURCE, a)
    emit(SOURCE, b)
    same(a, b)
    same(a, BASE / "generated")
    check_contracts(tmp)
    run(
        a,
        os.getenv("CC", "cc"),
        "-std=c11",
        "-Werror",
        "-Wall",
        "-Wextra",
        "-pedantic",
        "-I.",
        "-I",
        BASE,
        "-I",
        GRIN / "capi",
        "-c",
        BASE / "check.c",
        "-o",
        "check.o",
    )
    run(
        a,
        os.getenv("CXX", "g++"),
        "-std=c++17",
        "-fno-exceptions",
        "-fno-rtti",
        "-I",
        GRIN / "include",
        GRIN / "src/osc.cpp",
        GRIN / "capi/grin.cpp",
        "check.o",
        "-o",
        "check",
    )
    run(a, "./check")
    print("C ABI, clean regeneration, snapshot and semantic checks passed")
    for filename in ("check.mjs", "check.rs", "Check.kt"):
        shutil.copy(BASE / filename, a)
    missing = []
    for tool, commands in (
        ("node", [("node", "--experimental-strip-types", "check.mjs")]),
        (
            "rustc",
            [
                (
                    "rustc",
                    "--edition=2021",
                    "-Dwarnings",
                    "check.rs",
                    "-o",
                    "rust-test",
                ),
                ("./rust-test",),
            ],
        ),
        (
            "kotlinc",
            [
                (
                    "kotlinc",
                    "Mixer.kt",
                    "Check.kt",
                    "-include-runtime",
                    "-d",
                    "test.jar",
                ),
                ("java", "-jar", "test.jar"),
            ],
        ),
    ):
        if not shutil.which(tool):
            print("Missing", tool)
            missing.append(tool)
            continue
        for args in commands:
            run(a, *args)
        print(tool, "passed")
    if require_all and missing:
        raise SystemExit("Required compilers missing")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--require-all", action="store_true")
    with tempfile.TemporaryDirectory() as folder:
        main(Path(folder), parser.parse_args().require_all)
