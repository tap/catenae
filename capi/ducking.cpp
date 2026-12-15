/// @file ducking.cpp
/// @brief The C ABI's section for notebooks/ducking.ipynb: the chains of examples/ducking.h, the
/// voice's and the music's, the music's keyed by the voice and its duck made from numbers too; and
/// the voice's de-esser alone, with its high-pass and without.
//
// Copyright 2026 Timothy Place

#include "ducking.h"

#include <cstddef>

#include "catenae/chain.h"
#include "catenae/compressor.h"
#include "catenae/delay.h"
#include "catenae/dynamics_design.h"
#include "catenae/expected.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    /// The voice's chain: its rumble cut, de-essed and held under -1 dB, 48 frames late.
    struct voice {
        using type = example::voice_path_t;

        static type shipped() noexcept {
            return example::voice_path;
        }
    };

    /// The voice's de-esser alone: a compressor that detects its input through a high-pass at 5 kHz.
    struct deesser {
        using type = decltype(catenae::chain(example::voice_path.stage<example::voice_deesser_t>()));

        static type shipped() noexcept {
            return catenae::chain(example::voice_path.stage<example::voice_deesser_t>());
        }
    };

    /// The same compressor detecting its input as it is, with no high-pass: what a de-esser would be
    /// without its filter.
    struct deesser_unfiltered {
        using type = decltype(catenae::chain(catenae::compressor<float, 1>{example::deesser_design}));

        static type shipped() noexcept {
            return catenae::chain(catenae::compressor<float, 1>{example::deesser_design});
        }
    };

    /// The music's chain: delayed as the voice is, then ducked by the voice, its key, one value a frame.
    struct ducking {
        using type      = example::music_bus_t;
        using key_stage = example::ducker_t;

        static type shipped() noexcept {
            return example::music_bus;
        }

        /// The music's chain with a duck made from its spec's numbers.
        static catenae::expected<type, catenae::status> make(double threshold_db, double ratio, double knee_db,
                                                             double attack_frames, double release_frames,
                                                             double makeup_db) noexcept {
            const auto ducker = example::ducker_t::from_spec(
                catenae::compressor_spec{threshold_db, ratio, knee_db, attack_frames, release_frames, makeup_db});
            if (!ducker) {
                return catenae::unexpected(ducker.error());
            }
            return catenae::delay<float, 2, example::voice_lookahead>{} | *ducker;
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* key,
                                std::size_t key_values) noexcept {
            return c.process(st, ws, in, out, catenae::key<key_stage>(catenae::span<const float>(key, key_values)));
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_DUCKING)
