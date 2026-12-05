// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/third-band, E8 and E9): a skeleton of the three-path recursive stage by
// 3 on catenae's stage contract, so its instructions can be counted beside the library's own
// stages. It is not library code. What it gets right is what a count needs: the machines, the
// section arithmetic the half-band runs (detail/iir_allpass.h), three guard bits in Q15, and the
// exact mean of three. What it leaves rough is marked: its tails and its residue are placeholders.
//
//   H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)]
//   down: y[k] = 1/3 [A0(x[3k]) + A1(x[3k - 1]) + A2(x[3k - 2])], output k as input 3k arrives
//   up:   y[3n] = A0(x[n]), y[3n + 1] = A1(x[n]), y[3n + 2] = A2(x[n])
//
// float, double and q15 only. Q15's joints are Q3.28 (the maintainer's third guard bit).

#ifndef CATENAE_SKETCH_THIRDBAND_SKELETON_H
#define CATENAE_SKETCH_THIRDBAND_SKELETON_H

#include "catenae/compiler.h"
#include "catenae/detail/iir_allpass.h"
#include "catenae/profile.h"
#include "catenae/stage.h"
#include "thirdband_designs.h"

namespace sketch {

    /// The section arithmetic of the stage by 3: the half-band's, with a mean of three.
    template <typename V>
    struct arith3;

    template <typename F>
    struct floating_arith3 : catenae::detail::allpass_arithmetic<F> {
        static constexpr F mean3(F a, F b, F c) noexcept {
            return (a + b + c) * static_cast<F>(1.0 / 3.0);
        }
    };

    template <>
    struct arith3<float> : floating_arith3<float> {};

    template <>
    struct arith3<double> : floating_arith3<double> {};

    /// Q15 on Q3.28 joints: the half-band's sections unchanged, the input one bit lower.
    template <>
    struct arith3<std::int16_t> {
        using base   = catenae::detail::allpass_arithmetic<std::int16_t>;
        using state  = std::int32_t; ///< Q3.28
        using coeff1 = std::int32_t; ///< Q0.31

        static constexpr coeff1 make_coeff1(double a) noexcept {
            return base::make_coeff1(a);
        }

        static constexpr state input(std::int16_t x) noexcept {
            return static_cast<std::int32_t>(x) * 8192; // 2^13
        }

        static constexpr std::int16_t saturate(std::int32_t r) noexcept {
            return r > 32767 ? std::int16_t{32767} : (r < -32768 ? std::int16_t{-32768} : static_cast<std::int16_t>(r));
        }

        /// Q3.28 to Q0.15, round half up, saturating.
        static constexpr std::int16_t output(state y) noexcept {
            const std::int64_t wide = static_cast<std::int64_t>(y) + 4096;
            return saturate(static_cast<std::int32_t>(catenae::detail::shift_right(wide, 13)));
        }

        /// (a + b + c) / 3 to Q0.15, round half up, saturating, exactly: the sum shifted down, then
        /// its floor by 3, since floor(floor(s / 2^13) / 3) = floor(s / (3 2^13)).
        static constexpr std::int16_t mean3(state a, state b, state c) noexcept {
            const std::int64_t sum = static_cast<std::int64_t>(a) + b + c + 12288; // + 3 2^12
            const auto         v   = static_cast<std::int32_t>(catenae::detail::shift_right(sum, 13));
            // |v| < 3 2^18, so v + 3 2^20 is positive and an unsigned division floors.
            const auto q = static_cast<std::int32_t>(static_cast<std::uint32_t>(v + 3145728) / 3u) - 1048576;
            return saturate(q);
        }
    };

    /// The stage: `Ratio` is ratio_t<3, 1> or ratio_t<1, 3>, `Design` a type of thirdband_designs.h.
    template <typename S, std::size_t Ch, typename Ratio, typename Design>
    class thirdband {
        static_assert((Ratio::up == 3 && Ratio::down == 1) || (Ratio::up == 1 && Ratio::down == 3), "by 3");
        using value_type                            = catenae::storage_t<S>;
        using arith                                 = arith3<value_type>;
        using joint                                 = typename arith::state;
        using coeff                                 = typename arith::coeff1;
        static constexpr std::size_t k_n0           = Design::split[0];
        static constexpr std::size_t k_n1           = Design::split[1];
        static constexpr std::size_t k_n2           = Design::split[2];
        static constexpr std::size_t k_count        = k_n0 + k_n1 + k_n2;
        static constexpr std::size_t k_joints       = k_count + 3; ///< a channel's: each path's n + 1
        static constexpr std::size_t k_up           = Ratio::up;
        static constexpr std::size_t k_down         = Ratio::down;
        static constexpr bool        k_is_decimator = k_down == 3;

        static constexpr std::array<coeff, k_count> make_rows() noexcept {
            std::array<coeff, k_count> r{};
            for (std::size_t i = 0; i < k_count; ++i) {
                r[i] = arith::make_coeff1(Design::coefficients[i]);
            }
            return r;
        }

        static constexpr std::array<coeff, k_count> k_rows = make_rows(); ///< path after path

      public:
        using input_port  = catenae::port<S, Ch>;
        using output_port = catenae::port<S, Ch>;

        static constexpr catenae::ratio rate_ratio  = Ratio::value;
        static constexpr std::size_t    input_group = k_down;
        static constexpr catenae::ratio max_shortfall{0, 1};
        static constexpr catenae::ratio max_lead{static_cast<std::uint32_t>(k_down - 1),
                                                 static_cast<std::uint32_t>(k_down)};
        static constexpr std::size_t output_quantum    = k_down == 1 ? k_up : 1;
        static constexpr bool        is_in_place       = false;
        static constexpr bool        has_exact_latency = false;
        static constexpr bool        rests_at_zero     = true;

        struct state {
            std::array<joint, Ch * k_joints>                    joints;
            std::array<value_type, k_is_decimator ? 2 * Ch : 1> latch;  ///< x[3k - 1] then x[3k - 2], a channel
            std::uint32_t                                       dphase; ///< inputs since the last output
        };

        using workspace = catenae::no_workspace;

        std::size_t run(state& st, workspace&, catenae::span<const value_type> in,
                        catenae::span<value_type> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            const value_type* x      = in.data();
            value_type*       y      = out.data();
            if constexpr (k_is_decimator) {
                std::size_t   produced = 0;
                std::uint32_t dphase   = st.dphase;
                for (std::size_t i = 0; i < frames; ++i) {
                    const value_type* f = x + i * Ch;
                    if (dphase == 0) {
                        for (std::size_t c = 0; c < Ch; ++c) {
                            joint*      s  = st.joints.data() + c * k_joints;
                            const joint p0 = path(k_rows.data(), k_n0, s, arith::input(f[c]));
                            const joint p1 =
                                path(k_rows.data() + k_n0, k_n1, s + k_n0 + 1, arith::input(st.latch[2 * c]));
                            const joint p2 = path(k_rows.data() + k_n0 + k_n1, k_n2, s + k_n0 + k_n1 + 2,
                                                  arith::input(st.latch[2 * c + 1]));
                            y[produced * Ch + c] = arith::mean3(p0, p1, p2);
                        }
                        ++produced;
                        dphase = 1;
                    }
                    else if (dphase == 1) {
                        for (std::size_t c = 0; c < Ch; ++c) {
                            st.latch[2 * c + 1] = f[c]; // x[3(k + 1) - 2]
                        }
                        dphase = 2;
                    }
                    else {
                        for (std::size_t c = 0; c < Ch; ++c) {
                            st.latch[2 * c] = f[c]; // x[3(k + 1) - 1]
                        }
                        dphase = 0;
                    }
                }
                st.dphase = dphase;
                return produced;
            }
            else {
                for (std::size_t i = 0; i < frames; ++i) {
                    const value_type* f  = x + i * Ch;
                    value_type*       y0 = y + 3 * i * Ch;
                    for (std::size_t c = 0; c < Ch; ++c) {
                        joint*      s  = st.joints.data() + c * k_joints;
                        const joint v  = arith::input(f[c]);
                        y0[c]          = arith::output(path(k_rows.data(), k_n0, s, v));
                        y0[Ch + c]     = arith::output(path(k_rows.data() + k_n0, k_n1, s + k_n0 + 1, v));
                        y0[2 * Ch + c] =
                            arith::output(path(k_rows.data() + k_n0 + k_n1, k_n2, s + k_n0 + k_n1 + 2, v));
                    }
                }
                return 3 * frames;
            }
        }

        static constexpr std::size_t outputs_for(const state& st, std::size_t n) noexcept {
            if constexpr (k_is_decimator) {
                const std::size_t first = 1 + (k_down - st.dphase) % k_down;
                return n < first ? 0 : 1 + (n - first) / k_down;
            }
            else {
                return k_up * n;
            }
        }

        static constexpr std::size_t frames_needed(const state& st, std::size_t k) noexcept {
            if (k == 0) {
                return 0;
            }
            if constexpr (k_is_decimator) {
                return 1 + (k_down - st.dphase) % k_down + (k - 1) * k_down;
            }
            else {
                return (k + k_up - 1) / k_up;
            }
        }

        static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
            return (n * k_up + k_down - 1) / k_down;
        }

        static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept {
            return max_outputs_for(n);
        }

        /// The designer's delay at DC and stray, in a decimator's output frames (three times that up).
        catenae::stage_latency latency() const noexcept {
            const double scale = k_is_decimator ? 1.0 : 3.0;
            return {static_cast<float>(Design::delay_dc * scale), static_cast<float>(Design::stray * scale)};
        }

        /// A placeholder: the skeleton does not count its window.
        static constexpr std::size_t tail_frames() noexcept {
            return 4096;
        }

        /// A placeholder.
        static constexpr std::size_t practical_tail_frames() noexcept {
            return 4096;
        }

        /// A placeholder.
        static constexpr float flush_residue() noexcept {
            return 0.0f;
        }

      private:
        /// A path of n first-order sections over its n + 1 joints; the half-band's kernel, whose
        /// sections are the same in Q2.29 and Q3.28.
        static joint path(const coeff* a, std::size_t n, joint* s, joint x) noexcept {
            return catenae::detail::allpass1_path<value_type>(a, n, s, x);
        }
    };

    template <typename Profile, std::uint32_t Divisor>
    using design_at = thirdband_design<Profile::attenuation_db, Profile::passband.up, Profile::passband.down, Divisor>;

    template <typename S, std::size_t Ch, typename Profile = catenae::economy, std::uint32_t Divisor = 1>
    using up3 = thirdband<S, Ch, catenae::ratio_t<3, 1>, design_at<Profile, Divisor>>;

    template <typename S, std::size_t Ch, typename Profile = catenae::economy, std::uint32_t Divisor = 1>
    using down3 = thirdband<S, Ch, catenae::ratio_t<1, 3>, design_at<Profile, Divisor>>;

} // namespace sketch


namespace catenae {

    template <typename S, std::size_t Ch, typename Ratio, typename Design>
    struct is_stage<sketch::thirdband<S, Ch, Ratio, Design>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_SKETCH_THIRDBAND_SKELETON_H
