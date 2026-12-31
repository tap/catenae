/// @file crossover_designer.cpp
/// @brief Link two `float` crossovers whose designs are made at run time, of the orders the build names.
//
// Copyright 2026 Timothy Place
//
// Each is a moving stereo crossover of three bands: its design is made from a spec, set, and ramped to
// over a buffer of 64 frames. The orders are the build's:
//
//   catenae_gate_crossover_poles   orders 3 and 6, whose Butterworths have a real pole: a split of order
//                                  3 has a first-order section, and one of order 6 a section of Q 1/2
//                                  and its all-pass a first-order one. CAT-CROSSOVER-DESIGN-017 says that
//                                  a `float` design is made with no software double, and the gate reads
//                                  it here
//   catenae_gate_crossover_pairs   orders 4 and 8, whose Butterworths are pairs of poles alone: it holds
//                                  no symbol of the other orders' designer
//                                  (src/crossover_design_pole.cpp), which the same pattern finds in the
//                                  image above

#include <array>
#include <cstddef>

#include "catenae/crossover.h"

#ifndef CATENAE_GATE_CROSSOVER_FIRST
#define CATENAE_GATE_CROSSOVER_FIRST 4
#endif
#ifndef CATENAE_GATE_CROSSOVER_SECOND
#define CATENAE_GATE_CROSSOVER_SECOND 8
#endif

namespace {

    template <std::size_t Order>
    using moving = catenae::crossover<float, 2, 3, Order>;

    template <std::size_t Order>
    bool made_and_run(moving<Order>& stage, typename moving<Order>::state& state,
                      const typename moving<Order>::spec_type& spec, const std::array<float, 128>& in,
                      std::array<float, 384>& out) noexcept {
        const auto next = moving<Order>::design_type::from_spec(spec, 64);
        if (!next) {
            return false;
        }
        catenae::no_workspace none{};
        stage.set_design(*next);
        stage.run(state, none, in, out);
        return true;
    }

} // namespace


int main() {
    // Keep both designers reachable through link-time garbage collection even on bare metal.
    auto* volatile first  = &made_and_run<CATENAE_GATE_CROSSOVER_FIRST>;
    auto* volatile second = &made_and_run<CATENAE_GATE_CROSSOVER_SECOND>;
    return first == nullptr || second == nullptr ? 1 : 0;
}
