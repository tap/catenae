/// @file between_44k1_and_48k.h
/// @brief 44.1 kHz and 48 kHz, each way, as types: bridge at 160/147 and 147/160, and a chain
/// across the families through it (guide: Between 44.1 and 48 kHz).
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_EXAMPLES_BETWEEN_44K1_AND_48K_H
#define CATENAE_EXAMPLES_BETWEEN_44K1_AND_48K_H

#include <type_traits>

#include "catenae/bridge.h"
#include "catenae/bridge_chain.h"
#include "catenae/chain.h"
#include "catenae/profile.h"
#include "catenae/ratio.h"

namespace example {

    // ANCHOR: bridge
    // 44.1 kHz to 48 kHz and back. The ratio is the type: 160/147 or 147/160, and no other
    // ratio compiles. 147 frames at 44.1 kHz are 160 at 48 kHz, exactly.
    inline constexpr auto to_48k  = catenae::chain(catenae::bridge_to_48k<float, 2>{});  // economy
    inline constexpr auto to_44k1 = catenae::chain(catenae::bridge_to_44k1<float, 2>{}); // economy

    using to_48k_t  = std::remove_cv_t<decltype(to_48k)>;
    using to_44k1_t = std::remove_cv_t<decltype(to_44k1)>;

    static_assert(to_48k_t::rate_ratio == (catenae::ratio{160, 147}));
    static_assert(to_48k_t::exact_latency == (catenae::ratio{6079, 294})); // 20.68 frames at 48 kHz
    static_assert(to_44k1_t::exact_latency == (catenae::ratio{1705, 64})); // 26.64 frames at 44.1 kHz
    // ANCHOR_END: bridge

    // ANCHOR: across
    // A 44.1 kHz source into a 96 kHz path: bridge to 48 kHz, then up by 2. The chain designs
    // its rational stage for where it sits, and it is one type with one exact latency.
    inline constexpr auto across_to_96k =
        catenae::bridge_chain<float, 2, catenae::economy, catenae::ratio_t<160, 147>, catenae::ratio_t<2, 1>>{};
    using across_to_96k_t = std::remove_cv_t<decltype(across_to_96k)>;

    static_assert(across_to_96k_t::rate_ratio == (catenae::ratio{320, 147}));
    static_assert(across_to_96k_t::exact_latency == (catenae::ratio{8872, 147})); // 60.35 frames at 96 kHz
    // ANCHOR_END: across

} // namespace example

#endif // CATENAE_EXAMPLES_BETWEEN_44K1_AND_48K_H
