// Copyright 2026 Timothy Place
//
// steady<> of the const type decltype gives a constant.

#include "shapes.h"


int main() {
    const steady<decltype(k_gain)> s{k_gain};
    return static_cast<int>(sizeof(s));
}
