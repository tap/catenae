// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/second): an image for a core that makes a float design
// at run time and runs the float stage over it, with no standard output, so that what it links is
// the designer's and the stage's (arm.sh links it and reads it with scripts/link_gate.py).
// ARM_DOUBLE_DESIGNER 1 makes the design by from_spec_double(), the first sketch's designer; 0, the
// default, by from_spec(), in the stage's own type. Its result is a sum of the output's bits.

#include <array>
#include <cstdint>
#include <cstring>

#include "partitioned_fir_sketch2.h"

#ifndef ARM_DOUBLE_DESIGNER
#define ARM_DOUBLE_DESIGNER 0
#endif

namespace {

    constexpr std::size_t k_hop  = 64;
    constexpr std::size_t k_taps = 5 * k_hop + 9;

    using stage_t  = sketch2::partitioned_fir<float, 1, 1, k_hop, 32, sketch2::exchange::fade>;
    using design_t = stage_t::design_type;

    std::array<float, k_taps>                                           g_taps;
    std::array<design_t::bin_type, 6 * (k_hop + 1)>                     g_table;
    std::array<stage_t::backing_value, 6 * (k_hop + 1)>                 g_ring;
    stage_t::state                                                      g_state;
    stage_t::workspace                                                  g_workspace;
    std::array<float, 4 * k_hop>                                        g_in;
    std::array<float, 4 * k_hop>                                        g_out;
#if ARM_DOUBLE_DESIGNER
    std::array<catenae::complex<double>, design_t::double_workspace_size> g_double;
#endif

} // namespace

int main() {
    volatile std::uint32_t seed = 2463534242u; // read at run time: nothing here is a constant
    std::uint32_t          s    = seed;
    const auto next = [&s]() noexcept {
        s ^= s << 13u;
        s ^= s >> 17u;
        s ^= s << 5u;
        return static_cast<float>(s >> 8u) * (1.0f / 8388608.0f) - 1.0f;
    };
    for (float& v : g_taps) {
        v = next();
    }
    for (float& v : g_in) {
        v = next();
    }
    const design_t::spec_type spec = design_t::spec_type{}.with_response(0, 0, g_taps);
#if ARM_DOUBLE_DESIGNER
    const auto made = design_t::from_spec_double(spec, g_table, g_double);
#else
    const auto made = design_t::from_spec(
        spec, g_table, catenae::span<design_t::scratch_type, design_t::scratch_size>(nullptr, std::size_t{0}));
#endif
    if (!made) {
        return 1;
    }
    stage_t stage(*made);
    stage.reset(g_state, g_ring);
    std::size_t wrote = stage.run(g_state, g_workspace, catenae::span<const float>(g_in.data(), 100),
                                  catenae::span<float>(g_out.data(), g_out.size()));
    stage.set_design(*made);
    wrote += stage.run(g_state, g_workspace, catenae::span<const float>(g_in.data() + 100, g_in.size() - 100),
                       catenae::span<float>(g_out.data() + wrote, g_out.size() - wrote));
    std::uint32_t sum = static_cast<std::uint32_t>(wrote);
    for (const float v : g_out) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        sum = sum * 31u + bits;
    }
    volatile std::uint32_t result = sum;
    return result == 0u ? 2 : 0;
}
