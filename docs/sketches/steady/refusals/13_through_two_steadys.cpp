// Copyright 2026 Timothy Place
//
// A steady<> of a steady<> answers to the steady<> it holds alone.

#include "shapes.h"


int main() {
    const auto c = catenae::chain(steady<steady<gain_t>>(steady(k_gain)));
    return static_cast<int>(sizeof(c.stage<gain_t>()));
}
