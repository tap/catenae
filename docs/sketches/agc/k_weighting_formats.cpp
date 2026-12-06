// Sketch: the formats K-weighting can be made in, by rate. Throwaway evidence for
// docs/designs/agc.md section 9; not library code. Needs the library built (README.md).
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include "catenae/loudness_design.h"
#include "catenae/sample_format.h"
int main() {
    for (double r : {8000.0, 16000.0, 32000.0, 44100.0, 48000.0, 88200.0, 96000.0, 192000.0}) {
        const auto a = catenae::k_weighting_design<catenae::q15>::make(r);
        const auto b = catenae::k_weighting_design<catenae::q31>::make(r);
        const auto c = catenae::k_weighting_design<catenae::q4_27>::make(r);
        std::printf("k_weighting_design at %6.0f Hz: q15 %s, q31 %s, q4_27 %s\n", r, a ? "made" : "refused", b ? "made" : "refused", c ? "made" : "refused");
    }
}
