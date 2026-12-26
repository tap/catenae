// Copyright 2026 Timothy Place
//
// Two steadys of one stage type, one with a name, by the name and by the type.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    std::vector<float> b(64);
    reset(catenae::name<first>(steady(lag())) | steady(lag()), catenae::backing<first>(a),
          catenae::backing<lag_t>(b));
    return 0;
}
