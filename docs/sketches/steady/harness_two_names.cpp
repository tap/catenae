/// @file harness_two_names.cpp
/// @brief The generic harness over two named steadys of one backed stage, alone and inside names:
/// what it says, with harness.patch and without, and what the first of those chains writes when a
/// caller resets it by the two names.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cstdio>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/catenae.h"
#include "catenae_fixtures/backed.h"
#include "catenae_test/harness.h"

using catenae::operator|;
using lag_t = catenae_fixtures::lagged<float, 2>;

struct first;
struct second;
struct third;
struct outer;


template <typename Chain>
void harness(const char* what, const Chain& c) {
    const auto it = catenae_test::splitting_is_bit_exact(c, 1500);
    std::printf("the harness, %s: %s\n", what, it ? "ok" : it.message());
}


int main() {
    const auto c = catenae::name<first>(catenae::steady(lag_t({48, 100})))
                   | catenae::name<second>(catenae::steady(lag_t({5, 9})));
    using chain_t = std::remove_const_t<decltype(c)>;
    harness("two named steadys", c);
    harness("the two under a third name", catenae::chain(catenae::name<outer>(c)));
    harness("those beside another",
            catenae::name<outer>(c) | catenae::name<third>(catenae::steady(lag_t({3, 4}))));
    harness("a name on a name, beside the stage bare",
            catenae::chain(
                catenae::name<outer>(catenae::name<first>(catenae::steady(lag_t({48, 100})))))
                | lag_t({5, 9}));

    // In one call and in calls of 37 frames, each from the caller's own reset.
    const auto in  = catenae_test::input_for<chain_t>(600, 1);
    const auto own = [&](std::size_t call) {
        std::vector<float> s0(c.backing_sizes()[0]);
        std::vector<float> s1(c.backing_sizes()[1]);
        std::vector<float> out(in.size());
        auto               m = std::make_unique<catenae::memory_of<chain_t>>();
        c.reset(*m, catenae::backing<first>(s0), catenae::backing<second>(s1));
        for (std::size_t done = 0; done < 600; done += call) {
            const std::size_t n = std::min<std::size_t>(call, 600 - done);
            if (c.process(*m, catenae::span<const float>(in.data() + 2 * done, 2 * n),
                          catenae::span<float>(out.data() + 2 * done, 2 * n))
                != n) {
                return std::vector<float>{};
            }
        }
        return out;
    };
    std::printf("by the two names: %s\n",
                catenae_test::bit_equal(own(600), own(37)) ? "ok" : "differs");
    return 0;
}
