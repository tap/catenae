/// @file dynamics_kernel.h
/// @brief The dynamics stages' per-frame arithmetic: a frame's level, the gain computers and
/// the smooth decoupled peak detector, in the log domain (nepers).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Giannoulis, Massberg and Reiss ("Digital Dynamic Range Compressor Design: A Tutorial and
// Analysis", JAES 60(6), 2012): the gain computer takes the level x in dB to the reduction
// x - y(x), and the smooth decoupled peak detector smooths that reduction, a release one-pole
// that a rise overrides, then an attack one-pole:
//
//   y1[n] = max(r[n], alpha_R y1[n-1] + (1 - alpha_R) r[n])
//   y[n]  = alpha_A y[n-1] + (1 - alpha_A) y1[n]
//
// The expander's reduction opens quickly and closes slowly, so its detector is the mirror, a
// min, with a hold before the release (Reiss and McPherson, "Audio Effects", 2014, ch. 6).
//
// In fixed point the same equations run in integers, in bits as Q8.24 (log_domain.h): a frame's
// level is log2 of its largest magnitude; each one-pole is y += c (x - y) / 2^31 with c = 2^31 - alpha,
// floored, so a value never passes its target and both directions round toward less reduction.
#ifndef CATENAE_DETAIL_DYNAMICS_KERNEL_H
#define CATENAE_DETAIL_DYNAMICS_KERNEL_H

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "catenae/detail/abi.h"
#include "catenae/detail/convert.h"
#include "catenae/detail/log_domain.h"
#include "catenae/detail/shift.h"
#include "catenae/dynamics_design.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// The smallest magnitude a level is taken of, 2^-32 (-192.7 dB): silence has a level.
            template <typename T>
            inline constexpr T k_dynamics_floor = T(2.3283064365386962890625e-10);

            /// Below 2^-64 nepers a detector's value is its rest, 0: its state comes to rest
            /// exactly and never holds a subnormal, whatever the host flushes.
            template <typename T>
            inline constexpr T k_dynamics_rest = T(5.42101086242752217003726400434970855712890625e-20);

            /// The larger of a and b; b where they are equal or a is a NaN.
            template <typename T>
            constexpr T larger(T a, T b) noexcept {
                return a > b ? a : b;
            }

            /// The smaller of a and b; b where they are equal or a is a NaN.
            template <typename T>
            constexpr T smaller(T a, T b) noexcept {
                return a < b ? a : b;
            }

            /// 0 below the rest, the value otherwise.
            template <typename T>
            constexpr T to_rest(T x) noexcept {
                return x < k_dynamics_rest<T> ? T{0} : x;
            }

            /// The level of a frame, in nepers: the log of its largest magnitude, the channels
            /// linked, at least the floor's. A NaN sample is not the largest of anything.
            template <typename T, std::size_t Ch>
            T frame_level(const T* frame) noexcept {
                T peak = k_dynamics_floor<T>;
                for (std::size_t c = 0; c < Ch; ++c) {
                    const T v = frame[c];
                    const T a = v < T{0} ? -v : v;
                    peak      = a > peak ? a : peak;
                }
                return std::log(peak);
            }

            /// The compressor's reduction at level x: 0 below the knee, (1 - 1/R) (x - T) above
            /// it, and the paper's quadratic across it, (1 - 1/R) (x - T + W/2)^2 / (2W).
            template <typename T>
            constexpr T compressor_reduction(T x, const compressor_numbers<T>& n) noexcept {
                const T d = x - n.threshold;
                if (d > n.half_knee) {
                    return n.above * d;
                }
                if (d < -n.half_knee) {
                    return T{0};
                }
                const T t = d + n.half_knee;
                return n.knee_scale * t * t;
            }

            /// The expander's reduction at level x: 0 above the knee, (R - 1) (T - x) below it,
            /// (R - 1) (x - T - W/2)^2 / (2W) across it, and never more than the range. At a
            /// ratio of infinity, the range wherever it is below the knee's top.
            template <typename T>
            constexpr T expander_reduction(T x, const expander_numbers<T>& n) noexcept {
                const T d = x - n.threshold;
                if (d >= n.half_knee) {
                    return T{0};
                }
                T r;
                if (d <= -n.half_knee) {
                    r = n.below * -d; // -d > 0 here unless the knee is hard and d is 0, caught above
                }
                else {
                    const T t = d - n.half_knee; // below 0 strictly
                    r         = n.knee_scale * t * t;
                }
                return smaller(r, n.range);
            }

            /// The level of silence in fixed point: -32 bits, the floating floor's 2^-32.
            inline constexpr std::int32_t k_dynamics_fixed_floor = -32 * k_log_one;

            /// The level of a fixed-point frame, bits in Q8.24 against full scale: log2 of its largest
            /// magnitude less the format's `F` fraction bits, the channels linked; silence's floor.
            template <typename V, std::size_t Ch, int F>
            std::int32_t frame_level_fixed(const V* frame) noexcept {
                std::uint32_t peak = 0;
                for (std::size_t c = 0; c < Ch; ++c) {
                    const std::int64_t v = frame[c];
                    const auto         a = static_cast<std::uint32_t>(v < 0 ? -v : v);
                    peak                 = a > peak ? a : peak;
                }
                return peak == 0 ? k_dynamics_fixed_floor : log2_q8_24(peak) - F * k_log_one;
            }

            /// t^2 / (2W) in Q8.24 for t in Q8.24 with |t| at most W: t / (2W) in Q0.31 from the knee's
            /// mantissa and shift, then times t.
            constexpr std::int64_t knee_square(std::int32_t t, std::int32_t inverse, std::int32_t shift) noexcept {
                const std::int64_t k = shift_right(static_cast<std::int64_t>(t) * inverse, shift);
                return shift_right(static_cast<std::int64_t>(t) * k, 31);
            }

            /// The compressor's reduction at level x, in fixed point: the floating one's in Q8.24.
            constexpr std::int32_t compressor_reduction(std::int32_t                            x,
                                                        const compressor_numbers<std::int32_t>& n) noexcept {
                const std::int32_t d = x - n.threshold;
                if (d > n.half_knee) {
                    return narrow<std::int32_t>(shift_right(static_cast<std::int64_t>(n.above) * d, 30));
                }
                if (d < -n.half_knee) {
                    return 0;
                }
                const std::int64_t u = knee_square(d + n.half_knee, n.knee_inverse, n.knee_shift);
                return narrow<std::int32_t>(shift_right(n.above * u, 30));
            }

            /// The expander's reduction at level x, in fixed point: the floating one's in Q8.24, at
            /// most the range; a gate's below the knee's top.
            constexpr std::int32_t expander_reduction(std::int32_t                          x,
                                                      const expander_numbers<std::int32_t>& n) noexcept {
                const std::int32_t d = x - n.threshold;
                if (d >= n.half_knee) {
                    return 0;
                }
                if (n.below == k_dynamics_gate) {
                    return n.range;
                }
                const std::int64_t u = d <= -n.half_knee ? static_cast<std::int64_t>(-d)
                                                         : knee_square(d - n.half_knee, n.knee_inverse, n.knee_shift);
                const std::int64_t r = shift_right(n.below * u, 16);
                return r < n.range ? narrow<std::int32_t>(r) : n.range;
            }

            /// One step of a one-pole of coefficient `alpha` (Q0.31) from y toward x, floored: it
            /// never passes x.
            constexpr std::int32_t one_pole_step(std::int32_t y, std::int32_t x, std::int32_t alpha) noexcept {
                const std::int64_t complement = std::int64_t{2147483648} - alpha;
                return narrow<std::int32_t>(y + shift_right(complement * (static_cast<std::int64_t>(x) - y), 31));
            }

            /// The compressor's detector in fixed point: a release that a rise overrides, then the attack.
            constexpr void detect_rise(std::int32_t r, std::int32_t& y1, std::int32_t& y,
                                       const compressor_numbers<std::int32_t>& n) noexcept {
                y1 = larger(r, one_pole_step(y1, r, n.release));
                y  = one_pole_step(y, y1, n.attack);
            }

            /// The expander's detector in fixed point: a fall overrides the release, after the hold.
            constexpr void detect_fall(std::int32_t r, std::int32_t& y1, std::int32_t& y, std::uint32_t& hold,
                                       const expander_numbers<std::int32_t>& n) noexcept {
                if (!(r > y1)) {
                    y1   = r;
                    hold = n.hold;
                }
                else if (hold > 0) {
                    --hold;
                }
                else {
                    y1 = one_pole_step(y1, r, n.release);
                }
                y = one_pole_step(y, y1, n.attack);
            }

            /// The compressor's detector: a release that a rise overrides, then the attack.
            template <typename T>
            constexpr void detect_rise(T r, T& y1, T& y, const compressor_numbers<T>& n) noexcept {
                y1 = to_rest(larger(r, n.release * y1 + n.release_complement * r));
                y  = to_rest(n.attack * y + n.attack_complement * y1);
            }

            /// The expander's detector: its mirror, a fall overriding the release, with the
            /// hold before the release begins.
            template <typename T>
            constexpr void detect_fall(T r, T& y1, T& y, std::uint32_t& hold, const expander_numbers<T>& n) noexcept {
                if (!(r > y1)) {
                    y1   = r;
                    hold = n.hold;
                }
                else if (hold > 0) {
                    --hold;
                }
                else {
                    y1 = n.release * y1 + n.release_complement * r;
                }
                y1 = to_rest(y1);
                y  = to_rest(n.attack * y + n.attack_complement * y1);
            }

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_DETAIL_DYNAMICS_KERNEL_H
