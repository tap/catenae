/// @file guard_band.h
/// @brief `basic_guard_band`: the 1:1 guard band filter a chain runs at its lowest rate, after a
/// decimator or before an interpolator, as an odd-order Chebyshev II or a type II FIR.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out; 1:1, in place, input group 1 (frame-synchronous)  |
/// | Purpose    | a half-band's transition band folds onto the guard band (p, 1/2) of the low  |
/// |            | rate, its aliases strongest near Nyquist; this filter removes the band whole |
/// | Order      | the Chebyshev II's, which sets both forms' stop edge: the lowest odd order    |
/// |            | leaving every guard band alias at -A/2 behind the half-band `Kind` names:    |
/// |            | super_economy 5 behind `nonlinear`, else 7; economy and balanced 7;         |
/// |            | transparent 7 behind `nonlinear`, else 11 (SampleRateTap's table)            |
/// | Nonlinear  | `guard_phase::nonlinear`: the Chebyshev II, (n - 1) / 2 biquads and a first- |
/// |            | order section (b2 = a2 = 0), each at unity DC gain, flat to the passband    |
/// |            | within 0.01 dB and A down from its stop edge; run by the biquad kernels:     |
/// |            | transposed direct form II in S floating, direct form I on Q2.29 / Q2.60      |
/// |            | joints with Q2.30 rows in fixed point, five multiplies a section             |
/// | Linear     | `guard_phase::linear`: the even-length symmetric FIR, flat within 0.01 dB   |
/// |            | peak to peak and A down from the same stop edge; in Q15 at 70 dB DspTap's   |
/// |            | Q15 rows, longer at super_economy and balanced; the sum resample's: the     |
/// |            | traits' mac chain in double and fixed point, four partial sums in float     |
/// | Taps       | in a fixed format the first half by row-sum-preserving quantization,        |
/// |            | mirrored: symmetric bit for bit, the zero at Nyquist kept                    |
/// | State      | nonlinear: the cascade's per channel; linear: per channel a line of N - 1 + |
/// |            | `Slack` + 1 frames and the fill past its first N - 1; rests at zero          |
/// | Latency    | nonlinear: not exact, the group delay at DC and its largest stray over the  |
/// |            | passband; linear: exactly (N - 1) / 2 frames                                  |
/// | Tail       | nonlinear: SampleRateTap's window to an exactly zero state under flush-to-  |
/// |            | zero, and 120 dB by recursive_tail.h's search; linear: N - 1, both           |
/// | Residue    | floating Chebyshev II of order 7 or more: a zero-input cycle under flush-to- |
/// |            | zero, within 16 times S's smallest normal; else none, and without flush-to- |
/// |            | zero 32 of S's smallest subnormals                                            |
/// | Limits     | Q15's linear form at transparent runs the double rows' Q1.14 taps: -70.9 and |
/// |            | -69.2 dB from the stop edge, format-limited (DspTap has no Q15 row there)   |
/// | Formats    | float, double, q15, q31, Q4.27 (Q31's arithmetic on the same words)           |
/// | Method     | SampleRateTap's rational/guard_band.h at 4496888 over DspTap's designs and   |
/// |            | rows at 4b30a02 (NOTICE.md); the designs `iir_tables.h`'s                    |
/// | Rationale  | D24, D29, D35, D37, D39, D47, D54, PLAN.md 3.3, 12                            |
///
/// @req{CAT-GUARD-BAND-001} Each form is its card's, every channel alike, in place or not, and
/// the same bits for any chunking and, in the linear form, any slack, in every format.
/// @req{CAT-GUARD-BAND-002} The order behind each kind, the latency, the tails and the residue are
/// the card's; after the tail from a driven state the output is silence, but within the residue
/// where the card states one.
/// @req{CAT-GUARD-BAND-003} At its six settings, both forms are SampleRateTap's filter at 4496888
/// through a run and the tail: double, Q15 and Q31 bit for bit, Q4.27 Q31's words, float within
/// its measured floor of double; and their latency and tail are SampleRateTap's.
/// @req{CAT-GUARD-BAND-004} The linear form's taps in each fixed format are symmetric and sum to
/// the design's, rounded; Q15's attain the tier at 70 dB and its stated limit at 120 dB.
/// @req{CAT-GUARD-BAND-005} At its six settings the Chebyshev II is scipy's own design and the FIR
/// its row through scipy, float and double within their measured floors and Q15's own rows within
/// theirs of the reference clamped to Q15; the Chebyshev II's latency holds scipy's group delay.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_GUARD_BAND_H
#define CATENAE_GUARD_BAND_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

#include "catenae/chain.h" // so that a | b composes what this header declares
#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/iir_fixed.h"
#include "catenae/iir_halfband.h"
#include "catenae/iir_tables.h"
#include "catenae/port.h"
#include "catenae/profile.h"
#include "catenae/ratio.h"
#include "catenae/resample.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// The form of a guard band filter (SampleRateTap's I7).
        enum class guard_phase : std::uint8_t {
            nonlinear, ///< the odd-order Chebyshev II: the cheaper form, its phase nonlinear
            linear,    ///< the even-length symmetric (type II) FIR: linear phase, an exact latency
        };

        /// The half-band a guard band filter serves, beside it in the chain: its aliases are that
        /// half-band's, so the order depends on it.
        enum class half_band_kind : std::uint8_t {
            fir,         ///< the Nyquist half-band, `basic_rational` by 2
            nonlinear,   ///< the recursive half-band, `iir_phase::nonlinear`
            near_linear, ///< the recursive half-band, `iir_phase::near_linear`
        };

        namespace detail {

            /// The Chebyshev II order of a profile's guard band behind a kind (the card's table).
            template <typename Profile, half_band_kind Kind>
            constexpr unsigned guard_band_order() noexcept {
                static_assert(is_profile_v<Profile>,
                              "catenae: a profile is super_economy, economy, balanced or transparent");
                constexpr bool behind_nonlinear = Kind == half_band_kind::nonlinear;
                if constexpr (std::is_same<Profile, super_economy>::value) {
                    return behind_nonlinear ? 5u : 7u;
                }
                else if constexpr (std::is_same<Profile, transparent>::value) {
                    return behind_nonlinear ? 7u : 11u;
                }
                else {
                    return 7u;
                }
            }

            /// The Chebyshev II's rows in storage V: S's conversion floating, Q2.30 fixed.
            template <typename V, typename Design>
            struct guard_band_cheby2_rows {
                static constexpr std::size_t k_sections = Design::count;
                using coefficient_type = std::conditional_t<std::is_floating_point<V>::value, V, std::int32_t>;
                using table_type       = std::array<biquad_row<coefficient_type>, k_sections>;
                static constexpr table_type make() noexcept {
                    table_type t{};
                    for (std::size_t i = 0; i < k_sections; ++i) {
                        for (std::size_t j = 0; j < 5; ++j) {
                            const double c = Design::sections[5 * i + j];
                            if constexpr (std::is_floating_point<V>::value) {
                                t[i][j] = static_cast<V>(c);
                            }
                            else {
                                t[i][j] = round_sat<std::int32_t>(c * 1073741824.0); // Q2.30
                            }
                        }
                    }
                    return t;
                }
                static constexpr table_type k_value = make();
            };

            /// The FIR's taps in storage V: the first half quantized with its sum preserved, then
            /// mirrored (DspTap's quantize_symmetric_row_preserving_sum).
            template <typename V, typename Design>
            struct guard_band_fir_rows {
                static constexpr std::size_t k_taps = Design::taps.size();
                static_assert(k_taps % 2 == 0, "catenae: a guard band FIR is of even length (type II)");
                using coeff      = typename sample_traits<V>::coeff;
                using table_type = std::array<coeff, k_taps>;
                static constexpr table_type make() noexcept {
                    std::array<double, k_taps / 2> half{};
                    for (std::size_t i = 0; i < k_taps / 2; ++i) {
                        half[i] = Design::taps[i];
                    }
                    std::array<coeff, k_taps / 2> q{};
                    quantize_row<V, k_taps / 2>(half, k_taps / 2, q);
                    table_type t{};
                    for (std::size_t i = 0; i < k_taps / 2; ++i) {
                        t[i]              = q[i];
                        t[k_taps - 1 - i] = q[i];
                    }
                    return t;
                }
                static constexpr table_type k_value = make();
            };

            /// The design a form runs: the Chebyshev II, or the FIR (Q15's own row at 70 dB).
            template <typename V, typename Profile, unsigned Order, guard_phase Form>
            struct guard_band_design_of {
                static constexpr unsigned k_a   = Profile::attenuation_db;
                static constexpr unsigned k_num = Profile::passband.up;
                static constexpr unsigned k_den = Profile::passband.down;
                static constexpr bool     k_q15 = std::is_same<V, std::int16_t>::value && k_a == 70;
                using type =
                    std::conditional_t<Form == guard_phase::nonlinear,
                                       guard_band_cheby2_design<k_a, k_num, k_den, Order>,
                                       std::conditional_t<k_q15, guard_band_fir_q15_design<k_a, k_num, k_den, Order>,
                                                          guard_band_fir_design<k_a, k_num, k_den, Order>>>;
            };

            /// The taps of a form: the FIR's; 1 for the Chebyshev II, which keeps no line.
            template <typename Design, guard_phase Form>
            constexpr std::size_t guard_band_taps() noexcept {
                if constexpr (Form == guard_phase::linear) {
                    return Design::taps.size();
                }
                else {
                    return 1;
                }
            }

            /// A form's storage: the Chebyshev II's histories, or the FIR's lines of N - 1 + Slack + 1.
            template <typename S, typename Design, bool Linear, std::size_t Taps, std::size_t Slack>
            struct guard_band_shape {
                using rows                         = guard_band_cheby2_rows<storage_t<S>, Design>;
                static constexpr std::size_t k_k   = rows::k_sections;
                static constexpr std::size_t k_per = format_traits<S>::is_fixed_point ? k_fixed_joints<k_k> : 2 * k_k;
                static constexpr std::size_t k_cap = 0;
            };
            template <typename S, typename Design, std::size_t Taps, std::size_t Slack>
            struct guard_band_shape<S, Design, true, Taps, Slack> {
                using rows                         = guard_band_fir_rows<storage_t<S>, Design>;
                static constexpr std::size_t k_k   = 0;
                static constexpr std::size_t k_per = 0;
                static constexpr std::size_t k_cap = Taps - 1 + Slack + 1; ///< a line's frames
            };

        } // namespace detail

        /// @brief The linear guard band filter's exact latency, (N - 1) / 2 frames: a base of
        /// `basic_guard_band`, empty for the Chebyshev II, which has none.
        template <bool Linear, std::size_t Taps>
        struct guard_band_exact_latency {};
        template <std::size_t Taps>
        struct guard_band_exact_latency<true, Taps> {
            /// (N - 1) / 2 frames.
            static constexpr ratio exact_latency = reduce(ratio{static_cast<std::uint32_t>(Taps - 1), 2});
        };

        /// @brief The guard band filter over `port<S, Ch>` at `Profile`'s numbers, its order chosen
        /// by the half-band `Kind` it serves, in `Form`; `Slack`, the linear form's spare history.
        template <typename S, std::size_t Ch, half_band_kind Kind, typename Profile = economy,
                  guard_phase Form = guard_phase::nonlinear, std::size_t Slack = 64>
        class basic_guard_band
            : public guard_band_exact_latency<
                  Form == guard_phase::linear,
                  detail::guard_band_taps<
                      typename detail::guard_band_design_of<storage_t<S>, Profile,
                                                            detail::guard_band_order<Profile, Kind>(), Form>::type,
                      Form>()> {
            static_assert(Ch >= 1, "catenae: a guard band filter has at least one channel");
            static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                              || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                          "catenae: a guard band filter is float, double, q15, q31 or q4_27");
            using value_type                   = storage_t<S>;
            static constexpr bool     k_fixed  = format_traits<S>::is_fixed_point;
            static constexpr bool     k_linear = Form == guard_phase::linear;
            static constexpr unsigned k_order  = detail::guard_band_order<Profile, Kind>();
            using design_type = typename detail::guard_band_design_of<value_type, Profile, k_order, Form>::type;
            static constexpr std::size_t k_format = detail::k_iir_format_index<value_type>;
            static constexpr std::size_t k_taps   = detail::guard_band_taps<design_type, Form>();
            using history_type                    = typename detail::biquad_history<S>::type;

            using form_shape                   = detail::guard_band_shape<S, design_type, k_linear, k_taps, Slack>;
            using rows                         = typename form_shape::rows;
            static constexpr std::size_t k_cap = form_shape::k_cap;
            static_assert(k_cap <= std::numeric_limits<std::uint32_t>::max(),
                          "catenae: a guard band filter's history line holds at most 2^32 - 1 frames");

          public:
            using input_port  = port<S, Ch>; ///< what it reads
            using output_port = port<S, Ch>; ///< what it writes
            using design      = design_type; ///< the filter: a type, its coefficients constants

            static constexpr ratio       rate_ratio{1, 1};      ///< 1:1
            static constexpr std::size_t input_group = 1;       ///< frame by frame
            static constexpr ratio       max_shortfall{0, 1};   ///< never behind
            static constexpr ratio       max_lead{0, 1};        ///< never ahead
            static constexpr std::size_t output_quantum    = 1; ///< a frame at a time
            static constexpr bool        is_in_place       = true;
            static constexpr bool        has_exact_latency = k_linear; ///< the FIR's (N - 1) / 2; not a recursion's
            static constexpr bool        rests_at_zero     = true;     ///< an empty history

            /// The Chebyshev II order the profile and kind name.
            static constexpr unsigned order = k_order;

            /// Everything one instance remembers: the cascade's histories, or the FIR's lines.
            struct state {
                std::array<history_type, Ch * form_shape::k_per> z;    ///< nonlinear: per channel
                std::array<value_type, Ch * k_cap>               line; ///< linear: per channel, planar
                std::uint32_t                                    fill; ///< linear: frames past a line's first N - 1
            };
            using workspace = no_workspace; ///< nothing

            /// Every frame through the filter.
            std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
                if constexpr (detail::k_audit_level) {
                    detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
                    if constexpr (!k_fixed && !k_linear) {
                        detail::check_audit(detail::flush_to_zero_as_stated<value_type>(), check::flush_to_zero);
                    }
                }
                const std::size_t frames = in.size() / Ch;
                if constexpr (k_linear) {
                    fir(st, in.data(), frames, out.data());
                }
                else if constexpr (k_fixed) {
                    detail::biquad_fixed_block<value_type, form_shape::k_k, Ch>(rows::k_value, 0, st.z.data(),
                                                                                in.data(), frames, out.data());
                }
                else {
                    detail::biquad_cascade_block<value_type, form_shape::k_k, Ch>(rows::k_value, st.z.data(), in.data(),
                                                                                  frames, out.data());
                }
                return frames;
            }

            /// n frames in, n out.
            static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept { return n; }
            /// k frames out need k in.
            static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept { return k; }
            /// n, from any state.
            static constexpr std::size_t max_outputs_for(std::size_t n) noexcept { return n; }

            /// The FIR's exact (N - 1) / 2 and no deviation; the Chebyshev II's group delay at DC
            /// and its largest stray over the passband.
            stage_latency latency() const noexcept {
                if constexpr (k_linear) {
                    return {static_cast<float>(k_taps - 1) / 2.0f, 0.0f};
                }
                else {
                    return {static_cast<float>(design::group_delay_dc), static_cast<float>(design::deviation)};
                }
            }
            /// SampleRateTap's window: the FIR's N - 1, or the Chebyshev II's to an exactly zero state.
            static constexpr std::size_t tail_frames() noexcept {
                if constexpr (k_linear) {
                    return k_taps - 1;
                }
                else {
                    return design::flush_frames[k_format];
                }
            }
            /// 120 dB of decay: the FIR's N - 1, or the Chebyshev II's by recursive_tail.h's search.
            static constexpr std::size_t practical_tail_frames() noexcept {
                if constexpr (k_linear) {
                    return k_taps - 1;
                }
                else {
                    return design::practical_frames[k_format];
                }
            }
            /// After the tail: the card's bound.
            static constexpr float flush_residue() noexcept {
                if constexpr (k_fixed || k_linear) {
                    return 0.0f;
                }
                else {
                    constexpr bool   cycles    = k_order >= 7;
                    constexpr bool   flushed   = CATENAE_FLUSH_TO_ZERO != 0 && detail::k_subnormal_control<value_type>;
                    constexpr double normal    = static_cast<double>(std::numeric_limits<value_type>::min());
                    constexpr double subnormal = static_cast<double>(std::numeric_limits<value_type>::denorm_min());
                    return cycles ? detail::iir_residue(16.0, normal)
                                  : (flushed ? 0.0f : detail::iir_residue(32.0, subnormal));
                }
            }

            /// The linear form's tap t in storage order (symmetric); the Chebyshev II's rows.
            static constexpr const typename rows::table_type& table() noexcept { return rows::k_value; }

          private:
            using traits = sample_traits<value_type>;

            /// The FIR, a frame at a time: append each channel's sample to its line, then dot the
            /// newest N against the taps.
            static void fir(state& st, const value_type* x, std::size_t frames, value_type* y) noexcept {
                const auto&   taps = rows::k_value;
                std::uint32_t fill = st.fill;
                for (std::size_t i = 0; i < frames; ++i) {
                    if (k_taps - 1 + fill == k_cap) {
                        for (std::size_t c = 0; c < Ch; ++c) {
                            value_type* l = st.line.data() + c * k_cap;
                            std::memmove(l, l + fill, (k_taps - 1) * sizeof(value_type));
                        }
                        fill = 0;
                    }
                    for (std::size_t c = 0; c < Ch; ++c) {
                        st.line[c * k_cap + k_taps - 1 + fill] = x[i * Ch + c];
                    }
                    ++fill;
                    for (std::size_t c = 0; c < Ch; ++c) {
                        const value_type* w = st.line.data() + c * k_cap + fill - 1;
                        if constexpr (std::is_same<value_type, float>::value) {
                            float s[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                            detail::row_partial(s, taps.data(), w, k_taps);
                            y[i * Ch + c] = (s[0] + s[1]) + (s[2] + s[3]);
                        }
                        else {
                            y[i * Ch + c] = traits::finalize(
                                detail::row_mac<value_type>(typename traits::accum{}, taps.data(), w, k_taps));
                        }
                    }
                }
                st.fill = fill;
            }
        };

        template <typename S, std::size_t Ch, half_band_kind Kind, typename Profile, guard_phase Form,
                  std::size_t Slack>
        struct is_stage<basic_guard_band<S, Ch, Kind, Profile, Form, Slack>> : std::true_type {};

        template <std::size_t Ch, half_band_kind Kind, typename Profile = economy,
                  guard_phase Form = guard_phase::nonlinear>
        using guard_band = basic_guard_band<float, Ch, Kind, Profile, Form>; ///< in float (D24)
        template <std::size_t Ch, half_band_kind Kind, typename Profile = economy,
                  guard_phase Form = guard_phase::nonlinear>
        using guard_band_f64 = basic_guard_band<double, Ch, Kind, Profile, Form>; ///< in double
        template <std::size_t Ch, half_band_kind Kind, typename Profile = economy,
                  guard_phase Form = guard_phase::nonlinear>
        using guard_band_q15 = basic_guard_band<q15, Ch, Kind, Profile, Form>; ///< in Q15
        template <std::size_t Ch, half_band_kind Kind, typename Profile = economy,
                  guard_phase Form = guard_phase::nonlinear>
        using guard_band_q31 = basic_guard_band<q31, Ch, Kind, Profile, Form>; ///< in Q31
        template <std::size_t Ch, half_band_kind Kind, typename Profile = economy,
                  guard_phase Form = guard_phase::nonlinear>
        using guard_band_q4_27 = basic_guard_band<q4_27, Ch, Kind, Profile, Form>; ///< in Q4.27

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_GUARD_BAND_H
