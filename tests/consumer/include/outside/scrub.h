/// @file scrub.h
/// @brief `scrub`: the outside library's stage over catenae's line, written or frozen, read at a
/// point that moves either way.
//
// Copyright 2026 Timothy Place
//
// What a library written on catenae needs and finds public to keep a line: the backing's contract
// through catenae/stage.h, and `catenae::line`, the read's numbers, the ends a time is held to and
// the weights through catenae/line.h; nothing of catenae::detail. While it runs each frame is
// written and then read; while it is frozen the line holds what it held, `write` stays where it
// was, and the read point keeps moving over it.

#ifndef CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SCRUB_H
#define CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SCRUB_H

#include "catenae/line.h"
#include "catenae/stage.h"
#include "outside/names.h"
#include "outside/namespace.h"

OUTSIDE_BEGIN_NAMESPACE


/// What a scrub is configured by.
struct scrub_design {
    std::uint32_t longest; ///< the most frames back the read point reaches; at least 1
    float         start;   ///< frames back the point stands at the reset, held to [0, longest]
    float         speed;   ///< frames back it moves each frame, either way, wrapping on [0, longest)
    bool          frozen;  ///< whether the input is not written
};


/// Each frame out is the line read linearly at the point, frames back from its newest frame.
template <std::size_t Ch>
class scrub : public catenae::one_to_one {
    static_assert(Ch >= 1, "outside: scrub takes one channel or more");
    using line_type                             = catenae::line<float, Ch>;
    static constexpr catenae::delay_read k_read = catenae::delay_read::linear;

  public:
    using input_port    = catenae::port<float, Ch>;
    using output_port   = catenae::port<float, Ch>;
    using design_type   = scrub_design;
    using backing_value = float;
    using workspace     = catenae::no_workspace;

    static constexpr bool           is_in_place       = true;
    static constexpr bool           has_exact_latency = false; // its point moves
    static constexpr catenae::ratio exact_latency{0, 1};

    /// The line's view and the point.
    struct state {
        line_type line;
        float     point;
    };

    explicit constexpr scrub(const scrub_design& design) noexcept
    : m_design(design) {}

    constexpr const scrub_design& design() const noexcept {
        return m_design;
    }

    constexpr void set_design(const scrub_design& design) noexcept {
        m_design = design;
    }

    /// The values a line for reads to `longest` frames back holds.
    constexpr std::size_t backing_size() const noexcept {
        return line_type::values_for(catenae::line_frames_for<k_read>(m_design.longest));
    }

    /// Binds and empties the line, and stands the point at the start.
    void reset(state& st, catenae::span<float> backing) const noexcept {
        st = state{};
        st.line.bind(backing, catenae::line_frames_for<k_read>(m_design.longest));
        st.point = held(m_design.start, most(st));
    }

    std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
        const std::size_t   frames = in.size() / Ch;
        const std::uint32_t last   = most(st);
        const float         top    = static_cast<float>(last);
        float               p      = held(st.point, last); // a design set since may be shorter
        for (std::size_t f = 0; f < frames; ++f) {
            if (!m_design.frozen) {
                static_cast<void>(st.line.push(in.data() + (f * Ch)));
            }
            const std::uint32_t newest = st.line.before(st.line.write); // ahead 0
            // The time held to the line in integers too, where it enters the read.
            const std::uint32_t whole = static_cast<std::uint32_t>(p) < last ? static_cast<std::uint32_t>(p) : last;
            const auto          r     = catenae::delay_weights<float, k_read>(whole, p - static_cast<float>(whole));
            for (std::size_t c = 0; c < Ch; ++c) {
                out[(f * Ch) + c] = st.line.read(r, newest, c);
            }
            p += m_design.speed;
            if (p >= top) {
                p = top > 0.0f ? p - top : 0.0f;
            }
            else if (p < 0.0f) {
                p += top;
            }
            p = held(p, last);
        }
        st.point = p;
        return frames;
    }

    catenae::stage_latency latency() const noexcept {
        return {0.0f, static_cast<float>(m_design.longest)};
    }

    std::size_t tail_frames() const noexcept {
        return catenae::line_frames_for<k_read>(m_design.longest);
    }

    std::size_t practical_tail_frames() const noexcept {
        return tail_frames();
    }

    float flush_residue() const noexcept {
        return 0.0f;
    }

  private:
    /// The most whole frames back a read counted from the newest frame may be.
    static std::uint32_t most(const state& st) noexcept {
        return catenae::line_most_frames<k_read>(st.line.length, 0);
    }

    /// A point held to [0, most]: a read there takes frames the line holds.
    static float held(float p, std::uint32_t most) noexcept {
        const auto top = static_cast<float>(most);
        return p > top ? top : (p > 0.0f ? p : 0.0f);
    }

    scrub_design m_design;
};


OUTSIDE_END_NAMESPACE


namespace catenae {

    template <std::size_t Ch>
    struct is_stage<outside::scrub<Ch>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SCRUB_H
