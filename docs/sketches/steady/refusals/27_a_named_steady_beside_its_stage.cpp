// Copyright 2026 Timothy Place
//
// A stage beside a named steady<> of one, by type and by name.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    std::vector<float> b(64);
    reset(lag() | catenae::name<first>(steady(lag())), catenae::backing<lag_t>(a),
          catenae::backing<first>(b));
    return 0;
}
