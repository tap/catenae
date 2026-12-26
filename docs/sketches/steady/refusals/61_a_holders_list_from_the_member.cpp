// Copyright 2026 Timothy Place
//
// A holder written outside that publishes the member `backings` of what it holds, a named
// steady<>.

#include "shapes.h"


template <typename Held>
struct republished : steady<Held> {
    using steady<Held>::steady;
    using backings = typename Held::backings;
};

namespace catenae {

    template <typename Held>
    struct is_stage<republished<Held>> : std::true_type {};

} // namespace catenae


int main() {
    std::vector<float> a(64);
    const auto         held = catenae::name<first>(steady(lag()));
    const auto         c    = catenae::chain(republished<std::remove_const_t<decltype(held)>>(held));
    reset(c, catenae::backing<first>(a));
    return 0;
}
