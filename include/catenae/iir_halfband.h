/// @file iir_halfband.h
/// @brief `basic_iir_up2` and `basic_iir_down2`: a recursive two-path half-band by 2 at a
/// profile's numbers, nonlinear or near-linear in phase; `basic_iir_up_by` and
/// `basic_iir_down_by` cascade them by 4, 8 or 16, each stage designed at its own rate.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out; up 2/1, down 1/2                                   |
/// | Structure  | H(z) = 1/2 [A0(z^2) + z^-1 A1(z^2)] (Valenzuela and Constantinides 1983).    |
/// |            | `iir_phase::nonlinear`: A0, A1 first-order allpass cascades, the elliptic    |
/// |            | half-band; `near_linear`: A0 = z^-2K, A1 an allpass of order N (Renfors and  |
/// |            | Saramaki 1987), the passband delayed 2K high-rate samples within a deviation |
/// | Machines   | down: y[k] = 1/2 [A0(x[2k]) + A1(x[2k - 1])], x[< 0] = 0, output k as input  |
/// |            | 2k arrives, the odd input in a latch; near-linear A0's input x[2(k - K)]     |
/// |            | from a ring of K. up: y[2n] = A0(x[n]), y[2n + 1] = A1(x[n]) (the gain of 2 |
/// |            | included); near-linear y[2n] = x[n - K]                                       |
/// | Designs    | `iir_tables.h`, keyed by the profile and a design divisor of 1, 2, 4 or 8;   |
/// |            | another does not compile. Coefficients per format at compile time            |
/// | Arithmetic | `detail/iir_allpass.h`: in S floating; Q15 on Q2.29 states, Q31 on Q2.60     |
/// | State      | per channel the joints, the decimator's latch and the near-linear ring, the |
/// |            | ring's position and the decimator's phase; rests at zero                     |
/// | Arrival    | input group M, no shortfall, a lead of (M - 1) / M, output quantum L when M  |
/// |            | = 1 else 1; n frames from rest write ceil(n L / M)                           |
/// | Latency    | not exact: nonlinear, the group delay at DC and its largest stray over the   |
/// |            | passband; near-linear, K down or 2K up and the design's deviation            |
/// | Tail       | SampleRateTap's window: to an exactly zero state under flush-to-zero         |
/// |            | (floating: the format's largest value to its smallest normal through the    |
/// |            | largest pole radius, a frame a section; fixed: the decay from the headroom), |
/// |            | with the ring and the latch; practical: 120 dB through that radius          |
/// | Residue    | none, but the floating near-linear stage at transparent and divisor 1, a    |
/// |            | zero-input cycle under flush-to-zero within 8 times S's smallest normal;    |
/// |            | without flush-to-zero, 16 of S's smallest subnormals                          |
/// | Cascades   | `basic_iir_down_by<S, Ch, Factor, ...>`: the `chain<>` of down2s at the       |
/// |            | divisors Factor / 2 to 1; up_by: up2s at 1 to Factor / 2; Factor 2 to 16     |
/// | Formats    | float, double, q15, q31, Q4.27 (Q31's arithmetic on the same words)           |
/// | Method     | SampleRateTap's rational/iir_stage.h and iir_chain.h at 4496888, over DspTap's|
/// |            | designs and kernels at 4b30a02 (NOTICE.md), as stages with plain state       |
/// | Rationale  | D24, D29, D35, D37, D47, D54, PLAN.md 3.3, 12                                 |
///
/// @req{CAT-IIR-HALFBAND-001} Each machine is the formula its card writes, every channel alike,
/// and the same bits for any chunking, in every format.
/// @req{CAT-IIR-HALFBAND-002} The arrival numbers, the counts from every state and from rest,
/// the latency, the tails and the residue are the card's; after the tail from a driven state
/// the state is all zero, but within the residue where the card states one.
/// @req{CAT-IIR-HALFBAND-003} Only a profile and a design divisor of 1, 2, 4 or 8 compile, and a
/// cascade only by 2, 4, 8 or 16; each refusal names its reason.
/// @req{CAT-IIR-HALFBAND-004} At every profile and divisor, both variants and both directions are
/// SampleRateTap's stages at 4496888 through a run and the tail: double, Q15 and Q31 bit for bit,
/// Q4.27 Q31's words, float within its measured floor of double; and their latency and tail are
/// SampleRateTap's.
/// @req{CAT-IIR-HALFBAND-005} Every cascade, both variants and directions, at every profile, is
/// SampleRateTap's through a run and DspTap's flush, a stage at a time: double, Q15 and Q31 bit for
/// bit, Q4.27 Q31's words, float within its floor of double; its own flush, zero padding, gives the
/// same frames but within the residue of a stage that cycles.
/// @req{CAT-IIR-HALFBAND-006} Every stage of the battery is scipy's direct form of its transfer
/// function, float and double within their measured floors, and its latency and deviation hold
/// scipy's group delay at DC and at the passband edge.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_IIR_HALFBAND_H
#define CATENAE_IIR_HALFBAND_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>

#include "catenae/chain.h" // so that a | b composes what this header declares
#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/iir_allpass.h"
#include "catenae/iir_tables.h"
#include "catenae/port.h"
#include "catenae/profile.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// The phase variant of a recursive half-band (SampleRateTap's I2).
        enum class iir_phase : std::uint8_t {
            nonlinear,   ///< elliptic two-path: the fewest multiplies, the delay rising to the band edge
            near_linear, ///< one path a pure delay: the passband delayed by it, within a deviation
        };

        namespace detail {

            /// The generated design a profile takes at a design divisor in a variant.
            template <typename Profile, std::uint32_t Divisor, iir_phase Phase>
            struct iir_design_of {
                static_assert(is_profile_v<Profile>,
                              "catenae: a profile is super_economy, economy, balanced or transparent");
                static constexpr unsigned k_a   = Profile::attenuation_db;
                static constexpr unsigned k_num = Profile::passband.up;
                static constexpr unsigned k_den = Profile::passband.down;
                using type                      = std::conditional_t<Phase == iir_phase::nonlinear,
                                                                     nonlinear_halfband_design<k_a, k_num, k_den, Divisor>,
                                                                     near_linear_halfband_design<k_a, k_num, k_den, Divisor>>;
            };

            /// Where a format's numbers sit in a design's arrays: float, double, Q15, Q31 (Q4.27's).
            template <typename V>
            inline constexpr std::size_t k_iir_format_index =
                std::is_same<V, float>::value ? 0 : (std::is_same<V, double>::value ? 1 : (sizeof(V) == 2 ? 2 : 3));

            /// The residue bound as a float: factor times a positive v, or float's smallest positive
            /// value where that rounds to zero; 0 for a factor of 0.
            constexpr float iir_residue(double factor, double v) noexcept {
                const auto f = static_cast<float>(factor * v);
                return !(factor > 0.0) ? 0.0f : (f > 0.0f ? f : std::numeric_limits<float>::denorm_min());
            }

            /// A variant's coefficients in storage V, built at compile time from the design.
            template <typename V, typename Design, iir_phase Phase>
            struct iir_rows;

            /// The nonlinear half-band: path 0 the even coefficients, path 1 the odd.
            template <typename V, typename Design>
            struct iir_rows<V, Design, iir_phase::nonlinear> {
                using arith                            = allpass_arithmetic<V>;
                static constexpr std::size_t k_size0   = (Design::count + 1) / 2;
                static constexpr std::size_t k_size1   = Design::count / 2;
                static constexpr std::size_t k_joints  = k_size0 + k_size1 + 2; ///< a channel's
                static constexpr std::size_t k_delay   = 0;
                static constexpr std::size_t k_mults   = Design::count;
                static constexpr std::size_t k_flushes = k_size0 + k_size1;
                struct rows {
                    std::array<typename arith::coeff1, k_size0> path0;
                    std::array<typename arith::coeff1, k_size1> path1;
                };
                static constexpr rows make() noexcept {
                    rows r{};
                    for (std::size_t i = 0; i < k_size0; ++i) {
                        r.path0[i] = arith::make_coeff1(Design::coefficients[2 * i]);
                    }
                    for (std::size_t i = 0; i < k_size1; ++i) {
                        r.path1[i] = arith::make_coeff1(Design::coefficients[2 * i + 1]);
                    }
                    return r;
                }
                static constexpr rows k_value = make();
            };

            /// The near-linear half-band: A1's second-order sections, then its first-order one.
            template <typename V, typename Design>
            struct iir_rows<V, Design, iir_phase::near_linear> {
                using arith                           = allpass_arithmetic<V>;
                static constexpr std::size_t k_n2     = static_cast<std::size_t>(Design::order / 2);
                static constexpr std::size_t k_n1     = static_cast<std::size_t>(Design::order % 2);
                static constexpr std::size_t k_joints = 2 * (k_n2 + k_n1 + 1); ///< a channel's: s1 then s2
                static constexpr std::size_t k_delay  = static_cast<std::size_t>(Design::delay);
                static constexpr std::size_t k_mults  = static_cast<std::size_t>(Design::order);
                static_assert(k_delay >= 1, "catenae: a near-linear design delays its path 0");
                struct rows {
                    std::array<typename arith::coeff2, 2 * k_n2> second;
                    std::array<typename arith::coeff1, k_n1>     first;
                };
                static constexpr rows make() noexcept {
                    rows r{};
                    for (std::size_t i = 0; i < 2 * k_n2; ++i) {
                        r.second[i] = arith::make_coeff2(Design::sections[i]);
                    }
                    for (std::size_t i = 0; i < k_n1; ++i) {
                        r.first[i] = arith::make_coeff1(Design::sections[2 * k_n2]);
                    }
                    return r;
                }
                static constexpr rows k_value = make();
            };

        } // namespace detail

        /// @brief A recursive two-path half-band at `Ratio` (`ratio_t<2, 1>` or `ratio_t<1, 2>`) over
        /// `port<S, Ch>`, at `Profile`'s numbers and a design divisor, in `Phase`.
        template <typename S, std::size_t Ch, typename Ratio, typename Profile, std::uint32_t Divisor, iir_phase Phase>
        class basic_iir_halfband {
            static_assert(Ch >= 1, "catenae: a recursive half-band has at least one channel");
            static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                              || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                          "catenae: a recursive half-band is float, double, q15, q31 or q4_27");
            static_assert((Ratio::up == 2 && Ratio::down == 1) || (Ratio::up == 1 && Ratio::down == 2),
                          "catenae: a recursive half-band converts by 2 (ratio_t<2, 1> or ratio_t<1, 2>); by 3, and "
                          "the four-path stage by 4, SampleRateTap does not ship");
            static_assert(Divisor == 1 || Divisor == 2 || Divisor == 4 || Divisor == 8,
                          "catenae: a recursive half-band's design divisor is 1, 2, 4 or 8, the generated designs'");
            using value_type                            = storage_t<S>;
            using design_type                           = typename detail::iir_design_of<Profile, Divisor, Phase>::type;
            using arith                                 = detail::allpass_arithmetic<value_type>;
            using joint                                 = typename arith::state;
            using rows                                  = detail::iir_rows<value_type, design_type, Phase>;
            static constexpr bool        k_near         = Phase == iir_phase::near_linear;
            static constexpr std::size_t k_up           = Ratio::up;
            static constexpr std::size_t k_down         = Ratio::down;
            static constexpr bool        k_is_decimator = k_down == 2;
            static constexpr std::size_t k_joints       = rows::k_joints;
            static constexpr std::size_t k_delay        = rows::k_delay;
            static constexpr std::size_t k_format       = detail::k_iir_format_index<value_type>;
            static constexpr bool        k_fixed        = format_traits<S>::is_fixed_point;

          public:
            using input_port  = port<S, Ch>; ///< what it reads
            using output_port = port<S, Ch>; ///< what it writes
            using design      = design_type; ///< the half-band: a type, its coefficients constants

            static constexpr ratio       rate_ratio  = Ratio::value; ///< 2/1 or 1/2
            static constexpr std::size_t input_group = k_down;       ///< M frames write exactly L
            /// Never behind: a pair writes when its first frame arrives.
            static constexpr ratio max_shortfall{0, 1};
            /// Up to 1/2 ahead decimating: one frame in from rest writes one out.
            static constexpr ratio max_lead{static_cast<std::uint32_t>(k_down - 1), static_cast<std::uint32_t>(k_down)};
            /// An interpolator writes 2 a frame; a decimator single frames.
            static constexpr std::size_t output_quantum    = k_down == 1 ? k_up : 1;
            static constexpr bool        is_in_place       = false;
            static constexpr bool        has_exact_latency = false; ///< a recursion delays each frequency its own way
            static constexpr bool        rests_at_zero     = true;  ///< joints, latch and ring silent, at the start

            /// Everything one instance remembers, channel after channel in each array; an array a
            /// stage does not use holds one unused value, since a zero-length one is not plain storage on
            /// every standard library.
            struct state {
                std::array<joint, Ch * k_joints>                        joints; ///< the paths' joints
                std::array<value_type, k_is_decimator ? Ch : 1>         latch;  ///< x[2k - 1], decimating
                std::array<value_type, k_delay == 0 ? 1 : Ch * k_delay> ring;   ///< near-linear: path 0's delay
                std::uint32_t                                           at;     ///< the ring's oldest entry
                std::uint32_t                                           dphase; ///< inputs since the last output
            };
            using workspace = no_workspace; ///< nothing

            /// Consumes every input frame and writes outputs_for(frames) frames.
            std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
                const std::size_t frames = in.size() / Ch;
                if constexpr (detail::k_audit_level) {
                    detail::check_audit(out.size() >= outputs_for(st, frames) * Ch, check::index_out_of_range);
                    detail::check_audit(st.dphase < k_down && (k_delay == 0 || st.at < k_delay), check::invariant);
                    if constexpr (!k_fixed) {
                        detail::check_audit(detail::flush_to_zero_as_stated<value_type>(), check::flush_to_zero);
                    }
                }
                if constexpr (k_is_decimator) {
                    return run_down(st, in.data(), frames, out.data());
                }
                else {
                    return run_up(st, in.data(), frames, out.data());
                }
            }

            /// Exactly what the next n frames write, from the decimator's phase.
            static constexpr std::size_t outputs_for(const state& st, std::size_t n) noexcept {
                if constexpr (k_is_decimator) {
                    const std::size_t first = 1 + (k_down - st.dphase) % k_down;
                    return n < first ? 0 : 1 + (n - first) / k_down;
                }
                else {
                    return k_up * n;
                }
            }
            /// The smallest n with outputs_for(n) >= k.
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
            /// ceil(n L / M): from any state, n frames write no more.
            static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
                return (n * k_up + k_down - 1) / k_down;
            }
            /// From rest the first frame of a pair writes: ceil(n L / M).
            static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept { return max_outputs_for(n); }

            /// The nominal latency and its deviation, in output frames: nonlinear, the group delay at
            /// DC and its largest stray over the passband; near-linear, the delay path and the
            /// design's deviation.
            stage_latency latency() const noexcept {
                if constexpr (k_near) {
                    const double nominal = static_cast<double>(k_is_decimator ? k_delay : 2 * k_delay);
                    return {static_cast<float>(nominal),
                            static_cast<float>(design::delay_deviation / (k_is_decimator ? 2.0 : 1.0))};
                }
                else {
                    return {static_cast<float>(design::group_delay_dc / (k_is_decimator ? 2.0 : 1.0)),
                            static_cast<float>(k_is_decimator ? design::deviation_down : design::deviation_up)};
                }
            }
            /// SampleRateTap's window: zero frames after which the state is exactly zero under
            /// flush-to-zero; path frames with the ring's, each two inputs and the latch's decimating.
            static constexpr std::size_t tail_frames() noexcept { return input_frames(design::flush_path[k_format]); }
            /// Zero frames after which full scale has decayed by 120 dB.
            static constexpr std::size_t practical_tail_frames() noexcept {
                return input_frames(design::practical_path);
            }
            /// After the tail: none in fixed point; in floating point the card's bound.
            static constexpr float flush_residue() noexcept {
                if constexpr (k_fixed) {
                    return 0.0f;
                }
                else {
                    constexpr bool   cycles    = k_near && Profile::attenuation_db == 120 && Divisor == 1;
                    constexpr bool   flushed   = CATENAE_FLUSH_TO_ZERO != 0 && detail::k_subnormal_control<value_type>;
                    constexpr double normal    = static_cast<double>(std::numeric_limits<value_type>::min());
                    constexpr double subnormal = static_cast<double>(std::numeric_limits<value_type>::denorm_min());
                    return flushed ? detail::iir_residue(cycles ? 8.0 : 0.0, normal)
                                   : detail::iir_residue(cycles ? 8.0 : 16.0, cycles ? normal : subnormal);
                }
            }

            /// Multiplies per decimated output (per input interpolating), every path's sections.
            static constexpr std::size_t multiplies() noexcept { return rows::k_mults; }

          private:
            /// The decimator's frames: an output at each even input, the odd one latched.
            static std::size_t run_down(state& st, const value_type* x, std::size_t frames, value_type* y) noexcept {
                std::size_t   produced = 0;
                std::uint32_t at       = st.at;
                std::uint32_t dphase   = st.dphase;
                for (std::size_t i = 0; i < frames; ++i) {
                    const value_type* f = x + i * Ch;
                    if (dphase == 0) {
                        for (std::size_t c = 0; c < Ch; ++c) {
                            y[produced * Ch + c] = decimate(st, c, at, f[c]);
                        }
                        at = advance(at);
                        ++produced;
                        dphase = 1;
                    }
                    else {
                        for (std::size_t c = 0; c < Ch; ++c) {
                            st.latch[c] = f[c];
                        }
                        dphase = 0;
                    }
                }
                st.at     = at;
                st.dphase = dphase;
                return produced;
            }

            /// The interpolator's frames: two outputs each.
            static std::size_t run_up(state& st, const value_type* x, std::size_t frames, value_type* y) noexcept {
                std::uint32_t at = st.at;
                for (std::size_t i = 0; i < frames; ++i) {
                    const value_type* f  = x + i * Ch;
                    value_type*       y0 = y + 2 * i * Ch;
                    for (std::size_t c = 0; c < Ch; ++c) {
                        interpolate(st, c, at, f[c], y0 + c, y0 + Ch + c);
                    }
                    at = advance(at);
                }
                st.at = at;
                return 2 * frames;
            }

            static constexpr std::size_t input_frames(std::size_t path) noexcept {
                const std::size_t p = path + k_delay;
                return k_is_decimator ? k_down * (p + 1) : p;
            }

            static constexpr std::uint32_t advance(std::uint32_t at) noexcept {
                if constexpr (k_delay == 0) {
                    return at;
                }
                else {
                    return at + 1 == k_delay ? 0 : at + 1;
                }
            }

            /// One decimated output of channel c, the even input x arriving; the latch holds the odd.
            static value_type decimate(state& st, std::size_t c, std::uint32_t at, value_type x) noexcept {
                joint*      s   = st.joints.data() + c * k_joints;
                const auto& tab = rows::k_value;
                if constexpr (k_near) {
                    value_type&      slot    = st.ring[c * k_delay + at];
                    const value_type delayed = slot;
                    slot                     = x;
                    constexpr std::size_t j  = rows::k_n2 + rows::k_n1 + 1;
                    const joint p1 = detail::allpass2_path<value_type>(tab.second.data(), rows::k_n2, tab.first.data(),
                                                                       rows::k_n1, s, s + j, arith::input(st.latch[c]));
                    return arith::output_mean2(arith::input(delayed), p1);
                }
                else {
                    const joint p0 =
                        detail::allpass1_path<value_type>(tab.path0.data(), rows::k_size0, s, arith::input(x));
                    const joint p1 = detail::allpass1_path<value_type>(
                        tab.path1.data(), rows::k_size1, s + rows::k_size0 + 1, arith::input(st.latch[c]));
                    return arith::output_mean2(p0, p1);
                }
            }

            /// Channel c's two outputs for the input x.
            static void interpolate(state& st, std::size_t c, std::uint32_t at, value_type x, value_type* even,
                                    value_type* odd) noexcept {
                joint*      s   = st.joints.data() + c * k_joints;
                const auto& tab = rows::k_value;
                if constexpr (k_near) {
                    value_type& slot        = st.ring[c * k_delay + at];
                    *even                   = slot;
                    slot                    = x;
                    constexpr std::size_t j = rows::k_n2 + rows::k_n1 + 1;
                    *odd                    = arith::output(detail::allpass2_path<value_type>(
                        tab.second.data(), rows::k_n2, tab.first.data(), rows::k_n1, s, s + j, arith::input(x)));
                }
                else {
                    const joint in = arith::input(x);
                    *even = arith::output(detail::allpass1_path<value_type>(tab.path0.data(), rows::k_size0, s, in));
                    *odd  = arith::output(
                        detail::allpass1_path<value_type>(tab.path1.data(), rows::k_size1, s + rows::k_size0 + 1, in));
                }
            }
        };

        template <typename S, std::size_t Ch, typename Ratio, typename Profile, std::uint32_t Divisor, iir_phase Phase>
        struct is_stage<basic_iir_halfband<S, Ch, Ratio, Profile, Divisor, Phase>> : std::true_type {};

        /// @brief Up by 2 through a recursive half-band at a profile and a design divisor.
        template <typename S, std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using basic_iir_up2 = basic_iir_halfband<S, Ch, ratio_t<2, 1>, Profile, Divisor, Phase>;
        template <std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_up2 = basic_iir_up2<float, Ch, Profile, Divisor, Phase>; ///< in float (D24)
        template <std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_up2_f64 = basic_iir_up2<double, Ch, Profile, Divisor, Phase>; ///< in double
        template <std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_up2_q15 = basic_iir_up2<q15, Ch, Profile, Divisor, Phase>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_up2_q31 = basic_iir_up2<q31, Ch, Profile, Divisor, Phase>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_up2_q4_27 = basic_iir_up2<q4_27, Ch, Profile, Divisor, Phase>; ///< in Q4.27

        /// @brief Down by 2 through a recursive half-band at a profile and a design divisor.
        template <typename S, std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using basic_iir_down2 = basic_iir_halfband<S, Ch, ratio_t<1, 2>, Profile, Divisor, Phase>;
        template <std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_down2 = basic_iir_down2<float, Ch, Profile, Divisor, Phase>; ///< in float (D24)
        template <std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_down2_f64 = basic_iir_down2<double, Ch, Profile, Divisor, Phase>; ///< in double
        template <std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_down2_q15 = basic_iir_down2<q15, Ch, Profile, Divisor, Phase>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_down2_q31 = basic_iir_down2<q31, Ch, Profile, Divisor, Phase>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_down2_q4_27 = basic_iir_down2<q4_27, Ch, Profile, Divisor, Phase>; ///< in Q4.27

        namespace detail {

            /// log2 of a cascade's factor: 1 to 4 for 2 to 16, else 0.
            constexpr std::size_t iir_cascade_stages(std::size_t factor) noexcept {
                return factor == 2    ? std::size_t{1}
                       : factor == 4  ? std::size_t{2}
                       : factor == 8  ? std::size_t{3}
                       : factor == 16 ? std::size_t{4}
                                      : std::size_t{0};
            }

            template <typename S, std::size_t Ch, std::size_t Factor, typename Profile, iir_phase Phase, bool Up,
                      typename Index>
            struct iir_cascade_of;
            template <typename S, std::size_t Ch, std::size_t Factor, typename Profile, iir_phase Phase, bool Up,
                      std::size_t... I>
            struct iir_cascade_of<S, Ch, Factor, Profile, Phase, Up, std::index_sequence<I...>> {
                static_assert(sizeof...(I) != 0,
                              "catenae: a recursive cascade is by 2, 4, 8 or 16, the divisors the designs cover");
                /// Up from the low rate at the divisors 1 to Factor / 2; down to it from Factor / 2 to 1.
                using type = std::conditional_t<
                    Up, chain<basic_iir_up2<S, Ch, Profile, static_cast<std::uint32_t>(std::size_t{1} << I), Phase>...>,
                    chain<basic_iir_down2<S, Ch, Profile, static_cast<std::uint32_t>((Factor / 2) >> I), Phase>...>>;
            };

        } // namespace detail

        /// @brief Down by `Factor` (2, 4, 8 or 16) through recursive half-bands, each designed at its
        /// own rate: a `chain<>`.
        template <typename S, std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using basic_iir_down_by =
            typename detail::iir_cascade_of<S, Ch, Factor, Profile, Phase, false,
                                            std::make_index_sequence<detail::iir_cascade_stages(Factor)>>::type;
        template <std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_down_by = basic_iir_down_by<float, Ch, Factor, Profile, Phase>; ///< in float (D24)
        template <std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_down_by_f64 = basic_iir_down_by<double, Ch, Factor, Profile, Phase>; ///< in double
        template <std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_down_by_q15 = basic_iir_down_by<q15, Ch, Factor, Profile, Phase>; ///< in Q15
        template <std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_down_by_q31 = basic_iir_down_by<q31, Ch, Factor, Profile, Phase>; ///< in Q31
        template <std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_down_by_q4_27 = basic_iir_down_by<q4_27, Ch, Factor, Profile, Phase>; ///< in Q4.27

        /// @brief Up by `Factor` (2, 4, 8 or 16) through recursive half-bands, each designed at its
        /// own rate: a `chain<>`.
        template <typename S, std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using basic_iir_up_by =
            typename detail::iir_cascade_of<S, Ch, Factor, Profile, Phase, true,
                                            std::make_index_sequence<detail::iir_cascade_stages(Factor)>>::type;
        template <std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_up_by = basic_iir_up_by<float, Ch, Factor, Profile, Phase>; ///< in float (D24)
        template <std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_up_by_f64 = basic_iir_up_by<double, Ch, Factor, Profile, Phase>; ///< in double
        template <std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_up_by_q15 = basic_iir_up_by<q15, Ch, Factor, Profile, Phase>; ///< in Q15
        template <std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_up_by_q31 = basic_iir_up_by<q31, Ch, Factor, Profile, Phase>; ///< in Q31
        template <std::size_t Ch, std::size_t Factor, typename Profile = economy,
                  iir_phase Phase = iir_phase::nonlinear>
        using iir_up_by_q4_27 = basic_iir_up_by<q4_27, Ch, Factor, Profile, Phase>; ///< in Q4.27

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_IIR_HALFBAND_H
