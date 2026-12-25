// Copyright 2026 Timothy Place
//
// A backing by the type of the chain a steady<> holds.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    const auto         held = lag() | region_t{};
    reset(catenae::chain(steady(held)), catenae::backing<std::remove_const_t<decltype(held)>>(a));
    return 0;
}
