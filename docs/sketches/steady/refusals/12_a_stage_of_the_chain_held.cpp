// Copyright 2026 Timothy Place
//
// A stage inside the chain a steady<> holds, which no lookup reaches.

#include "shapes.h"


int main() {
    const auto c = catenae::chain(steady(k_gain | region_t{}));
    return static_cast<int>(sizeof(c.stage<gain_t>()));
}
