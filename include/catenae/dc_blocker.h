/// @file dc_blocker.h
/// @brief `dc_blocker`: a zero at DC and a pole at R = 0.999, its gain 1 at Nyquist, a feedback
/// delay's default loop stage.
///
/// Each frame of each channel is y = (1 + R)/2 (x - x1) + R y1, R = 0.999 at every rate: a zero at
/// 1 and a pole at R (Smith, "Introduction to Digital Filters", 2007, the DC blocker), normalized by
/// (1 + R)/2 so that its gain at Nyquist is 1, the form of TapTools' delay. It needs no rate, and so
/// its corner moves with one: 1.59e-4 cycles a sample, 7.64 Hz at 48 kHz and 30.56 Hz at 192 kHz,
/// where a frequency within 3 dB of Nyquist's gain begins. A repeat of a feedback delay loses -0.59
/// dB at 20 Hz and -0.16 dB at 40 Hz at 48 kHz, -5.23 dB and -2.00 dB at 192 kHz. A recursion
/// delays each frequency its own way: its latency is nominal, the group delay at Nyquist,
/// (1 - R)/(2(1 + R)), and its deviation over the band within 3 dB is R/(1 - R^2), reached at the
/// corner. Its tail is the 13,809 frames R^n takes to fall to 1e-6 from a step within full scale,
/// and its residue 1e-6. Where the host does not flush to zero its state settles on a subnormal
/// after its input stops, and stays there.
///
/// | Contract   |                                                                                  |
/// |------------|----------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out                                                         |
/// | Ratio      | 1:1, in place, input group 1                                                     |
/// | Configured | nothing: R is 0.999 and its normalization (1 + R)/2                              |
/// | State      | each channel's last input and last output; at rest at zero                       |
/// | Workspace  | none                                                                             |
/// | Response   | 0 at DC, 1 at Nyquist; its corner 1.59e-4 cycles a sample                        |
/// | Latency    | not exact: nominal 2.5013e-4 frames, deviation 499.75 frames over its passband   |
/// | Tail       | 13,809 frames, exact and practical; residue 1e-6                                 |
/// | Formats    | float, double                                                                    |
/// | Limits     | its corner with the rate, a subnormal state without flush-to-zero                |
///
/// It assumes that `in` and `out` are one buffer or do not overlap. Its requirements,
/// @reqref{CAT-DC-BLOCKER-001} to @reqref{CAT-DC-BLOCKER-005}, are in `requirements/dc_blocker.sdoc`,
/// its limits @reqref{CAT-DC-BLOCKER-004} and @reqref{CAT-DC-BLOCKER-005}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DC_BLOCKER_H
#define CATENAE_DC_BLOCKER_H

#include "catenae/compiler.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// A DC blocker over `Ch` channels: y = (1 + R)/2 (x - x1) + R y1, R = 0.999.
template <typename S, std::size_t Ch>
class dc_blocker : public one_to_one {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: a DC blocker is in float or double");
    static_assert(Ch >= 1, "catenae: a DC blocker has at least one channel");

  public:
    using input_port  = port<S, Ch>;  ///< what it reads
    using output_port = port<S, Ch>;  ///< what it writes
    using workspace   = no_workspace; ///< nothing

    static constexpr bool  is_in_place       = true;  ///< in place
    static constexpr bool  rests_at_zero     = true;  ///< its rest is zero
    static constexpr bool  has_exact_latency = false; ///< a recursion delays each frequency its own way
    static constexpr ratio exact_latency{0, 1};

    /// R, the pole.
    static constexpr S pole = S(0.999);

    /// (1 + R)/2, its gain at Nyquist's normalization.
    static constexpr S normalization = (S{1} + pole) * S(0.5);

    /// Each channel's last input and last output.
    struct state {
        std::array<S, Ch> x1; ///< the last input
        std::array<S, Ch> y1; ///< the last output
    };

    /// Nominal, the group delay at Nyquist, (1 - R)/(2(1 + R)); its deviation over the band within
    /// 3 dB of Nyquist's gain, R/(1 - R^2), reached at the band's lower edge.
    static constexpr stage_latency latency() noexcept {
        return {2.5012506e-4f, 499.74987f};
    }

    /// The frames R^n takes to fall to 1e-6: ceil(ln 1e-6 / ln 0.999).
    static constexpr std::size_t tail_frames() noexcept {
        return 13809;
    }

    /// The same.
    static constexpr std::size_t practical_tail_frames() noexcept {
        return 13809;
    }

    /// What its state leaves past its tail, at most.
    static constexpr float flush_residue() noexcept {
        return 1.0e-6f;
    }

    /// Every frame through the recursion.
    std::size_t run(state& st, workspace&, span<const S> in, span<S> out) const noexcept {
        if constexpr (detail::k_audit_level) {
            check_audit(out.size() >= in.size(), check::index_out_of_range);
            check_audit(detail::flush_to_zero_as_stated<S>(), check::flush_to_zero);
        }
        const std::size_t frames = in.size() / Ch;
        for (std::size_t c = 0; c < Ch; ++c) {
            S x1 = st.x1[c];
            S y1 = st.y1[c];
            for (std::size_t f = 0; f < frames; ++f) {
                const S x         = in[(f * Ch) + c];
                const S y         = (normalization * (x - x1)) + (pole * y1);
                out[(f * Ch) + c] = y;
                x1                = x;
                y1                = y;
            }
            st.x1[c] = x1;
            st.y1[c] = y1;
        }
        return frames;
    }
};


template <typename S, std::size_t Ch>
struct is_stage<dc_blocker<S, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_DC_BLOCKER_H
