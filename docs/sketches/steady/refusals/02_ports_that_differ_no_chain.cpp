// Copyright 2026 Timothy Place
//
// The same steady<>, run by hand and asked of no traits.

#include "shapes.h"


int main() {
    const auto region =
        catenae_fixtures::segmented_stage<1, 32>{} | catenae::mix<float, 1, 2>{{1.0f, 1.0f}, 0};
    const auto s = steady(region);
    using s_t    = std::remove_const_t<decltype(s)>;
    s_t::state     st{};
    s_t::workspace ws{};
    s.reset(st);
    const float in[1]  = {1.0f};
    float       out[2] = {};
    return static_cast<int>(s.run(st, ws, in, out));
}
