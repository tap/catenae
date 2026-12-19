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
/// after its input stops, and stays there. In q15, q31 and Q4.27 it is one section of the fixed
/// biquad kernel (`detail/iir_fixed.h`): (1 + R)/2 and R in Q2.30, 1073204953 and 1072668082, the
/// joints the kernel's, the section truncated toward zero and the output rounded half up and
/// saturated; R's rounding to Q2.30, 1.6e-10, moves a step's response by up to 130 of q31's last
/// bit, and its state comes to rest at zero after its input stops.
///
/// | Contract   |                                                                                  |
/// |------------|----------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out                                                         |
/// | Ratio      | 1:1, in place, input group 1                                                     |
/// | Configured | nothing: R is 0.999 and its normalization (1 + R)/2                              |
/// | State      | each channel's last input and last output, joints in fixed point; rest at zero   |
/// | Workspace  | none                                                                             |
/// | Response   | 0 at DC, 1 at Nyquist; its corner 1.59e-4 cycles a sample                        |
/// | Latency    | not exact: nominal 2.5013e-4 frames, deviation 499.75 frames over its passband   |
/// | Tail       | 13,809 frames, exact and practical; residue 1e-6                                 |
/// | Formats    | float, double, q15, q31, Q4.27                                                   |
/// | Limits     | its corner with the rate, a subnormal state without flush-to-zero                |
///
/// It assumes that `in` and `out` are one buffer or do not overlap. Its requirements,
/// @reqref{CAT-DC-BLOCKER-001} to @reqref{CAT-DC-BLOCKER-007}, are in `requirements/dc_blocker.sdoc`,
/// its limits @reqref{CAT-DC-BLOCKER-004}, @reqref{CAT-DC-BLOCKER-005} and @reqref{CAT-DC-BLOCKER-007}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DC_BLOCKER_H
#define CATENAE_DC_BLOCKER_H

#include "catenae/compiler.h"
#include "catenae/detail/iir_fixed.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// A DC blocker over `Ch` channels: y = (1 + R)/2 (x - x1) + R y1, R = 0.999.
template <typename S, std::size_t Ch>
class dc_blocker : public one_to_one {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                  "catenae: a DC blocker is in float, double, q15, q31 or Q4.27");

    static constexpr bool k_fixed = format_traits<S>::is_fixed_point;
    static_assert(Ch >= 1, "catenae: a DC blocker has at least one channel");

  public:
    using input_port  = port<S, Ch>;                              ///< what it reads
    using output_port = port<S, Ch>;                              ///< what it writes
    using workspace   = no_workspace;                             ///< nothing
    using value_type  = storage_t<S>;                             ///< a sample
    using joint_type  = typename detail::biquad_history<S>::type; ///< a sample, or the kernel's joint

    static constexpr bool  is_in_place       = true;  ///< in place
    static constexpr bool  rests_at_zero     = true;  ///< its rest is zero
    static constexpr bool  has_exact_latency = false; ///< a recursion delays each frequency its own way
    static constexpr ratio exact_latency{0, 1};

    /// R, the pole, in Q2.30 in fixed point: 0.999 2^30 rounded once.
    static constexpr std::int32_t pole_q30 = 1072668082;

    /// (1 + R)/2 in Q2.30 in fixed point: 0.9995 2^30 rounded once.
    static constexpr std::int32_t normalization_q30 = 1073204953;

    /// Each channel's last input and last output, in fixed point as the kernel's joints.
    struct state {
        std::array<joint_type, Ch> x1; ///< the last input
        std::array<joint_type, Ch> y1; ///< the last output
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
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        if constexpr (detail::k_audit_level) {
            check_audit(out.size() >= in.size(), check::index_out_of_range);
            check_audit(detail::flush_to_zero_as_stated<S>(), check::flush_to_zero);
        }
        const std::size_t frames = in.size() / Ch;
        for (std::size_t c = 0; c < Ch; ++c) {
            joint_type x1 = st.x1[c];
            joint_type y1 = st.y1[c];
            for (std::size_t f = 0; f < frames; ++f) {
                const value_type x = in[(f * Ch) + c];
                if constexpr (k_fixed) {
                    using ladder       = detail::iir_ladder<value_type>;
                    const joint_type v = ladder::input(x);
                    const joint_type y =
                        ladder::section(v, x1, 0, y1, 0, normalization_q30, -normalization_q30, 0, pole_q30, 0);
                    out[(f * Ch) + c] = ladder::output(y, 0);
                    x1                = v;
                    y1                = y;
                }
                else {
                    const S y         = (k_normalization * (x - x1)) + (k_pole * y1);
                    out[(f * Ch) + c] = y;
                    x1                = x;
                    y1                = y;
                }
            }
            st.x1[c] = x1;
            st.y1[c] = y1;
        }
        return frames;
    }

  private:
    using floating = std::conditional_t<k_fixed, float, S>;

    /// R and (1 + R)/2 in the format, where it floats.
    static constexpr floating k_pole          = floating(0.999);
    static constexpr floating k_normalization = (floating{1} + k_pole) * floating(0.5);
};


template <typename S, std::size_t Ch>
struct is_stage<dc_blocker<S, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_DC_BLOCKER_H
