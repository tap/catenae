/// @file freeze.cpp
/// @brief The C ABI's section for notebooks/freeze.ipynb: the freeze of examples/freeze.h, a stage
/// of the reader's own over the library's line, stereo and mono, made from frames, its line the
/// caller's, frozen, its loop and its speed set between calls.
//
// Copyright 2026 Timothy Place

#include "freeze.h"

#include <cstddef>
#include <cstdint>

#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/span.h"
#include "catenae_c_definitions.h"

namespace {

    /// The largest whole time a design's 32 bits hold, less the line's frames past it.
    constexpr double k_largest_frames = 4294967290.0;

    /// A freeze of `Ch` channels: made from frames, reset over the caller's line.
    template <std::size_t Ch>
    struct freeze_entry {
        using stage_t = example::freeze<Ch>;
        using type    = catenae::chain<stage_t>;

        /// The example's: its longest loop a second at 48 kHz, its loop a quarter, not frozen.
        static type shipped() noexcept {
            return catenae::chain(stage_t{example::freeze_design{}});
        }

        /// A freeze whose longest loop is `longest_frames`, its loop `loop_frames` played at `speed`,
        /// not frozen, each count taken in whole frames; one below 1 or past 32 bits is invalid.
        static catenae::expected<type, catenae::status> make(double longest_frames, double loop_frames,
                                                             double speed) noexcept {
            for (const double v : {longest_frames, loop_frames}) {
                if (!(v >= 1.0 && v <= k_largest_frames)) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
            }
            return catenae::chain(stage_t{{static_cast<std::uint32_t>(longest_frames),
                                           static_cast<std::uint32_t>(loop_frames), static_cast<float>(speed), false}});
        }

        /// Frozen, or not: any value but 0 freezes it.
        static void set_frozen(type& c, std::uint32_t frozen) noexcept {
            example::freeze_design d = catenae::stage<0>(c).design();
            d.frozen                 = frozen != 0u;
            catenae::apply_design<0>(c, d);
        }

        /// The loop's frames, held by the stage to the line its state holds.
        static void set_loop_frames(type& c, double frames) noexcept {
            if (frames >= 1.0 && frames <= k_largest_frames) {
                example::freeze_design d = catenae::stage<0>(c).design();
                d.loop_frames            = static_cast<std::uint32_t>(frames);
                catenae::apply_design<0>(c, d);
            }
        }

        /// The loop's speed, frames a frame, either way.
        static void set_speed(type& c, double speed) noexcept {
            example::freeze_design d = catenae::stage<0>(c).design();
            d.speed                  = static_cast<float>(speed);
            catenae::apply_design<0>(c, d);
        }

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t line_values) noexcept {
            c.reset(st, catenae::backing<stage_t>(catenae::span<float>(line, line_values)));
        }
    };

} // namespace


namespace catenae_c_types {

    /// The example's freeze, stereo, and the same mono.
    struct freeze : freeze_entry<2> {};
    struct freeze_mono : freeze_entry<1> {};

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_FREEZE)
