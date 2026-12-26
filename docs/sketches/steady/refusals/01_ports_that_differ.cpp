// Copyright 2026 Timothy Place
//
// A region from one channel to two, in steady<>, in a chain.

#include "shapes.h"


int main() {
    const auto region =
        catenae_fixtures::segmented_stage<1, 32>{} | catenae::mix<float, 1, 2>{{1.0f, 1.0f}, 0};
    const auto c = catenae::chain(steady(region));
    return static_cast<int>(sizeof(c));
}
