/// @file iir_fixed.h
/// @brief The fixed-point biquad cascade, one frame at a time and over a buffer: an integer kernel.
///
/// It runs under `biquad`, `butterworth` and the loudness meter's K-weighting. Each of
/// K sections of (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2), in order, runs in direct
/// form I with shared joints: section i reads joint i, its input, and writes joint i + 1, its
/// output, y = trunc((b0 v + b1 v1 + b2 v2 - a1 y1 - a2 y2) / 2^30), toward zero. The Q15 ladder
/// stores 16 bits: its joints are int32 in Q2.29, the word holding 4 full scales; the input is
/// taken as x 2^14, and each product int32 x int32 in 64 bits, the five summed modulo 2^64. The
/// Q31 ladder stores 32 bits: its joints are int64 in Q2.60, the word holding 8 full scales (a
/// biquad has no difference node for DspTap's spare top bit); the input is taken as x 2^29, and
/// each product int32 x int64 is 96 bits, formed exactly from two 32 x 32 multiplies, the five
/// summed modulo 2^96. Each ladder rounds once, at the section's output. The output is the last
/// joint times 2^k, the design's gain shift k of 0 to 3, leaving its Q2.x once, rounded half up
/// and saturated to storage: the only saturation. Inside, a joint past its word wraps and is fed
/// back so; the design's scaling keeps a full-scale sine's within 4 full scales in the steady
/// state (`biquad_design.h`). The arithmetic is DspTap's `iir_kernels.h` (`iir_traits<int16_t>`,
/// `iir_traits<int32_t>`, `wide_accumulator`, `biquad_cascade`) at b26a7db (NOTICE.md), bit for
/// bit, its negated denominator written in the subtraction, with one difference: DspTap's Q31
/// output overflows adding 2^28 to a joint within that of the int64 maximum, and this one
/// saturates. Magnitude truncation in every section and round half up at the output are its
/// choices (Jackson 1969, 1970). A cascade asked to saturate runs each ladder's second section,
/// whose value is the same section's clamped to the joint's word, its sum's size read first from
/// a coarse sum of the products' top bits in 32 bits, the exact sum only where that cannot have
/// wrapped: the same bits wherever no joint leaves its word. Every conversion and shift is defined
/// in C++17. It assumes that `in` and `out` are one buffer or do not overlap, and that neither
/// overlaps the state.
///
/// | Contract     |                                                                                                 |
/// |--------------|-------------------------------------------------------------------------------------------------|
/// | Structure    | K sections in order, direct form I with shared joints: section i reads joint i and writes i + 1 |
/// | Coefficients | Q2.30 in int32, \|c\| < 2: the design's rows as `biquad_design` stores them                     |
/// | Joints       | q15's Q2.29 in int32, its word 4 full scales; q31's Q2.60 in int64, its word 8 full scales      |
/// | Sections     | the five products summed modulo 2^64 (q15) or 2^96 (q31), then one rounding toward zero         |
/// | Saturating   | the same section clamped to the joint's word, where a cascade is asked to saturate              |
/// | Output       | the last joint times 2^k, k of 0 to 3, rounded once half up and saturated                       |
/// | State        | per channel joints 0 to K, then their previous values: 2 (K + 1) values; all zero is at rest    |
/// | Buffer       | per channel the per-frame arithmetic in the same order on the same state: the same bits         |
/// | Defined      | sums unsigned, words read by `twos_complement`, every signed shift `shift_right` (DEV-007)      |
///
/// Its requirements, @reqref{CAT-IIR-FIXED-001} to @reqref{CAT-IIR-FIXED-004}, are in
/// `requirements/iir_fixed.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_IIR_FIXED_H
#define CATENAE_DETAIL_IIR_FIXED_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/shift.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The signed value of an unsigned word read as two's complement: the conversion C++20
    /// defines and C++17 leaves to the implementation, written so every compiler agrees.
    template <typename T, typename U>
    constexpr T twos_complement(U u) noexcept {
        static_assert(std::is_unsigned<U>::value && std::is_signed<T>::value && sizeof(T) == sizeof(U),
                      "catenae: two's complement reads an unsigned word as the signed type of its width");
        constexpr U k_top = static_cast<U>(std::numeric_limits<T>::max());
        if (u <= k_top) {
            return static_cast<T>(u);
        }
        // u - 2^w = -(~u) - 1: ~u is at most the largest T, so neither step overflows.
        return static_cast<T>(-static_cast<T>(static_cast<U>(~u)) - T{1});
    }

    /// The low 32 bits of v, as a signed word: v modulo 2^32.
    constexpr std::int32_t low_word(std::int64_t v) noexcept {
        return twos_complement<std::int32_t>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(v)));
    }

    /// v / 2^shift, toward zero (magnitude truncation), for shift 1 to 62.
    constexpr std::int64_t shift_toward_zero(std::int64_t v, int shift) noexcept {
        // A negative value gains 2^shift - 1 before the floor: never an overflow.
        const std::int64_t bias = v < 0 ? shift_left(std::int64_t{1}, shift) - 1 : 0;
        return shift_right(v + bias, shift);
    }

    /// An exact accumulator of int32 x int64 products: hi 2^32 + lo, hi modulo 2^64.
    struct wide_accumulator {
        std::uint64_t hi; ///< two's complement, modulo 2^64
        std::uint64_t lo; ///< below 2^35 until read

        /// += c d, exactly: d = dh 2^32 + dl with dl in [0, 2^32).
        constexpr void mac(std::int32_t c, std::int64_t d) noexcept {
            const std::int64_t dh = shift_right(d, 32);
            const auto         dl = static_cast<std::int64_t>(static_cast<std::uint64_t>(d) & 0xffffffffu);
            const std::int64_t ph = static_cast<std::int64_t>(c) * dh; // |.| <= 2^62
            const std::int64_t pl = static_cast<std::int64_t>(c) * dl; // |.| < 2^63
            hi += static_cast<std::uint64_t>(ph) + static_cast<std::uint64_t>(shift_right(pl, 32));
            lo += static_cast<std::uint64_t>(pl) & 0xffffffffu;
        }

        /// += v 2^30, exactly (DspTap's add_shifted30).
        constexpr void add_shifted30(std::int64_t v) noexcept {
            hi += static_cast<std::uint64_t>(shift_right(v, 2));
            lo += (static_cast<std::uint64_t>(v) & 3u) << 30u;
        }

        /// The value / 2^shift for shift 1 to 32, toward zero, modulo 2^64.
        constexpr std::int64_t toward_zero(int shift) const noexcept {
            const std::uint64_t h        = hi + (lo >> 32u);
            const std::uint64_t l        = lo & 0xffffffffu;
            const std::uint64_t mask     = (std::uint64_t{1} << static_cast<unsigned>(shift)) - 1u;
            const auto          fl       = twos_complement<std::int64_t>((h << static_cast<unsigned>(32 - shift))
                                                                         + (l >> static_cast<unsigned>(shift)));
            const bool          negative = (h >> 63u) != 0u;
            // The floor of a negative value with a remainder is one below its truncation.
            return negative && (l & mask) != 0u ? fl + 1 : fl;
        }
    };

    /// The integer ladder a storage type's recursion runs on.
    template <typename Storage>
    struct iir_ladder;

    /// Q15: Q0.15 samples, Q2.29 int32 joints, Q2.30 coefficients, 64-bit products.
    template <>
    struct iir_ladder<std::int16_t> {
        using joint                            = std::int32_t; ///< Q2.29: two guard bits
        static constexpr int k_joint_frac_bits = 29;
        static constexpr int k_input_shift     = 14; ///< Q0.15 -> Q2.29
        static constexpr int k_coeff_frac_bits = 30;

        static constexpr joint input(std::int16_t x) noexcept {
            return shift_left(static_cast<std::int32_t>(x), k_input_shift);
        }

        /// Q2.29 times 2^k -> Q0.15, round half up, saturating, for a gain shift k of 0 to 3.
        static constexpr std::int16_t output(joint y, int k) noexcept {
            const std::int64_t r =
                shift_right(static_cast<std::int64_t>(y) + shift_left(std::int64_t{1}, 13 - k), 14 - k);
            return r > 32767 ? std::int16_t{32767} : (r < -32768 ? std::int16_t{-32768} : static_cast<std::int16_t>(r));
        }

        /// trunc((b0 v + b1 v1 + b2 v2 - a1 y1 - a2 y2) / 2^30), toward zero; n1 and n2 are
        /// -a1 and -a2.
        static constexpr joint section(joint v, joint v1, joint v2, joint y1, joint y2, std::int32_t b0,
                                       std::int32_t b1, std::int32_t b2, std::int32_t n1, std::int32_t n2) noexcept {
            std::uint64_t full = static_cast<std::uint64_t>(static_cast<std::int64_t>(b0) * v);
            full += static_cast<std::uint64_t>(static_cast<std::int64_t>(b1) * v1);
            full += static_cast<std::uint64_t>(static_cast<std::int64_t>(b2) * v2);
            full += static_cast<std::uint64_t>(static_cast<std::int64_t>(n1) * y1);
            full += static_cast<std::uint64_t>(static_cast<std::int64_t>(n2) * y2);
            return low_word(shift_toward_zero(twos_complement<std::int64_t>(full), 30));
        }

        /// The section's value clamped to the joint's word. The coarse sum of (c >> 18)(v >> 18),
        /// each product within 2^26 and the five within 2^29, times 2^36 is within 2^53 of the
        /// exact sum: at 2^26 or more in size the value is past 2^61, past the word, and saturates by
        /// its sign; below it the exact sum is under 2^63 in size and the sum modulo 2^64 is it.
        static constexpr joint section_saturating(joint v, joint v1, joint v2, joint y1, joint y2, std::int32_t b0,
                                                  std::int32_t b1, std::int32_t b2, std::int32_t n1,
                                                  std::int32_t n2) noexcept {
            const std::int32_t coarse =
                shift_right(b0, 18) * shift_right(v, 18) + shift_right(b1, 18) * shift_right(v1, 18)
                + shift_right(b2, 18) * shift_right(v2, 18) + shift_right(n1, 18) * shift_right(y1, 18)
                + shift_right(n2, 18) * shift_right(y2, 18);
            if (coarse >= k_coarse_past_word) {
                return std::numeric_limits<joint>::max();
            }
            if (coarse <= -k_coarse_past_word) {
                return std::numeric_limits<joint>::min();
            }
            std::uint64_t full = static_cast<std::uint64_t>(static_cast<std::int64_t>(b0) * v);
            full += static_cast<std::uint64_t>(static_cast<std::int64_t>(b1) * v1);
            full += static_cast<std::uint64_t>(static_cast<std::int64_t>(b2) * v2);
            full += static_cast<std::uint64_t>(static_cast<std::int64_t>(n1) * y1);
            full += static_cast<std::uint64_t>(static_cast<std::int64_t>(n2) * y2);
            const std::int64_t y = shift_toward_zero(twos_complement<std::int64_t>(full), 30);
            if (y > std::numeric_limits<joint>::max()) {
                return std::numeric_limits<joint>::max();
            }
            return y < std::numeric_limits<joint>::min() ? std::numeric_limits<joint>::min() : narrow<joint>(y);
        }

      private:
        /// The coarse sum's size at which a section's value is past the word.
        static constexpr std::int32_t k_coarse_past_word = shift_left(std::int32_t{1}, 26);
    };

    /// Q31: Q0.31 samples, Q2.60 int64 joints, Q2.30 coefficients, exact 96-bit products.
    template <>
    struct iir_ladder<std::int32_t> {
        using joint                            = std::int64_t; ///< Q2.60: two guard bits, the top bit spare
        static constexpr int k_joint_frac_bits = 60;
        static constexpr int k_input_shift     = 29; ///< Q0.31 -> Q2.60
        static constexpr int k_coeff_frac_bits = 30;

        static constexpr joint input(std::int32_t x) noexcept {
            return shift_left(static_cast<std::int64_t>(x), k_input_shift);
        }

        /// Q2.60 times 2^k -> Q0.31, round half up, saturating, for a gain shift k of 0 to 3:
        /// floor((y + 2^(28 - k)) / 2^(29 - k)), taken as floor((floor(y / 2^(28 - k)) + 1) / 2)
        /// so that no sum can overflow.
        static constexpr std::int32_t output(joint y, int k) noexcept {
            const std::int64_t r = shift_right(shift_right(y, 28 - k) + 1, 1);
            return r > std::numeric_limits<std::int32_t>::max()
                       ? std::numeric_limits<std::int32_t>::max()
                       : (r < std::numeric_limits<std::int32_t>::min() ? std::numeric_limits<std::int32_t>::min()
                                                                       : static_cast<std::int32_t>(r));
        }

        /// The Q15 ladder's section, every product exact and the sum exact, modulo 2^64 after
        /// the shift.
        static constexpr joint section(joint v, joint v1, joint v2, joint y1, joint y2, std::int32_t b0,
                                       std::int32_t b1, std::int32_t b2, std::int32_t n1, std::int32_t n2) noexcept {
            wide_accumulator acc{0u, 0u};
            acc.mac(b0, v);
            acc.mac(b1, v1);
            acc.mac(b2, v2);
            acc.mac(n1, y1);
            acc.mac(n2, y2);
            return acc.toward_zero(30);
        }

        /// The section's value clamped to the joint's word. The coarse sum of (c >> 18)(v >> 50),
        /// each product within 2^26 and the five within 2^29, times 2^68 is within 2^85 of the
        /// exact sum: at 2^26 or more in size the value is past 2^93, past the word, and saturates by
        /// its sign; below it the exact sum is under 2^95 in size and the 96-bit sum is it, whose
        /// top 64 bits say whether its value / 2^30 is inside the word.
        static constexpr joint section_saturating(joint v, joint v1, joint v2, joint y1, joint y2, std::int32_t b0,
                                                  std::int32_t b1, std::int32_t b2, std::int32_t n1,
                                                  std::int32_t n2) noexcept {
            const std::int32_t coarse = shift_right(b0, 18) * top_bits(v) + shift_right(b1, 18) * top_bits(v1)
                                        + shift_right(b2, 18) * top_bits(v2) + shift_right(n1, 18) * top_bits(y1)
                                        + shift_right(n2, 18) * top_bits(y2);
            if (coarse >= k_coarse_past_word) {
                return std::numeric_limits<joint>::max();
            }
            if (coarse <= -k_coarse_past_word) {
                return std::numeric_limits<joint>::min();
            }
            wide_accumulator acc{0u, 0u};
            acc.mac(b0, v);
            acc.mac(b1, v1);
            acc.mac(b2, v2);
            acc.mac(n1, y1);
            acc.mac(n2, y2);
            const auto top = twos_complement<std::int64_t>(acc.hi + (acc.lo >> 32u));
            if (top >= k_top_past_word) {
                return std::numeric_limits<joint>::max();
            }
            return top < -k_top_past_word ? std::numeric_limits<joint>::min() : acc.toward_zero(30);
        }

      private:
        /// A joint's top 14 bits, v / 2^50 rounded down: the coarse sum's operand.
        static constexpr std::int32_t top_bits(joint v) noexcept {
            return narrow<std::int32_t>(shift_right(v, 50));
        }

        /// The coarse sum's size at which a section's value is past the word.
        static constexpr std::int32_t k_coarse_past_word = shift_left(std::int32_t{1}, 26);

        /// The 96-bit sum's top 64 bits at which its value / 2^30 is past the word.
        static constexpr std::int64_t k_top_past_word = shift_left(std::int64_t{1}, 61);
    };

    /// One section of a ladder, wrapping or saturating.
    template <typename Storage, bool Saturate>
    constexpr typename iir_ladder<Storage>::joint
    iir_section(typename iir_ladder<Storage>::joint v, typename iir_ladder<Storage>::joint v1,
                typename iir_ladder<Storage>::joint v2, typename iir_ladder<Storage>::joint y1,
                typename iir_ladder<Storage>::joint y2, std::int32_t b0, std::int32_t b1, std::int32_t b2,
                std::int32_t n1, std::int32_t n2) noexcept {
        if constexpr (Saturate) {
            return iir_ladder<Storage>::section_saturating(v, v1, v2, y1, y2, b0, b1, b2, n1, n2);
        }
        else {
            return iir_ladder<Storage>::section(v, v1, v2, y1, y2, b0, b1, b2, n1, n2);
        }
    }

    /// What a cascade in format S keeps per value of its history: a floating sample, or the
    /// ladder's joint.
    template <typename S, bool Fixed = format_traits<S>::is_fixed_point>
    struct biquad_history {
        using type = storage_t<S>;
    };

    template <typename S>
    struct biquad_history<S, true> {
        using type = typename iir_ladder<storage_t<S>>::joint;
    };

    /// The values a channel's fixed-point cascade of K sections keeps.
    template <std::size_t K>
    inline constexpr std::size_t k_fixed_joints = 2 * (K + 1);

    /// The largest gain shift a fixed-point design carries: its output is the last joint
    /// times 2^k, k from 0 to 3.
    inline constexpr int k_max_gain_shift = 3;

    /// One frame of one channel through the cascade, to its last joint: `j` holds its
    /// 2 (K + 1) joints, the current K + 1 then the previous.
    template <typename Storage, std::size_t K, bool Saturate = false>
    inline typename iir_ladder<Storage>::joint
    biquad_fixed_joint(const std::array<biquad_row<std::int32_t>, K>& sections, typename iir_ladder<Storage>::joint* j,
                       Storage x) noexcept {
        using ladder    = iir_ladder<Storage>;
        using joint     = typename ladder::joint;
        joint* const s1 = j;
        joint* const s2 = j + K + 1;
        joint        v  = ladder::input(x);
        for (std::size_t i = 0; i < K; ++i) {
            const biquad_row<std::int32_t>& c = sections[i];
            const joint                     y =
                iir_section<Storage, Saturate>(v, s1[i], s2[i], s1[i + 1], s2[i + 1], c[0], c[1], c[2], -c[3], -c[4]);
            s2[i] = s1[i];
            s1[i] = v;
            v     = y;
        }
        s2[K] = s1[K];
        s1[K] = v;
        return v;
    }

    /// One frame of one channel through the cascade, its output the last joint times 2^k.
    template <typename Storage, std::size_t K, bool Saturate = false>
    inline Storage biquad_fixed_frame(const std::array<biquad_row<std::int32_t>, K>& sections, int k,
                                      typename iir_ladder<Storage>::joint* j, Storage x) noexcept {
        return iir_ladder<Storage>::output(biquad_fixed_joint<Storage, K, Saturate>(sections, j, x), k);
    }

    /// n frames of Ch interleaved channels through the cascade, channel by channel, its
    /// joints and coefficients in locals over the buffer. `state` holds Ch channels'
    /// 2 (K + 1) joints each, one after another.
    template <typename Storage, std::size_t K, std::size_t Ch, bool Saturate = false>
    inline void biquad_fixed_block(const std::array<biquad_row<std::int32_t>, K>& sections, int k,
                                   typename iir_ladder<Storage>::joint* state, const Storage* in, std::size_t n,
                                   Storage* out) noexcept {
        using ladder = iir_ladder<Storage>;
        using joint  = typename ladder::joint;
        static_assert(K >= 1 && Ch >= 1, "catenae: a cascade has a section and a channel");
        if (n == 0) {
            return; // nothing to filter, and an empty buffer's pointer may be null
        }
        std::int32_t cf[K][5];
        for (std::size_t s = 0; s < K; ++s) {
            cf[s][0] = sections[s][0];
            cf[s][1] = sections[s][1];
            cf[s][2] = sections[s][2];
            cf[s][3] = -sections[s][3];
            cf[s][4] = -sections[s][4];
        }
        for (std::size_t c = 0; c < Ch; ++c) {
            joint        s1[K + 1];
            joint        s2[K + 1];
            joint* const j = state + c * k_fixed_joints<K>;
            for (std::size_t i = 0; i <= K; ++i) {
                s1[i] = j[i];
                s2[i] = j[K + 1 + i];
            }
            const Storage* x = in + c;
            Storage*       o = out + c;
            for (std::size_t f = 0; f < n; ++f, x += Ch, o += Ch) {
                joint v = ladder::input(*x);
                for (std::size_t s = 0; s < K; ++s) {
                    const joint y = iir_section<Storage, Saturate>(v, s1[s], s2[s], s1[s + 1], s2[s + 1], cf[s][0],
                                                                   cf[s][1], cf[s][2], cf[s][3], cf[s][4]);
                    s2[s]         = s1[s];
                    s1[s]         = v;
                    v             = y;
                }
                s2[K] = s1[K];
                s1[K] = v;
                *o    = ladder::output(v, k);
            }
            for (std::size_t i = 0; i <= K; ++i) {
                j[i]         = s1[i];
                j[K + 1 + i] = s2[i];
            }
        }
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_IIR_FIXED_H
