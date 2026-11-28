/// @file ppm_meter.h
/// @brief `ppm_meter`: a peak programme meter, each channel's quasi-peak reading at every hop,
/// with the ballistics of its design (C5, D11, IEC 60268-10).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Reads      | `port<S, Ch>`; an analyzer, put in a chain by `tap<Ch, ppm_meter<...>>`      |
/// | Detector   | per channel and frame, y += attack (\|x\| - y) where \|x\| > y, else y x     |
/// |            | release (Zolzer, "Digital Audio Signal Processing", 2008, ch. 7); a y below  |
/// |            | S's smallest normal value is set to 0, so silence holds no subnormal. In     |
/// |            | fixed point y += floor(attack (\|x\| - y) / 2^31), else y = floor(y release /  |
/// |            | 2^31), \|x\| saturated, so a level always drains: Q0.31 numbers, y in Q0.31   |
/// |            | for q15 (widened) and q31, in Q4.27's own integers for Q4.27                 |
/// | Configured | a `ppm_design<S>`: `ppm_design<S>::make(ebu_ppm(rate))` for the EBU's Type   |
/// |            | IIb meter, or a caller's times; `set_design()` between calls                 |
/// | Results    | every `Hop` frames, each channel's y at the hop's last frame; `window_frames` |
/// |            | is `Hop`, the ballistics' memory being their own                             |
/// | Result     | `std::array<S, Ch>`, or of int32 levels in fixed point                       |
/// | Reading    | `dbfs(y)`: 20 log10 y over full scale, off the audio path; silence reads     |
/// |            | minus infinity                                                               |
/// | State      | y per channel and the latest result; at rest all zero (`rests_at_zero`)      |
/// | Formats    | float, double, q15, q31 and Q4.27 (D47)                                      |
/// | Limits     | Zolzer's detector meets EBU Tech 3205-E's burst table (its Table 2) at 100,  |
/// |            | 10 and 5 ms, and reads low for shorter bursts: at 48 kHz a 1.5 ms burst      |
/// |            | reads -11.1 dB (the table: -9 +- 1) and 0.5 ms -19.3 (-17 +- 2); a test pins |
/// |            | the five rows. A steady sine reads below its peak by the ripple between its  |
/// |            | peaks: 0.21 dB for 1 kHz at 48 kHz. A NaN holds its channel's y until reset. |
/// |            | In fixed point, below 1 / (1 - release) LSB, 48,641 at 48 kHz (-92.9 dBFS in |
/// |            | q15 and q31, -68.8 in Q4.27), the release is under an LSB and y falls one a  |
/// |            | frame; and each floor makes a fall a little fast: 24 dB in 2.8 s reads       |
/// |            | 0.0014 dB more in q15 and q31, 0.024 in Q4.27                                |
/// | Contraction| pinned at contraction off; a header template, it compiles under the caller's |
/// |            | flags, and a fused multiply-add there can move y by an ULP                   |
/// | Rationale  | D11, D12, D24, D47, D49                                                      |
///
/// @req{CAT-PPM-001} From reset each channel's y follows the card's detector frame by frame,
/// bit for bit, and after every `Hop` frames the result is each channel's y.
/// @req{CAT-PPM-002} With `ebu_ppm` at 48 kHz, isolated 5 kHz bursts of 100, 10, 5, 1.5 and
/// 0.5 ms read the card's numbers below the steady reading, within 0.05 dB, a steady 1 kHz sine
/// reads 0.21 dB below its peak, and a steady tone removed falls 24 dB in 2.8 s; a y below the
/// smallest normal value is 0; a NaN holds.
/// @req{CAT-PPM-003} In q15, q31 and Q4.27 each channel's y follows the card's fixed detector
/// frame by frame, bit for bit; the EBU bursts read the float detector's numbers within 0.05 dB,
/// the fall reads as the card says, and below the release's LSB y falls an LSB a frame to 0.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_PPM_METER_H
#define CATENAE_PPM_METER_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/analyzer_traits.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/convert.h"
#include "catenae/detail/meter.h"
#include "catenae/detail/shift.h"
#include "catenae/port.h"
#include "catenae/ppm_design.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// @brief A peak programme meter over a `port<S, Ch>`, a reading every `Hop` frames.
        template <typename S, std::size_t Ch, std::size_t Hop>
        class basic_ppm_meter {
            static_assert(Hop >= 1 && Hop <= std::size_t{1} << 31u, "catenae: a meter's hop is 1 to 2^31 frames");

          public:
            using input_port                           = port<S, Ch>;                      ///< what it reads
            using value_type                           = storage_t<S>;                     ///< a sample
            using design_type                          = ppm_design<S>;                    ///< its ballistics
            using level_type                           = typename design_type::value_type; ///< what y is held in
            using result_type                          = std::array<level_type, Ch>;       ///< each channel's reading
            using reading_type                         = detail::reading_t<S>;             ///< what a reading is in
            static constexpr std::size_t hop_frames    = Hop;  ///< a result every Hop frames
            static constexpr std::size_t window_frames = Hop;  ///< the ballistics hold the rest
            static constexpr bool        rests_at_zero = true; ///< all zero is at rest

            /// Each channel's detector, and the latest result.
            struct state {
                result_type   level;  ///< y, per channel
                result_type   latest; ///< the latest result
                std::uint32_t frames; ///< frames into the hop
                std::uint32_t ready;  ///< results since reset, wrapping
            };

            /// A meter with `design`'s ballistics.
            explicit constexpr basic_ppm_meter(const design_type& design) noexcept
                : m_design(design) {}

            /// The design.
            constexpr const design_type& design() const noexcept { return m_design; }
            /// A new design, from the next frame on. Between calls only.
            constexpr void set_design(const design_type& design) noexcept { m_design = design; }

            /// Each frame through each channel's detector; a result at each hop's end.
            void analyze(state& st, span<const value_type> in) const noexcept {
                const level_type        attack  = m_design.numbers().attack;
                const level_type        release = m_design.numbers().release;
                const std::size_t       frames  = in.size() / Ch;
                const value_type* const x       = in.data();
                std::size_t             done    = 0;
                while (done < frames) {
                    const std::size_t n = frames - done < Hop - st.frames ? frames - done : Hop - st.frames;
                    for (std::size_t c = 0; c < Ch; ++c) {
                        level_type y = st.level[c];
                        if constexpr (k_fixed) {
                            for (std::size_t f = done; f < done + n; ++f) {
                                y = fixed_step(y, x[f * Ch + c], attack, release);
                            }
                        }
                        else {
                            for (std::size_t f = done; f < done + n; ++f) {
                                const level_type a = std::fabs(x[f * Ch + c]);
                                if (a > y) {
                                    y += attack * (a - y);
                                }
                                else if (std::isnan(a)) {
                                    y = a;
                                }
                                else {
                                    y *= release;
                                }
                                // Either branch can leave a subnormal where nothing flushes it (a
                                // software double, or a host without flush-to-zero): it reads as 0.
                                y = y < std::numeric_limits<level_type>::min() ? level_type{} : y;
                            }
                        }
                        st.level[c] = y;
                    }
                    done += n;
                    st.frames += static_cast<std::uint32_t>(n);
                    if (st.frames == Hop) {
                        st.latest = st.level;
                        st.frames = 0;
                        ++st.ready;
                    }
                }
            }

            /// The latest result.
            const result_type& result(const state& st) const noexcept { return st.latest; }
            /// Results since reset, a count that wraps.
            std::uint32_t results_ready(const state& st) const noexcept { return st.ready; }

            /// 20 log10 of a reading over full scale. Off the audio path.
            static reading_type dbfs(level_type y) noexcept {
                if constexpr (k_fixed) {
                    return detail::amplitude_db(detail::over_full_scale<level_format>(y));
                }
                else {
                    return detail::amplitude_db(static_cast<reading_type>(y));
                }
            }

          private:
            /// One frame of the fixed-point detector: |x| saturated and widened to the level's
            /// format; above y, y += floor(attack (|x| - y) / 2^31), else y = floor(y release / 2^31),
            /// which falls at least one LSB a frame, so a level always drains to 0.
            static level_type fixed_step(level_type y, value_type x, level_type attack, level_type release) noexcept {
                level_type a = detail::meter_magnitude<S>(x);
                if constexpr (std::is_same<S, q15>::value) {
                    a = detail::shift_left(a, 16); // Q0.15 -> Q0.31
                }
                if (a > y) {
                    const std::int64_t rise = static_cast<std::int64_t>(attack) * (static_cast<std::int64_t>(a) - y);
                    return static_cast<level_type>(y + detail::shift_right(rise, 31)); // at most a
                }
                return static_cast<level_type>(
                    detail::shift_right(static_cast<std::int64_t>(y) * static_cast<std::int64_t>(release), 31));
            }

            static constexpr bool k_fixed = format_traits<S>::is_fixed_point;
            /// The format a fixed-point level is in: q15's widened to Q0.31, the others their own.
            using level_format = std::conditional_t<std::is_same<S, q15>::value, q31, S>;

            design_type m_design;
        };

        template <std::size_t Ch, std::size_t Hop>
        using ppm_meter = basic_ppm_meter<float, Ch, Hop>; ///< in float (D24)
        template <std::size_t Ch, std::size_t Hop>
        using ppm_meter_f64 = basic_ppm_meter<double, Ch, Hop>; ///< in double
        template <std::size_t Ch, std::size_t Hop>
        using ppm_meter_q15 = basic_ppm_meter<q15, Ch, Hop>; ///< in Q15, its level in Q0.31
        template <std::size_t Ch, std::size_t Hop>
        using ppm_meter_q31 = basic_ppm_meter<q31, Ch, Hop>; ///< in Q31
        template <std::size_t Ch, std::size_t Hop>
        using ppm_meter_q4_27 = basic_ppm_meter<q4_27, Ch, Hop>; ///< in Q4.27

        template <typename S, std::size_t Ch, std::size_t Hop>
        struct is_analyzer<basic_ppm_meter<S, Ch, Hop>> : std::true_type {};

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_PPM_METER_H
