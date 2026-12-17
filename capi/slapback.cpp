/// @file slapback.cpp
/// @brief The C ABI's section for notebooks/slapback.ipynb: the slapback of examples/slapback.h,
/// made at a rate and a time from numbers, its line the caller's; and the delay line alone, mono,
/// in each of its reads, made from frames.
//
// Copyright 2026 Timothy Place

#include "slapback.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "catenae/chain.h"
#include "catenae/delay_line.h"
#include "catenae/expected.h"
#include "catenae/span.h"
#include "catenae_c_definitions.h"

namespace {

    /// The largest whole time a spec's 32 bits hold.
    constexpr double k_largest_frames = 4294967295.0;

    /// `line` set to a time of `frames`, its longest and its fade as they are: the time clamped to
    /// the longest, and one the design refuses (not a number, below the read's least, a fraction
    /// for a truncated read) leaving the time as it was.
    template <typename Line>
    void retime(Line& line, double frames) noexcept {
        if (!(frames >= 0.0)) {
            return;
        }
        const double clamped = std::min(frames, static_cast<double>(line.design().longest_frames()));
        const double whole   = std::floor(clamped);
        const auto   made    = Line::design_type::from_spec(line.design()
                                                                .spec()
                                                                .with_frames(static_cast<std::uint32_t>(whole))
                                                                .with_fraction(static_cast<float>(clamped - whole)));
        if (made) {
            line.set_design(*made);
        }
    }

    /// A mono delay line of `Read` at `frames`, `longest_frames` and `fade_frames`, each a number of
    /// frames, the first with its fraction; one that is not a count of frames is invalid.
    template <catenae::delay_read Read>
    catenae::expected<catenae::chain<catenae::delay_line<float, 1, Read>>, catenae::status>
    line_of(double frames, double longest_frames, double fade_frames) noexcept {
        using line_t = catenae::delay_line<float, 1, Read>;
        for (const double v : {frames, longest_frames, fade_frames}) {
            if (!(v >= 0.0 && v <= k_largest_frames)) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
        }
        const double whole = std::floor(frames);
        const auto   line  = line_t::from_spec(catenae::delay_line_spec<float>{}
                                                   .with_frames(static_cast<std::uint32_t>(whole))
                                                   .with_fraction(static_cast<float>(frames - whole))
                                                   .with_longest_frames(static_cast<std::uint32_t>(longest_frames))
                                                   .with_fade_frames(static_cast<std::uint32_t>(fade_frames)));
        if (!line) {
            return catenae::unexpected(line.error());
        }
        return catenae::chain(*line);
    }

    /// A delay line alone: made from frames, retimed in frames, reset over the caller's line.
    template <catenae::delay_read Read>
    struct line_entry {
        using line_t = catenae::delay_line<float, 1, Read>;
        using type   = catenae::chain<line_t>;

        /// 10.5 frames (10 truncated), at most 64, a time changed at once.
        static type shipped() noexcept {
            return *make(Read == catenae::delay_read::truncated ? 10.0 : 10.5, 64.0, 0.0);
        }

        static catenae::expected<type, catenae::status> make(double frames, double longest_frames,
                                                             double fade_frames) noexcept {
            return line_of<Read>(frames, longest_frames, fade_frames);
        }

        static void set_time_frames(type& c, double frames) noexcept {
            retime(catenae::stage<0>(c), frames);
        }

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t line_values) noexcept {
            c.reset(st, catenae::backing<line_t>(catenae::span<float>(line, line_values)));
        }
    };

} // namespace


namespace catenae_c_types {

    /// The example's slapback: the dry pair beside a stereo delay line, summed.
    struct slapback {
        using type = example::slapback_t;

        /// At 48 kHz, 90 ms, its echo at half the dry signal's level.
        static type shipped() noexcept {
            return *example::slapback(48000.0, 90.0, 0.5f);
        }

        /// At `rate` frames a second and `time_ms`, its echo at `wet`.
        static catenae::expected<type, catenae::status> make(double rate, double time_ms, double wet) noexcept {
            return example::slapback(rate, time_ms, static_cast<float>(wet));
        }

        /// The delay's time in frames, the host's milliseconds at its rate.
        static void set_time_frames(type& c, double frames) noexcept {
            retime(c.stage<1>().arm<1>(), frames);
        }

        /// The echo's level in the sum, ramped to over its 480 frames.
        static void set_wet(type& c, float wet) noexcept {
            auto design      = c.stage<2>().design();
            design.matrix[2] = wet;
            design.matrix[7] = wet;
            c.stage<2>().set_design(design);
        }

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t line_values) noexcept {
            c.reset(st, catenae::backing<example::slap_line_t>(catenae::span<float>(line, line_values)));
        }
    };

    /// The delay line alone in each read.
    struct line_truncated : line_entry<catenae::delay_read::truncated> {};
    struct line_linear : line_entry<catenae::delay_read::linear> {};
    struct line_hermite : line_entry<catenae::delay_read::hermite> {};

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_SLAPBACK)
