// Copyright 2026 Timothy Place
//
// A named holder written outside that specialises is_chain and has a reset of its own.

#include "shapes.h"


struct own_reset : steady<lag_t> {
    using steady<lag_t>::steady;
    using steady<lag_t>::reset;
    void reset(state& st, catenae::span<float> line) const noexcept {
        steady<lag_t>::reset_backings(st, catenae::backing<lag_t>(line));
    }
};

namespace catenae {

    template <>
    struct is_stage<own_reset> : std::true_type {};

    template <>
    struct is_chain<own_reset> : std::true_type {};

} // namespace catenae


int main() {
    std::vector<float>             a(64);
    const auto                     c = catenae::name<first>(own_reset(lag()));
    catenae::state_of<decltype(c)> st{};
    c.reset(st, catenae::span<float>(a));
    return 0;
}
