/// @file convert.h
/// @brief `convert`: one sample format to another, with its numeric contract.
///
/// A `convert<From, To, Ch>` writes every value of a `port<From, Ch>` in format `To`, among float,
/// q15, q31, Q4.27 and Q7.24, by `std::transform` with one converter for each pair of formats. A value is
/// rounded once: into a fixed format half up, by adding half an LSB and taking the floor, and into
/// float by the target's integer conversion, to nearest with ties to even. Between fixed formats a
/// wider fraction is an exact shift and a narrower one rounds half up. Every conversion into a
/// fixed format saturates at its limits, and NaN converts to 0, so no input is undefined.
///
/// | Contract   |                                                                                        |
/// |------------|----------------------------------------------------------------------------------------|
/// | Ports      | `port<From, Ch>` in, `port<To, Ch>` out                                                |
/// | Ratio      | 1:1, input group 1; not in place, the two ports differ                                 |
/// | Configured | by nothing: the formats are its type                                                   |
/// | State      | none (`rests_at_zero`)                                                                 |
/// | Workspace  | none                                                                                   |
/// | Latency    | exactly 0                                                                              |
/// | Tail       | 0 frames                                                                               |
/// | Formats    | among float, q15, q31, Q4.27 and Q7.24, in either direction                            |
/// | Scale      | x in [-1, 1) is x x 2^15 in q15 and x x 2^31 in q31; Q4.27 is x x 2^27 over [-16, 16)  |
/// | Q7.24      | x x 2^24 over [-128, 128): octaves, or a q31 signal made a control of them             |
/// | Rounding   | once: half up into a fixed format (add half an LSB, floor); to nearest even into float |
/// | Saturation | at the format's limits: q15 and q31 at +-1.0, Q4.27 at +-16, Q7.24 at +-128; NaN to 0  |
///
/// Its requirements, @reqref{CAT-CONVERT-002} to @reqref{CAT-CONVERT-006}, are in
/// `requirements/convert.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_CONVERT_H
#define CATENAE_CONVERT_H

#include "catenae/detail/shift.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    template <typename S>
    inline constexpr bool k_converts =
        std::is_same<S, float>::value || std::is_same<S, q15>::value || std::is_same<S, q31>::value
        || std::is_same<S, q4_27>::value || std::is_same<S, q7_24>::value;

    /// floor(v + 1/2) for a float below 2^31 in magnitude, exactly: v + 0.5f can round,
    /// so the fraction is taken apart first (v less its truncation is exact). The
    /// truncation is to 32 bits, which hold it: a single-precision FPU converts float to
    /// and from int32 in one instruction each, where a 64-bit conversion is a libgcc
    /// routine that runs in software double on the Cortex-M, where the float profile stays on
    /// the single-precision FPU (the link-stage gate's C1 probe refused it).
    inline std::int64_t round_half_up(float v) noexcept {
        const auto  whole = static_cast<std::int32_t>(v); // truncates toward zero
        const float frac  = v - static_cast<float>(whole);
        if (frac >= 0.5f) {
            return whole + 1;
        }
        if (frac < -0.5f) {
            return whole - 1;
        }
        return whole;
    }

    /// One value of format From as format To.
    template <typename From, typename To>
    struct converter;

    /// float into a fixed format: scaled, rounded half up once, saturated; NaN to 0.
    template <typename St, int F>
    struct converter<float, fixed<St, F>> {
        St operator()(float x) const noexcept {
            constexpr float scale = static_cast<float>(shift_left(std::int64_t{1}, F));
            // The format's limits, as floats: exact powers of two.
            constexpr float top = static_cast<float>(shift_left(std::int64_t{1}, std::numeric_limits<St>::digits));
            const float     v   = x * scale;
            if (v >= top) {
                return std::numeric_limits<St>::max();
            }
            if (v <= -top) {
                return std::numeric_limits<St>::min();
            }
            if (!(v > -top)) {
                return St{0}; // NaN fails every comparison
            }
            return clamp_sat<St>(round_half_up(v));
        }
    };

    /// A fixed format into float: one rounding, by the integer conversion.
    template <typename St, int F>
    struct converter<fixed<St, F>, float> {
        float operator()(St x) const noexcept {
            constexpr float unit = 1.0f / static_cast<float>(shift_left(std::int64_t{1}, F));
            return static_cast<float>(x) * unit;
        }
    };

    /// Between fixed formats: an exact shift up, a half-up shift down, saturated.
    template <typename St1, int F1, typename St2, int F2>
    struct converter<fixed<St1, F1>, fixed<St2, F2>> {
        St2 operator()(St1 x) const noexcept {
            const std::int64_t wide = x;
            if constexpr (F2 >= F1) {
                return clamp_sat<St2>(shift_left(wide, F2 - F1));
            }
            else {
                constexpr int d = F1 - F2;
                return clamp_sat<St2>(shift_right(wide + shift_left(std::int64_t{1}, d - 1), d));
            }
        }
    };

} // namespace detail


/// Every value of a `port<From, Ch>` in format To.
template <typename From, typename To, std::size_t Ch>
class convert : public one_to_one_immediate {
    static_assert(detail::k_converts<From> && detail::k_converts<To>,
                  "catenae: convert is among float, q15, q31, Q4.27 and Q7.24 (D29)");
    static_assert(!std::is_same<From, To>::value, "catenae: convert is between two different formats");

  public:
    using input_port  = port<From, Ch>; ///< what it reads
    using output_port = port<To, Ch>;   ///< what it writes

    static constexpr bool is_in_place   = false;
    static constexpr bool rests_at_zero = true; ///< it remembers nothing

    /// Nothing.
    struct state {};

    using workspace = no_workspace; ///< nothing

    /// Each value converted.
    std::size_t run(state&, workspace&, typename input_port::input_view in,
                    typename output_port::output_view out) const noexcept {
        std::transform(in.begin(), in.end(), out.begin(), detail::converter<From, To>{});
        return in.size() / Ch;
    }

    /// One value converted, by the contract above.
    static storage_t<To> value(storage_t<From> x) noexcept {
        return detail::converter<From, To>{}(x);
    }
};


template <typename From, typename To, std::size_t Ch>
struct is_stage<convert<From, To, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_CONVERT_H
