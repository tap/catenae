/// @file tape_echo.cpp
/// @brief The C ABI's section for notebooks/tape_echo.ipynb: the echo of examples/tape_echo.h, its
/// knob in milliseconds and its line the caller's; the chorus and the flanger and the LFO of each;
/// and the feedback delay alone, mono, made from frames, gliding and with its time a control in
/// each read.
//
// Copyright 2026 Timothy Place

#include "tape_echo.h"

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/feedback_delay.h"
#include "catenae/span.h"
#include "catenae_c_definitions.h"

namespace {

    /// The largest whole time a spec's 32 bits hold.
    constexpr double k_largest_frames = 4294967295.0;

    /// Whether `v` is a whole count of frames a spec holds.
    bool frames_of(double v) noexcept {
        return v >= 0.0 && v <= k_largest_frames && !(v - std::floor(v) > 0.0);
    }

    /// A spec in frames: the time and its fraction, the longest, the glide, the feedback, the mix and
    /// the ramp, or nothing where a count is not a whole number of frames a spec holds.
    catenae::expected<catenae::feedback_delay_spec<float>, catenae::status>
    spec_of(double frames, double longest_frames, double glide_frames, double feedback, double mix,
            double ramp_frames) noexcept {
        if (!(frames >= 0.0 && frames <= k_largest_frames) || !frames_of(longest_frames) || !frames_of(glide_frames)
            || !frames_of(ramp_frames)) {
            return catenae::unexpected(catenae::status::invalid_argument);
        }
        const double whole = std::floor(frames);
        return catenae::feedback_delay_spec<float>{}
            .with_frames(static_cast<std::uint32_t>(whole))
            .with_fraction(static_cast<float>(frames - whole))
            .with_longest_frames(static_cast<std::uint32_t>(longest_frames))
            .with_glide_frames(static_cast<std::uint32_t>(glide_frames))
            .with_feedback(static_cast<float>(feedback))
            .with_mix(static_cast<float>(mix))
            .with_ramp_frames(static_cast<std::uint32_t>(ramp_frames));
    }

    /// A chain that holds a feedback delay `Stage`, reset over the caller's line.
    template <typename Stage>
    void reset_over(const catenae::chain<Stage>& c, catenae::state_of<catenae::chain<Stage>>& st, float* line,
                    std::size_t line_values) noexcept {
        c.reset(st, catenae::backing<Stage>(catenae::span<float>(line, line_values)));
    }

    /// A call of a chain whose feedback delay `Stage` takes its time as a control, a frame each.
    template <typename Stage, typename In, typename Out>
    std::size_t call_with(const catenae::chain<Stage>& c, catenae::state_of<catenae::chain<Stage>>& st,
                          catenae::workspace_of<catenae::chain<Stage>>& ws, In in, Out out, const float* time,
                          std::size_t time_values) noexcept {
        return c.process(st, ws, in, out,
                         catenae::control<Stage, catenae::unit::frames>(catenae::span<const float>(time, time_values)));
    }

    /// The feedback delay alone in `Read`, its time a control: its range from its least time to
    /// `longest_frames`, the design's time the longest.
    template <catenae::delay_read Read>
    struct controlled_entry {
        using stage_t = catenae::feedback_delay<float, 1, Read, catenae::dc_blocker<float, 1>, 32,
                                                catenae::feedback_delay_control::frames>;
        using type    = catenae::chain<stage_t>;

        /// At most 4800 frames, a feedback of 0 and the repeats alone.
        static type shipped() noexcept {
            return *make(4800.0, 0.0, 1.0);
        }

        static catenae::expected<type, catenae::status> make(double longest_frames, double feedback,
                                                             double mix) noexcept {
            const auto spec = spec_of(longest_frames, longest_frames, 0.0, feedback, mix, 0.0);
            if (!spec) {
                return catenae::unexpected(spec.error());
            }
            const auto stage = stage_t::from_spec(*spec);
            if (!stage) {
                return catenae::unexpected(stage.error());
            }
            return catenae::chain(*stage);
        }

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t line_values) noexcept {
            reset_over(c, st, line, line_values);
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* time,
                                std::size_t time_values) noexcept {
            return call_with(c, st, ws, in, out, time, time_values);
        }
    };

} // namespace


namespace catenae_c_types {

    /// The example's echo: its knob in milliseconds, its repeats through a low-pass at 3 kHz.
    struct tape_echo {
        using type = catenae::chain<example::tape_echo_t>;

        /// The knob at 375 ms, the repeats at a half and an equal mix.
        static type shipped() noexcept {
            return *example::tape_echo(375.0, 0.5f, 0.5f);
        }

        static catenae::expected<type, catenae::status> make(double time_ms, double feedback, double mix) noexcept {
            return example::tape_echo(time_ms, static_cast<float>(feedback), static_cast<float>(mix));
        }

        /// The knob turned: a time in milliseconds, glided to over half a second, the feedback and
        /// the mix as they are; one the design refuses leaves the time as it was.
        static void set_time_ms(type& c, double time_ms) noexcept {
            const auto& now  = c.stage<0>().design();
            const auto  made = example::tape_design(time_ms, now.feedback(), now.mix());
            if (made) {
                c.stage<0>().set_design(*made);
            }
        }

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t line_values) noexcept {
            reset_over(c, st, line, line_values);
        }
    };

    /// The example's chorus, its time the LFO's.
    struct chorus {
        using type = catenae::chain<example::chorus_t>;

        static type shipped() noexcept {
            return catenae::chain(*example::chorus());
        }

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t line_values) noexcept {
            reset_over(c, st, line, line_values);
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* time,
                                std::size_t time_values) noexcept {
            return call_with(c, st, ws, in, out, time, time_values);
        }
    };

    /// The chorus's LFO: 0.8 Hz, 864 to 1,056 frames.
    struct chorus_lfo {
        using type = decltype(example::chorus_lfo);

        static type shipped() noexcept {
            return example::chorus_lfo;
        }
    };

    /// The example's flanger, at a chunk of 8, its time the LFO's.
    struct flanger {
        using type = catenae::chain<example::flanger_t>;

        static type shipped() noexcept {
            return catenae::chain(*example::flanger());
        }

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t line_values) noexcept {
            reset_over(c, st, line, line_values);
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* time,
                                std::size_t time_values) noexcept {
            return call_with(c, st, ws, in, out, time, time_values);
        }
    };

    /// The flanger's LFO: 0.2 Hz, 24 to 240 frames.
    struct flanger_lfo {
        using type = decltype(example::flanger_lfo);

        static type shipped() noexcept {
            return example::flanger_lfo;
        }
    };

    /// The feedback delay alone, mono, Hermite's, its loop the DC blocker: made from frames,
    /// retimed in frames and glided to.
    struct feedback_delay {
        using stage_t = catenae::feedback_delay<float, 1>;
        using type    = catenae::chain<stage_t>;

        /// 4800 frames, at most 9600, a glide of 4800, the repeats alone at a feedback of 0.
        static type shipped() noexcept {
            return *make(4800.0, 9600.0, 4800.0, 0.0, 1.0, 0.0);
        }

        static catenae::expected<type, catenae::status> make(double frames, double longest_frames, double glide_frames,
                                                             double feedback, double mix, double ramp_frames) noexcept {
            const auto spec = spec_of(frames, longest_frames, glide_frames, feedback, mix, ramp_frames);
            if (!spec) {
                return catenae::unexpected(spec.error());
            }
            const auto stage = stage_t::from_spec(*spec);
            if (!stage) {
                return catenae::unexpected(stage.error());
            }
            return catenae::chain(*stage);
        }

        /// A new time in frames, glided to as the design says; one the design refuses leaves the
        /// time as it was.
        static void set_time_frames(type& c, double frames) noexcept {
            if (!(frames >= 0.0 && frames <= k_largest_frames)) {
                return;
            }
            const double whole = std::floor(frames);
            const auto   made  = stage_t::design_type::from_spec(c.stage<0>()
                                                                     .design()
                                                                     .spec()
                                                                     .with_frames(static_cast<std::uint32_t>(whole))
                                                                     .with_fraction(static_cast<float>(frames - whole)));
            if (made) {
                c.stage<0>().set_design(*made);
            }
        }

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t line_values) noexcept {
            reset_over(c, st, line, line_values);
        }
    };

    /// The feedback delay alone in each read, its time a control.
    struct controlled_truncated : controlled_entry<catenae::delay_read::truncated> {};
    struct controlled_linear : controlled_entry<catenae::delay_read::linear> {};
    struct controlled_hermite : controlled_entry<catenae::delay_read::hermite> {};

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_TAPE_ECHO)
