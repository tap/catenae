// Copyright 2026 Timothy Place
//
// A steady<> of that stage made from its design: it is not, nor is the stage.

#include "shapes.h"


int main() {
    using echo_t =
        catenae::feedback_delay<float, 2, catenae::delay_read::hermite, catenae::svf<float, 2, 1>>;
    const steady<echo_t> made(*echo_t::design_type::from_spec({}));
    return static_cast<int>(sizeof made);
}
