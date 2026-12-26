// Copyright 2026 Timothy Place
//
// stage<T>() where one member is named T and a steady<> holds a T.

#include "shapes.h"


int main() {
    const auto c = catenae::name<gain_t>(delay_t{}) | steady(k_gain);
    return static_cast<int>(sizeof(c.stage<gain_t>()));
}
