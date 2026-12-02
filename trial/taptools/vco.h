/// @file vco.h
/// @brief The trial's oscillator: TapTools' `vco_osc` twice, as a catenae generator (nothing
/// arrives for it) and as a stage whose input port carries its FM and sync signals.
///
/// | Contract   |                                                                                |
/// |------------|--------------------------------------------------------------------------------|
/// | `vco`      | a generator: `port<S, 1>` out, TapTools' `process()` a frame                   |
/// | `vco_driven` | a stage: `port<S, 2>` in (FM in Hz, then sync), `port<S, 1>` out, 1:1, input |
/// |            | group 1; TapTools' `process(fm_hz, sync)` a frame                              |
/// | Configured | a `vco_design<S>` made by `make(params, rate, seed)`: the thirteen parameters |
/// |            | and the unit's tolerances; `set_design()` between calls                       |
/// | State      | the thirteen ramps, the phase, the triangle's integrator, the drift, jitter   |
/// |            | and vibrato, the sync's last sample; at rest as TapTools' prepare() (`reset`) |
/// | Formats    | double, where it is TapTools' output bit for bit; float, to a tolerance       |
/// | Left out   | the 16 presets and their morph (trial/README.md, T7); `process_at`             |
/// | Method     | TapTools' `vco.h` at a2b2260: one phase, polyBLEP edges, the triangle a leaky |
/// |            | integral of the square, a morph across four shapes                             |
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TRIAL_TAPTOOLS_VCO_H
#define CATENAE_TRIAL_TAPTOOLS_VCO_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/chain.h" // so that a | b composes what this header declares
#include "catenae/expected.h"
#include "catenae/generator_traits.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "trial/taptools/ramp.h"

namespace catenae_trial {

    /// The parameters, in TapTools' order.
    enum vco_parameter : std::size_t {
        vco_gain = 0,      ///< dB
        vco_frequency,     ///< Hz
        vco_shape,         ///< 0 sine, 1 triangle, 2 saw, 3 pulse, and between
        vco_pw,            ///< pulse width, 1 to 99 %
        vco_drift,         ///< cents
        vco_detune,        ///< cents
        vco_imperfect,     ///< 0 to 1
        vco_jitter,        ///< cents
        vco_track,         ///< cents an octave from A440
        vco_vibrato,       ///< cents
        vco_vibrato_rate,  ///< Hz
        vco_vibrato_delay, ///< ms
        vco_bend,          ///< semitones
        vco_parameters
    };

    /// What an oscillator is designed from: the thirteen values, and the ramp time.
    struct vco_params {
        std::array<double, vco_parameters> value;
        double                             smooth_ms;
    };

    /// TapTools' defaults: a saw at 220 Hz, its ramps 20 ms.
    inline constexpr vco_params vco_defaults = {{0.0, 220.0, 2.0, 50.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 5.0, 0.0, 0.0},
                                                20.0};

    /// @brief An oscillator's targets at one sample rate, with the tolerances its seed draws.
    template <typename S>
    class vco_design {
      public:
        /// The design of `params` at `rate` Hz for the unit `seed`, each value held to TapTools'
        /// range; none for a rate or a value that is not finite, or a rate not above 0.
        static catenae::expected<vco_design, catenae::status> make(const vco_params& params, double rate,
                                                                   std::uint32_t seed = 1) noexcept {
            constexpr double low[vco_parameters]  = {-1.0e300, 0.01,  0.0, 1.0,  0.0, -1200.0, 0.0,
                                                     0.0,      -10.0, 0.0, 0.05, 0.0, -24.0};
            constexpr double high[vco_parameters] = {1.0e300, 20000.0, 3.0,   99.0, 100.0,  1200.0, 1.0,
                                                     20.0,    10.0,    100.0, 20.0, 5000.0, 24.0};
            vco_design       d{};
            for (std::size_t i = 0; i < vco_parameters; ++i) {
                if (!(params.value[i] > -1.0e300 && params.value[i] < 1.0e300)) {
                    return catenae::unexpected<catenae::status>(catenae::status::invalid_argument);
                }
                d.m_target[i] = static_cast<S>(held(params.value[i], low[i], high[i]));
            }
            if (!(params.smooth_ms > -1.0e300 && params.smooth_ms < 1.0e300) || !(rate < 1.0e300)) {
                return catenae::unexpected<catenae::status>(catenae::status::invalid_argument);
            }
            if (!(rate > 0.0)) {
                return catenae::unexpected<catenae::status>(catenae::status::out_of_range);
            }
            d.m_rate   = static_cast<S>(rate);
            d.m_smooth = frames_of(params.smooth_ms < 0.0 ? 0.0 : params.smooth_ms, rate);
            d.m_seed   = seed == 0 ? 1u : seed;
            // TapTools' compute_tolerances(): a stream of its own from the seed.
            std::uint32_t r    = d.m_seed * 2654435761u + 12345u;
            const auto    next = [&r]() noexcept {
                r = r * 1664525u + 1013904223u;
                return (static_cast<double>(r) / 2147483648.0) - 1.0;
            };
            d.m_tolerance[0] = static_cast<S>(next() * 1.5);
            d.m_tolerance[1] = static_cast<S>(next() * 6.0);
            d.m_tolerance[2] = static_cast<S>(next() * 2.0);
            d.m_tolerance[3] = static_cast<S>(0.8 + 0.2 * next());
            return d;
        }

        constexpr S             target(std::size_t parameter) const noexcept { return m_target[parameter]; }
        constexpr S             rate() const noexcept { return m_rate; }
        constexpr std::int32_t  smooth_frames() const noexcept { return m_smooth; }
        constexpr std::uint32_t seed() const noexcept { return m_seed; }
        /// The unit's tolerances: pulse width, triangle skew, cents, the saw's curvature.
        constexpr S tolerance(std::size_t which) const noexcept { return m_tolerance[which]; }

      private:
        constexpr vco_design() noexcept = default;

        std::array<S, vco_parameters> m_target{};
        std::array<S, 4>              m_tolerance{};
        S                             m_rate{};
        std::int32_t                  m_smooth{};
        std::uint32_t                 m_seed{};
    };

    /// What one oscillator remembers (TapTools' state members, and its ramps).
    template <typename S>
    struct vco_state {
        std::array<ramp<S>, vco_parameters> parameter;
        S                                   phase;
        S                                   tri;
        S                                   sync_prev;
        S                                   pending;
        S                                   drift_sh;
        S                                   drift_lp;
        S                                   jit_sh;
        S                                   jit_lp;
        S                                   vib_phase;
        S                                   vib_env;
        S                                   round_lp;
        S                                   round_a;
        S                                   round_imp;
        std::uint32_t                       rng;
        std::int32_t                        drift_count;
        std::int32_t                        jit_count;
    };

    namespace vco_detail {

        template <typename S>
        inline constexpr S k_pi = S(3.14159265358979323846);

        template <typename S>
        S wrap01(S p) noexcept {
            return p - std::floor(p);
        }
        template <typename S>
        S poly_blep(S t, S dt) noexcept {
            if (t < dt) {
                t /= dt;
                return t + t - t * t - S(1);
            }
            if (t > S(1) - dt) {
                t = (t - S(1)) / dt;
                return t * t + t + t + S(1);
            }
            return S(0);
        }
        template <typename S>
        S bent(S p, S bend) noexcept {
            return p + bend * p * (S(1) - p);
        }
        template <typename S>
        S saw_at(S p, S dt, S bend) noexcept {
            return S(2) * bent(p, bend) - S(1) - poly_blep(p, dt);
        }
        template <typename S>
        S pulse_at(S p, S dt, S pw) noexcept {
            S y = (p < pw) ? S(1) : S(-1);
            y += poly_blep(p, dt);
            y -= poly_blep(wrap01(p - pw), dt);
            return y;
        }
        template <typename S>
        S tri_tick(vco_state<S>& st, S p, S adt, S tri_pw) noexcept {
            const S sq = pulse_at(p, adt, tri_pw);
            st.tri     = S(0.999) * st.tri + S(4) * adt * sq;
            return st.tri;
        }
        template <typename S>
        S waveform(vco_state<S>& st, S p, S adt, S shape, S pw, S bend, S tri_pw) noexcept {
            if (shape <= S(1)) {
                const S a = shape;
                const S s = std::sin(S(2) * k_pi<S> * bent(p, S(0.5) * bend));
                if (a <= S(0)) {
                    return s;
                }
                return (S(1) - a) * s + a * tri_tick(st, p, adt, tri_pw);
            }
            if (shape <= S(2)) {
                const S a = shape - S(1);
                const S t = tri_tick(st, p, adt, tri_pw);
                if (a <= S(0)) {
                    return t;
                }
                return (S(1) - a) * t + a * saw_at(p, adt, bend);
            }
            const S a = shape - S(2);
            const S s = saw_at(p, adt, bend);
            if (a <= S(0)) {
                return s;
            }
            return (S(1) - a) * s + a * pulse_at(p, adt, pw);
        }
        template <typename S>
        S waveform_peek(const vco_state<S>& st, S p, S shape, S pw, S bend) noexcept {
            if (shape <= S(1)) {
                const S a = shape;
                const S s = std::sin(S(2) * k_pi<S> * bent(p, S(0.5) * bend));
                return (S(1) - a) * s + a * st.tri;
            }
            if (shape <= S(2)) {
                const S a = shape - S(1);
                return (S(1) - a) * st.tri + a * (S(2) * bent(p, bend) - S(1));
            }
            const S a = shape - S(2);
            const S s = S(2) * bent(p, bend) - S(1);
            const S q = (p < pw) ? S(1) : S(-1);
            return (S(1) - a) * s + a * q;
        }
        template <typename S>
        S uniform(vco_state<S>& st) noexcept {
            st.rng = st.rng * 1664525u + 1013904223u;
            return static_cast<S>((static_cast<double>(st.rng) / 2147483648.0) - 1.0);
        }

        /// As TapTools' prepare(): clear(), then the ramps at their targets.
        template <typename S>
        void reset(const vco_design<S>& design, vco_state<S>& st) noexcept {
            st = vco_state<S>{};
            for (std::size_t i = 0; i < vco_parameters; ++i) {
                ramp_snap(st.parameter[i], design.target(i));
            }
            st.rng       = design.seed();
            st.round_a   = S(1);
            st.round_imp = S(-1);
        }

        /// What a setter did since the last call: TapTools' set_param, a new frequency re-arming
        /// the vibrato's onset.
        template <typename S>
        void follow(const vco_design<S>& design, vco_state<S>& st) noexcept {
            for (std::size_t i = 0; i < vco_parameters; ++i) {
                if (!same(design.target(i), st.parameter[i].target)) {
                    if (i == vco_frequency) {
                        st.vib_env = S(0);
                    }
                    ramp_to(st.parameter[i], design.target(i), design.smooth_frames());
                }
            }
        }

        /// TapTools' step(): one frame.
        template <typename S>
        S step(const vco_design<S>& design, vco_state<S>& st, S fm_hz, S sync) noexcept {
            const S sr = design.rate();
            // TapTools' process() reads the frequency before step() moves the ramps, so the pitch
            // runs one frame behind the other parameters: kept, for its output's sake.
            const S base_hz = st.parameter[vco_frequency].current;
            for (auto& r : st.parameter) {
                static_cast<void>(ramp_tick(r));
            }
            const auto at  = [&st](std::size_t i) noexcept { return st.parameter[i].current; };
            const S    imp = at(vco_imperfect);

            // tick_drift
            S drift = S(0);
            if (at(vco_drift) > S(0)) {
                if (--st.drift_count <= 0) {
                    st.drift_count = static_cast<std::int32_t>(sr / S(2));
                    st.drift_sh    = uniform(st);
                }
                const S a = S(1) - std::exp(S(-2) * k_pi<S> * S(0.5) / sr);
                st.drift_lp += a * (st.drift_sh - st.drift_lp);
                drift = at(vco_drift) * st.drift_lp;
            }
            // tick_jitter
            S jitter = S(0);
            if (at(vco_jitter) > S(0)) {
                if (--st.jit_count <= 0) {
                    st.jit_count = std::max(std::int32_t{1}, static_cast<std::int32_t>(sr / S(80)));
                    st.jit_sh    = uniform(st);
                }
                const S a = S(1) - std::exp(S(-2) * k_pi<S> * S(40) / sr);
                st.jit_lp += a * (st.jit_sh - st.jit_lp);
                jitter = at(vco_jitter) * st.jit_lp;
            }
            // tick_vibrato
            st.vib_phase     = wrap01(st.vib_phase + at(vco_vibrato_rate) / sr);
            const S delay_ms = at(vco_vibrato_delay);
            if (delay_ms <= S(0)) {
                st.vib_env = S(1);
            }
            else {
                const S a = S(1) - std::exp(S(-1) / (delay_ms * S(0.001) * sr));
                st.vib_env += a * (S(1) - st.vib_env);
            }
            const S vibrato =
                at(vco_vibrato) <= S(0) ? S(0) : at(vco_vibrato) * st.vib_env * std::sin(S(2) * k_pi<S> * st.vib_phase);

            S cents = at(vco_detune) + drift + jitter + vibrato + at(vco_bend) * S(100) + imp * design.tolerance(2);
            const S track = at(vco_track);
            if (!same(track, S(0)) && base_hz > S(0)) {
                cents += track * std::log2(base_hz / S(440));
            }
            const S f_eff = base_hz * std::exp2(cents / S(1200)) + fm_hz;
            S       dt    = f_eff / sr;
            dt            = held(dt, S(-0.49), S(0.49));
            const S adt   = std::max(std::abs(dt), S(1.0e-8));

            const S shape  = at(vco_shape);
            const S bend   = S(0.35) * imp * design.tolerance(3);
            const S tri_pw = held(S(0.5) + imp * design.tolerance(1) * S(0.01), S(0.05), S(0.95));
            const S pw     = held(at(vco_pw) * S(0.01) + imp * design.tolerance(0) * S(0.01), S(0.01), S(0.99));

            S correction = st.pending;
            st.pending   = S(0);
            if (st.sync_prev <= S(0) && sync > S(0)) {
                const S frac  = st.sync_prev / (st.sync_prev - sync);
                const S p_old = wrap01(st.phase + dt * frac);
                const S p_new = (S(1) - frac) * dt;
                const S d =
                    waveform_peek(st, p_old, shape, pw, bend) - waveform_peek(st, wrap01(p_new), shape, pw, bend);
                const S x = S(1) - frac;
                correction += d * S(0.5) * x * x;
                st.phase = wrap01(p_new);
            }
            else {
                st.phase = wrap01(st.phase + dt);
            }
            st.sync_prev = sync;

            S y = waveform(st, st.phase, adt, shape, pw, bend, tri_pw) + correction;
            if (imp > S(0)) {
                if (!same(imp, st.round_imp)) {
                    const S fc   = std::min(S(22000) - S(14000) * imp, S(0.45) * sr);
                    st.round_a   = S(1) - std::exp(S(-2) * k_pi<S> * fc / sr);
                    st.round_imp = imp;
                }
                st.round_lp += st.round_a * (y - st.round_lp);
                y = st.round_lp;
            }
            else {
                st.round_lp = y;
            }
            const S g = std::pow(S(10), at(vco_gain) * S(0.05));
            return y * g;
        }

    } // namespace vco_detail

    /// @brief TapTools' oscillator free-running: a generator.
    template <typename S>
    class basic_vco {
      public:
        using output_port = catenae::port<S, 1>;
        using design_type = vco_design<S>;
        using state       = vco_state<S>;

        explicit constexpr basic_vco(const design_type& design) noexcept
            : m_design(design) {}

        constexpr const design_type& design() const noexcept { return m_design; }
        constexpr void               set_design(const design_type& design) noexcept { m_design = design; }

        void reset(state& st) const noexcept { vco_detail::reset(m_design, st); }
        void generate(state& st, catenae::span<S> out) const noexcept {
            vco_detail::follow(m_design, st);
            for (S& v : out) {
                v = vco_detail::step(m_design, st, S(0), S(0));
            }
        }

      private:
        design_type m_design;
    };

    /// @brief TapTools' oscillator with its FM and sync inlets: a stage, two channels in, one out.
    template <typename S>
    class basic_vco_driven {
      public:
        using input_port  = catenae::port<S, 2>; ///< FM in Hz, then sync
        using output_port = catenae::port<S, 1>;
        using design_type = vco_design<S>;
        using state       = vco_state<S>;
        using workspace   = catenae::no_workspace;

        static constexpr catenae::ratio rate_ratio{1, 1};
        static constexpr std::size_t    input_group = 1;
        static constexpr catenae::ratio max_shortfall{0, 1};
        static constexpr catenae::ratio max_lead{0, 1};
        static constexpr std::size_t    output_quantum    = 1;
        static constexpr bool           is_in_place       = false;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{0, 1};

        explicit constexpr basic_vco_driven(const design_type& design) noexcept
            : m_design(design) {}

        constexpr const design_type& design() const noexcept { return m_design; }
        constexpr void               set_design(const design_type& design) noexcept { m_design = design; }

        void        reset(state& st) const noexcept { vco_detail::reset(m_design, st); }
        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            vco_detail::follow(m_design, st);
            const std::size_t frames = in.size() / 2;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                out[frame] = vco_detail::step(m_design, st, in[2 * frame], in[2 * frame + 1]);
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
        design_type m_design;
    };

    using vco            = basic_vco<float>;
    using vco_f64        = basic_vco<double>;
    using vco_driven     = basic_vco_driven<float>;
    using vco_driven_f64 = basic_vco_driven<double>;

} // namespace catenae_trial

namespace catenae {
    inline namespace CATENAE_ABI {
        template <typename S>
        struct is_generator<catenae_trial::basic_vco<S>> : std::bool_constant<std::is_floating_point<S>::value> {};
        template <typename S>
        struct is_stage<catenae_trial::basic_vco_driven<S>> : std::bool_constant<std::is_floating_point<S>::value> {};
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_TRIAL_TAPTOOLS_VCO_H
