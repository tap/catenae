// Copyright 2026 Timothy Place
//
// A steady<> of a named stage, by the name.

#include "shapes.h"


int main() {
    const auto c = catenae::chain(steady(catenae::name<first>(k_gain)));
    return static_cast<int>(sizeof(c.stage<first>()));
}
