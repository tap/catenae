/// @file weigh.cpp
/// @brief What a chain with a steady<> in it is: its type, its published backings and its bytes,
/// printed the same way over the library with steady.patch and without, so diff says what moved.
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <type_traits>

#include "catenae/catenae.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"

namespace {

    using catenae::steady;
    using catenae::operator|;
    using lag_t    = catenae_fixtures::lagged<float, 2>;
    using region_t = catenae_fixtures::segmented_stage<2, 32>;
    using swept_t  = catenae_fixtures::swept<2>;
    struct first;
    struct second;

    template <typename T>
    const char* name_of_type() {
        return __PRETTY_FUNCTION__;
    }

    template <typename T>
    void weigh(const char* what, const T&) {
        using traits = catenae::stage_traits<T>;
        std::printf(
            "%s: %zu %zu %zu bytes; in place %d; view %d\n  %s\n  controls %s\n  backings %s\n",
            what, sizeof(T), sizeof(typename T::state), sizeof(typename T::workspace),
            traits::is_in_place, catenae::holds_view<T>::value, name_of_type<T>(),
            name_of_type<typename traits::controls>(), name_of_type<typename traits::backings>());
    }

} // namespace


int main() {
    const catenae::gain<float, 2> g(0.5f, 0);
    const lag_t                   lag({4, 8});
    weigh("steady of a gain", steady(g));
    weigh("steady of a steady of a gain", steady<steady<catenae::gain<float, 2>>>(steady(g)));
    weigh("steady of a region", steady(region_t{}));
    weigh("steady of a chain", steady(g | region_t{}));
    weigh("steady of a controlled stage ahead of a region", steady(swept_t{} | region_t{}));
    weigh("a chain with it", g | steady(swept_t{} | region_t{}) | g);
    weigh("steady of a parallel", steady(catenae::parallel(g, g)));
    weigh("steady of a backed stage", steady(lag));
    weigh("a chain with it", g | steady(lag));
    weigh("a named stage with a backing", catenae::name<first>(lag));
    weigh("a named steady of one", catenae::name<first>(steady(lag)));
    weigh("a chain with it", g | catenae::name<first>(steady(lag)));
    weigh("a named steady of a stage with none", catenae::name<first>(steady(g)));
    return 0;
}
