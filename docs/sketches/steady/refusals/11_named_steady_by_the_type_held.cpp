// Copyright 2026 Timothy Place
//
// A name hides the type.

#include "shapes.h"


int main() {
    const auto c = catenae::chain(catenae::name<first>(steady(k_gain)));
    return static_cast<int>(sizeof(c.stage<gain_t>()));
}
