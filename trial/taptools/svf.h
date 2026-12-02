/// @file svf.h
/// @brief The trial's state-variable filter: TapTools' `svf_filter` (its clean circuit) as a
/// catenae stage, with and without a signal-rate cutoff.
///
/// | Contract   |                                                                                |
/// |------------|--------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out; `Modulated`: `port<S, Ch + 1>` in, its last channel |
/// |            | the cutoff in Hz for that frame, in place of the design's                      |
/// | Ratio      | 1:1, input group 1; in place where it is not modulated                         |
/// | Configured | an `svf_design<S>` made by `make(params, rate)`: frequency, resonance, morph, |
/// |            | gain, mode, order, the ramp time; `set_design()` between calls                |
/// | State      | each parameter's ramp, the coefficients they give, two integrators a section  |
/// |            | and channel; at rest with the ramps at their targets (`reset`)                |
/// | Latency    | nominal 0, not exact: a recursion                                              |
/// | Tail       | 0 reported: the trial does not design one (see trial/README.md, T9)           |
/// | Formats    | double, where it is TapTools' output bit for bit; float, to a tolerance       |
/// | Left out   | the driven circuit, its drive and its oversampling                             |
/// | Method     | TapTools' `svf.h` at a2b2260: Simper's trapezoidal SVF, the Butterworth Q      |
/// |            | spread over 1, 2 or 4 sections, the output mixes and the EQ trio               |
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TRIAL_TAPTOOLS_SVF_H
#define CATENAE_TRIAL_TAPTOOLS_SVF_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/chain.h" // so that a | b composes what this header declares
#include "catenae/expected.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "trial/taptools/ramp.h"

namespace catenae_trial {

    /// The responses, in TapTools' order.
    enum class svf_mode : std::int32_t {
        lowpass = 0,
        highpass,
        bandpass,
        notch,
        peak,
        allpass,
        morph,
        bell,
        lowshelf,
        highshelf,
    };

    /// What a filter is designed from, in TapTools' units.
    struct svf_params {
        double   frequency_hz; ///< cutoff or centre, 1 to 20000
        double   resonance;    ///< 0 (Butterworth) to 1
        double   morph;        ///< 0 to 1 around lowpass, bandpass, highpass, notch (`svf_mode::morph`)
        double   gain_db;      ///< the bell's and the shelves' boost or cut, -24 to 24
        svf_mode mode;         ///< the response
        int      order;        ///< 2, 4 or 8
        double   smooth_ms;    ///< how long a parameter takes to reach a new value
    };

    /// TapTools' defaults: a low-pass of order 2 at 1 kHz, its ramps 20 ms.
    inline constexpr svf_params svf_defaults = {1000.0, 0.0, 0.0, 0.0, svf_mode::lowpass, 2, 20.0};

    inline constexpr std::size_t svf_max_sections = 4;

    /// @brief A filter's targets at one sample rate, in the stage's sample type: what `make()`
    /// gives, a mailbox carries and a stage runs.
    template <typename S>
    class svf_design {
      public:
        /// The design of `params` at `rate` Hz, each value held to TapTools' range; none for a
        /// rate or a value that is not finite, or a rate not above 0.
        static catenae::expected<svf_design, catenae::status> make(const svf_params& params, double rate) noexcept {
            const double values[] = {params.frequency_hz, params.resonance, params.morph,
                                     params.gain_db,      params.smooth_ms, rate};
            for (const double v : values) {
                if (!(v > -1.0e300 && v < 1.0e300)) {
                    return catenae::unexpected<catenae::status>(catenae::status::invalid_argument);
                }
            }
            if (!(rate > 0.0)) {
                return catenae::unexpected<catenae::status>(catenae::status::out_of_range);
            }
            svf_design d{};
            d.m_target[0] = static_cast<S>(held(params.frequency_hz, 1.0, 20000.0));
            d.m_target[1] = static_cast<S>(held(params.resonance, 0.0, 1.0));
            d.m_target[2] = static_cast<S>(held(params.morph, 0.0, 1.0));
            d.m_target[3] = static_cast<S>(held(params.gain_db, -24.0, 24.0));
            d.m_rate      = static_cast<S>(rate);
            d.m_mode      = held(static_cast<std::int32_t>(params.mode), std::int32_t{0}, std::int32_t{9});
            d.m_sections  = params.order >= 8 ? 4 : (params.order >= 4 ? 2 : 1);
            d.m_smooth    = frames_of(params.smooth_ms < 0.0 ? 0.0 : params.smooth_ms, rate);
            return d;
        }

        constexpr S            target(std::size_t parameter) const noexcept { return m_target[parameter]; }
        constexpr S            rate() const noexcept { return m_rate; }
        constexpr std::int32_t mode() const noexcept { return m_mode; }
        constexpr std::int32_t sections() const noexcept { return m_sections; }
        constexpr std::int32_t smooth_frames() const noexcept { return m_smooth; }

      private:
        constexpr svf_design() noexcept = default;

        std::array<S, 4> m_target{}; ///< frequency, resonance, morph, gain
        S                m_rate{};
        std::int32_t     m_mode{};
        std::int32_t     m_sections{};
        std::int32_t     m_smooth{};
    };

    /// @brief TapTools' clean state-variable filter over `Ch` channels; `Modulated` adds a
    /// channel to the input that carries the cutoff in Hz.
    template <typename S, std::size_t Ch, bool Modulated = false>
    class basic_svf {
        static constexpr std::size_t k_in = Ch + (Modulated ? 1 : 0);

      public:
        using input_port  = catenae::port<S, k_in>; ///< the audio, then the cutoff where modulated
        using output_port = catenae::port<S, Ch>;   ///< the audio
        using design_type = svf_design<S>;

        static constexpr catenae::ratio rate_ratio{1, 1};
        static constexpr std::size_t    input_group = 1;
        static constexpr catenae::ratio max_shortfall{0, 1};
        static constexpr catenae::ratio max_lead{0, 1};
        static constexpr std::size_t    output_quantum    = 1;
        static constexpr bool           is_in_place       = !Modulated;
        static constexpr bool           has_exact_latency = false;

        /// One section's coefficients (TapTools' section_coeffs).
        struct coefficients {
            S g, k, a1, a2, a3, m0, m1, m2;
        };
        /// The ramps, what they give, and each channel's integrators.
        struct state {
            std::array<ramp<S>, 4>                     parameter; ///< frequency, resonance, morph, gain
            std::array<coefficients, svf_max_sections> section;
            std::array<std::array<std::array<S, 2>, svf_max_sections>, Ch> integrator; ///< ic1, ic2
            S                                                              g_scale;
            S             cutoff; ///< the cutoff the solve is for; -1 when stale
            std::int32_t  active; ///< sections running
            std::int32_t  mode;   ///< the mode the shape is for
            std::int32_t  sections;
            std::uint32_t dirty; ///< the shape wants computing
        };
        using workspace = catenae::no_workspace;

        explicit constexpr basic_svf(const design_type& design) noexcept
            : m_design(design) {}

        constexpr const design_type& design() const noexcept { return m_design; }
        /// A new design, between calls: its parameters are ramped to from the next call.
        constexpr void set_design(const design_type& design) noexcept { m_design = design; }

        /// As TapTools' prepare(): the ramps at their targets, the integrators empty.
        void reset(state& st) const noexcept {
            st = state{};
            for (std::size_t i = 0; i < 4; ++i) {
                ramp_snap(st.parameter[i], m_design.target(i));
            }
            st.cutoff   = S(-1);
            st.g_scale  = S(1);
            st.active   = 1;
            st.mode     = m_design.mode();
            st.sections = m_design.sections();
            st.dirty    = 1;
        }

        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            // What a setter did since the last call: TapTools' set_param, set_mode and set_order.
            for (std::size_t i = 0; i < 4; ++i) {
                if (!same(m_design.target(i), st.parameter[i].target)) {
                    ramp_to(st.parameter[i], m_design.target(i), m_design.smooth_frames());
                    st.dirty = i != 0 ? 1u : st.dirty;
                }
            }
            if (m_design.mode() != st.mode || m_design.sections() != st.sections) {
                st.mode     = m_design.mode();
                st.sections = m_design.sections();
                st.dirty    = 1;
            }
            const std::size_t frames = in.size() / k_in;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                for (std::size_t i = 0; i < 4; ++i) {
                    if (ramp_tick(st.parameter[i]) && i != 0) {
                        st.dirty = 1;
                    }
                }
                if (st.dirty != 0) {
                    shape(st);
                }
                if constexpr (Modulated) {
                    solve(st, held(in[frame * k_in + Ch], S(1), S(20000)));
                }
                else {
                    solve(st, st.parameter[0].current);
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[frame * Ch + c] = core(st, c, in[frame * k_in + c]);
                }
            }
            return frames;
        }

        static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept { return n; }
        static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept { return k; }
        static constexpr std::size_t max_outputs_for(std::size_t n) noexcept { return n; }
        catenae::stage_latency       latency() const noexcept { return {0.0f, 0.0f}; }
        std::size_t                  tail_frames() const noexcept { return 0; }
        std::size_t                  practical_tail_frames() const noexcept { return 0; }
        float                        flush_residue() const noexcept { return 0.0f; }

      private:
        static constexpr S k_pi = S(3.14159265358979323846);

        /// The Butterworth Q of section `i` of `sections` (TapTools' butterworth_q).
        static constexpr S spread_q(std::int32_t sections, std::int32_t i) noexcept {
            constexpr S q2[1] = {S(0.70710678118654752)};
            constexpr S q4[2] = {S(0.54119610014619698), S(1.30656296487637653)};
            constexpr S q8[4] = {S(0.50979557910415918), S(0.60134488693504529), S(0.89997622313641570),
                                 S(2.56291544774150610)};
            return sections == 4 ? q8[i] : (sections == 2 ? q4[i] : q2[i]);
        }

        /// TapTools' update_shape(): everything the cutoff does not touch.
        void shape(state& st) const noexcept {
            const S            res  = st.parameter[1].current;
            const S            a    = std::pow(S(10), st.parameter[3].current / S(40));
            const auto         mode = static_cast<svf_mode>(st.mode);
            const bool         eq = mode == svf_mode::bell || mode == svf_mode::lowshelf || mode == svf_mode::highshelf;
            const std::int32_t wanted = eq ? 1 : st.sections;
            if (wanted > st.active) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    for (std::int32_t i = st.active; i < wanted; ++i) {
                        st.integrator[c][static_cast<std::size_t>(i)] = {S{0}, S{0}};
                    }
                }
            }
            st.active = wanted;
            st.g_scale =
                mode == svf_mode::lowshelf ? S(1) / std::sqrt(a) : (mode == svf_mode::highshelf ? std::sqrt(a) : S(1));
            for (std::int32_t i = 0; i < st.active; ++i) {
                coefficients& c = st.section[static_cast<std::size_t>(i)];
                S             k = S{0};
                if (eq) {
                    const S d = std::max(S(1) - held(res, S(0), S(1)), S(1e-4));
                    const S q = spread_q(1, 0) / d;
                    k         = mode == svf_mode::bell ? S(1) / (q * a) : S(1) / q;
                }
                else {
                    k = S(1) / spread_q(st.sections, i);
                    if (i == st.active - 1) {
                        k = std::max(k * (S(1) - res), S(0.01));
                    }
                }
                c.k = k;
                switch (mode) {
                case svf_mode::lowpass:
                    c.m0 = S(0), c.m1 = S(0), c.m2 = S(1);
                    break;
                case svf_mode::highpass:
                    c.m0 = S(1), c.m1 = -k, c.m2 = S(-1);
                    break;
                case svf_mode::bandpass:
                    c.m0 = S(0), c.m1 = S(1), c.m2 = S(0);
                    break;
                case svf_mode::notch:
                    c.m0 = S(1), c.m1 = -k, c.m2 = S(0);
                    break;
                case svf_mode::peak:
                    c.m0 = S(1), c.m1 = -k, c.m2 = S(-2);
                    break;
                case svf_mode::allpass:
                    c.m0 = S(1), c.m1 = S(-2) * k, c.m2 = S(0);
                    break;
                case svf_mode::bell:
                    c.m0 = S(1), c.m1 = k * (a * a - S(1)), c.m2 = S(0);
                    break;
                case svf_mode::lowshelf:
                    c.m0 = S(1), c.m1 = k * (a - S(1)), c.m2 = a * a - S(1);
                    break;
                case svf_mode::highshelf:
                    c.m0 = a * a, c.m1 = k * (S(1) - a) * a, c.m2 = S(1) - a * a;
                    break;
                case svf_mode::morph:
                    morph(c, st.parameter[2].current);
                    break;
                }
            }
            st.dirty  = 0;
            st.cutoff = S(-1);
        }

        /// TapTools' morph_mix(): the mix around lowpass, bandpass, highpass, notch, lowpass.
        static void morph(coefficients& c, S position) noexcept {
            const S k            = c.k;
            const S corner[5][3] = {
                {S(0), S(0), S(1)}, {S(0), S(1), S(0)}, {S(1), -k, S(-1)}, {S(1), -k, S(0)}, {S(0), S(0), S(1)},
            };
            const S   p = held(position, S(0), S(1)) * S(4);
            const int i = std::min(static_cast<int>(p), 3);
            const S   t = p - static_cast<S>(i);
            c.m0        = corner[i][0] + t * (corner[i + 1][0] - corner[i][0]);
            c.m1        = corner[i][1] + t * (corner[i + 1][1] - corner[i][1]);
            c.m2        = corner[i][2] + t * (corner[i + 1][2] - corner[i][2]);
        }

        /// TapTools' update_cutoff(): the prewarped tan and the three solve constants a section.
        void solve(state& st, S fc) const noexcept {
            if (same(fc, st.cutoff)) {
                return;
            }
            st.cutoff  = fc;
            const S fs = m_design.rate();
            const S f  = std::min(std::max(fc, S(1)), S(0.49) * fs);
            const S g  = std::tan(k_pi * f / fs) * st.g_scale;
            for (std::int32_t i = 0; i < st.active; ++i) {
                coefficients& c = st.section[static_cast<std::size_t>(i)];
                c.g             = g;
                c.a1            = S(1) / (S(1) + g * (g + c.k));
                c.a2            = g * c.a1;
                c.a3            = g * c.a2;
            }
        }

        /// TapTools' core<false>(): the cascade for one channel.
        static S core(state& st, std::size_t channel, S x) noexcept {
            S v0 = S(1) * x;
            for (std::int32_t i = 0; i < st.active; ++i) {
                const coefficients& q  = st.section[static_cast<std::size_t>(i)];
                std::array<S, 2>&   s  = st.integrator[channel][static_cast<std::size_t>(i)];
                const S             v3 = v0 - s[1];
                const S             v1 = q.a1 * s[0] + q.a2 * v3;
                const S             v2 = s[1] + q.g * v1;
                s[0]                   = flush_small(S(2) * v1 - s[0]);
                s[1]                   = flush_small(S(2) * v2 - s[1]);
                v0                     = q.m0 * v0 + q.m1 * v1 + q.m2 * v2;
            }
            return v0;
        }

        design_type m_design;
    };

    template <std::size_t Ch>
    using svf = basic_svf<float, Ch>;
    template <std::size_t Ch>
    using svf_f64 = basic_svf<double, Ch>;
    template <std::size_t Ch>
    using svf_modulated = basic_svf<float, Ch, true>;
    template <std::size_t Ch>
    using svf_modulated_f64 = basic_svf<double, Ch, true>;

} // namespace catenae_trial

namespace catenae {
    inline namespace CATENAE_ABI {
        template <typename S, std::size_t Ch, bool Modulated>
        struct is_stage<catenae_trial::basic_svf<S, Ch, Modulated>>
            : std::bool_constant<std::is_floating_point<S>::value> {};
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_TRIAL_TAPTOOLS_SVF_H
