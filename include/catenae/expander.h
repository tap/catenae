/// @file expander.h
/// @brief `expander`: a downward expander, at a ratio of infinity a gate, with a range and a hold.
///
/// An `expander_design<S>` holds a gain computer and a detector in nepers, after Reiss and
/// McPherson ("Audio Effects", 2014, ch. 6) and Giannoulis, Massberg and Reiss (JAES 60(6), 2012).
/// Each frame's level x is the log of the largest magnitude of its channels, at least 2^-32
/// (-192.7 dB), so every channel takes the same gain. The gain computer takes x to a reduction r,
/// at most the range: 0 above the knee, (R - 1) (T - x) below it and the quadratic across it; at a
/// ratio of infinity, the range wherever x is below the knee's top. The detector is the mirror of
/// the compressor's smooth decoupled peak detector: a fall in r sets y1 = r and restarts the hold;
/// a rise waits out the hold, then y1 = aR y1 + (1 - aR) r; y = aA y + (1 - aA) y1; each value
/// below 2^-64 nepers is taken as 0; and the frame is multiplied by exp(-y). From reset it is
/// closed, y1 and y at the range. Floating, it works in S with the runtime's `log` and `exp` for S:
/// the stage's own float sums stay in float, and so do newlib's `logf` and `expf` where the FPU has
/// single precision only (the M4F, the M33); where it has double (the M55) they take the double
/// path in hardware, and no image links a software double.
///
/// In q15, q31 and Q4.27 the same equations run in integers, as in `compressor`: levels in bits as
/// Q8.24, one-poles floored toward less reduction, and the gain 2^-y the integer log domain's
/// Q4.27; open and at rest, the output is the input bit for bit. It assumes a finite input: a
/// caller who cannot vouch for its input puts `sanitize` before it.
///
/// | Contract    |                                                                                                |
/// |-------------|------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                       |
/// | Ratio       | 1:1, in place, input group 1 (frame-synchronous)                                               |
/// | Configured  | an `expander_design<S>` by value (40 bytes in float); `set_design()` between calls             |
/// | Level       | the log of a frame's largest magnitude, at least 2^-32: one gain for every channel             |
/// | State       | the detector's y1 and y, nepers of reduction, and the frames of hold left                      |
/// | Rest        | closed: y1 and y at the design's range, no hold (`reset`, not zero)                            |
/// | Workspace   | none                                                                                           |
/// | Latency     | exactly 0: the gain acts on the frame its level is taken from                                  |
/// | Tail        | 0 frames: silence in is silence out; residue 0                                                 |
/// | Formats     | float, double, q15, q31 and Q4.27                                                              |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add moves the detector's last bits |
/// | Limits      | a NaN sample; open, the input bit for bit only once at rest; a gate's step, within rounding    |
///
/// Its requirements, @reqref{CAT-EXPANDER-001} to @reqref{CAT-EXPANDER-008}, are in
/// `requirements/expander.sdoc`, its three limits @reqref{CAT-EXPANDER-006} to
/// @reqref{CAT-EXPANDER-008}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_EXPANDER_H
#define CATENAE_EXPANDER_H

#include <cmath>

#include "catenae/detail/dynamics_kernel.h"
#include "catenae/detail/made.h"
#include "catenae/dynamics_design.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// A downward expander over a `port<S, Ch>`, from a design.
template <typename S, std::size_t Ch>
class expander : public one_to_one_immediate {
    static_assert(Ch >= 1, "catenae: an expander has at least one channel");

  public:
    using input_port  = port<S, Ch>;        ///< what it reads
    using output_port = port<S, Ch>;        ///< what it writes
    using design_type = expander_design<S>; ///< what it runs

  private:
    using value_type                 = storage_t<S>;
    using level_type                 = typename design_type::value_type;
    static constexpr bool k_is_fixed = format_traits<S>::is_fixed_point;

  public:
    static constexpr bool is_in_place = true;

    /// The detector and its hold.
    struct state {
        level_type    held;    ///< y1, the release stage
        level_type    reduced; ///< y, the reduction applied, nepers
        std::uint32_t hold;    ///< frames before a rise in y1 may begin
    };

    using workspace = no_workspace; ///< nothing

    /// An expander running `design`.
    explicit constexpr expander(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::make(spec)` makes, or the designer's status.
    /// Outside the audio path.
    static expected<expander, status> make(const expander_spec& spec) noexcept {
        return detail::made<expander>(design_type::make(spec));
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

    /// Closed: the reduction at the range, no hold running.
    void reset(state& st) const noexcept {
        st.held    = m_design.numbers().range;
        st.reduced = m_design.numbers().range;
        st.hold    = 0;
    }

    /// Every frame times its gain.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
        const typename design_type::numbers_type& n      = m_design.numbers();
        const std::size_t                         frames = in.size() / Ch;
        level_type                                held   = st.held;    // locals: a store through
        level_type                                y      = st.reduced; // `out` may alias the state
        std::uint32_t                             hold   = st.hold;
        const value_type* const                   from   = in.data();
        value_type* const                         to     = out.data();
        for (std::size_t f = 0; f < frames; ++f) {
            if constexpr (k_is_fixed) {
                const std::int32_t x =
                    detail::frame_level_fixed<value_type, Ch, format_traits<S>::fraction_bits>(from + f * Ch);
                detail::detect_fall(detail::expander_reduction(x, n), held, y, hold, n);
                const std::int32_t g = detail::exp2_q4_27(-y);
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[f * Ch + c] = detail::apply_q4_27(from[f * Ch + c], g);
                }
            }
            else {
                const level_type x = detail::frame_level<value_type, Ch>(from + f * Ch);
                detail::detect_fall(detail::expander_reduction(x, n), held, y, hold, n);
                const level_type g = std::exp(-y);
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[f * Ch + c] = from[f * Ch + c] * g;
                }
            }
        }
        st.held    = held;
        st.reduced = y;
        st.hold    = hold;
        return frames;
    }

  private:
    design_type m_design;
};


template <typename S, std::size_t Ch>
struct is_stage<expander<S, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_EXPANDER_H
