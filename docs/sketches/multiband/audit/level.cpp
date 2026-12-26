// Copyright 2026 Timothy Place

/// @file level.cpp
/// @brief Writes audit_level.h for longer.sh: the example's compressor at a threshold of -40 dB, its
/// numbers as constants, so a constant multiband of it can be counted.
///
/// Throwaway (docs/sketches/multiband/audit).

#include <cstdio>

#include "catedyn/dynamics_design.h"

int main() {
    const auto made = catedyn::compressor_design<float>::from_spec({-40.0, 4.0, 6.0, 240.0, 4800.0, 6.0});
    if (!made) {
        return 1;
    }
    const auto& n = made->numbers();
    std::printf("#ifndef AUDIT_LEVEL_H\n#define AUDIT_LEVEL_H\n#include \"dynamics_tables.h\"\nnamespace audit {\n"
                "    inline constexpr auto low_design = catedyn::compressor_design<float>::from_table({");
    for (const float value : {n.threshold, n.half_knee, n.above, n.knee_scale, n.makeup, n.attack, n.attack_complement,
                              n.release, n.release_complement}) {
        std::printf("%af, ", static_cast<double>(value));
    }
    std::printf("});\n}\n#endif\n");
    return 0;
}
