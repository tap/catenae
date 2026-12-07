/// @file leveling.cpp
/// @brief The C ABI's section for notebooks/leveling.ipynb: the two strips of examples/leveling.h and
/// each leveler alone, each with the gain it applies, and a microphone's leveler made from numbers.
//
// Copyright 2026 Timothy Place

#include "leveling.h"

#include <utility>

#include "catenae/agc.h"
#include "catenae/agc_design.h"
#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace leveling {

        template <typename Stage>
        constexpr auto chained(const Stage& s) noexcept {
            return catenae::chain(s);
        }

        template <typename Stage>
        using chained_t = decltype(chained(std::declval<Stage>()));

    } // namespace leveling

    /// The microphone: the high-pass, the leveler and the limiter.
    struct microphone {
        using type = example::microphone_strip_t;

        static type shipped() noexcept {
            return example::microphone_strip;
        }

        /// The gain its leveler applies, as an amplitude.
        static void gain(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            out[0] = type::stage_state<example::microphone_agc_t>(st).applied;
        }
    };

    /// The microphone's leveler alone; make() takes a spec's eight numbers, so a gate, a limit or a
    /// time can be moved.
    struct microphone_leveler {
        using type = leveling::chained_t<example::microphone_agc_t>;

        static type shipped() noexcept {
            return leveling::chained(example::microphone_agc_t{example::microphone_design});
        }

        static catenae::expected<type, catenae::status> make(double target_db, double max_gain_db, double min_gain_db,
                                                             double gate_db, double integration_frames,
                                                             double gate_frames, double attack_frames,
                                                             double release_frames) noexcept {
            const auto made = example::microphone_agc_t::make(catenae::agc_spec{}
                                                                  .with_target_db(target_db)
                                                                  .with_max_gain_db(max_gain_db)
                                                                  .with_min_gain_db(min_gain_db)
                                                                  .with_gate_db(gate_db)
                                                                  .with_integration_frames(integration_frames)
                                                                  .with_gate_frames(gate_frames)
                                                                  .with_attack_frames(attack_frames)
                                                                  .with_release_frames(release_frames));
            if (!made) {
                return catenae::unexpected(made.error());
            }
            return leveling::chained(*made);
        }

        /// The gain it applies, as an amplitude.
        static void gain(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            out[0] = type::stage_state<0>(st).applied;
        }
    };

    /// The programme: the K-weighted leveler and the limiter.
    struct programme {
        using type = example::programme_strip_t;

        static type shipped() noexcept {
            return example::programme_strip;
        }

        /// The gain its leveler applies, as an amplitude.
        static void gain(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            out[0] = type::stage_state<example::programme_agc_t>(st).applied;
        }
    };

    /// The programme's leveler alone, K-weighted.
    struct programme_leveler {
        using type = leveling::chained_t<example::programme_agc_t>;

        static type shipped() noexcept {
            return leveling::chained(example::programme_strip.stage<example::programme_agc_t>());
        }

        /// The gain it applies, as an amplitude.
        static void gain(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            out[0] = type::stage_state<0>(st).applied;
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_LEVELING)
