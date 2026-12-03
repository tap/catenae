/// @file meters.cpp
/// @brief The C ABI's section for notebooks/meters.ipynb: examples/meters.h's bus meters, and the
/// EBU programme meter in float and q31, read every frame.
//
// Copyright 2026 Timothy Place

#include "meters.h"

#include <type_traits>

#include "catenae/chain.h"
#include "catenae/ppm_meter.h"
#include "catenae/tap.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    /// The bus meters: peak, RMS, PPM and correlation, each a tap, the audio passing through.
    struct bus_meters {
        using type = example::bus_meters_t;

        static type shipped() noexcept {
            return example::bus_meters;
        }

        /// The left channel's peak, RMS and PPM in dBFS, and the correlation at lag 0.
        static void left(const type& c, const catenae::state_of<type>& st, float* out) noexcept {
            out[0] = example::peak_t::dbfs(c.stage<0>().result(type::stage_state<0>(st))[0]);
            out[1] = example::rms_t::dbfs(c.stage<1>().result(type::stage_state<1>(st))[0]);
            out[2] = example::ppm_t::dbfs(c.stage<2>().result(type::stage_state<2>(st))[0]);
            out[3] = example::correlation_t::normalized(c.stage<3>().result(type::stage_state<3>(st)), 0);
        }
    };

    namespace meters {

        /// The EBU PPM with a hop of one frame, so that a reading after each frame is its level.
        template <typename S>
        using every_frame = catenae::ppm_meter<S, 2, 1>;
        inline constexpr auto ppm =
            catenae::chain(catenae::tap<2, every_frame<float>>{every_frame<float>{example::ebu_ppm_48k}});
        inline constexpr auto ppm_q31 = catenae::chain(
            catenae::tap<2, every_frame<catenae::q31>>{every_frame<catenae::q31>{example::ebu_ppm_48k_q31}});

    } // namespace meters

    struct ppm_meter {
        using type = decltype(meters::ppm);

        static type shipped() noexcept {
            return meters::ppm;
        }

        /// Each channel's reading, dBFS.
        static void level(const type& c, const catenae::state_of<type>& st, float* out) noexcept {
            const auto& r = c.stage<0>().result(type::stage_state<0>(st));
            out[0]        = meters::every_frame<float>::dbfs(r[0]);
            out[1]        = meters::every_frame<float>::dbfs(r[1]);
        }
    };

    struct ppm_meter_q31 {
        using type = decltype(meters::ppm_q31);

        static type shipped() noexcept {
            return meters::ppm_q31;
        }

        static void level(const type& c, const catenae::state_of<type>& st, float* out) noexcept {
            const auto& r = c.stage<0>().result(type::stage_state<0>(st));
            out[0]        = meters::every_frame<catenae::q31>::dbfs(r[0]);
            out[1]        = meters::every_frame<catenae::q31>::dbfs(r[1]);
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_METERS)
