/// @file biquad.h
/// @brief `biquad`: a cascade of biquad sections, run from a design that cannot fail to apply.
///
/// A `biquad` runs each channel through a cascade of `Sections` biquad sections, a buffer at a
/// time, from a `biquad_design` (`biquad_design.h`: the Audio EQ Cookbook's nine responses, a
/// Butterworth low-pass or high-pass, or a checked table), held by value: an order-16 Butterworth
/// in double is 320 bytes of coefficients. `butterworth` is the cascade of an order from 1 to 16. A
/// lower order, named in the spec, gives the finite values of that order's own type with
/// contraction off, a -0 alone coming out +0, and costs what its type's sections cost. A floating
/// format runs transposed direct form II in S (`detail/biquad_kernel.h`); a fixed one runs direct
/// form I (`detail/iir_fixed.h`) on joints of Q2.29 in q15 and Q2.60 in q31 and Q4.27, whose
/// integers are q31's, with Q2.30 coefficients, each section truncated toward zero and the output,
/// the last joint times 2^k, rounded once (Jackson 1969, 1970). A design set between calls applies
/// to the state as it stands: under a live signal the change is a transient, which this stage does
/// not smooth; `ramped_biquad` ramps to it. Where the order goes from odd to even that transient is
/// loud in float and double, where a row of one pole leaves a pair half its history: a constant of
/// 0.5 through a high-pass at 20 Hz of 48 kHz reaches 87 full scales, and twice that an octave
/// lower; from even to odd it passes the settled level by about the input's. In fixed point the
/// last joint's history stays at the gain shift that wrote it, so a design of another shift reads
/// it at 2^(new - old) times its level, a quarter from a shift of 2 to 0; `ramped_biquad` with a
/// ramp of 0 frames is the same jump with that history taken to the new shift. A recursion delays
/// each frequency its own way, so the latency is not exact. In fixed point a joint has a word, 4
/// full scales in q15 and 8 in q31: `from_spec()` scales the sections so that no full-scale sine in
/// the steady state takes one past 4, but a sine's onset at a low Q near +12 dB, a square wave, an
/// input matched to a resonance or a redesign under a live signal can. Past it a joint wraps, by
/// default (`biquad_overflow::unchecked`), or, with `biquad_overflow::saturates`, is clamped there,
/// the same bits wherever no joint leaves its word: where a wrapped joint inverts the output, a
/// clamped one clips it, at a coarse sum and a compare a section more; neither brings back every
/// section a redesign has disturbed. It assumes that `in` and `out` are one buffer or do not
/// overlap and, in float and double, that the host's flush-to-zero setting is the one the build
/// states, `CATENAE_FLUSH_TO_ZERO`, on by default, which the audit level checks where a control bit
/// governs S; with it off, the state decays to a residue of a few subnormals.
///
/// | Contract    |                                                                                                    |
/// |-------------|----------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                           |
/// | Ratio       | 1:1, in place, input group 1                                                                       |
/// | Configured  | a `biquad_design<S, Sections>`, held by value; `set_design()` between calls                        |
/// | State       | per channel 2 Sections values of S, or 2 (Sections + 1) int32 (q15) or int64 joints; rests at zero |
/// | Workspace   | none                                                                                               |
/// | Latency     | not exact: the design's `{nominal, deviation}`; a `parallel` arm with it is aligned by its caller  |
/// | Tail        | the design's exact and practical tails, and its residue: its rows' bound floating, 0 fixed         |
/// | Formats     | float, double, q15, q31 and Q4.27, which is q31's integers                                         |
/// | Overflow    | fixed: a joint past its word wraps (`unchecked`, the default) or is clamped there (`saturates`)    |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add moves floating formats' last bits  |
/// | Limits      | not finite; cycles under flush-to-zero, within the residue; q15 joints wrap; q31 and q15 cycles    |
/// |             | a redesign under a live signal can leave the output wrong until a reset, wrapped or clamped; an    |
/// |             | order changed from odd to even is loud floating; float off at 1e-4 and at 20 Hz                    |
///
/// Its requirements, @reqref{CAT-BIQUAD-001} to @reqref{CAT-BIQUAD-025}, are in
/// `requirements/biquad.sdoc`, its limits @reqref{CAT-BIQUAD-010} to @reqref{CAT-BIQUAD-014},
/// @reqref{CAT-BIQUAD-016}, @reqref{CAT-BIQUAD-017}, @reqref{CAT-BIQUAD-020} and
/// @reqref{CAT-BIQUAD-023} to @reqref{CAT-BIQUAD-025}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_BIQUAD_H
#define CATENAE_BIQUAD_H

#include "catenae/biquad_design.h"
#include "catenae/compiler.h"
#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/iir_fixed.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// What a fixed-point section does with a value past its joint's word.
enum class biquad_overflow : std::uint8_t {
    unchecked, ///< nothing: in fixed point the joint wraps, as two's complement does
    saturates  ///< the joint is clamped to its word; fixed point only
};


/// A cascade of `Sections` biquads over a `port<S, Ch>`, from a design.
template <typename S, std::size_t Ch, std::size_t Sections = 1, biquad_overflow Overflow = biquad_overflow::unchecked>
class biquad : public one_to_one {
    static_assert(Ch >= 1, "catenae: a biquad has at least one channel");
    static_assert(format_traits<S>::is_fixed_point || Overflow == biquad_overflow::unchecked,
                  "catenae: a float or double biquad has no word to saturate; biquad_overflow::saturates is fixed "
                  "point's");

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

    /// The stage of the design `design_type::from_spec(spec)` makes, one section from the cookbook,
    /// or the designer's status. Outside the audio path.
    static expected<biquad, status> from_spec(const biquad_spec& spec) noexcept {
        return made<biquad>(design_type::from_spec(spec));
    }

    /// The stage of the design a caller's own sections make (`biquad_rows.h`), or the status.
    /// Outside the audio path.
    static expected<biquad, status> from_rows(const biquad_rows<Sections>& rows) noexcept {
        return made<biquad>(design_type::from_rows(rows));
    }

    /// The same with the latency stated by the caller.
    static expected<biquad, status> from_rows(const biquad_rows<Sections>& rows, stage_latency latency) noexcept {
        return made<biquad>(design_type::from_rows(rows, latency));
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
            check_audit(out.size() >= in.size(), check::index_out_of_range);
            if constexpr (!k_fixed) {
                check_audit(flush_to_zero_as_stated<value_type>(), check::flush_to_zero);
            }
        }
        const std::size_t frames = in.size() / Ch;
        if constexpr (k_fixed) {
            detail::biquad_fixed_block<value_type, Sections, Ch, Overflow == biquad_overflow::saturates>(
                m_design.table(), m_design.gain_shift(), st.z.data(), in.data(), frames, out.data());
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


template <typename S, std::size_t Ch, std::size_t Order, biquad_overflow Overflow = biquad_overflow::unchecked>
using butterworth =
    biquad<S, Ch, detail::butterworth_sections_of<Order>::k_value, Overflow>; ///< of order `Order`, 1 to 16

template <typename S, std::size_t Ch, std::size_t Sections, biquad_overflow Overflow>
struct is_stage<biquad<S, Ch, Sections, Overflow>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_BIQUAD_H
