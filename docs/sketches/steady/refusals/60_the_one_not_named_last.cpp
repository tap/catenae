// Copyright 2026 Timothy Place
//
// Case 59 the other way round.

#include "shapes.h"


int main() {
    const auto c = catenae::name<first>(steady(lag())) | steady(lag());
    return static_cast<const void*>(&c.stage<lag_t>()) == static_cast<const void*>(&c.stage<1>()) ? 0 : 1;
}
