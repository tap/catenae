// Copyright 2026 Timothy Place
//
// A band refused for two reasons, a key and a width of one channel: the earlier alone is printed. Ahead of
// it, in the control too, the thirteen reasons are asked two at a time, each beside the next, and the
// earlier is the answer.
// @relation(CAT-MULTIBAND-004, scope=line)
// Expect: catenae: a multiband carries no key
// Never: catenae: (each_band|one stage|a multiband( has| carries no control| aligns|'s))

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/fft_fir.h"
#include "catenae/fir.h"
#include "catenae/gain.h"
#include "catenae/interleave.h"
#include "catenae/mix.h"
#include "catenae/multiband.h"
#include "catenae/resample.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/keyed.h"

namespace cf {

    using split = catenae::crossover<float, 2, 2>;
    using trim  = catenae::gain<float, 2>;
    using keyed = catenae_fixtures::added<float, 2, 1>;
    using swept = catenae_fixtures::swept<2>;
    using bell  = catenae::biquad<float, 2>;
    using fast  = catenae::fft_fir<float, 2, 65, 64>;
    using apart = catenae::deinterleave<float, 2>;
    using why   = catenae::detail::multiband_refusal;

    /// Why a multiband by type is refused.
    template <typename Crossover, typename... Stages>
    constexpr why asked() {
        return catenae::detail::refusal_of<catenae::align::by_type, Crossover, Stages...>();
    }

    static_assert(asked<trim, trim>() == why::crossover, "ahead of the count");
    static_assert(asked<split, int>() == why::count, "ahead of a band that is no stage");
    static_assert(asked<split, keyed, int>() == why::stage, "ahead of a key");
    static_assert(asked<split, swept, keyed>() == why::key, "ahead of a control");
    static_assert(asked<split, catenae::gain<float, 1>, swept>() == why::control, "ahead of a width read");
    static_assert(asked<split, trim, catenae::gain<float, 1>>() == why::reads, "ahead of a width written");
    static_assert(asked<split, trim, catenae::mix<double, 2, 1>>() == why::writes, "ahead of a format");
    static_assert(asked<split, apart, catenae::gain<double, 2>>() == why::format, "ahead of a layout");
    static_assert(asked<split, apart, catenae::up2<float, 2>>() == why::layout, "ahead of a ratio");
    static_assert(asked<split, fast, catenae::up2<float, 2>>() == why::ratio, "ahead of a burst");
    static_assert(asked<split, bell, fast>() == why::bursts, "ahead of a latency not exact");
    static_assert(asked<split, catenae::fir<float, 2, 32>, bell>() == why::latency, "ahead of half a frame");
    static_assert(asked<split, trim, catenae::fir<float, 2, 32>>() == why::fraction, "the last");
    static_assert(asked<split, trim, trim>() == why::none, "and none of the thirteen");

#ifdef CATENAE_CF_CONTROL
    using band = trim;
#else
    using band = catenae_fixtures::added<float, 1, 1>;
#endif
    static_assert(sizeof(catenae::multiband<split, trim, band>) != 0, "the type is formed");

} // namespace cf
