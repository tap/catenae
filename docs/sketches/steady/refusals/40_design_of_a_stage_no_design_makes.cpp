// Copyright 2026 Timothy Place
//
// A design for a stage that has one and is not made from it alone: the tape echo's, whose loop is
// an svf.

#include "shapes.h"


int main() {
    using echo_t =
        catenae::feedback_delay<float, 2, catenae::delay_read::hermite, catenae::svf<float, 2, 1>>;
    const auto design = echo_t::design_type::from_spec({});
    const auto loop   = catenae::svf<float, 2, 1>::from_spec({});
    auto       c      = catenae::chain(steady(echo_t(*design, *loop)));
    c.stage<echo_t>().inner().set_design(*design);
    catenae::apply_design<echo_t>(c, *design);
    return 0;
}
