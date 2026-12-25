// Copyright 2026 Timothy Place
//
// A name over a chain that holds two.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    const auto         pair = catenae::name<second>(lag()) | lag();
    reset(catenae::chain(catenae::name<first>(pair)), catenae::backing<first>(a));
    return 0;
}
