/// @file delay_line.h
/// @brief The trial's delay: TapTools' `delay::line` as a catenae stage, its longest delay a
/// template argument, with and without a signal-rate delay time.
///
/// | Contract   |                                                                                |
/// |------------|--------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out; `Modulated`: `port<S, Ch + 1>` in, its last channel |
/// |            | the delay in ms for that frame, in place of the design's                       |
/// | Ratio      | 1:1, input group 1; in place where it is not modulated                         |
/// | Configured | a `delay_design<S>` made by `make(params, rate)`: time, feedback, mix, the    |
/// |            | interpolation, the ramp time; `set_design()` between calls                    |
/// | State      | per channel `MaxFrames` + 4 samples, a write index and the loop's DC blocker; |
/// |            | the three ramps; at rest empty, the ramps at their targets (`reset`)          |
/// | Longest    | `MaxFrames`, a template argument: what TapTools buys at `prepare(sr, max_ms)` |
/// |            | is the type's here (trial/README.md, T5)                                       |
/// | Latency    | nominal 0: the dry path is not delayed, and the echo is the effect            |
/// | Tail       | the frames an echo takes to fall 120 dB, from the design's time and feedback  |
/// | Formats    | double, where it is TapTools' output bit for bit; float, to a tolerance       |
/// | Left out   | `multitap`                                                                     |
/// | Method     | TapTools' `delay.h` at a2b2260: a 4-point, 3rd-order Hermite read (Laakso,    |
/// |            | Valimaki, Karjalainen and Laine, "Splitting the Unit Delay", IEEE SP Mag.     |
/// |            | 13(1), 1996), or a truncated one; a DC blocker in the loop; equal-power mix   |
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TRIAL_TAPTOOLS_DELAY_LINE_H
#define CATENAE_TRIAL_TAPTOOLS_DELAY_LINE_H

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

    /// How a delay between samples is read.
    enum class delay_interp : std::int32_t {
        truncated = 0, ///< the whole sample below, as the 1999 object
        hermite   = 1, ///< 4-point, 3rd-order Hermite
    };

    /// What a delay is designed from, in TapTools' units.
    struct delay_params {
        double       time_ms;   ///< the delay, 0 up
        double       feedback;  ///< 0 to 0.99
        double       mix;       ///< 0 (dry) to 100 (wet), equal power between
        delay_interp interp;    ///< how a fractional delay is read
        double       smooth_ms; ///< how long a parameter takes to reach a new value
    };

    /// TapTools' defaults: no delay asked for, no feedback, dry, Hermite, 20 ms ramps.
    inline constexpr delay_params delay_defaults = {0.0, 0.0, 0.0, delay_interp::hermite, 20.0};

    /// @brief A delay's targets at one sample rate, in the stage's sample type.
    template <typename S>
    class delay_design {
      public:
        /// The design of `params` at `rate` Hz, each value held to TapTools' range; none for a
        /// rate or a value that is not finite, or a rate not above 0.
        static catenae::expected<delay_design, catenae::status> make(const delay_params& params, double rate) noexcept {
            const double values[] = {params.time_ms, params.feedback, params.mix, params.smooth_ms, rate};
            for (const double v : values) {
                if (!(v > -1.0e300 && v < 1.0e300)) {
                    return catenae::unexpected<catenae::status>(catenae::status::invalid_argument);
                }
            }
            if (!(rate > 0.0)) {
                return catenae::unexpected<catenae::status>(catenae::status::out_of_range);
            }
            delay_design d{};
            d.m_target[0] = static_cast<S>(params.time_ms < 0.0 ? 0.0 : params.time_ms);
            d.m_target[1] = static_cast<S>(held(params.feedback, 0.0, 0.99));
            d.m_target[2] = static_cast<S>(held(params.mix, 0.0, 100.0));
            d.m_rate      = static_cast<S>(rate);
            d.m_hermite   = params.interp == delay_interp::truncated ? 0 : 1;
            d.m_smooth    = frames_of(params.smooth_ms < 0.0 ? 0.0 : params.smooth_ms, rate);
            return d;
        }

        constexpr S            target(std::size_t parameter) const noexcept { return m_target[parameter]; }
        constexpr S            rate() const noexcept { return m_rate; }
        constexpr bool         hermite() const noexcept { return m_hermite != 0; }
        constexpr std::int32_t smooth_frames() const noexcept { return m_smooth; }

      private:
        constexpr delay_design() noexcept = default;

        std::array<S, 3> m_target{}; ///< time in ms, feedback, mix
        S                m_rate{};
        std::int32_t     m_hermite{};
        std::int32_t     m_smooth{};
    };

    /// @brief TapTools' delay line over `Ch` channels, at most `MaxFrames` frames long;
    /// `Modulated` adds a channel to the input that carries the delay in ms.
    template <typename S, std::size_t Ch, std::size_t MaxFrames, bool Modulated = false>
    class basic_delay_line {
        static_assert(MaxFrames >= 8, "a delay line holds at least 8 frames, as TapTools' does");
        static constexpr std::size_t k_in   = Ch + (Modulated ? 1 : 0);
        static constexpr std::size_t k_size = MaxFrames + 4;

      public:
        using input_port  = catenae::port<S, k_in>; ///< the audio, then the time where modulated
        using output_port = catenae::port<S, Ch>;   ///< the audio
        using design_type = delay_design<S>;

        static constexpr catenae::ratio rate_ratio{1, 1};
        static constexpr std::size_t    input_group = 1;
        static constexpr catenae::ratio max_shortfall{0, 1};
        static constexpr catenae::ratio max_lead{0, 1};
        static constexpr std::size_t    output_quantum    = 1;
        static constexpr bool           is_in_place       = !Modulated;
        static constexpr bool           has_exact_latency = false;

        /// One channel's line.
        struct line {
            std::array<S, k_size> buffer;
            std::uint32_t         write; ///< where the next sample goes
            S                     dc_x1; ///< the loop's DC blocker
            S                     dc_y1;
        };
        /// The ramps (time, feedback, mix) and every channel's line.
        struct state {
            std::array<ramp<S>, 3> parameter;
            std::array<line, Ch>   channel;
        };
        using workspace = catenae::no_workspace;

        explicit constexpr basic_delay_line(const design_type& design) noexcept
            : m_design(design) {}

        constexpr const design_type& design() const noexcept { return m_design; }
        /// A new design, between calls: its parameters are ramped to from the next call.
        constexpr void set_design(const design_type& design) noexcept { m_design = design; }

        /// As TapTools' prepare(): the ramps at their targets, the lines empty. In place: the
        /// state is too large to build a second one beside it.
        void reset(state& st) const noexcept {
            for (std::size_t i = 0; i < 3; ++i) {
                ramp_snap(st.parameter[i], m_design.target(i));
            }
            for (line& l : st.channel) {
                for (S& v : l.buffer) {
                    v = S{0};
                }
                l.write = 0;
                l.dc_x1 = S{0};
                l.dc_y1 = S{0};
            }
        }

        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            for (std::size_t i = 0; i < 3; ++i) {
                if (!same(m_design.target(i), st.parameter[i].target)) {
                    ramp_to(st.parameter[i], m_design.target(i), m_design.smooth_frames());
                }
            }
            const std::size_t frames = in.size() / k_in;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                if constexpr (Modulated) {
                    // TapTools' process(in, time_ms): the time ramp snaps to the signal.
                    const S time = in[frame * k_in + Ch];
                    ramp_snap(st.parameter[0], time < S{0} ? S{0} : time);
                }
                else {
                    static_cast<void>(ramp_tick(st.parameter[0]));
                }
                static_cast<void>(ramp_tick(st.parameter[1]));
                static_cast<void>(ramp_tick(st.parameter[2]));
                const S time_ms  = st.parameter[0].current;
                const S feedback = st.parameter[1].current;
                const S mix      = st.parameter[2].current;
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[frame * Ch + c] = tick(st.channel[c], in[frame * k_in + c], time_ms, feedback, mix);
                }
            }
            return frames;
        }

        static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept { return n; }
        static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept { return k; }
        static constexpr std::size_t max_outputs_for(std::size_t n) noexcept { return n; }
        catenae::stage_latency       latency() const noexcept { return {0.0f, 0.0f}; }
        /// The frames an echo at the design's time and feedback takes to fall 120 dB.
        std::size_t tail_frames() const noexcept {
            const double delay = std::fmin(
                std::fmax(static_cast<double>(m_design.target(0)) * 0.001 * static_cast<double>(m_design.rate()), 1.0),
                static_cast<double>(MaxFrames));
            const auto   fb      = static_cast<double>(m_design.target(1));
            const double repeats = fb > 0.0 ? std::ceil(std::log(1.0e-6) / std::log(fb)) : 0.0;
            return static_cast<std::size_t>(std::ceil(delay * (repeats + 1.0))) + 4;
        }
        std::size_t practical_tail_frames() const noexcept { return tail_frames(); }
        float       flush_residue() const noexcept { return 1.0e-6f; }

      private:
        static constexpr S k_pi      = S(3.14159265358979323846);
        static constexpr S k_dc_r    = S(0.999);
        static constexpr S k_dc_norm = (S(1.0) + S(0.999)) * S(0.5);

        static std::size_t wrap(long i) noexcept {
            constexpr long n = static_cast<long>(k_size);
            return static_cast<std::size_t>(((i % n) + n) % n);
        }

        /// TapTools' delay_buffer::read_hermite().
        static S read_hermite(const line& l, S d) noexcept {
            const S    pos  = static_cast<S>(l.write) - d;
            const S    fpos = std::floor(pos);
            const S    frac = pos - fpos;
            const long base = static_cast<long>(fpos);
            const S    xm1  = l.buffer[wrap(base - 1)];
            const S    x0   = l.buffer[wrap(base)];
            const S    x1   = l.buffer[wrap(base + 1)];
            const S    x2   = l.buffer[wrap(base + 2)];
            const S    c    = (x1 - xm1) * S(0.5);
            const S    v    = x0 - x1;
            const S    w    = c + v;
            const S    a    = w + v + (x2 - x0) * S(0.5);
            const S    b    = w + a;
            return (((a * frac - b) * frac + c) * frac + x0);
        }

        /// TapTools' line::tick().
        S tick(line& l, S in, S time_ms, S feedback, S mix) const noexcept {
            constexpr S most      = static_cast<S>(MaxFrames);
            const S     d_samples = time_ms * S(0.001) * m_design.rate();
            S           delayed   = S{0};
            if (m_design.hermite()) {
                delayed = read_hermite(l, held(d_samples, S(2.5), most));
            }
            else {
                const long d = held(static_cast<long>(d_samples), 1L, static_cast<long>(MaxFrames));
                delayed      = l.buffer[wrap(static_cast<long>(l.write) - d)];
            }
            const S dc_out    = k_dc_norm * (delayed - l.dc_x1) + k_dc_r * l.dc_y1;
            l.dc_x1           = delayed;
            l.dc_y1           = flush_small(dc_out);
            l.buffer[l.write] = flush_small(in + feedback * dc_out);
            if (++l.write >= k_size) {
                l.write = 0;
            }
            if (mix <= S(0)) {
                return in;
            }
            if (mix >= S(100)) {
                return delayed;
            }
            const S theta = mix * S(0.01) * (k_pi * S(0.5));
            return std::cos(theta) * in + std::sin(theta) * delayed;
        }

        design_type m_design;
    };

    template <std::size_t Ch, std::size_t MaxFrames>
    using delay_line = basic_delay_line<float, Ch, MaxFrames>;
    template <std::size_t Ch, std::size_t MaxFrames>
    using delay_line_f64 = basic_delay_line<double, Ch, MaxFrames>;
    template <std::size_t Ch, std::size_t MaxFrames>
    using delay_line_modulated_f64 = basic_delay_line<double, Ch, MaxFrames, true>;

} // namespace catenae_trial

namespace catenae {
    inline namespace CATENAE_ABI {
        template <typename S, std::size_t Ch, std::size_t MaxFrames, bool Modulated>
        struct is_stage<catenae_trial::basic_delay_line<S, Ch, MaxFrames, Modulated>>
            : std::bool_constant<std::is_floating_point<S>::value> {};
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_TRIAL_TAPTOOLS_DELAY_LINE_H
