/// @file compressor.h
/// @brief `compressor`: a feed-forward compressor with a soft knee, its channels linked by their largest level.
///
/// A `compressor_design<S>` holds the gain computer and the smooth decoupled peak detector of
/// Giannoulis, Massberg and Reiss ("Digital Dynamic Range Compressor Design: A Tutorial and
/// Analysis", JAES 60(6), 2012), in nepers. Each frame's level x is the log of the largest
/// magnitude of its channels, at least 2^-32 (-192.7 dB), so every channel takes the same gain;
/// there is no side chain, the level being the input's own. The gain computer takes x to a
/// reduction r: 0 below the knee, which begins at -192 dB or above, so that silence is no
/// reduction, (1 - 1/R) (x - T) above it and the paper's quadratic across it. The detector smooths
/// r, y1 = max(r, aR y1 + (1 - aR) r), then y = aA y + (1 - aA) y1, each value below 2^-64 nepers
/// taken as 0, and the frame is multiplied by exp(M - y), M the make-up gain.
/// Floating, it works in S with the runtime's `log` and `exp` for S: the stage's own float sums
/// stay in float, and so do newlib's `logf` and `expf` where the FPU has single precision only (the
/// M4F, the M33); where it has double (the M55) they take the double path in hardware, and no image
/// links a software double.
///
/// In q15, q31 and Q4.27 the same equations run in integers, with no FPU and no libm: the level is
/// log2 of the largest magnitude in bits as Q8.24 against full scale (silence -32 bits), each
/// one-pole is y += (2^31 - alpha)(x - y) / 2^31 floored, toward less reduction, and the gain
/// 2^(M - y) is the integer log domain's Q4.27 (`detail/log_domain.h`), each sample one rounding of
/// its product, saturated. Below the knee with no make-up the output is the input, bit for bit. It
/// assumes a finite input: a caller who cannot vouch for its input puts `sanitize` before it.
///
/// | Contract    |                                                                                                |
/// |-------------|------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                       |
/// | Ratio       | 1:1, in place, input group 1 (frame-synchronous)                                               |
/// | Configured  | a `compressor_design<S>` by value (36 bytes in float); `set_design()` between calls            |
/// | Level       | the log of a frame's largest magnitude, at least 2^-32: one gain for every channel             |
/// | State       | the detector's y1 and y, nepers of reduction; rests at zero, no reduction                      |
/// | Workspace   | none                                                                                           |
/// | Latency     | exactly 0: the gain acts on the frame its level is taken from                                  |
/// | Tail        | 0 frames: silence in is silence out; residue 0                                                 |
/// | Formats     | float, double, q15, q31 and Q4.27                                                              |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add moves the detector's last bits |
/// | Limits      | a NaN sample, an infinite sample                                                               |
///
/// Its requirements, @reqref{CAT-COMPRESSOR-001} to @reqref{CAT-COMPRESSOR-007}, are in
/// `requirements/compressor.sdoc`, its limits @reqref{CAT-COMPRESSOR-006} and
/// @reqref{CAT-COMPRESSOR-007}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_COMPRESSOR_H
#define CATENAE_COMPRESSOR_H

#include <cmath>

#include "catenae/detail/dynamics_kernel.h"
#include "catenae/detail/made.h"
#include "catenae/dynamics_design.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// A feed-forward compressor over a `port<S, Ch>`, from a design.
template <typename S, std::size_t Ch>
class compressor : public one_to_one_immediate {
    static_assert(Ch >= 1, "catenae: a compressor has at least one channel");

  public:
    using input_port  = port<S, Ch>;          ///< what it reads
    using output_port = port<S, Ch>;          ///< what it writes
    using design_type = compressor_design<S>; ///< what it runs

  private:
    using value_type                 = storage_t<S>;
    using level_type                 = typename design_type::value_type;
    static constexpr bool k_is_fixed = format_traits<S>::is_fixed_point;

  public:
    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true; ///< no reduction

    /// The detector.
    struct state {
        level_type held;    ///< y1, the release stage
        level_type reduced; ///< y, the reduction applied, nepers
    };

    using workspace = no_workspace; ///< nothing

    /// A compressor running `design`.
    explicit constexpr compressor(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::make(spec)` makes, or the designer's status.
    /// Outside the audio path.
    static expected<compressor, status> make(const compressor_spec& spec) noexcept {
        return detail::made<compressor>(design_type::make(spec));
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

    /// Every frame times its gain.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
        const typename design_type::numbers_type& n      = m_design.numbers();
        const std::size_t                         frames = in.size() / Ch;
        level_type                                held   = st.held;    // locals: a store through
        level_type                                y      = st.reduced; // `out` may alias the state
        const value_type* const                   from   = in.data();
        value_type* const                         to     = out.data();
        for (std::size_t f = 0; f < frames; ++f) {
            if constexpr (k_is_fixed) {
                const std::int32_t x =
                    detail::frame_level_fixed<value_type, Ch, format_traits<S>::fraction_bits>(from + f * Ch);
                detail::detect_rise(detail::compressor_reduction(x, n), held, y, n);
                const std::int32_t g = detail::exp2_q4_27(n.makeup - y);
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[f * Ch + c] = detail::apply_q4_27(from[f * Ch + c], g);
                }
            }
            else {
                const level_type x = detail::frame_level<value_type, Ch>(from + f * Ch);
                detail::detect_rise(detail::compressor_reduction(x, n), held, y, n);
                const level_type g = std::exp(n.makeup - y);
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[f * Ch + c] = from[f * Ch + c] * g;
                }
            }
        }
        st.held    = held;
        st.reduced = y;
        return frames;
    }

  private:
    design_type m_design;
};


template <typename S, std::size_t Ch>
struct is_stage<compressor<S, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_COMPRESSOR_H
