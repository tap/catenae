// Copyright 2026 Timothy Place
//
// A name over two stages of two types, each with a backing.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    std::vector<float> b(64);
    using line_t   = catenae::delay_line<float, 2>;
    const auto two = lag() | *line_t::from_spec({});
    reset(catenae::chain(catenae::name<first>(two)), catenae::backing<first>(a),
          catenae::backing<line_t>(b));
    return 0;
}
