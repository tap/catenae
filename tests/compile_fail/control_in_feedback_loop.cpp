// Copyright 2026 Timothy Place
//
// A loop whose forward chain takes a control: feedback_loop carries no control.
// @relation(CAT-FEEDBACK-LOOP-001, CAT-CONTROL-008, scope=line)
// Expect: catenae: feedback_loop<> carries no control

#include <cstddef>

#include "catenae/canceller.h"
#include "catenae/feedback_loop.h"
#include "catenae/mix.h"
#include "catenae_fixtures/controlled.h"

using canceller_t = catenae::canceller<float, 1, 1, 16, 2>;
constexpr catenae::mix<float, 3, 1> k_bus{{0.0f, 1.0f, 0.0f}, 0};
#ifdef CATENAE_CF_CONTROL
using forward_t = decltype(catenae::chain(k_bus));
#else
using forward_t = decltype(k_bus | catenae_fixtures::swept<1>{});
#endif
using loop_t = catenae::feedback_loop<canceller_t, forward_t, 64>;

std::size_t run_loop(const loop_t& loop, loop_t::state& st, loop_t::workspace& ws, catenae::span<const float> in,
                     catenae::span<float> out) noexcept;


std::size_t run_loop(const loop_t& loop, loop_t::state& st, loop_t::workspace& ws, catenae::span<const float> in,
                     catenae::span<float> out) noexcept {
    return loop.run(st, ws, in, out);
}
