/// @file rate_within_a_family.cpp
/// @brief The C ABI's section for notebooks/rate_within_a_family.ipynb: rational's half-band up
/// and the recursive half-band up at the four profiles, their double and fixed-point profiles at
/// economy, the 2/3 stage, the chain by 4, the guard band filter, the recursive stage by 3 the
/// same way, and the monitor and codec paths of examples/rate_within_a_family.h.
//
// Copyright 2026 Timothy Place

#include "rate_within_a_family.h"

#include <type_traits>

#include "catenae/chain.h"
#include "catenae/guard_band.h"
#include "catenae/iir_halfband.h"
#include "catenae/iir_thirdband.h"
#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "catenae/resample.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace family {

        /// A single stage as a chain of one, shipped as the library ships its configuration.
        template <typename Stage>
        struct one {
            using type = decltype(catenae::chain(Stage{}));

            static type shipped() noexcept {
                return catenae::chain(Stage{});
            }
        };

        template <typename Profile>
        using iir_up2_at = catenae::iir_up2<float, 1, Profile>;

        template <typename Profile>
        using iir_up3_at = catenae::iir_up3<float, 1, Profile>;

    } // namespace family

    /// rational's half-band up by 2, mono, at each profile.
    struct up2_super_economy : family::one<catenae::up2<float, 1, catenae::super_economy>> {};

    struct up2_economy : family::one<catenae::up2<float, 1, catenae::economy>> {};

    struct up2_balanced : family::one<catenae::up2<float, 1, catenae::balanced>> {};

    struct up2_transparent : family::one<catenae::up2<float, 1, catenae::transparent>> {};

    /// The same at economy in double, Q15 and Q31.
    struct up2_f64 : family::one<catenae::up2<double, 1>> {};

    struct up2_q15 : family::one<catenae::up2<catenae::q15, 1>> {};

    struct up2_q31 : family::one<catenae::up2<catenae::q31, 1>> {};

    /// 2/3 in one stage, mono, at economy.
    struct two_thirds : family::one<catenae::rational<float, 1, catenae::ratio_t<2, 3>>> {};

    /// Up by 4 by intent: up2, then up2 designed at twice the rate.
    struct up_by4 {
        using type = catenae::up_by4<float, 1>;

        static type shipped() noexcept {
            return type{};
        }
    };

    /// The recursive half-band up by 2, nonlinear in phase, mono, at each profile.
    struct iir_up2_super_economy : family::one<family::iir_up2_at<catenae::super_economy>> {};

    struct iir_up2_economy : family::one<family::iir_up2_at<catenae::economy>> {};

    struct iir_up2_balanced : family::one<family::iir_up2_at<catenae::balanced>> {};

    struct iir_up2_transparent : family::one<family::iir_up2_at<catenae::transparent>> {};

    /// Near-linear in phase, at economy.
    struct iir_near_up2
    : family::one<catenae::iir_up2<float, 1, catenae::economy, 1, catenae::iir_phase::near_linear>> {};

    /// The nonlinear one at economy in double, Q15 and Q31.
    struct iir_up2_f64 : family::one<catenae::iir_up2<double, 1>> {};

    struct iir_up2_q15 : family::one<catenae::iir_up2<catenae::q15, 1>> {};

    struct iir_up2_q31 : family::one<catenae::iir_up2<catenae::q31, 1>> {};

    /// The guard band filter behind the nonlinear half-band, at economy: the Chebyshev II.
    struct guard_band : family::one<catenae::guard_band<float, 1, catenae::half_band_kind::nonlinear>> {};

    /// The example's monitor path: the recursive half-band down and its guard band filter.
    struct monitor {
        using type = example::monitor_t;

        static type shipped() noexcept {
            return example::monitor;
        }
    };

    /// The FIR half-band down it stands in for.
    struct fir_monitor {
        using type = example::fir_monitor_t;

        static type shipped() noexcept {
            return example::fir_monitor;
        }
    };

    /// The recursive stage up by 3, nonlinear in phase, mono, at each profile.
    struct iir_up3_super_economy : family::one<family::iir_up3_at<catenae::super_economy>> {};

    struct iir_up3_economy : family::one<family::iir_up3_at<catenae::economy>> {};

    struct iir_up3_balanced : family::one<family::iir_up3_at<catenae::balanced>> {};

    struct iir_up3_transparent : family::one<family::iir_up3_at<catenae::transparent>> {};

    /// Near-linear in phase, at economy.
    struct iir_near_up3
    : family::one<catenae::iir_up3<float, 1, catenae::economy, 1, catenae::iir_phase::near_linear>> {};

    /// The nonlinear one at economy in double, Q15 and Q31.
    struct iir_up3_f64 : family::one<catenae::iir_up3<double, 1>> {};

    struct iir_up3_q15 : family::one<catenae::iir_up3<catenae::q15, 1>> {};

    struct iir_up3_q31 : family::one<catenae::iir_up3<catenae::q31, 1>> {};

    /// The example's codec paths: the recursive stage down by 3, and the cascade down by 6, each
    /// with its guard band filter.
    struct to_16k {
        using type = example::to_16k_t;

        static type shipped() noexcept {
            return example::to_16k;
        }
    };

    struct to_8k {
        using type = example::to_8k_t;

        static type shipped() noexcept {
            return example::to_8k;
        }
    };

    /// The FIR down by 3 the first stands in for.
    struct fir_to_16k {
        using type = example::fir_to_16k_t;

        static type shipped() noexcept {
            return example::fir_to_16k;
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_RATE_WITHIN_A_FAMILY)
