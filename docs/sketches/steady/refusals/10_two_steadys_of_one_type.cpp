// Copyright 2026 Timothy Place
//
// stage<T>() where two steady<>s hold a T.

#include "shapes.h"


int main() {
    const auto c = steady(k_gain) | steady(k_gain);
    return static_cast<int>(sizeof(c.stage<gain_t>()));
}
