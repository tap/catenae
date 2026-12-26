// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): an image that makes two float designs when it
// runs and fades from one to the other, and prints nothing, so that scripts/link_gate.py can say
// whether anything of it links software double on a Cortex-M4F.

#include "partitioned_fir_sketch4.h"

namespace {

    using stage_type = sketch4::partitioned_fir<float, 2, 2, 128, sketch4::change::fade>;
    using design     = stage_type::design_type;

    constexpr std::size_t k_taps = 1000;

    float                 s_taps[k_taps];
    float                 s_in[64 * 2];
    float                 s_out[128 * 2];
    design::bin_type      s_table[2][design::table_size_for({k_taps, k_taps, k_taps, k_taps})];
    design::bin_type      s_ring[design::backing_size_for(k_taps)];
    stage_type::state     s_state;
    stage_type::workspace s_ws;

} // namespace


int main() {
    for (std::size_t n = 0; n < k_taps; ++n) {
        s_taps[n] = 1.0f / static_cast<float>(n + 1);
    }
    const catenae::span<const float> taps(s_taps, k_taps);
    const auto first  = design::from_spec(design::spec_type{}.with_response(0, 0, taps),
                                          catenae::span<design::bin_type>(s_table[0]));
    const auto second = design::from_spec(design::spec_type{}.with_response(1, 1, taps),
                                          catenae::span<design::bin_type>(s_table[1]));
    if (!first || !second) {
        return 1;
    }
    stage_type stage(*first);
    stage.reset(s_state, s_ring);
    std::size_t written = 0;
    for (std::size_t call = 0; call < 16; ++call) {
        s_in[0] = s_out[0] + 1.0f;
        written += stage.run(s_state, s_ws, s_in, s_out);
        stage.set_design(call % 4 < 2 ? *second : *first);
    }
    return written == 16 * 64 ? 0 : 1;
}
