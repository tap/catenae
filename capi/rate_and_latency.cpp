/// @file rate_and_latency.cpp
/// @brief The C ABI's section for notebooks/rate_and_latency.ipynb: the overdrive of
/// examples/overdrive.cpp, oversampled, bare and beside a dry path, and its half-bands.
// Copyright 2026 Timothy Place and the catenae contributors
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/map.h"
#include "catenae/mix.h"
#include "catenae/oversample.h"
#include "catenae/parallel.h"
#include "catenae/resample.h"
#include "catenae_c_definitions.h"
#include "overdrive.h"

namespace catenae_c_types {

    namespace rate {
        /// A stage that changes nothing, as the battery's AnImpulseIsSymmetricAboutTheLatency.
        struct pass {
            constexpr float operator()(float x) const noexcept { return x; }
        };

        inline constexpr example::soft_clip k_clip{4.0f};

        /// The example's bare chain: the soft clip between the four half-bands, no oversample.
        inline constexpr auto bare = catenae::up2<float, 2>{} | catenae::up2<float, 2, catenae::economy, 2>{}
                                     | catenae::map<float, 2, example::soft_clip>{k_clip}
                                     | catenae::down2<float, 2, catenae::economy, 2>{} | catenae::down2<float, 2>{};
        /// The same with the clip taken out: the half-bands alone.
        inline constexpr auto half_bands = catenae::up2<float, 2>{} | catenae::up2<float, 2, catenae::economy, 2>{}
                                           | catenae::down2<float, 2, catenae::economy, 2>{}
                                           | catenae::down2<float, 2>{};
        /// The example's wet and dry paths, aligned by parallel and mixed half and half.
        inline constexpr auto wet_and_dry =
            catenae::parallel<example::overdrive_t, catenae::gain<float, 2>>(example::overdrive,
                                                                             catenae::gain<float, 2>{1.0f, 0})
            | catenae::mix<float, 4, 2>{{0.5f, 0.0f, 0.5f, 0.0f, 0.0f, 0.5f, 0.0f, 0.5f}, 0};
    } // namespace rate

    /// The overdrive: the soft clip at four times the rate, its latency made whole.
    struct overdrive {
        using type = example::overdrive_t;
        static type shipped() noexcept { return example::overdrive; }
    };

    /// The same soft clip at the base rate.
    struct soft_clip {
        using type =
            std::remove_cv_t<decltype(catenae::chain(catenae::map<float, 2, example::soft_clip>{rate::k_clip}))>;
        static type shipped() noexcept {
            return catenae::chain(catenae::map<float, 2, example::soft_clip>{rate::k_clip});
        }
    };

    struct overdrive_bare {
        using type = std::remove_cv_t<decltype(rate::bare)>;
        static type shipped() noexcept { return rate::bare; }
    };

    struct half_bands {
        using type = std::remove_cv_t<decltype(rate::half_bands)>;
        static type shipped() noexcept { return rate::half_bands; }
    };

    /// oversample<4> around a stage that changes nothing.
    struct oversampled_pass {
        using type = catenae::oversample<4, catenae::map<float, 2, rate::pass>>;
        static type shipped() noexcept { return type{catenae::map<float, 2, rate::pass>{rate::pass{}}}; }
    };

    struct wet_and_dry {
        using type = std::remove_cv_t<decltype(rate::wet_and_dry)>;
        static type shipped() noexcept { return rate::wet_and_dry; }
    };

    /// The outer half-band up: a frame in, two out.
    struct up2_outer {
        using type = std::remove_cv_t<decltype(catenae::chain(catenae::up2<float, 1>{}))>;
        static type shipped() noexcept { return catenae::chain(catenae::up2<float, 1>{}); }
    };

    /// The inner half-band up, at twice the base rate.
    struct up2_inner {
        using type = std::remove_cv_t<decltype(catenae::chain(catenae::up2<float, 1, catenae::economy, 2>{}))>;
        static type shipped() noexcept { return catenae::chain(catenae::up2<float, 1, catenae::economy, 2>{}); }
    };

} // namespace catenae_c_types

CATENAE_C_DEFINE_SECTION(CATENAE_C_RATE_AND_LATENCY)
