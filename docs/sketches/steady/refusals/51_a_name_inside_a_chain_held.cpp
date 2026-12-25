// Copyright 2026 Timothy Place
//
// A name inside a chain in one steady<> and on the stage another holds: a backing's and a lookup's.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    const auto         c =
        steady(catenae::name<first>(lag()) | region_t{}) | steady(catenae::name<first>(k_gain));
    reset(c, catenae::backing<first>(a));
    return static_cast<const void*>(&c.stage<first>()) == static_cast<const void*>(&c.stage<1>())
               ? 0
               : 1;
}
