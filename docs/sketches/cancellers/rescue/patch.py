"""The design's 12.9: writes two copies of examples/echo.cpp into a directory, each tracing its
canceller alone hop by hop, the second with the shadow rescue held off (its hold past the call).

    python3 patch.py examples/echo.cpp DIR

Copyright 2026 Timothy Place
"""

import pathlib
import sys

TRACE = """        {
            const auto& cst = ALONE.stage_state<example::echo_canceller_16k>(s_canceller.state);
            const auto& c   = cst.counters[0];
            const std::size_t h = call + 1;
            if (h % 16 == 0 || (h >= 43 && h <= 46) || (h >= 75 && h <= 79)) {
                std::printf("hop %3zu, %.3f s: explained %8.3f, %s, drop %u, shadow %2u, lifts %u, "
                            "the main residual over the shadow's %6.2f\\n",
                            h, static_cast<double>(h * k_hop) / static_cast<double>(k_rate),
                            static_cast<double>(c.explained), c.latched ? "latched" : "not latched",
                            c.drop_count, c.shadow_count, c.rescues,
                            static_cast<double>(c.main_power / c.shadow_power));
            }
        }
        if (call + 1 == 240) { // 3.84 s, inside a syllable"""

HELD = """    constexpr catenae::canceller_numbers<float> held_numbers = [] {
        catenae::canceller_numbers<float> n = example::canceller_16k_numbers;
        n.shadow_hold                     = 1000000u;
        return n;
    }();
    inline constexpr auto held = catenae::chain(
        example::echo_canceller_16k{example::echo_canceller_16k::design_type::from_table(held_numbers)});

    constexpr std::size_t k_hop  = example::echo_hop;"""


def replaced(text, old, new):
    if old not in text:
        sys.exit(f"examples/echo.cpp no longer holds: {old!r}")
    return text.replace(old, new)


def main():
    source = pathlib.Path(sys.argv[1]).read_text()
    out = pathlib.Path(sys.argv[2])
    traced = replaced(source, "        if (call + 1 == 240) { // 3.84 s, inside a syllable", TRACE)
    (out / "echo_traced.cpp").write_text(traced.replace("ALONE.", "example::echo_canceller."))
    held = replaced(traced, "    constexpr std::size_t k_hop  = example::echo_hop;", HELD)
    held = replaced(held, "return example::echo_canceller.process(s_canceller, in, out);",
                    "return held.process(s_canceller, in, out);")
    held = replaced(held, "example::echo_canceller.reset(s_canceller.state);", "held.reset(s_canceller.state);")
    (out / "echo_held.cpp").write_text(held.replace("ALONE.", "held."))


if __name__ == "__main__":
    main()
