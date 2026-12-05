# Copyright 2026 Timothy Place
"""Writes scenarios.h and scenarios.cmake: the skeleton's Cortex-M4F workloads (E8, E9).

  python3 make_scenarios.py

Each scenario is one stage or chain, stereo, 32 frames of its lower rate a call. A scenario's
name says what it is: `go_` the stage by 3 alone at divisor 1 beside the FIR and behind the guard
band filter; `cas_` a cascade by 6, 12 or 24 in one order, its factors listed from the high-rate
end; `lib_` the library's own `iir_down3` and `iir_up3` at divisor 1 in a variant (CT's fourth part). A half-band at a divisor the library has no design for (3, 6, 12) is run by a library design
with the same number of coefficients, since a count does not depend on a coefficient's value:
Gazsi's form takes 2, 1, 1 at the 70 dB profiles and 3, 3, 2 at transparent (gazsi_counts.cpp).
"""
import itertools
import pathlib

HERE = pathlib.Path(__file__).resolve().parent
PROFILES = ["super_economy", "economy", "balanced", "transparent"]
FORMATS = {"f32": "float", "q15": "catenae::q15"}
LOWER_FRAMES = 32

# A half-band divisor the library lacks -> a library divisor with the same coefficient count.
PROXY_70 = {1: 1, 2: 2, 3: 2, 4: 4, 6: 8, 8: 8, 12: 8}
PROXY_120 = {1: 1, 2: 2, 3: 4, 4: 4, 6: 4, 8: 8, 12: 8}


def halfband(direction, s, profile, divisor):
    proxy = (PROXY_120 if profile == "transparent" else PROXY_70)[divisor]
    return f"catenae::iir_{direction}2<{s}, 2, catenae::{profile}, {proxy}>"


def third(direction, s, profile, divisor):
    return f"sketch::{direction}3<{s}, 2, catenae::{profile}, {divisor}>"


def cascade(direction, s, profile, order):
    """`order` lists the factors from the high-rate end. Each stage's divisor is its lower rate
    over the chain's lowest."""
    stages, remaining = [], 1
    for f in order:
        remaining *= f
    for f in order:
        remaining //= f
        stages.append(third(direction, s, profile, remaining) if f == 3 else halfband(direction, s, profile, remaining))
    if direction == "up":
        stages.reverse()
    return "catenae::chain<" + ", ".join(stages) + ">"


def orders(factor):
    twos = {6: 1, 12: 2, 24: 3}[factor]
    return [tuple(2 if i != at else 3 for i in range(twos + 1)) for at in range(twos + 1)]


def main():
    rows = []  # (name, type, input frames)
    for profile, (fmt, s) in itertools.product(PROFILES, FORMATS.items()):
        guard = f"catenae::guard_band<{s}, 2, catenae::half_band_kind::nonlinear, catenae::{profile}>"
        for direction in ("down", "up"):
            frames = LOWER_FRAMES * 3 if direction == "down" else LOWER_FRAMES
            iir = third(direction, s, profile, 1)
            fir = f"catenae::{direction}3<{s}, 2, catenae::{profile}>"
            rows.append((f"go_iir_{direction}3_{profile}_{fmt}", iir, frames))
            rows.append((f"go_fir_{direction}3_{profile}_{fmt}", fir, frames))
            both = f"{iir}, {guard}" if direction == "down" else f"{guard}, {iir}"
            rows.append((f"go_iirguard_{direction}3_{profile}_{fmt}", f"catenae::chain<{both}>", frames))
            for factor in (6, 12, 24):
                for order in orders(factor):
                    frames = LOWER_FRAMES * factor if direction == "down" else LOWER_FRAMES
                    name = f"cas_{direction}{factor}_{''.join(map(str, order))}_{profile}_{fmt}"
                    rows.append((name, cascade(direction, s, profile, order), frames))
    # CT's fourth part: the library's own stage by 3 in both variants, where Q6 left the
    # near-linear one's instructions to its pull request. After every row above, whose numbers
    # they do not move.
    for profile, (fmt, s) in itertools.product(PROFILES, FORMATS.items()):
        for direction in ("down", "up"):
            frames = LOWER_FRAMES * 3 if direction == "down" else LOWER_FRAMES
            for phase in ("nonlinear", "near_linear"):
                kind = f"catenae::iir_{direction}3<{s}, 2, catenae::{profile}, 1, catenae::iir_phase::{phase}>"
                rows.append((f"lib_{phase}_{direction}3_{profile}_{fmt}", kind, frames))
    # And what Q6 calls its sibling: the library's near-linear half-band beside the FIR by 2.
    for profile, (fmt, s) in itertools.product(PROFILES, FORMATS.items()):
        for direction in ("down", "up"):
            frames = LOWER_FRAMES * 2 if direction == "down" else LOWER_FRAMES
            near = f"catenae::iir_{direction}2<{s}, 2, catenae::{profile}, 1, catenae::iir_phase::near_linear>"
            rows.append((f"lib_near_linear_{direction}2_{profile}_{fmt}", near, frames))
            rows.append((f"lib_fir_{direction}2_{profile}_{fmt}", f"catenae::{direction}2<{s}, 2, catenae::{profile}>", frames))
    lines = ["// Copyright 2026 Timothy Place", "//", "// Throwaway: written by make_scenarios.py.", ""]
    for i, (name, kind, frames) in enumerate(rows):
        lines += [f"#{'if' if i == 0 else 'elif'} TB_SCENARIO == {i} // {name}", f"using stage_t = {kind};",
                  f"constexpr std::size_t k_frames = {frames};"]
    lines += ["#else", '#error "TB_SCENARIO"', "#endif", ""]
    (HERE / "scenarios.h").write_text("\n".join(lines))
    cmake = ["# Copyright 2026 Timothy Place", "#", "# Throwaway: written by make_scenarios.py.", "set(TB_SCENARIOS"]
    cmake += [f"    {name}:{i}" for i, (name, _, _) in enumerate(rows)]
    cmake += [")", ""]
    (HERE / "scenarios.cmake").write_text("\n".join(cmake))
    print(len(rows), "scenarios")


if __name__ == "__main__":
    main()
