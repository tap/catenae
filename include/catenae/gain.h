/// @file gain.h
/// @brief `gain`: a level that ramps when it changes, so a change does not click.
///
/// A `gain_design<S>` holds a level and a ramp of R frames. A design set between calls starts a
/// linear ramp from the level applied now to the new one, each frame's level computed from the
/// goal rather than accumulated, so the ramp's last frame applies the goal exactly; R = 0 jumps,
/// and so does a change from a level that is not finite, from which no ramp would be.
/// In fixed point the level is Q4.27 whatever the sample's format, the ramp's step is truncated
/// toward zero in 64 bits, and each sample is its 64-bit product rounded once, half up, and
/// saturated. A steady level is applied in runs of 16 samples, which the compiler may vectorise:
/// where the vector unit flushes subnormals and the scalar unit does not (the M55 under QEMU at
/// -O3), subnormal samples and NaN payloads can differ between builds of one source. It assumes
/// that `in` and `out` are one buffer or do not overlap, and that the host's flush-to-zero setting
/// is the one the build states.
///
/// | Contract    |                                                                                                    |
/// |-------------|----------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                           |
/// | Ratio       | 1:1, in place, input group 1                                                                       |
/// | Configured  | a `gain_design<S>`: a level and a ramp length; `set_design()` between calls                        |
/// | Level       | in S when floating; Q4.27 in an int32 when fixed, under 16 (+24.08 dB)                             |
/// | State       | the level applied now, its goal, the step and the frames left                                      |
/// | Rest        | the configured level with no ramp running, by `reset`, not zero                                    |
/// | Workspace   | none                                                                                               |
/// | Latency     | exactly 0                                                                                          |
/// | Tail        | 0 frames                                                                                           |
/// | Formats     | float, double, q15, q31, Q4.27, and Q7.24 (a control of octaves: a depth in octaves per octave)    |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add can move a ramp's levels by an ULP |
/// | Limits      | a level that is not finite                                                                         |
///
/// Its requirements, @reqref{CAT-GAIN-001} to @reqref{CAT-GAIN-009}, are in
/// `requirements/gain.sdoc`, its limit @reqref{CAT-GAIN-007}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_GAIN_H
#define CATENAE_GAIN_H

#include <limits>

#include "catenae/compiler.h"
#include "catenae/detail/bits.h"
#include "catenae/detail/log_domain.h"
#include "catenae/detail/with.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The type a gain's level is held in: the sample's, for a floating format; Q4.27 in
    /// an int32 for a fixed-point one.
    template <typename S>
    using gain_level_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int32_t, storage_t<S>>;

    /// A ramp's step: the level's type, or 64 bits for a fixed-point level, whose
    /// difference may not fit its own type.
    template <typename S>
    using gain_step_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int64_t, storage_t<S>>;

} // namespace detail


/// What a gain is configured with: its level and how long a change of level takes.
/// An aggregate, `{level, ramp_frames}`, and what `gain<S, Ch>::design()` returns and
/// `set_design()` takes, whatever the channel count: a fader's value in a `mailbox`.
template <typename S>
struct gain_design {
    using level_type = detail::gain_level_t<S>; ///< the sample's type, or Q4.27 in an int32

    level_type    level;       ///< what every sample is multiplied by
    std::uint32_t ramp_frames; ///< the frames a change of level is spread over; 0 jumps

    /// A copy with this `level`.
    constexpr gain_design with_level(level_type value) const noexcept {
        return detail::with(*this, &gain_design::level, value);
    }

    /// A copy with this `ramp_frames`.
    constexpr gain_design with_ramp_frames(std::uint32_t value) const noexcept {
        return detail::with(*this, &gain_design::ramp_frames, value);
    }
};


/// A level applied to every channel of a `port<S, Ch>`, ramped when it changes.
template <typename S, std::size_t Ch>
class gain : public one_to_one_immediate {
  public:
    using input_port  = port<S, Ch>;                      ///< what it reads
    using output_port = port<S, Ch>;                      ///< what it writes
    using design_type = gain_design<S>;                   ///< what it is configured with
    using level_type  = typename design_type::level_type; ///< what a level is held in

  private:
    using value_type                 = storage_t<S>;
    using step_type                  = detail::gain_step_t<S>;
    static constexpr bool k_is_fixed = format_traits<S>::is_fixed_point;

  public:
    static constexpr bool is_in_place = true;

    /// Where the ramp has got to.
    struct state {
        level_type    current;   ///< the level applied to the last frame
        level_type    goal;      ///< the level being ramped to
        step_type     step;      ///< per frame, while a ramp runs
        std::uint32_t remaining; ///< frames of ramp left
    };

    using workspace = no_workspace; ///< nothing

    /// A gain at `level`, which ramps over `ramp_frames` frames when it is changed.
    constexpr gain(level_type level, std::uint32_t ramp_frames) noexcept
    : m_design{level, ramp_frames} {}

    /// A gain at a design's level and ramp.
    explicit constexpr gain(const design_type& design) noexcept
    : m_design(design) {}

    /// The level and the ramp's length, as configured.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design: its level is ramped to from the next run(), over its ramp's length.
    /// Between calls only.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// The configured level.
    constexpr level_type level() const noexcept {
        return m_design.level;
    }

    /// The ramp's length in frames.
    constexpr std::uint32_t ramp_frames() const noexcept {
        return m_design.ramp_frames;
    }

    /// At the configured level, with no ramp running.
    void reset(state& st) const noexcept {
        st.current   = m_design.level;
        st.goal      = m_design.level;
        st.step      = step_type{};
        st.remaining = 0;
    }

    /// Every frame times the level, ramping when it has changed.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        if (!detail::same_bits(st.goal, m_design.level)) {
            st.goal = m_design.level;
            // A ramp starts from the level applied now, and from one that is not finite every
            // frame of it would not be either: the new level is applied at once instead.
            if (m_design.ramp_frames == 0 || !finite_level(st.current)) {
                st.current   = m_design.level;
                st.remaining = 0;
            }
            else {
                st.step      = ramp_step(m_design.level, st.current, m_design.ramp_frames);
                st.remaining = m_design.ramp_frames;
            }
        }
        // A store through `out` may be a store to the state for all the compiler knows, so
        // each frame's level is a local: a ramp's frames take the frame-by-frame path, which
        // reads its counters from the state, and the steady rest reads the state once.
        const std::size_t       frames = in.size() / Ch;
        const value_type* const from   = in.data();
        value_type* const       to     = out.data();
        // The loops index raw pointers, which span's audit check no longer sees, and tell
        // the compiler the two buffers are one or apart: both are checked here at audit.
        detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
        detail::check_audit(one_or_apart(from, to, in.size()), check::buffers_overlap);
        std::size_t frame = 0;
        for (; frame < frames && st.remaining > 0; ++frame) {
            --st.remaining;
            st.current             = ramp_level(st.goal, st.step, st.remaining);
            const level_type level = st.current;
            for (std::size_t c = 0; c < Ch; ++c) {
                to[frame * Ch + c] = times(from[frame * Ch + c], level);
            }
        }
        // The rest is at one level. `in` and `out` are one buffer or do not overlap, which
        // `is_in_place` allows and audit checks above, and each case has a loop that says so.
        const std::size_t done = frame * Ch;
        const std::size_t left = (frames - frame) * Ch;
        if (from == to) {
            scale_in_place(to + done, left, st.current);
        }
        else {
            scale(from + done, to + done, left, st.current);
        }
        return frames;
    }

  private:
    /// Whether a level is finite: false for a NaN or an infinity; a fixed-point one always is.
    static constexpr bool finite_level(level_type level) noexcept {
        if constexpr (k_is_fixed) {
            return true;
        }
        else {
            return level <= std::numeric_limits<level_type>::max() && level >= -std::numeric_limits<level_type>::max();
        }
    }

    /// A ramp's step from `start` to `goal` over `frames`: in fixed point in 64 bits,
    /// truncated toward zero.
    static constexpr step_type ramp_step(level_type goal, level_type start, std::uint32_t frames) noexcept {
        if constexpr (k_is_fixed) {
            return (static_cast<std::int64_t>(goal) - start) / static_cast<std::int64_t>(frames);
        }
        else {
            return (goal - start) / static_cast<level_type>(frames);
        }
    }

    /// The level with `left` frames of ramp to go: the goal less that many steps.
    static constexpr level_type ramp_level(level_type goal, step_type step, std::uint32_t left) noexcept {
        if constexpr (k_is_fixed) {
            // Between the start and the goal, so inside the level's type.
            return narrow<level_type>(static_cast<std::int64_t>(goal) - step * static_cast<std::int64_t>(left));
        }
        else {
            return goal - step * static_cast<level_type>(left);
        }
    }

    /// A sample times a level: in fixed point one rounding, half up, and saturation.
    static constexpr value_type times(value_type x, level_type level) noexcept {
        if constexpr (k_is_fixed) {
            return detail::apply_q4_27(x, level);
        }
        else {
            return x * level;
        }
    }

    /// Whether `count` samples at `a` and at `b` are one buffer or do not overlap, by
    /// address (relational operators on unrelated pointers are unspecified).
    static bool one_or_apart(const value_type* a, const value_type* b, std::size_t count) noexcept {
        const auto x     = reinterpret_cast<std::uintptr_t>(a);
        const auto y     = reinterpret_cast<std::uintptr_t>(b);
        const auto bytes = count * sizeof(value_type);
        return x == y || x + bytes <= y || y + bytes <= x;
    }

    /// Samples a steady level is applied to at a time: a fixed count the compiler
    /// unrolls, a whole number of every vector width in use.
    static constexpr std::size_t k_run = 16;

    /// `count` samples times `level`, from one buffer to another that it does not overlap. The
    /// compiler is told so (DEV-003), and `run` checks it at audit.
    static void scale(const value_type* CATENAE_RESTRICT from, value_type* CATENAE_RESTRICT to, std::size_t count,
                      level_type level) noexcept {
        std::size_t i = 0;
        for (; i + k_run <= count; i += k_run) {
            for (std::size_t j = 0; j < k_run; ++j) {
                to[i + j] = times(from[i + j], level);
            }
        }
        for (; i < count; ++i) {
            to[i] = times(from[i], level);
        }
    }

    /// `count` samples times `level`, where they stand, through the one pointer (DEV-003).
    static void scale_in_place(value_type* CATENAE_RESTRICT samples, std::size_t count, level_type level) noexcept {
        std::size_t i = 0;
        for (; i + k_run <= count; i += k_run) {
            for (std::size_t j = 0; j < k_run; ++j) {
                samples[i + j] = times(samples[i + j], level);
            }
        }
        for (; i < count; ++i) {
            samples[i] = times(samples[i], level);
        }
    }

    design_type m_design;
};


template <typename S, std::size_t Ch>
struct is_stage<gain<S, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_GAIN_H
