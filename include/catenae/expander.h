/// @file expander.h
/// @brief `expander`: a downward expander, at a ratio of infinity a gate, with a range and a
/// hold, its channels linked by their largest level, from a design (PLAN.md 2).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out                                                     |
/// | Ratio      | 1:1, in place, input group 1 (frame-synchronous)                             |
/// | Configured | an `expander_design<S>` by value (40 bytes in float); `set_design()` between |
/// |            | calls                                                                        |
/// | State      | the detector's y1 and y, nepers of reduction, and the frames of hold left    |
/// | Rest       | closed: y1 and y at the design's range, no hold (`reset`, not zero)          |
/// | Workspace  | none                                                                         |
/// | Level      | per frame, the log of the largest magnitude of its channels, at least 2^-32  |
/// |            | (-192.7 dB): one level, so every channel takes the same gain                 |
/// | Gain       | the reduction r(x) of the gain computer (`expander_design`'s card), at most  |
/// |            | the range, then the mirror of the smooth decoupled detector: a fall in r     |
/// |            | sets y1 = r and restarts the hold; a rise waits out the hold, then          |
/// |            | y1 = aR y1 + (1 - aR) r; y = aA y + (1 - aA) y1; each value below 2^-64     |
/// |            | nepers taken as 0; the frame times exp(-y) (Reiss and McPherson, "Audio      |
/// |            | Effects", 2014, ch. 6; Giannoulis, Massberg and Reiss, JAES 60(6), 2012)     |
/// | Arithmetic | in S, with the runtime's `log` and `exp` for S; the stage's own float sums   |
/// |            | stay in float, and where the FPU has single precision only (M4F, M33)        |
/// |            | newlib's `logf` and `expf` do too; where it has double (the M55) they take   |
/// |            | the double path in hardware; no image links a software double               |
/// | Latency    | exactly 0: the gain acts on the frame its level is taken from                 |
/// | Tail       | 0 frames: silence in is silence out                                          |
/// | Limits     | a NaN sample is passed through and not read as a level; open, the output is  |
/// |            | the input bit for bit once y has come to rest at 0; at a ratio of infinity   |
/// |            | the static curve steps from 0 to the range at T + W/2, and a level within    |
/// |            | rounding of the step may fall on either side                                 |
/// | Fixed point| q15, q31 and Q4.27 run the same equations in integers, as `compressor`'s card |
/// |            | states: levels in bits as Q8.24, one-poles floored toward less reduction, the |
/// |            | gain 2^-y exp2's Q4.27; open, at rest, the output is the input bit for bit    |
/// | Formats    | float, double, q15, q31 and Q4.27                                            |
/// | Contraction| pinned at contraction off; a header template, it compiles under the caller's |
/// |            | flags, where a fused multiply-add moves the detector's last bits             |
/// | Rationale  | D12, D24, D37, D47, D49, PLAN.md 2                                           |
///
/// @req{CAT-EXPANDER-001} From reset each frame is multiplied by exp(-y), y the detector's value
/// after the frame's reduction, by the card's equations in order; every channel takes the same
/// gain, in place or not, and the output is the same bits for any chunking.
/// @req{CAT-EXPANDER-002} Settled on a steady level, its output level is the gain computer's
/// static curve: unity above the knee, the ratio below it, the quadratic across it, never cut
/// by more than the range; at a ratio of infinity it is a gate, cutting by the range below.
/// @req{CAT-EXPANDER-003} After the level falls, the reduction does not rise for the hold's
/// frames; from reset the stage is closed; its exact latency is 0 and its tail 0.
/// @req{CAT-EXPANDER-004} A design set between calls applies from the next call to the state as
/// it stands.
/// @req{CAT-EXPANDER-005} The float stage follows the double one within the bound its battery
/// states; in q15, q31 and Q4.27 the stage runs the card's integer equations, and follows the
/// double stage within the bounds its battery states.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_EXPANDER_H
#define CATENAE_EXPANDER_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/chain.h" // so that a | b composes what this header declares
#include "catenae/check.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/convert.h"
#include "catenae/detail/dynamics_kernel.h"
#include "catenae/dynamics_design.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// @brief A downward expander over a `port<S, Ch>`, from a design.
        template <typename S, std::size_t Ch>
        class basic_expander {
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
            static constexpr ratio       rate_ratio{1, 1};      ///< 1:1
            static constexpr std::size_t input_group = 1;       ///< frame by frame
            static constexpr ratio       max_shortfall{0, 1};   ///< never behind
            static constexpr ratio       max_lead{0, 1};        ///< never ahead
            static constexpr std::size_t output_quantum    = 1; ///< a frame at a time
            static constexpr bool        is_in_place       = true;
            static constexpr bool        has_exact_latency = true;
            static constexpr ratio       exact_latency{0, 1};

            /// The detector and its hold.
            struct state {
                level_type    held;    ///< y1, the release stage
                level_type    reduced; ///< y, the reduction applied, nepers
                std::uint32_t hold;    ///< frames before a rise in y1 may begin
            };
            using workspace = no_workspace; ///< nothing

            /// An expander running `design`.
            explicit constexpr basic_expander(const design_type& design) noexcept
                : m_design(design) {}

            /// The design it runs.
            constexpr const design_type& design() const noexcept { return m_design; }
            /// A new design, applied from the next run() to the state as it stands. Between calls
            /// only; it cannot fail.
            constexpr void set_design(const design_type& design) noexcept { m_design = design; }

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

            /// n frames in, n out.
            static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept { return n; }
            /// k frames out need k in.
            static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept { return k; }
            /// n, from any state.
            static constexpr std::size_t max_outputs_for(std::size_t n) noexcept { return n; }
            /// None.
            stage_latency latency() const noexcept { return {0.0f, 0.0f}; }
            /// None: silence in is silence out.
            std::size_t tail_frames() const noexcept { return 0; }
            /// None.
            std::size_t practical_tail_frames() const noexcept { return 0; }
            /// None.
            float flush_residue() const noexcept { return 0.0f; }

          private:
            design_type m_design;
        };

        template <std::size_t Ch>
        using expander = basic_expander<float, Ch>; ///< in float (D24)
        template <std::size_t Ch>
        using expander_f64 = basic_expander<double, Ch>; ///< in double
        template <std::size_t Ch>
        using expander_q15 = basic_expander<q15, Ch>; ///< in Q15
        template <std::size_t Ch>
        using expander_q31 = basic_expander<q31, Ch>; ///< in Q31
        template <std::size_t Ch>
        using expander_q4_27 = basic_expander<q4_27, Ch>; ///< in Q4.27

        template <typename S, std::size_t Ch>
        struct is_stage<basic_expander<S, Ch>> : std::true_type {};

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_EXPANDER_H
