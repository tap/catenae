/// @file cuts.h
/// @brief A channel's low cut and high cut, whose corner and slope a host chooses while it runs, made in
/// either of the library's two families of recursive filter behind the same few lines, and the response a
/// host's panel draws for them (guide: Low cuts and high cuts).
//
// Copyright 2026 Timothy Place
//
// A family is a structure that makes its stage, in_biquad or in_svf, and everything after the two takes
// either as its template argument. The rate is the host's, learnt at run time, so nothing here is a
// constant and no table is kept.

#ifndef CATENAE_EXAMPLES_CUTS_H
#define CATENAE_EXAMPLES_CUTS_H

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/frequency.h"
#include "catenae/made.h"
#include "catenae/named.h"
#include "catenae/ramped_biquad.h"
#include "catenae/response.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"

namespace example {

    // ANCHOR: ask
    /// A cut's slope, as a panel's menu lists them: each is the order of a Butterworth, 6 dB an octave.
    enum class slope : std::uint32_t { db_6 = 1, db_12, db_18, db_24, db_30, db_36, db_42, db_48 };

    /// What a host asks of a cut: its corner, where it is 3 dB down, and its slope past it.
    struct cut_setting {
        float hertz;
        slope db_per_octave;
    };

    /// The name of the cut that takes away what is below its corner, and its response in each family's words.
    struct low_cut {
        static constexpr auto as_biquad = catenae::butterworth_response::highpass;
        static constexpr auto as_svf    = catenae::svf_response::highpass;
    };

    /// The name of the cut that takes away what is above its corner.
    struct high_cut {
        static constexpr auto as_biquad = catenae::butterworth_response::lowpass;
        static constexpr auto as_svf    = catenae::svf_response::lowpass;
    };

    /// The frames a change of corner or of slope is spread over: 100 ms at 48 kHz.
    inline constexpr std::uint32_t cut_ramp_frames = 4800;
    // ANCHOR_END: ask

    // ANCHOR: biquad
    /// The cuts as `biquad` runs them: a Butterworth of any order to 8, its coefficients ramped.
    struct in_biquad {
        using stage_type = catenae::ramped_butterworth<float, 1, 8>;

        template <typename Cut>
        static catenae::expected<stage_type, catenae::status> make(cut_setting ask, float rate) noexcept {
            const auto spec = catenae::butterworth_spec{}
                                  .with_response(Cut::as_biquad)
                                  .with_cutoff(static_cast<double>(catenae::cycles_per_sample(ask.hertz, rate)))
                                  .with_order(static_cast<std::uint32_t>(ask.db_per_octave));
            return catenae::made<stage_type>(catenae::butterworth_design<float, 8>::from_spec(spec), cut_ramp_frames);
        }
    };
    // ANCHOR_END: biquad

    // ANCHOR: svf
    /// The cuts as `svf` runs them: the same Butterworths over four sections, their words ramped.
    struct in_svf {
        using stage_type = catenae::svf<float, 1, 4>;

        template <typename Cut>
        static catenae::expected<stage_type, catenae::status> make(cut_setting ask, float rate) noexcept {
            return stage_type::from_spec(catenae::svf_spec<float>{}
                                             .with_response(Cut::as_svf)
                                             .with_frequency(catenae::cycles_per_sample(ask.hertz, rate))
                                             .with_order(static_cast<std::uint32_t>(ask.db_per_octave))
                                             .with_ramp_frames(cut_ramp_frames));
        }
    };
    // ANCHOR_END: svf

    // ANCHOR: channel
    /// A channel's two cuts, in either family: a chain of two stages, each found by its name.
    template <typename Family>
    using channel_cuts = catenae::chain<catenae::named<low_cut, typename Family::stage_type>,
                                        catenae::named<high_cut, typename Family::stage_type>>;

    /// The channel as it starts, or what a designer refused. Outside the audio path.
    template <typename Family>
    catenae::expected<channel_cuts<Family>, catenae::status> make_cuts(cut_setting low, cut_setting high,
                                                                       float rate) noexcept {
        const auto low_stage  = Family::template make<low_cut>(low, rate);
        const auto high_stage = Family::template make<high_cut>(high, rate);
        if (!low_stage || !high_stage) {
            return catenae::unexpected(low_stage ? high_stage.error() : low_stage.error());
        }
        return catenae::name<low_cut>(*low_stage) | catenae::name<high_cut>(*high_stage);
    }

    /// What a host does when a knob or the menu moves, between two calls: the state runs on,
    /// and the stage ramps to the new corner and the new slope together. False where the designer refuses them,
    /// and the cut stays as it was. The designer runs on a control thread; a host with one posts the design
    /// through a mailbox for the audio thread to set.
    template <typename Family, typename Cut>
    bool set_cut(channel_cuts<Family>& cuts, cut_setting ask, float rate) noexcept {
        const auto stage = Family::template make<Cut>(ask, rate);
        if (stage) {
            catenae::apply_design<Cut>(cuts, stage->design());
        }
        return stage.has_value();
    }
    // ANCHOR_END: channel

    // ANCHOR: response
    /// What the panel draws: the two cuts together at `hertz`, in dB, read from the words their designs hold.
    template <typename Cuts>
    float response_db(const Cuts& cuts, float hertz, float rate) noexcept {
        const float f    = catenae::cycles_per_sample(hertz, rate);
        const auto  both = catenae::in_series(catenae::response_at(catenae::stage<low_cut>(cuts).design(), f),
                                              catenae::response_at(catenae::stage<high_cut>(cuts).design(), f));
        return 20.0f * std::log10(std::max(std::hypot(both.re, both.im), 1e-10f));
    }
    // ANCHOR_END: response

} // namespace example

#endif // CATENAE_EXAMPLES_CUTS_H
