/// @file between_44k1_and_48k.cpp
/// @brief The C ABI's section for notebooks/between_44k1_and_48k.ipynb: bridge up to 48 kHz at
/// the four profiles, down to 44.1 kHz at economy, the way up in double, Q15 and Q31 at economy,
/// and the chain to 96 kHz of examples/between_44k1_and_48k.h.
//
// Copyright 2026 Timothy Place

#include "between_44k1_and_48k.h"

#include <type_traits>

#include "catenae/bridge.h"
#include "catenae/chain.h"
#include "catenae/profile.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace bridging {

        /// One bridge, mono, as a chain of one.
        template <typename Stage>
        struct one {
            using type = decltype(catenae::chain(Stage{}));

            static type shipped() noexcept {
                return catenae::chain(Stage{});
            }
        };

    } // namespace bridging

    /// 44.1 kHz to 48 kHz, mono, at each profile.
    struct to_48k_super_economy : bridging::one<catenae::bridge_to_48k<float, 1, catenae::super_economy>> {};

    struct to_48k_economy : bridging::one<catenae::bridge_to_48k<float, 1, catenae::economy>> {};

    struct to_48k_balanced : bridging::one<catenae::bridge_to_48k<float, 1, catenae::balanced>> {};

    struct to_48k_transparent : bridging::one<catenae::bridge_to_48k<float, 1, catenae::transparent>> {};

    /// 48 kHz to 44.1 kHz, mono, at economy.
    struct to_44k1_economy : bridging::one<catenae::bridge_to_44k1<float, 1, catenae::economy>> {};

    /// The way up at economy in double, Q15 and Q31.
    struct to_48k_f64 : bridging::one<catenae::bridge_to_48k<double, 1>> {};

    struct to_48k_q15 : bridging::one<catenae::bridge_to_48k<catenae::q15, 1>> {};

    struct to_48k_q31 : bridging::one<catenae::bridge_to_48k<catenae::q31, 1>> {};

    /// The example's chain across the families: 44.1 kHz to 96 kHz through bridge, stereo.
    struct across_to_96k {
        using type = example::across_to_96k_t;

        static type shipped() noexcept {
            return example::across_to_96k;
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_BETWEEN_44K1_AND_48K)
