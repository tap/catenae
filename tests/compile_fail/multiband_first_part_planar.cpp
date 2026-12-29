// Copyright 2026 Timothy Place
//
// A splitter of an author's own whose bands are planar, by the type and with bands to match: the sum
// reads interleaved frames, and it is the multiband that says so and not the joint.
// @relation(CAT-MULTIBAND-003, CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a multiband's first part is a crossover, or another stage whose splits_into_bands<> says
// Never: catenae: (each_band|one stage|a band sum|a multiband( has| carries| aligns|'s band))

#include <cstddef>
#include <type_traits>

#include "catenae/interleave.h"
#include "catenae/multiband.h"

namespace cf {

    /// The ports of a splitter: a type a multiband is formed over reads nothing else before it refuses.
    struct split {
        using input_port  = catenae::port<float, 2>;
        using output_port = catenae::port<float, 4, catenae::layout::planar>;
    };

#ifdef CATENAE_CF_CONTROL
    using first = catenae::crossover<float, 2, 2>;
    using band  = catenae::chain<catenae::deinterleave<float, 2>, catenae::interleave<float, 2>>;
#else
    using first = split;
    using band  = catenae::interleave<float, 2>;
#endif

} // namespace cf


namespace catenae {

    template <>
    struct is_stage<cf::split> : std::true_type {};

    template <>
    struct splits_into_bands<cf::split> : std::integral_constant<std::size_t, 2> {};

} // namespace catenae


static_assert(sizeof(catenae::multiband<cf::first, cf::band, cf::band>) != 0, "the type is formed");
