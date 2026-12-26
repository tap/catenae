// Copyright 2026 Timothy Place
//
// A multitap of three taps in steady<>.

#include "shapes.h"


int main() {
    using taps_t = catenae::multitap<float, 1, 3>;
    const auto t = taps_t::from_spec({{{{7, 0.0f}, {9, 0.0f}, {11, 0.0f}}}, 40, 0});
    const auto c = catenae::chain(steady(*t));
    return static_cast<int>(sizeof(c));
}
