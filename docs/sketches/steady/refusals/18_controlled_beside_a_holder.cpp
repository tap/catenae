// Copyright 2026 Timothy Place
//
// A stage with a control beside a steady<> of one.

#include "shapes.h"


int main() {
    const auto c = swept_t{} | steady(swept_t{});
    return static_cast<int>(sizeof(c));
}
