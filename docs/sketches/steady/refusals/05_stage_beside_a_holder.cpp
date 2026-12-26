// Copyright 2026 Timothy Place
//
// stage<T>() where one member is a T and a steady<> holds one.

#include "shapes.h"


int main() {
    const auto c = k_gain | steady(k_gain);
    return static_cast<int>(sizeof(c.stage<gain_t>()));
}
