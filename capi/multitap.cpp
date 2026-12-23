/// @file multitap.cpp
/// @brief The C ABI's section for notebooks/multitap.ipynb: the pattern of
/// examples/multitap_pattern.h, made at a rate and a tempo, its line the caller's and its tempo
/// set between calls; four taps of one mono line alone, a frame out each tap's, made from frames;
/// and a mix of one channel to two, its place set along the equal-power path and ramped.
//
// Copyright 2026 Timothy Place

#include "catenae/multitap.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/mix.h"
#include "catenae/span.h"
#include "catenae_c_definitions.h"
#include "multitap_pattern.h"

namespace {

    /// The four taps alone, mono, read by Hermite's cubic.
    using taps_t = catenae::multitap<float, 1, 4>;

    /// The taps' design: tap t at (t + 1) `spacing` frames, each a whole time and a fraction.
    catenae::expected<taps_t::design_type, catenae::status> spaced(double spacing, std::uint32_t longest,
                                                                   std::uint32_t glide) noexcept {
        if (!(spacing >= 0.0 && spacing * 4.0 <= 2147483647.0)) {
            return catenae::unexpected(catenae::status::invalid_argument);
        }
        catenae::multitap_spec<float, 4> spec{};
        for (std::size_t t = 0; t < 4; ++t) {
            const double frames = spacing * static_cast<double>(t + 1);
            const double whole  = std::floor(frames);
            spec.taps[t]        = {static_cast<std::uint32_t>(whole), static_cast<float>(frames - whole)};
        }
        return taps_t::design_type::from_spec(spec.with_longest_frames(longest).with_glide_frames(glide));
    }

    /// A mix of one channel to two at place `p`, -1 the left and 1 the right, on the equal-power
    /// path: the left cos(theta), the right sin(theta), theta = (1 + p) pi / 4.
    catenae::mix_design<float, 1, 2>::matrix_type placed(double p) noexcept {
        constexpr double quarter_pi = 0.785398163397448309616;
        const double     theta      = (1.0 + p) * quarter_pi;
        return {static_cast<float>(std::cos(theta)), static_cast<float>(std::sin(theta))};
    }

} // namespace


namespace catenae_c_types {

    /// The example's pattern: four taps at a tempo, each at its gain and place.
    struct pattern {
        using type = example::pattern_t;

        /// At 48 kHz and 120 beats a minute.
        static type shipped() noexcept {
            return *example::multitap_pattern(48000.0, 120.0);
        }

        /// At `rate` frames a second and `bpm` beats a minute, at least 60.
        static catenae::expected<type, catenae::status> make(double rate, double bpm) noexcept {
            return example::multitap_pattern(rate, bpm);
        }

        /// A new tempo at 48 kHz, each tap gliding to its time; one below 60 a minute leaves the
        /// tempo as it was.
        static void set_bpm(type& c, double bpm) noexcept {
            const auto design = example::pattern_design(48000.0, bpm);
            if (design) {
                c.stage<example::pattern_taps_t>().set_design(*design);
            }
        }

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t line_values) noexcept {
            c.reset(st, catenae::backing<example::pattern_taps_t>(catenae::span<float>(line, line_values)));
        }
    };

    /// Four taps of a mono line alone, tap t at (t + 1) times a spacing in frames.
    struct taps {
        using type = catenae::chain<taps_t>;

        /// 1,000 frames apart, the longest 8,000, a new time reached in 2,400 frames.
        static type shipped() noexcept {
            return *make(1000.0, 8000.0, 2400.0);
        }

        /// Taps `spacing_frames` apart, the longest `longest_frames`, a glide of `glide_frames`; a
        /// count that is not one of frames is invalid, and a time the designer refuses its status.
        static catenae::expected<type, catenae::status> make(double spacing_frames, double longest_frames,
                                                             double glide_frames) noexcept {
            for (const double v : {longest_frames, glide_frames}) {
                if (!(v >= 0.0 && v <= 2147483647.0)) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
            }
            const auto design = spaced(spacing_frames, static_cast<std::uint32_t>(longest_frames),
                                       static_cast<std::uint32_t>(glide_frames));
            if (!design) {
                return catenae::unexpected(design.error());
            }
            return catenae::chain(taps_t{*design});
        }

        /// A new spacing, each tap gliding to its new time; one the designer refuses leaves the
        /// times as they were.
        static void set_spacing_frames(type& c, double spacing) noexcept {
            const taps_t::design_type& now    = c.stage<0>().design();
            const auto                 design = spaced(spacing, now.longest_frames(), now.glide_frames());
            if (design) {
                c.stage<0>().set_design(*design);
            }
        }

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t line_values) noexcept {
            c.reset(st, catenae::backing<taps_t>(catenae::span<float>(line, line_values)));
        }
    };

    /// A mix of one channel to two, placed on the equal-power path, a change ramped.
    struct pan {
        using type = catenae::chain<catenae::mix<float, 1, 2>>;

        /// At the centre, a change over 960 frames.
        static type shipped() noexcept {
            return catenae::chain(catenae::mix<float, 1, 2>{placed(0.0), 960});
        }

        /// A new place, -1 the left and 1 the right, ramped to over the design's frames.
        static void set_position(type& c, double p) noexcept {
            const auto d = c.stage<0>().design();
            c.stage<0>().set_design(d.with_matrix(placed(p)));
        }

        /// The frames the next change takes; the matrix stays where it is going.
        static void set_ramp_frames(type& c, double frames) noexcept {
            if (frames >= 0.0 && frames <= 4294967295.0) {
                const auto d = c.stage<0>().design();
                c.stage<0>().set_design(d.with_ramp_frames(static_cast<std::uint32_t>(frames)));
            }
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_MULTITAP)
