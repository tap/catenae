/// @file biquad.h
/// @brief `biquad`: a cascade of biquad sections, run from a design that cannot fail to apply.
///
/// A `biquad` runs each channel through a cascade of `Sections` biquad sections, a block at a
/// time, from a `biquad_design` (`biquad_design.h`: the Audio EQ Cookbook's nine responses, an
/// even-order Butterworth, or a checked table), held by value: an order-16 Butterworth in double
/// is 320 bytes of coefficients. `butterworth` is the cascade of an even order. A floating format
/// runs transposed direct form II in S (`detail/biquad_kernel.h`); a fixed one runs direct form I
/// (`detail/iir_fixed.h`) on joints of Q2.29 in q15 and Q2.60 in q31 and Q4.27, whose integers
/// are q31's, with Q2.30 coefficients, each section truncated toward zero and the output, the
/// last joint times 2^k, rounded once (Jackson 1969, 1970). A design set between calls applies
/// to the state as it stands: under a live signal the change is a small transient, which this
/// stage does not smooth; `ramped_biquad` ramps to it, in float and double. A recursion delays
/// each frequency its own way, so the latency is not exact. In fixed point a joint past its word,
/// 4 full scales in q15 and 8 in q31, wraps: `make()` scales the sections so that no full-scale
/// sine in the steady state takes one past 4, but a sine's onset at a low Q near +12 dB, a square
/// wave or an input matched to a resonance can. It assumes that `in` and `out` are one buffer or
/// do not overlap and, in float and double, that the host's flush-to-zero setting is the one the
/// build states, `CATENAE_FLUSH_TO_ZERO`, on by default, which the audit level checks where a
/// control bit governs S; with it off, the state decays to a residue of a few subnormals.
///
/// | Contract    |                                                                                                    |
/// |-------------|----------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                           |
/// | Ratio       | 1:1, in place, input group 1                                                                       |
/// | Configured  | a `biquad_design<S, Sections>`, held by value; `set_design()` between calls                        |
/// | State       | per channel 2 Sections values of S, or 2 (Sections + 1) int32 (q15) or int64 joints; rests at zero |
/// | Workspace   | none                                                                                               |
/// | Latency     | not exact: the design's `{nominal, deviation}`; a `parallel` arm with it is aligned by its caller  |
/// | Tail        | the design's exact and practical tails, and its residue: S's bound floating, 0 fixed               |
/// | Formats     | float, double, q15, q31 and Q4.27, which is q31's integers                                         |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add moves floating formats' last bits  |
/// | Limits      | not finite; cycles under flush-to-zero, some past the residue; q15 joints wrap; q31 and q15 cycles |
///
/// Its requirements, @reqref{CAT-BIQUAD-001} to @reqref{CAT-BIQUAD-017}, are in
/// `requirements/biquad.sdoc`, its limits @reqref{CAT-BIQUAD-010} to @reqref{CAT-BIQUAD-017}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_BIQUAD_H
#define CATENAE_BIQUAD_H

#include "catenae/biquad_design.h"
#include "catenae/compiler.h"
#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/iir_fixed.h"
#include "catenae/detail/made.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// A cascade of `Sections` biquads over a `port<S, Ch>`, from a design.
template <typename S, std::size_t Ch, std::size_t Sections = 1>
class biquad : public one_to_one {
    static_assert(Ch >= 1, "catenae: a biquad has at least one channel");

  public:
    using input_port  = port<S, Ch>;                ///< what it reads
    using output_port = port<S, Ch>;                ///< what it writes
    using design_type = biquad_design<S, Sections>; ///< what it runs

  private:
    using value_type                         = storage_t<S>;
    static constexpr bool k_fixed            = format_traits<S>::is_fixed_point;
    using history_type                       = typename detail::biquad_history<S>::type;
    static constexpr std::size_t k_histories = k_fixed ? detail::k_fixed_joints<Sections> : 2 * Sections;

  public:
    static constexpr bool is_in_place       = true;
    static constexpr bool has_exact_latency = false; ///< a recursion delays each frequency its own way
    static constexpr bool rests_at_zero     = true;  ///< an empty history

    /// Every channel's history, channel after channel: in floating point z1 then z2 of each
    /// section; in fixed point the joints 0 to Sections, then their previous values.
    struct state {
        std::array<history_type, Ch * k_histories> z; ///< the histories
    };

    using workspace = no_workspace; ///< nothing

    /// A cascade running `design`.
    explicit constexpr biquad(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::make(spec)` makes, one section from the cookbook,
    /// or the designer's status. Outside the audio path.
    static expected<biquad, status> make(const biquad_spec& spec) noexcept {
        return detail::made<biquad>(design_type::make(spec));
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, applied from the next run() to the state as it stands. Between calls
    /// only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// Every frame through the sections.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        if constexpr (detail::k_audit_level) {
            detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
            if constexpr (!k_fixed) {
                detail::check_audit(detail::flush_to_zero_as_stated<value_type>(), check::flush_to_zero);
            }
        }
        const std::size_t frames = in.size() / Ch;
        if constexpr (k_fixed) {
            detail::biquad_fixed_block<value_type, Sections, Ch>(m_design.table(), m_design.gain_shift(), st.z.data(),
                                                                 in.data(), frames, out.data());
        }
        else {
            detail::biquad_cascade_block<value_type, Sections, Ch>(m_design.table(), st.z.data(), in.data(), frames,
                                                                   out.data());
        }
        return frames;
    }

    /// The design's `{nominal, deviation}`.
    stage_latency latency() const noexcept {
        return m_design.latency();
    }

    /// The design's exact tail.
    std::size_t tail_frames() const noexcept {
        return m_design.tail_frames();
    }

    /// The design's practical tail.
    std::size_t practical_tail_frames() const noexcept {
        return m_design.practical_tail_frames();
    }

    /// The design's residue bound.
    float flush_residue() const noexcept {
        return m_design.flush_residue();
    }

  private:
    design_type m_design;
};


namespace detail {

    /// The sections of an even-order Butterworth.
    template <std::size_t Order>
    struct butterworth_sections_of {
        static_assert(Order >= 2 && Order <= 16 && Order % 2 == 0, "catenae: a Butterworth is of even order 2 to 16");
        static constexpr std::size_t k_value = Order / 2;
    };

} // namespace detail


template <typename S, std::size_t Ch, std::size_t Order>
using butterworth = biquad<S, Ch, detail::butterworth_sections_of<Order>::k_value>; ///< of order N

template <typename S, std::size_t Ch, std::size_t Sections>
struct is_stage<biquad<S, Ch, Sections>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_BIQUAD_H
