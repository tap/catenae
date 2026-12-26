// Copyright 2026 Timothy Place
//
// stage_state<T>() in that chain.

#include "shapes.h"


int main() {
    const auto                      c = k_gain | steady(k_gain);
    catenae::memory_of<decltype(c)> m{};
    return static_cast<int>(sizeof(c.stage_state<gain_t>(m.state)));
}
