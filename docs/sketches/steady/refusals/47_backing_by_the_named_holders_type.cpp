// Copyright 2026 Timothy Place
//
// A backing by the whole type of a named steady<>, which finds the holder in a lookup.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    using holder_t = catenae::named<first, steady<lag_t>>;
    const auto c   = catenae::chain(catenae::name<first>(steady(lag())));
    static_assert(sizeof(c.stage<holder_t>()) != 0, "a lookup finds it");
    reset(c, catenae::backing<holder_t>(a));
    return 0;
}
