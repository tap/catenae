/// @file octaves_to_frequency.h
/// @brief `octaves_to_frequency`: a control in octaves about Nyquist as a frequency, c = 2^o.
///
/// `octaves_to_frequency<S>` reads a control of octaves, o = log2 c with 0 at Nyquist, and writes
/// the frequency c = 2 f / fs it names, one frame for each, so a chain that makes a control reads
/// as what it does: `emit(tone) | gain | offset | octaves_to_frequency`. Its output is a control,
/// which the caller gives a filter's chain as `control<cutoff, unit::frequency>(buffer)`: a further
/// pipe joins it to an audio input of one channel, as a plain signal. In Q7.24 it is the log
/// domain's 2^o rounded once to q31 (`exp2_q31`), in integers. In `float` it is the log domain's
/// quotient by Horner in the type, and in `double` a quotient of degree 10, each with o's whole
/// part as the exponent and no call into the maths library. In `float` and `double` an o that is not
/// a number, told by its bits, gives one that is not; 0 and above give 1, Nyquist; and an o whose
/// 2^o is below the type's smallest normal number gives 0, so no result is subnormal.
///
/// | Contract    |                                                                                         |
/// |-------------|-----------------------------------------------------------------------------------------|
/// | Ports       | `control_port_for<S, unit::octaves>` in, `control_port_for<S, unit::frequency>` out     |
/// | Ratio       | 1:1, input group 1; not in place, the two ports differ                                  |
/// | Configured  | by nothing: the format is its type                                                      |
/// | State       | none (`rests_at_zero`)                                                                  |
/// | Workspace   | none                                                                                    |
/// | Latency     | exactly 0                                                                               |
/// | Tail        | 0 frames                                                                                |
/// | Formats     | float, double, and Q7.24 in with q31 out                                                |
/// | Q7.24       | within 16 of q31's last bit of 2^o; 1 at -31 and -32 octaves, 0 below; 2^31 - 1 from 0  |
/// | float       | within 2 of 2^-24 of 2^o from -18 octaves up; 0 below -126; 1 from 0                    |
/// | double      | within 2 of 2^-53 of 2^o from -18 octaves up; 0 below -1022; 1 from 0                   |
/// | Monotone    | a result never falls as o rises, in every format                                        |
/// | Arithmetic  | no call into the maths library; Q7.24 in integers alone                                 |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add can move a result's ULP |
/// | Limits      | a negative frequency, which octaves cannot name                                         |
///
/// Its requirements, @reqref{CAT-OCTAVES-001} to @reqref{CAT-OCTAVES-006}, are in
/// `requirements/octaves_to_frequency.sdoc`, its limit @reqref{CAT-OCTAVES-006}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_OCTAVES_TO_FREQUENCY_H
#define CATENAE_OCTAVES_TO_FREQUENCY_H

#include "catenae/detail/control_tables.h"
#include "catenae/detail/log_domain.h"
#include "catenae/sanitize.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The log domain's quotient r in float, c[0] first: each Q2.30 word as a float, scaled exactly.
    inline constexpr std::array<float, 6> k_exp2_quotient_f32 = {{
        static_cast<float>(k_exp2_quotient[0]) * (1.0f / 1073741824.0f),
        static_cast<float>(k_exp2_quotient[1]) * (1.0f / 1073741824.0f),
        static_cast<float>(k_exp2_quotient[2]) * (1.0f / 1073741824.0f),
        static_cast<float>(k_exp2_quotient[3]) * (1.0f / 1073741824.0f),
        static_cast<float>(k_exp2_quotient[4]) * (1.0f / 1073741824.0f),
        static_cast<float>(k_exp2_quotient[5]) * (1.0f / 1073741824.0f),
    }};

    /// What a floating `octaves_to_frequency` evaluates: the quotient, the exponent's bias and
    /// field, and the lowest whole o whose 2^o is normal.
    template <typename T>
    struct octaves_float;

    template <>
    struct octaves_float<float> {
        static constexpr const std::array<float, 6>& k_quotient = k_exp2_quotient_f32;
        static constexpr std::int32_t                k_bias     = 127;
        static constexpr unsigned                    k_shift    = 23;
    };

    template <>
    struct octaves_float<double> {
        static constexpr const std::array<double, 11>& k_quotient = k_exp2_quotient_f64;
        static constexpr std::int32_t                  k_bias     = 1023;
        static constexpr unsigned                      k_shift    = 52;
    };

    /// 2^o in T, float or double, by the quotient with o's whole part as the exponent: o itself
    /// where it is not a number, 1 from 0 up, and 0 where 2^o is below T's smallest normal number.
    template <typename T>
    T octaves_to_frequency_value(T o) noexcept {
        using fields = ieee_fields<T>;
        using form   = octaves_float<T>;
        typename fields::bits bits;
        std::memcpy(&bits, &o, sizeof bits); // a bit cast (DEV-006)
        if ((bits & fields::k_magnitude) > fields::k_exponent) {
            return o; // not a number, told by its bits under any flags
        }
        if (!(o < T{0})) {
            return T{1};
        }
        if (o < static_cast<T>(1 - form::k_bias)) {
            return T{0};
        }
        const auto  whole = static_cast<std::int32_t>(o); // toward zero
        const auto  n     = whole - (o < static_cast<T>(whole) ? 1 : 0);
        const T     f     = o - static_cast<T>(n);
        const auto& r     = form::k_quotient;
        T           acc   = r[r.size() - 1];
        for (std::size_t i = r.size() - 1; i-- > 0;) {
            acc = r[i] + acc * f;
        }
        const auto field = static_cast<typename fields::bits>(n + form::k_bias) << form::k_shift;
        T          scale;
        std::memcpy(&scale, &field, sizeof scale); // 2^n, a bit cast (DEV-006)
        return (T{1} + f * acc) * scale;
    }

} // namespace detail


/// A control of octaves about Nyquist as the frequency it names, c = 2^o.
template <typename S>
class octaves_to_frequency : public one_to_one_immediate {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q7_24>::value,
                  "catenae: octaves_to_frequency takes float, double or q7_24");

  public:
    using input_port  = control_port_for<S, unit::octaves>;   ///< o = log2 c, 0 at Nyquist
    using output_port = control_port_for<S, unit::frequency>; ///< c = 2 f / fs; q31 from Q7.24

    static constexpr bool is_in_place   = false;
    static constexpr bool rests_at_zero = true; ///< it remembers nothing

    /// Nothing.
    struct state {};

    using workspace = no_workspace; ///< nothing

    /// Each frame's octaves as a frequency.
    std::size_t run(state&, workspace&, typename input_port::input_view in,
                    typename output_port::output_view out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = value(in[i]);
        }
        return in.size();
    }

    /// One frame's octaves as a frequency, by the contract above.
    static typename output_port::value_type value(typename input_port::value_type o) noexcept {
        if constexpr (std::is_same<S, q7_24>::value) {
            return detail::exp2_q31(o);
        }
        else {
            return detail::octaves_to_frequency_value(o);
        }
    }
};


template <typename S>
struct is_stage<octaves_to_frequency<S>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_OCTAVES_TO_FREQUENCY_H
