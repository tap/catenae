/// @file audio_callback.cpp
/// @brief The C ABI's section for notebooks/audio_callback.ipynb: the Butterworth strip of
/// examples/audio_callback.cpp, as the guide's "The audio callback" runs it.
//
// Copyright 2026 Timothy Place

#include <type_traits>

#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/gain.h"
#include "catenae_c_definitions.h"
#include "lowpass_table.h"

namespace catenae_c_types {

    /// examples/audio_callback.cpp's strip: the order-4 Butterworth at 0.1 from its table in ROM,
    /// then a gain, stereo.
    inline constexpr auto lowpass_strip =
        catenae::chain(catenae::butterworth<float, 2, 4>{example::lowpass_at_0_1}) | catenae::gain<float, 2>{1.0f, 96};

    /// The strip; from_spec(cutoff) is the example's retune(), a design made at run time.
    struct lowpass {
        using type = std::remove_const_t<decltype(lowpass_strip)>; // a copy it retunes

        static type shipped() noexcept {
            return lowpass_strip;
        }

        static catenae::expected<type, catenae::status> from_spec(double cutoff) noexcept {
            const auto designed = catenae::butterworth_design<float, 4>::from_spec(catenae::butterworth_spec{cutoff});
            if (!designed) {
                return catenae::unexpected(designed.error());
            }
            type made = shipped();
            made.stage<0>().set_design(*designed);
            return made;
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_AUDIO_CALLBACK)
