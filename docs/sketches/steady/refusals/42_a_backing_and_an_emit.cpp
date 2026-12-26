// Copyright 2026 Timothy Place
//
// The same of an emit, as the library is.

#include "shapes.h"


int main() {
    using counter_t = catenae_fixtures::counter<2>;
    std::vector<float> a(64);
    const auto         c = catenae::emit{counter_t{}} | steady(catenae::name<counter_t>(lag()));
    reset(c, catenae::backing<counter_t>(a));
    return static_cast<const void*>(&c.stage<counter_t>())
                   == static_cast<const void*>(&c.stage<0>())
               ? 0
               : 1;
}
