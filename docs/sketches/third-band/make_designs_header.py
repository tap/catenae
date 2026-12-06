# Copyright 2026 Timothy Place
"""Writes thirdband_designs.h, the skeleton's designs as types, from the designer's JSON.

  ./designer --json > designer.json
  ./designer > designer.txt
  python3 make_designs_header.py designer.json designer.txt > thirdband_designs.h

The delay at DC and its stray come from the designer's text output, which prints them.
"""
import json
import re
import sys

PROFILES = {"super_economy": (70, 1, 3), "economy": (70, 3, 8), "balanced": (70, 19, 48), "transparent": (120, 5, 12)}


def main():
    designs = json.load(open(sys.argv[1]))
    delays = {}
    for line in open(sys.argv[2]):
        m = re.match(r"(\w+)\s+d=(\d+) .*delay at DC \S+ \(([-0-9.]+)\)\s+stray \S+ \(([-0-9.]+)\)", line)
        if m:
            delays[(m.group(1), int(m.group(2)))] = (float(m.group(3)), float(m.group(4)))
    print("// Copyright 2026 Timothy Place\n//\n// Throwaway (docs/sketches/third-band): the skeleton's designs,"
          " written by make_designs_header.py\n// from designer.cpp's output. Not library code.\n")
    print("#ifndef CATENAE_SKETCH_THIRDBAND_DESIGNS_H\n#define CATENAE_SKETCH_THIRDBAND_DESIGNS_H\n")
    print("#include <array>\n#include <cstddef>\n\nnamespace sketch {\n")
    print("    template <unsigned A, unsigned PassNum, unsigned PassDen, unsigned Divisor>\n    struct thirdband_design;\n")
    for d in designs:
        a, num, den = PROFILES[d["profile"]]
        delay, stray = delays[(d["profile"], d["divisor"])]
        c = d["coefficients"]
        print(f"    /// {d['profile']} at design divisor {d['divisor']}: {len(c)} coefficients, {d['stopband_db']:.2f} dB.")
        print(f"    template <>\n    struct thirdband_design<{a}, {num}, {den}, {d['divisor']}> {{")
        print(f"        static constexpr std::array<std::size_t, 3> split = {{{{{d['split'][0]}, {d['split'][1]}, {d['split'][2]}}}}};")
        print(f"        static constexpr double delay_dc = {delay};")
        print(f"        static constexpr double stray = {stray};")
        print(f"        static constexpr std::array<double, {len(c)}> coefficients = {{{{")
        for v in c:
            print(f"            {float(v).hex()},")
        print("        }};\n    };\n")
    print("} // namespace sketch\n\n#endif // CATENAE_SKETCH_THIRDBAND_DESIGNS_H")


if __name__ == "__main__":
    main()
