/// @file mix.h
/// @brief `mix`: a matrix from `In` channels to `Out`, each output a weighted sum of the
/// inputs, ramped when the matrix changes (PLAN.md 2, 9.6).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | `port<S, In>` in, `port<S, Out>` out                                         |
/// | Ratio      | 1:1, input group 1 (frame-synchronous); not in place: every output reads every input |
/// | Configured | a `mix_design<S, In, Out>`: the matrix, `Out` rows of `In` coefficients (row o |
/// |            | makes output o), and a ramp length in frames; `set_design()` between calls   |
/// | Held       | by value while the configuration fits its 512 bytes (8 x 8 in float is 256);  |
/// |            | a larger matrix by `table_view`, so the stage `holds_view` and a temporary   |
/// |            | matrix does not convert (D54)                                                |
/// | Sum        | output o is the sum over i ascending of m[o][i] x[i], in the format's own type |
/// |            | (float in float, D36); in fixed point `sample_traits`' FIR datapath: q15's    |
/// |            | Q1.14 coefficients and exact 64-bit sum, q31's and Q4.27's Q1.30 coefficients |
/// |            | and products floored to 45 fraction bits, each rounded once, half up, and     |
/// |            | saturated                                                                    |
/// | Ramp       | as `gain`'s, per coefficient: frame k of R applies goal - step x (R - k), step |
/// |            | = (goal - start) / R, so frame R applies the goal exactly; R = 0 jumps; in    |
/// |            | fixed point the step in 64 bits, truncated toward zero                       |
/// | State      | the matrix applied now, the one it ramps to, the steps and the frames left;  |
/// |            | at rest, the configured matrix with no ramp running (`reset`, not zero)      |
/// | Workspace  | none                                                                         |
/// | Latency    | exactly 0                                                                    |
/// | Tail       | 0 frames                                                                     |
/// | Formats    | float, double, q15 (Q1.14 coefficients), q31 and Q4.27 (Q1.30 coefficients)  |
/// | Limits     | a non-finite coefficient poisons its output until a finite one is ramped to  |
/// | Contraction| pinned at contraction off; under the caller's flags a fused multiply-add can |
/// |            | move a sum by an ULP                                                         |
/// | Rationale  | D24, D36, D47, D54, PLAN.md 2 (two signals meet only as channels of one port) |
///
/// @req{CAT-MIX-001} From reset, output o of every frame is the sum over i ascending of
/// m[o][i] x[i], in the format's own type: a stereo pair to mono at one half each, a mono
/// input to two outputs, and a 3 x 2 matrix with every coefficient distinct.
/// @req{CAT-MIX-002} A matrix set between calls (`set_design()`) is reached over the ramp's R frames, every
/// coefficient as `gain`'s level (CAT-GAIN-002): frame R applies the new matrix exactly, R = 0
/// jumps, and the output is the same for any chunking, a ramp that spans calls included.
/// @req{CAT-MIX-003} A matrix whose configuration fits 512 bytes is held by value; a larger one
/// is held by `table_view`, refused from a temporary, and the stage then holds a view.
/// @req{CAT-MIX-004} In q15 the coefficients are Q1.14, in q31 and Q4.27 Q1.30, and each output is
/// `sample_traits`' dot product of its row and the frame, rounded once and saturated; the ramp is
/// CAT-MIX-002's in integers, its step truncated toward zero.
/// @req{CAT-MIX-005} `design()` is the matrix and the ramp's length as configured, and a mix
/// made from a design is the mix made from that matrix and length; a design of a matrix held
/// by view holds a view too.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_MIX_H
#define CATENAE_MIX_H

#include "catenae/detail/convert.h"
#include "catenae/detail/with.h"
#include "catenae/namespace.h"
#include "catenae/sample_traits.h"
#include "catenae/stage.h"
#include "catenae/table_view.h"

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
    /// matrix and the ramp's length, within the 512 bytes a stage may be (D54).
    template <typename S, std::size_t In, std::size_t Out>
    struct mix_by_value {
        struct probe {
            std::array<mix_coefficient_t<S>, Out * In> matrix;
            std::uint32_t                              ramp;
        };
        static constexpr bool k_value = sizeof(probe) <= max_configuration_bytes;
    };
} // namespace detail

/// @brief What a mix is configured with: its matrix and how long a change of matrix takes.
///
/// An aggregate, `{matrix, ramp_frames}`, and what `basic_mix<S, In, Out>::design()` returns
/// and `set_design()` takes.
template <typename S, std::size_t In, std::size_t Out>
struct mix_design {
    using coefficient_type = detail::mix_coefficient_t<S>;           ///< one weight
    using matrix_type      = std::array<coefficient_type, Out * In>; ///< row o, then column i
    /// True when the matrix is held by value, false when by view (CAT-MIX-003).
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

/// @brief `Out` weighted sums of a `port<S, In>`'s channels, ramped when they change.
template <typename S, std::size_t In, std::size_t Out>
class basic_mix {
    static_assert(In >= 1 && Out >= 1, "catenae: a mix has at least one input and one output");

  public:
    using input_port       = port<S, In>;                            ///< what it reads
    using output_port      = port<S, Out>;                           ///< what it writes
    using design_type      = mix_design<S, In, Out>;                 ///< what it is configured with
    using coefficient_type = typename design_type::coefficient_type; ///< one weight
    using matrix_type      = typename design_type::matrix_type;      ///< row o, then column i
    /// True when the matrix is held by value, false when by view (CAT-MIX-003).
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
    static constexpr ratio       rate_ratio{1, 1};      ///< 1:1
    static constexpr std::size_t input_group = 1;       ///< frame by frame
    static constexpr ratio       max_shortfall{0, 1};   ///< never behind
    static constexpr ratio       max_lead{0, 1};        ///< never ahead
    static constexpr std::size_t output_quantum    = 1; ///< a frame at a time
    static constexpr bool        is_in_place       = false;
    static constexpr bool        has_exact_latency = true;
    static constexpr ratio       exact_latency{0, 1};

    /// Where the ramp has got to.
    struct state {
        matrix_type   current;   ///< the matrix applied to the last frame
        matrix_type   goal;      ///< the matrix being ramped to
        steps_type    step;      ///< per frame, while a ramp runs
        std::uint32_t remaining; ///< frames of ramp left
    };
    using workspace = no_workspace; ///< nothing

    /// A mix through `matrix`, which ramps over `ramp_frames` frames when it is changed.
    constexpr basic_mix(matrix_holder matrix, std::uint32_t ramp_frames) noexcept
        : m_design{matrix, ramp_frames} {}
    /// A mix through a design's matrix, at its ramp.
    explicit constexpr basic_mix(const design_type& design) noexcept
        : m_design(design) {}

    /// The matrix and the ramp's length, as configured.
    constexpr const design_type& design() const noexcept { return m_design; }
    /// A new design: its matrix is ramped to from the next run(), over its ramp's length.
    /// Between calls only.
    constexpr void set_design(const design_type& design) noexcept { m_design = design; }
    /// The configured matrix's coefficient for output `o` from input `i`.
    constexpr coefficient_type at(std::size_t o, std::size_t i) const noexcept { return m_design.matrix[o * In + i]; }
    /// The ramp's length in frames.
    constexpr std::uint32_t ramp_frames() const noexcept { return m_design.ramp_frames; }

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
                    st.step[k] = ramp_step(st.goal[k], st.current[k], m_design.ramp_frames);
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

    /// n frames in, n out.
    static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept { return n; }
    /// k frames out need k in.
    static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept { return k; }
    /// n, from any state.
    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept { return n; }
    /// None.
    stage_latency latency() const noexcept { return {0.0f, 0.0f}; }
    /// None.
    std::size_t tail_frames() const noexcept { return 0; }
    /// None.
    std::size_t practical_tail_frames() const noexcept { return 0; }
    /// None.
    float flush_residue() const noexcept { return 0.0f; }

  private:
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
            return detail::narrow<coefficient_type>(static_cast<std::int64_t>(goal)
                                                    - step * static_cast<std::int64_t>(left));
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

template <std::size_t In, std::size_t Out>
using mix = basic_mix<float, In, Out>; ///< in float (D24)
template <std::size_t In, std::size_t Out>
using mix_f64 = basic_mix<double, In, Out>; ///< in double
template <std::size_t In, std::size_t Out>
using mix_q15 = basic_mix<q15, In, Out>; ///< in Q15, Q1.14 coefficients
template <std::size_t In, std::size_t Out>
using mix_q31 = basic_mix<q31, In, Out>; ///< in Q31, Q1.30 coefficients
template <std::size_t In, std::size_t Out>
using mix_q4_27 = basic_mix<q4_27, In, Out>; ///< in Q4.27, Q1.30 coefficients

template <typename S, std::size_t In, std::size_t Out>
struct is_stage<basic_mix<S, In, Out>> : std::true_type {};
/// A mix whose matrix is too large to hold by value views the caller's.
template <typename S, std::size_t In, std::size_t Out>
struct holds_view<basic_mix<S, In, Out>> : std::bool_constant<!basic_mix<S, In, Out>::holds_by_value> {};
/// And so does its design.
template <typename S, std::size_t In, std::size_t Out>
struct holds_view<mix_design<S, In, Out>> : std::bool_constant<!mix_design<S, In, Out>::holds_by_value> {};

CATENAE_END_NAMESPACE

#endif // CATENAE_MIX_H
