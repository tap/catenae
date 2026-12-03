/// @file what_arithmetic_costs.cpp
/// @brief The C ABI's section for notebooks/what_arithmetic_costs.ipynb: the 63-tap low-pass of
/// examples/arithmetic_costs.cpp in every format, and its golden model.
// Copyright 2026 Timothy Place and the catenae contributors
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/convert.h"
#include "catenae/fir.h"
#include "catenae/fir_design.h"
#include "catenae/sample_format.h"
#include "catenae_c_definitions.h"
#include "fir_tables.h"

namespace catenae_c_types {

    namespace arithmetic {
        /// The example's specification: a low-pass at 0.1, 60 dB down.
        inline constexpr catenae::fir_lowpass k_lowpass{0.1, 60.0};

        /// A Q31 or Q4.27 design between convert stages, as the example's through().
        template <typename Q>
        constexpr auto through(const catenae::fir_design<Q, 63>& design) noexcept {
            return catenae::convert<float, Q, 1>{} | catenae::fir<Q, 1, 63>{design} | catenae::convert<Q, float, 1>{};
        }

        /// A design the library makes from the specification, which it meets.
        template <typename Q>
        catenae::fir_design<Q, 63> made() noexcept {
            return *catenae::fir_design<Q, 63>::make(k_lowpass);
        }
    } // namespace arithmetic

    /// The golden model: the design and every product and sum in double.
    struct fir_double {
        using type =
            std::remove_cv_t<decltype(catenae::chain(catenae::fir<double, 1, 63>{arithmetic::made<double>()}))>;
        static type shipped() noexcept {
            return catenae::chain(catenae::fir<double, 1, 63>{arithmetic::made<double>()});
        }
    };

    /// The float profile: the taps a table in ROM, every product and sum in float.
    struct fir_float {
        using type = std::remove_cv_t<decltype(catenae::chain(catenae::fir<float, 1, 63>{example::fir_lowpass}))>;
        static type shipped() noexcept { return catenae::chain(catenae::fir<float, 1, 63>{example::fir_lowpass}); }
    };

    /// Q15 between convert stages: its taps Q1.14 from a table in ROM, the sum exact and rounded once.
    struct fir_q15 {
        static constexpr auto make_path() noexcept {
            return catenae::convert<float, catenae::q15, 1>{}
                   | catenae::fir<catenae::q15, 1, 63>{example::fir_lowpass_q15}
                   | catenae::convert<catenae::q15, float, 1>{};
        }
        using type = std::remove_cv_t<decltype(catenae::convert<float, catenae::q15, 1>{}
                                               | catenae::fir<catenae::q15, 1, 63>{example::fir_lowpass_q15}
                                               | catenae::convert<catenae::q15, float, 1>{})>;
        static type shipped() noexcept { return make_path(); }
    };

    /// Q31, the same words and arithmetic as Q4.27 with the binary point elsewhere.
    struct fir_q31 {
        using type = std::remove_cv_t<decltype(arithmetic::through(arithmetic::made<catenae::q31>()))>;
        static type shipped() noexcept { return arithmetic::through(arithmetic::made<catenae::q31>()); }
    };

    /// Q4.27: from -16 to 16, with 24 dB less resolution than Q31.
    struct fir_q4_27 {
        using type = std::remove_cv_t<decltype(arithmetic::through(arithmetic::made<catenae::q4_27>()))>;
        static type shipped() noexcept { return arithmetic::through(arithmetic::made<catenae::q4_27>()); }
    };

} // namespace catenae_c_types

CATENAE_C_DEFINE_SECTION(CATENAE_C_WHAT_ARITHMETIC_COSTS)
