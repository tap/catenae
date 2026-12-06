/// @file mix.h
/// @brief `mix`: a matrix from `In` channels to `Out`, each output a weighted sum, ramped when the matrix changes.
///
/// `mix<S, In, Out>` makes each of `Out` outputs a weighted sum of its `In` inputs, through a
/// matrix of `Out` rows of `In` coefficients, row o making output o: two signals meet only as
/// channels of one port, and a mix is where they are summed. Output o is the sum over i ascending
/// of m[o][i] x[i], in the format's own type, float in float; in fixed point it is `sample_traits`'
/// FIR datapath, each output rounded once, half up, and saturated. A matrix set between calls is
/// ramped to as `gain`'s level is, each coefficient on its own: frame k of R applies goal - step x
/// (R - k), step = (goal - start) / R, so frame R applies the goal exactly, and R = 0 jumps, as
/// does a coefficient set in place of one that is not finite, from which no ramp would be; in
/// fixed point the step is in 64 bits, truncated toward zero. A matrix too large for a stage's
/// configuration is the caller's, held by `table_view`, so the stage holds a view and a temporary
/// matrix does not convert. It assumes that `in` and `out` do not overlap, and that a matrix it
/// views outlives it.
///
/// | Contract    |                                                                                                  |
/// |-------------|--------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, In>` in, `port<S, Out>` out                                                             |
/// | Ratio       | 1:1, input group 1 (frame-synchronous); not in place: every output reads every input             |
/// | Configured  | a `mix_design<S, In, Out>`: the matrix and a ramp length in frames; `set_design()` between calls |
/// | Held        | by value within a stage's 512 bytes (8 x 8 in float is 256); a larger matrix by `table_view`     |
/// | State       | the matrix applied now, the one it ramps to, the steps and the frames left                       |
/// | Rest        | the configured matrix with no ramp running, by `reset`, not zero                                 |
/// | Workspace   | none                                                                                             |
/// | Latency     | exactly 0                                                                                        |
/// | Tail        | 0 frames                                                                                         |
/// | Formats     | float, double, q15 (Q1.14 coefficients), q31 and Q4.27 (Q1.30 coefficients)                      |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add can move a sum by an ULP         |
/// | Limits      | a coefficient that is not finite                                                                 |
///
/// Its requirements, @reqref{CAT-MIX-001} to @reqref{CAT-MIX-007}, are in `requirements/mix.sdoc`,
/// its limit @reqref{CAT-MIX-007}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_MIX_H
#define CATENAE_MIX_H

#include <limits>

#include "catenae/detail/with.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// A mix's coefficient: the sample's own type when it floats, its FIR datapath's in
    /// fixed point (Q1.14 in an int16 for q15, Q1.30 in an int32 for q31 and Q4.27).
    template <typename S>
    using mix_coefficient_t = typename sample_traits<storage_t<S>>::coeff;

    /// A ramp's step: the coefficient's type, or 64 bits in fixed point.
    template <typename S>
    using mix_step_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int64_t, storage_t<S>>;

    /// Whether a mix of these sizes holds its matrix by value: its configuration, the
    /// matrix and the ramp's length, within the 512 bytes a stage may be.
    template <typename S, std::size_t In, std::size_t Out>
    struct mix_by_value {
        struct probe {
            std::array<mix_coefficient_t<S>, Out * In> matrix;
            std::uint32_t                              ramp;
        };

        static constexpr bool k_value = sizeof(probe) <= max_configuration_bytes;
    };

} // namespace detail


/// What a mix is configured with: its matrix and how long a change of matrix takes.
/// An aggregate, `{matrix, ramp_frames}`, and what `mix<S, In, Out>::design()` returns
/// and `set_design()` takes.
template <typename S, std::size_t In, std::size_t Out>
struct mix_design {
    using coefficient_type = detail::mix_coefficient_t<S>;           ///< one weight
    using matrix_type      = std::array<coefficient_type, Out * In>; ///< row o, then column i

    /// True when the matrix is held by value, false when it is too large and held by view.
    static constexpr bool holds_by_value = detail::mix_by_value<S, In, Out>::k_value;

    /// What a design holds: the matrix, or a view of the caller's.
    using matrix_holder = std::conditional_t<holds_by_value, matrix_type, table_view<coefficient_type, Out * In>>;

    matrix_holder matrix;      ///< `Out` rows of `In` coefficients
    std::uint32_t ramp_frames; ///< the frames a change of matrix is spread over; 0 jumps

    /// A copy with this `matrix`.
    constexpr mix_design with_matrix(matrix_holder value) const noexcept {
        return detail::with(*this, &mix_design::matrix, value);
    }

    /// A copy with this `ramp_frames`.
    constexpr mix_design with_ramp_frames(std::uint32_t value) const noexcept {
        return detail::with(*this, &mix_design::ramp_frames, value);
    }
};


/// `Out` weighted sums of a `port<S, In>`'s channels, ramped when they change.
template <typename S, std::size_t In, std::size_t Out>
class mix : public one_to_one_immediate {
    static_assert(In >= 1 && Out >= 1, "catenae: a mix has at least one input and one output");

  public:
    using input_port       = port<S, In>;                            ///< what it reads
    using output_port      = port<S, Out>;                           ///< what it writes
    using design_type      = mix_design<S, In, Out>;                 ///< what it is configured with
    using coefficient_type = typename design_type::coefficient_type; ///< one weight
    using matrix_type      = typename design_type::matrix_type;      ///< row o, then column i

    /// True when the matrix is held by value, false when it is too large and held by view.
    static constexpr bool holds_by_value = design_type::holds_by_value;

    /// What the configuration holds: the matrix, or a view of the caller's.
    using matrix_holder = typename design_type::matrix_holder;

  private:
    using value_type                 = storage_t<S>;
    using traits                     = sample_traits<value_type>;
    using step_type                  = detail::mix_step_t<S>;
    using steps_type                 = std::array<step_type, Out * In>;
    static constexpr bool k_is_fixed = format_traits<S>::is_fixed_point;

  public:
    static constexpr bool is_in_place = false;

    /// Where the ramp has got to.
    struct state {
        matrix_type   current;   ///< the matrix applied to the last frame
        matrix_type   goal;      ///< the matrix being ramped to
        steps_type    step;      ///< per frame, while a ramp runs
        std::uint32_t remaining; ///< frames of ramp left
    };

    using workspace = no_workspace; ///< nothing

    /// A mix through `matrix`, which ramps over `ramp_frames` frames when it is changed.
    constexpr mix(matrix_holder matrix, std::uint32_t ramp_frames) noexcept
    : m_design{matrix, ramp_frames} {}

    /// A mix through a design's matrix, at its ramp.
    explicit constexpr mix(const design_type& design) noexcept
    : m_design(design) {}

    /// The matrix and the ramp's length, as configured.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design: its matrix is ramped to from the next run(), over its ramp's length.
    /// Between calls only.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// The configured matrix's coefficient for output `o` from input `i`.
    constexpr coefficient_type at(std::size_t o, std::size_t i) const noexcept {
        return m_design.matrix[o * In + i];
    }

    /// The ramp's length in frames.
    constexpr std::uint32_t ramp_frames() const noexcept {
        return m_design.ramp_frames;
    }

    /// At the configured matrix, with no ramp running.
    void reset(state& st) const noexcept {
        for (std::size_t k = 0; k < Out * In; ++k) {
            st.current[k] = m_design.matrix[k];
            st.goal[k]    = m_design.matrix[k];
            st.step[k]    = step_type{};
        }
        st.remaining = 0;
    }

    /// Every frame's outputs, each the weighted sum of its inputs, ramping when the
    /// matrix has changed.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        if (!same_as_goal(st)) {
            for (std::size_t k = 0; k < Out * In; ++k) {
                st.goal[k] = m_design.matrix[k];
            }
            if (m_design.ramp_frames == 0) {
                st.current   = st.goal;
                st.remaining = 0;
            }
            else {
                for (std::size_t k = 0; k < Out * In; ++k) {
                    // A ramp starts from the coefficient applied now, and from one that is not
                    // finite every frame of it would not be either: the new one is applied at
                    // once instead, its step 0 holding it while the others ramp.
                    if (finite_coefficient(st.current[k])) {
                        st.step[k] = ramp_step(st.goal[k], st.current[k], m_design.ramp_frames);
                    }
                    else {
                        st.current[k] = st.goal[k];
                        st.step[k]    = step_type{};
                    }
                }
                st.remaining = m_design.ramp_frames;
            }
        }
        const std::size_t frames = in.size() / In;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            if (st.remaining > 0) {
                --st.remaining;
                for (std::size_t k = 0; k < Out * In; ++k) {
                    st.current[k] = ramp_level(st.goal[k], st.step[k], st.remaining);
                }
            }
            for (std::size_t o = 0; o < Out; ++o) {
                out[frame * Out + o] = row_sum(st.current.data() + o * In, in.data() + frame * In);
            }
        }
        return frames;
    }

  private:
    /// Whether a coefficient is finite: false for a NaN or an infinity; a fixed-point one always
    /// is.
    static constexpr bool finite_coefficient(coefficient_type c) noexcept {
        if constexpr (k_is_fixed) {
            return true;
        }
        else {
            return c <= std::numeric_limits<coefficient_type>::max()
                   && c >= -std::numeric_limits<coefficient_type>::max();
        }
    }

    /// A coefficient's ramp step from `start` to `goal` over `frames`: in fixed point in
    /// 64 bits, truncated toward zero.
    static constexpr step_type ramp_step(coefficient_type goal, coefficient_type start, std::uint32_t frames) noexcept {
        if constexpr (k_is_fixed) {
            return (static_cast<std::int64_t>(goal) - start) / static_cast<std::int64_t>(frames);
        }
        else {
            return (goal - start) / static_cast<coefficient_type>(frames);
        }
    }

    /// A coefficient with `left` frames of ramp to go: the goal less that many steps.
    static constexpr coefficient_type ramp_level(coefficient_type goal, step_type step, std::uint32_t left) noexcept {
        if constexpr (k_is_fixed) {
            // Between the start and the goal, so inside the coefficient's type.
            return narrow<coefficient_type>(static_cast<std::int64_t>(goal) - step * static_cast<std::int64_t>(left));
        }
        else {
            return goal - step * static_cast<coefficient_type>(left);
        }
    }

    /// One output: its row's weighted sum of a frame, i ascending; in fixed point the FIR
    /// datapath's, rounded once.
    static value_type row_sum(const coefficient_type* row, const value_type* frame) noexcept {
        if constexpr (k_is_fixed) {
            typename traits::accum acc{};
            for (std::size_t i = 0; i < In; ++i) {
                acc = traits::mac(acc, frame[i], row[i]);
            }
            return traits::finalize(acc);
        }
        else {
            value_type sum{};
            for (std::size_t i = 0; i < In; ++i) {
                sum += row[i] * frame[i];
            }
            return sum;
        }
    }

    /// Whether the state's goal is the configured matrix, bit for bit: a held matrix or
    /// the caller's, read in place.
    bool same_as_goal(const state& st) const noexcept {
        return std::memcmp(st.goal.data(), m_design.matrix.data(), sizeof(matrix_type)) == 0;
    }

    design_type m_design;
};


template <typename S, std::size_t In, std::size_t Out>
struct is_stage<mix<S, In, Out>> : std::true_type {};

/// A mix whose matrix is too large to hold by value views the caller's.
template <typename S, std::size_t In, std::size_t Out>
struct holds_view<mix<S, In, Out>> : std::bool_constant<!mix<S, In, Out>::holds_by_value> {};

/// And so does its design.
template <typename S, std::size_t In, std::size_t Out>
struct holds_view<mix_design<S, In, Out>> : std::bool_constant<!mix_design<S, In, Out>::holds_by_value> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_MIX_H
