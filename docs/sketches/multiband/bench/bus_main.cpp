// Copyright 2026 Timothy Place

/// @file bus_main.cpp
/// @brief Writes bus_tables.h: catedyn's example compressor at a threshold of -40 dB, by its designer on
/// the host.
///
/// Throwaway (docs/sketches/multiband). The example's own table is at -18 dB (dynamics_tables.h), under
/// which the lowest band of the rows' noise asks for no reduction; at -40 dB every band does
/// (check_main.cpp). The numbers are constants so that no design is made in a count and a multiband
/// of them can be one.

#include <cstdio>

#include "catedyn/dynamics_design.h"

int main() {
    // The example's spec (dynamics_tables.h) but for the threshold.
    const auto made = catedyn::compressor_design<float>::from_spec({-40.0, 4.0, 6.0, 240.0, 4800.0, 6.0});
    if (!made) {
        return 1;
    }
    std::printf("// Copyright 2026 Timothy Place\n\n"
                "/// @file bus_tables.h\n"
                "/// @brief The compressor the mb_comp40_ rows run, written by bus_main.cpp (tables.sh); not edited by "
                "hand.\n"
                "///\n/// Throwaway (docs/sketches/multiband).\n\n"
                "#ifndef SKETCH_BENCH_BUS_TABLES_H\n#define SKETCH_BENCH_BUS_TABLES_H\n\n"
                "#include \"catedyn/dynamics_design.h\"\n\nnamespace shapes {\n\n"
                "    /// -40 dB, ratio 4, a 6 dB knee, attack 240, release 4800, make-up 6 dB.\n"
                "    inline constexpr auto low_bus = catedyn::compressor_design<float>::from_table(\n        {");
    const auto& n  = made->numbers();
    int         at = 0;
    for (const float value : {n.threshold, n.half_knee, n.above, n.knee_scale, n.makeup, n.attack, n.attack_complement,
                              n.release, n.release_complement}) {
        std::printf("%s%af", at == 0 ? "" : at == 7 ? ",\n         " : ", ", static_cast<double>(value));
        ++at;
    }
    std::printf("});\n\n} // namespace shapes\n\n#endif // SKETCH_BENCH_BUS_TABLES_H\n");
    return 0;
}
