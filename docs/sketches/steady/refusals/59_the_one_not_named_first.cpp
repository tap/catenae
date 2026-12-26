// Copyright 2026 Timothy Place
//
// Case 46's two steadys looked up by the type, the one with no name first.

#include "shapes.h"


int main() {
    const auto c = steady(lag()) | catenae::name<first>(steady(lag()));
    return static_cast<const void*>(&c.stage<lag_t>()) == static_cast<const void*>(&c.stage<0>()) ? 0 : 1;
}
