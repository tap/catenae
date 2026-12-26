// Copyright 2026 Timothy Place
//
// A control by the type of the stage in a steady<>, and by its name where it has one.

#include "shapes.h"


int main() {
    const auto by_type = delay_t{} | steady(swept_t{});
    const auto by_name = delay_t{} | steady(catenae::name<first>(swept_t{}));
    catenae::memory_of<decltype(by_type)> m{};
    catenae::memory_of<decltype(by_name)> n{};
    by_type.reset(m);
    by_name.reset(n);
    float                            x[4] = {};
    const float                      g[2] = {};
    const catenae::span<const float> in(x), level(g);
    const catenae::span<float>       out(x);
    static_cast<void>(
        by_type.process(m, in, out, catenae::control<swept_t, catenae::unit::level>(level)));
    static_cast<void>(
        by_name.process(n, in, out, catenae::control<first, catenae::unit::level>(level)));
    return static_cast<int>(by_type.latency_before<swept_t>().nominal
                            + by_name.latency_before<first>().nominal)
           - 14;
}
