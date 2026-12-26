// Copyright 2026 Timothy Place
//
// One name, two stages: backing<first> binds the second member's, stage<first>() is the first.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    const auto c = catenae::name<first>(steady(k_gain)) | steady(catenae::name<first>(lag()));
    reset(c, catenae::backing<first>(a));
    return static_cast<const void*>(&c.stage<first>()) == static_cast<const void*>(&c.stage<0>())
               ? 0
               : 1;
}
