// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together4): the instructions of the audio thread's one
// call over the fourth sketch's own stage, whose settled() compares a table's address and every
// path's count: ../exchange4/count4.cpp's method, over a fixture's there. One image an operation
// (TAKE4_OP), a rule (TAKE4_FIRST), a change (TAKE4_FADE) and the channels in and out (TAKE4_CH);
// 1,000 calls, each inside a hop. take4.py runs them and names the operations.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "call_marker.h"
#include "exchange4.h"
#include "partitioned_fir_sketch4.h"

namespace {

    constexpr auto k_rule =
        TAKE4_FIRST != 0 ? sketch4::take_up::first_frame : sketch4::take_up::next_hop;
    constexpr auto k_change = TAKE4_FADE != 0 ? sketch4::change::fade : sketch4::change::step;

    using stage  = sketch4::partitioned_fir<float, TAKE4_CH, TAKE4_CH, 64, k_change, k_rule>;
    using design = stage::design_type;

    constexpr std::size_t k_taps  = 300; // two partitions a path
    constexpr std::size_t k_paths = TAKE4_CH * TAKE4_CH;

    std::array<design::bin_type, k_paths * 2 * design::bins>       s_tables[2];
    std::array<design::bin_type, design::backing_size_for(k_taps)> s_ring;
    std::array<float, k_taps>                                      s_response[2];
    std::array<float, 128 * TAKE4_CH>                              s_in;
    std::array<float, 192 * TAKE4_CH>                              s_out;
    stage::state                                                   s_state;
    stage::workspace                                               s_ws;
    sketch4::exchange<design>                                      s_designs;
    std::uint32_t                                                  s_sum;

    design made(std::size_t n) {
        design::spec_type spec{};
        for (std::size_t path = 0; path < k_paths; ++path) {
            spec = spec.with_response(path / TAKE4_CH, path % TAKE4_CH, s_response[n]);
        }
        return *design::from_spec(spec, s_tables[n]);
    }

    stage* s_stage;

    void run(std::size_t frames) {
        s_stage->run(s_state, s_ws, catenae::span<const float>(s_in.data(), frames * TAKE4_CH),
                     s_out);
    }

    void take() {
        s_sum += s_designs.take_into(*s_stage, s_state) ? 1u : 0u;
    }

} // namespace

extern "C" {

CATENAE_PROBE_NOINLINE void catenae_host_counted() noexcept {
    catenae_call_begin();
#if TAKE4_OP != 0
    s_sum += s_designs.take_into(*s_stage, s_state) ? 1u : 0u;
#endif
    catenae_call_end();
}
}


int main() {
    for (std::size_t n = 0; n < k_taps; ++n) {
        s_response[0][n] = n % 7 == 0 ? 0.1f : -0.02f;
        s_response[1][n] = n % 5 == 0 ? 0.1f : -0.03f;
    }
    const design d[2] = {made(0), made(1)};
    static stage running(d[0]);
    s_stage = &running;
    running.reset(s_state, s_ring);
    run(32);
    for (std::uint32_t call = 0; call < 1000u; ++call) {
#if TAKE4_OP >= 2
        s_designs.post(d[(call + 1u) % 2u]);
#endif
#if TAKE4_OP == 3 || TAKE4_OP == 4
        take(); // set inside a hop
#endif
#if TAKE4_OP == 4
        run(128); // the last hop that reads the old table is out
#endif
        catenae_host_counted();
#if TAKE4_OP == 2 || TAKE4_OP == 3
        run(128);
        take();
#endif
    }
    static_cast<void>(&take);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08x\n", static_cast<unsigned>(s_sum));
    return 0;
}
