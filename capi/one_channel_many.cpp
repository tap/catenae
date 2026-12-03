/// @file one_channel_many.cpp
/// @brief The C ABI's section for notebooks/one_channel_many.ipynb: examples/planar.cpp's mono
/// strip over six channels, and the six-channel strip it is measured against.
// Copyright 2026 Timothy Place and the catenae contributors
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/planar_section.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace planar {
        inline constexpr auto mono_strip      = catenae::gain<float, 1>{0.5f, 96} | catenae::delay<float, 1, 32>{};
        inline constexpr auto six_from_mono   = catenae::chain(catenae::planar<6>(mono_strip));
        inline constexpr auto six_interleaved = catenae::gain<float, 6>{0.5f, 96} | catenae::delay<float, 6, 32>{};
    } // namespace planar

    /// One configuration, six states: the mono strip over each channel of a six-channel port.
    struct six_from_mono {
        using type = std::remove_cv_t<decltype(planar::six_from_mono)>;
        static type shipped() noexcept { return planar::six_from_mono; }
    };
    /// The same strip written for six channels, interleaved.
    struct six_interleaved {
        using type = std::remove_cv_t<decltype(planar::six_interleaved)>;
        static type shipped() noexcept { return planar::six_interleaved; }
    };

} // namespace catenae_c_types

CATENAE_C_DEFINE_SECTION(CATENAE_C_ONE_CHANNEL_MANY)
