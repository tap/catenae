#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The cancellers' modelled rooms, tests/fixtures/rooms/rir_<name>.h.

    python3 tools/fixtures/make_rooms.py [--only NAME] [--out DIR]

Carried from MuTap's tools/fixtures/make_rir_fixtures.py at c6ce7a7 (NOTICE.md), its rooms and
their conditioning unchanged, its output in catenae's form. Each room is pyroomacoustics'
image-source method over a shoebox, then conditioned the same way: its bulk delay trimmed to a
guard of 32 samples before the first sample within 40 dB of its peak, truncated to 4096 taps (85
ms at 48 kHz), and normalised to unit energy.

The committed rooms are MuTap's values, text for text: baselines its measured numbers were taken
on. In tools/fixtures/requirements.txt's environment this program writes the same floats for the
cabin, the studio and the hall, and for the rehearsal room the same floats but one, 2 units in the
last place at -4.75e-8, its tap 1939; eight or nine values of each room differ in the text's last
digit. A committed room is a baseline: one is written again only when it is meant to change.
"""
import argparse
import pathlib
import textwrap

import numpy as np

REPO = pathlib.Path(__file__).resolve().parents[2]
OUT_DIR = REPO / "tests" / "fixtures" / "rooms"
FS = 48000
TAPS = 4096
GUARD = 32

ROOMS = {
    "studio": dict(
        dims=[5.0, 4.0, 2.8],
        absorption=0.35,
        max_order=17,
        speaker=[1.0, 2.0, 1.2],
        mic=[2.1, 2.4, 1.3],
        blurb="a small dry control room, the microphone 1.2 m from a wedge",
    ),
    "rehearsal": dict(
        dims=[8.0, 6.0, 3.5],
        absorption=0.20,
        max_order=17,
        speaker=[2.5, 3.1, 1.7],
        mic=[5.5, 2.0, 1.4],
        blurb="a mid-size rehearsal room, the microphone 3.2 m from the loudspeaker",
    ),
    "hall": dict(
        dims=[15.0, 10.0, 6.0],
        absorption=0.12,
        max_order=17,
        speaker=[4.0, 5.0, 2.0],
        mic=[9.5, 4.2, 1.6],
        blurb="a reverberant hall, the microphone 5.6 m out",
    ),
    "cabin": dict(
        dims=[1.9, 1.45, 0.95],
        absorption=0.75,
        max_order=40,
        speaker=[0.35, 0.4, 0.25],
        mic=[1.1, 0.7, 0.85],
        blurb="a car cabin, the microphone at the mirror, the loudspeaker in the footwell",
    ),
}


def condition(rir: np.ndarray) -> np.ndarray:
    rir = np.asarray(rir, dtype=np.float64)
    peak = np.max(np.abs(rir))
    if peak <= 0:
        raise ValueError("silent RIR")
    onset = int(np.argmax(np.abs(rir) >= peak * 10 ** (-40 / 20)))
    start = max(0, onset - GUARD)
    rir = rir[start : start + TAPS]
    if len(rir) < TAPS:
        rir = np.pad(rir, (0, TAPS - len(rir)))
    return rir / np.sqrt(np.sum(rir * rir))


def header(name: str, values: list[str]) -> str:
    """The header of room `name` over its values, each already the text of a float literal."""
    spec = ROOMS[name]
    guard = f"CATENAE_TESTS_FIXTURES_ROOMS_RIR_{name.upper()}_H"
    note = (f"Written by tools/fixtures/make_rooms.py, MuTap's room at c6ce7a7 (NOTICE.md); not edited "
            f"by hand. pyroomacoustics' image-source method, a shoebox of {spec['dims']} m, uniform "
            f"absorption {spec['absorption']}, max_order {spec['max_order']}, the loudspeaker at "
            f"{spec['speaker']}, the microphone at {spec['mic']}, {FS} Hz; its delay trimmed to a guard "
            f"of {GUARD} samples, {TAPS} taps, unit energy.")
    brief = textwrap.wrap(f"@brief A modelled room: {spec['blurb']}.", 96)
    lines = [f"/// @file rir_{name}.h", f"/// {brief[0]}"] + [f"/// {ln}" for ln in brief[1:]]
    lines += ["//", "// Copyright 2026 Timothy Place", "//"]
    lines += [f"// {ln}" for ln in textwrap.wrap(note, 96)]
    lines += [
        "",
        f"#ifndef {guard}",
        f"#define {guard}",
        "",
        "namespace catenae_test {",
        "",
        "    namespace rooms {",
        "",
        f"        inline constexpr unsigned {name}_rate = {FS};",
        f"        inline constexpr unsigned {name}_taps = {len(values)};",
        "",
        f"        inline constexpr float {name}[{len(values)}] = {{",
        "            // clang-format off",
    ]
    for i in range(0, len(values), 4):
        lines.append("            " + ", ".join(values[i : i + 4]) + ",")
    lines += [
        "            // clang-format on",
        "        };",
        "",
        "    } // namespace rooms",
        "",
        "} // namespace catenae_test",
        "",
        f"#endif // {guard}",
        "",
    ]
    return "\n".join(lines)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--only", default=None, help="one room alone")
    ap.add_argument("--out", type=pathlib.Path, default=OUT_DIR, help="where the headers go")
    args = ap.parse_args()
    import pyroomacoustics as pra

    args.out.mkdir(parents=True, exist_ok=True)
    for name, spec in ROOMS.items():
        if args.only is not None and name != args.only:
            continue
        room = pra.ShoeBox(spec["dims"], fs=FS, materials=pra.Material(spec["absorption"]),
                           max_order=spec["max_order"])
        room.add_source(spec["speaker"])
        room.add_microphone(spec["mic"])
        room.compute_rir()
        values = [f"{v:.8e}f" for v in condition(room.rir[0][0])]
        path = args.out / f"rir_{name}.h"
        path.write_text(header(name, values))
        print(f"wrote {path} ({len(values)} taps)")


if __name__ == "__main__":
    main()
