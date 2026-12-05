/// @file sanitize.h
/// @brief `sanitize`: every sample a later stage can trust, for a caller who cannot vouch for its input.
///
/// `sanitize<S, Ch>` replaces every NaN, infinity and subnormal with +0 and passes every other
/// value unchanged. A sample's content is no stage's precondition, any bytes being a valid sample,
/// so a caller who cannot vouch for its input puts a `sanitize` first. It reads each sample's
/// exponent field through its bits, so its result is the same whatever the host's flush-to-zero and
/// denormals-are-zero settings.
///
/// | Contract   |                                                                |
/// |------------|----------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out, S float or double                    |
/// | Ratio      | 1:1, in place, input group 1 (frame-synchronous)               |
/// | Configured | by nothing: the format and the channel count are its type      |
/// | Replaces   | NaN, +infinity, -infinity and every subnormal with +0          |
/// | Keeps      | every finite normal value and both zeros, bit for bit          |
/// | State      | none (`rests_at_zero`)                                         |
/// | Workspace  | none                                                           |
/// | Latency    | exactly 0                                                      |
/// | Tail       | 0 frames                                                       |
/// | Formats    | float and double: a fixed-point value is always a valid sample |
/// | Limits     | none                                                           |
///
/// Its requirements, @reqref{CAT-SANITIZE-001} and @reqref{CAT-SANITIZE-002}, are in
/// `requirements/sanitize.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SANITIZE_H
#define CATENAE_SANITIZE_H

#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The bits of an IEEE 754 binary32 or binary64 value, and its exponent field and
    /// magnitude within them.
    template <typename S>
    struct ieee_fields;

    template <>
    struct ieee_fields<float> {
        using bits                        = std::uint32_t;
        static constexpr bits k_exponent  = 0x7F800000u;
        static constexpr bits k_magnitude = 0x7FFFFFFFu;
    };

    template <>
    struct ieee_fields<double> {
        using bits                        = std::uint64_t;
        static constexpr bits k_exponent  = 0x7FF0000000000000u;
        static constexpr bits k_magnitude = 0x7FFFFFFFFFFFFFFFu;
    };

    static_assert(sizeof(float) == 4 && sizeof(double) == 8 && std::numeric_limits<float>::is_iec559
                      && std::numeric_limits<double>::is_iec559,
                  "catenae: float and double are IEEE 754 binary32 and binary64");

} // namespace detail


/// Every NaN, infinity and subnormal of a `port<S, Ch>` replaced with zero.
template <typename S, std::size_t Ch>
class sanitize : public one_to_one_immediate {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: sanitize is for float and double: a fixed-point value is always valid");

  public:
    using input_port  = port<S, Ch>; ///< what it reads
    using output_port = port<S, Ch>; ///< what it writes

    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true; ///< it remembers nothing

    /// Nothing.
    struct state {};

    using workspace = no_workspace; ///< nothing

    /// Every sample, made one a later stage can trust.
    std::size_t run(state&, workspace&, span<const S> in, span<S> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = value(in[i]);
        }
        return in.size() / Ch;
    }

    /// One sample: +0 for a NaN, an infinity or a subnormal; itself otherwise.
    static S value(S x) noexcept {
        bits_t bits;
        std::memcpy(&bits, &x, sizeof bits); // a bit cast (DEV-006)
        const bits_t exponent = bits & k_exponent;
        const bool   special  = exponent == k_exponent;                     // NaN or infinity
        const bool   tiny     = exponent == 0 && (bits & k_magnitude) != 0; // subnormal
        return special || tiny ? S{0} : x;
    }

  private:
    using bits_t                        = typename detail::ieee_fields<S>::bits;
    static constexpr bits_t k_exponent  = detail::ieee_fields<S>::k_exponent;
    static constexpr bits_t k_magnitude = detail::ieee_fields<S>::k_magnitude;
};


template <typename S, std::size_t Ch>
struct is_stage<sanitize<S, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_SANITIZE_H
