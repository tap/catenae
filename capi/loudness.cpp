/// @file loudness.cpp
/// @brief The C ABI's section for notebooks/loudness.ipynb: examples/loudness.h's programme
/// meters, and the K-weighting carried to any rate in double.
//
// Copyright 2026 Timothy Place

#include "loudness.h"

#include <type_traits>

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/loudness_design.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    /// Loudness and true peak, each a tap, the audio passing through.
    struct programme_meters {
        using type = example::programme_meters_t;

        static type shipped() noexcept {
            return example::programme_meters;
        }

        /// Momentary, short-term and integrated loudness, LUFS.
        static void loudness(const type& c, const catenae::state_of<type>& st, float* out) noexcept {
            const auto& r = c.stage<0>().result(type::stage_state<0>(st));
            out[0]        = example::loudness_t::lufs(r.momentary);
            out[1]        = example::loudness_t::lufs(r.short_term);
            out[2]        = example::loudness_t::lufs(r.integrated);
        }

        /// The larger channel's true peak over the last second, dBTP.
        static void true_peak(const type& c, const catenae::state_of<type>& st, float* out) noexcept {
            const auto& r = c.stage<1>().result(type::stage_state<1>(st));
            out[0]        = example::true_peak_t::dbtp(r[0] > r[1] ? r[0] : r[1]);
        }
    };

    /// The K-weighting's two sections in double, made at 48 kHz; from_spec(loudness_spec{rate}) carries it to a rate.
    struct k_weighting {
        static catenae::biquad_design<double, 2> at(double rate) noexcept {
            return *catenae::k_weighting_design<double>::from_spec(catenae::loudness_spec{rate});
        }

        using type = decltype(catenae::chain(catenae::biquad<double, 1, 2>{at(48000.0)}));

        static type shipped() noexcept {
            return catenae::chain(catenae::biquad<double, 1, 2>{at(48000.0)});
        }

        static catenae::expected<type, catenae::status> from_spec(double rate) noexcept {
            const auto designed = catenae::k_weighting_design<double>::from_spec(catenae::loudness_spec{rate});
            if (!designed) {
                return catenae::unexpected(designed.error());
            }
            return catenae::chain(catenae::biquad<double, 1, 2>{*designed});
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_LOUDNESS)
