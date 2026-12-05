/// @file true_peak_meter.h
/// @brief `true_peak_meter`: each channel's largest magnitude interpolated four times, after BS.1770-4 Annex 2.
///
/// A true-peak meter interpolates each channel four times by ITU-R BS.1770-4 Annex 2's order-48,
/// four-phase FIR and takes the absolute value: the four rows of the Annex's table, each dotted
/// with the channel's last 12 frames oldest first, are the four interpolated points of each frame.
/// It gives each channel's largest point over the last `Window` frames, a whole number of its
/// `Hop`-frame hops, every hop; frames before reset count as silence. The same filter serves every
/// rate, 4x of it: the Annex's 48 kHz filter, its ratio preferred at any rate. It applies no
/// 12.04 dB attenuation: the sums have the headroom. The taps are the Annex's, multiples of 2^-13,
/// exact in float and double, which sum each point in S, its products in tap order; a fixed-point
/// format sums in integers, exactly under any compiler flags, with no rounding point and no
/// overflow: the largest sum, 2.023 x full scale, is below 2^30 from Q15 and 2^46 from 32 bits. A
/// fixed-point format's result is in units of 2^-13 raw, an `int32_t` for 16-bit storage and an
/// `int64_t` for 32-bit storage. Its reading, `dbtp(peak)`, is 20 log10 of the peak over full
/// scale, off the audio path; it reads above 0 dB TP where the waveform is, and silence reads minus
/// infinity.
///
/// The filter delays by 23.5 points at 4x: frame n's points are the waveform at n - 5.875, -5.625,
/// -5.375 and -5.125 frames, so a peak's result can come a hop after the frame that holds it. It is
/// the Annex's filter as published, and its limits are that filter's: its points fall an eighth of
/// a frame off the samples, so a peak on a sample reads below it, and its phases pass a steady
/// level at +0.014 and -0.238 dB, so EBU Tech 3341's true-peak signals read away from its table's
/// values, within the Tech's tolerance. A NaN among a channel's last 12 frames is its result until
/// the window has passed it. It is an analyzer: `tap<Ch, true_peak_meter<S, ...>>` puts it in a
/// chain.
///
/// | Contract    |                                                                                                    |
/// |-------------|----------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in, none out                                                                         |
/// | Configured  | by its template arguments: `Hop` and `Window`, a whole number of hops                              |
/// | Results     | every `Hop` frames, each channel's largest interpolated magnitude over the last `Window` frames    |
/// | Result      | `std::array<peak, Ch>`: in S when floating, in units of 2^-13 raw when fixed                       |
/// | Reading     | `dbtp(peak)`: 20 log10 of the peak over full scale, off the audio path                             |
/// | State       | a channel's last 12 frames twice over, each hop's peaks, the hop so far, the latest; rests at zero |
/// | Formats     | float, double, q15, q31, Q4.27                                                                     |
/// | Delay       | 23.5 points at 4x: frame n's points at n - 5.875, -5.625, -5.375 and -5.125 frames                 |
/// | Cost        | a frame and channel: 48 multiply-adds, 4 magnitudes, 4 comparisons; a hop: `Window / Hop` compared |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add can move a float point by an ULP   |
/// | Limits      | the Annex's filter: a peak on a sample, its phases' DC gains, EBU Tech 3341's signals; a NaN       |
///
/// Its requirements, @reqref{CAT-TRUE-PEAK-001} to @reqref{CAT-TRUE-PEAK-008}, are in
/// `requirements/true_peak_meter.sdoc`, its limits @reqref{CAT-TRUE-PEAK-005} to
/// @reqref{CAT-TRUE-PEAK-008}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TRUE_PEAK_METER_H
#define CATENAE_TRUE_PEAK_METER_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/analyzer_traits.h"
#include "catenae/detail/meter.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// BS.1770-4 Annex 2's order-48, 4-phase interpolating FIR, as published: phase by
    /// phase, its twelve coefficients in the Annex's order, each the integer it is times
    /// 2^-13 (0.0017089843750 is 14 x 2^-13).
    inline constexpr std::array<std::array<std::int16_t, 12>, 4> k_true_peak_phases = {{
        {{14, 90, -161, 272, -487, 1125, 7964, -838, 390, -218, 122, -68}},
        {{-239, 240, -424, 730, -1364, 3810, 6388, -1641, 832, -477, 271, -155}},
        {{-155, 271, -477, 832, -1641, 6388, 3810, -1364, 730, -424, 240, -239}},
        {{-68, 122, -218, 390, -838, 7964, 1125, -487, 272, -161, 90, 14}},
    }};

    /// The bits the Annex's coefficients are fractions of.
    inline constexpr int k_true_peak_fraction_bits = 13;

    /// What an interpolated point is summed in, and a peak held in: the sample's own type
    /// when it floats; for a fixed-point format an integer wide enough to hold the sum
    /// exactly, 32 bits from 16-bit storage and 64 from 32-bit storage.
    template <typename S>
    using true_peak_t = std::conditional_t<!format_traits<S>::is_fixed_point, storage_t<S>,
                                           std::conditional_t<sizeof(storage_t<S>) == 2, std::int32_t, std::int64_t>>;

    /// The coefficients in the type a point is summed in: exactly the Annex's numbers for
    /// a floating format, their integers for a fixed-point one.
    template <typename S>
    constexpr std::array<std::array<true_peak_t<S>, 12>, 4> true_peak_taps() noexcept {
        using value = true_peak_t<S>;
        std::array<std::array<value, 12>, 4> taps{};
        for (std::size_t k = 0; k < 4; ++k) {
            for (std::size_t j = 0; j < 12; ++j) {
                if constexpr (std::is_floating_point<value>::value) {
                    taps[k][j] =
                        static_cast<value>(k_true_peak_phases[k][j]) * power_of_two<value>(-k_true_peak_fraction_bits);
                }
                else {
                    taps[k][j] = static_cast<value>(k_true_peak_phases[k][j]);
                }
            }
        }
        return taps;
    }

} // namespace detail


/// Each channel's largest interpolated magnitude over `Window` frames of a
/// `port<S, Ch>`, every `Hop`, after BS.1770-4 Annex 2.
template <typename S, std::size_t Ch, std::size_t Hop, std::size_t Window = Hop>
class true_peak_meter {
    static_assert(Hop >= 1 && Window >= Hop && Window % Hop == 0,
                  "catenae: a meter's window is a whole number of its hops");
    static_assert(Window <= std::size_t{1} << 31u, "catenae: a meter's window is at most 2^31 frames");
    static constexpr std::size_t k_hops    = Window / Hop;
    static constexpr std::size_t k_taps    = 12;
    static constexpr auto        k_weights = detail::true_peak_taps<S>();

  public:
    using input_port                           = port<S, Ch>;               ///< what it reads
    using value_type                           = storage_t<S>;              ///< a sample
    using peak_type                            = detail::true_peak_t<S>;    ///< a point, and a peak
    using result_type                          = std::array<peak_type, Ch>; ///< each channel's peak
    using reading_type                         = detail::reading_t<S>;      ///< what a reading is in
    static constexpr std::size_t hop_frames    = Hop;                       ///< a result every Hop frames
    static constexpr std::size_t window_frames = Window;                    ///< over the last Window
    static constexpr bool        rests_at_zero = true;                      ///< all zero is at rest

    /// Each channel's last frames, each hop's peaks, the hop so far and the latest result.
    struct state {
        std::array<std::array<value_type, 2 * k_taps>, Ch> history; ///< the last 12 frames, twice
        std::array<result_type, k_hops>                    hops;    ///< the window's hops
        result_type                                        running; ///< the hop so far
        result_type                                        latest;  ///< the latest result
        std::uint32_t                                      at;      ///< where the next frame goes
        std::uint32_t                                      frames;  ///< frames into the hop
        std::uint32_t                                      slot;    ///< where the next hop goes
        std::uint32_t                                      ready;   ///< results since reset, wrapping
    };

    /// Each frame's four points into the hop; a result at each hop's end.
    void analyze(state& st, span<const value_type> in) const noexcept {
        const std::size_t       frames = in.size() / Ch;
        const value_type* const x      = in.data();
        std::size_t             done   = 0;
        while (done < frames) {
            const std::size_t n = frames - done < Hop - st.frames ? frames - done : Hop - st.frames;
            for (std::size_t f = done; f < done + n; ++f) {
                // The frame goes in twice, so its last 12 frames, oldest first, are one
                // run from the slot after it.
                const std::uint32_t at = st.at;
                for (std::size_t c = 0; c < Ch; ++c) {
                    value_type* const h = st.history[c].data();
                    h[at]               = x[f * Ch + c];
                    h[at + k_taps]      = x[f * Ch + c];
                    st.running[c]       = detail::meter_larger(st.running[c], largest_point(h + at + 1));
                }
                st.at = at + 1 == k_taps ? 0 : at + 1;
            }
            done += n;
            st.frames += static_cast<std::uint32_t>(n);
            if (st.frames == Hop) {
                close_hop(st);
            }
        }
    }

    /// The latest result.
    const result_type& result(const state& st) const noexcept {
        return st.latest;
    }

    /// Results since reset, a count that wraps.
    std::uint32_t results_ready(const state& st) const noexcept {
        return st.ready;
    }

    /// 20 log10 of a peak over full scale, in dB TP. Off the audio path.
    static reading_type dbtp(peak_type peak) noexcept {
        if constexpr (format_traits<S>::is_fixed_point) {
            constexpr reading_type scale = detail::power_of_two<reading_type>(-detail::k_true_peak_fraction_bits);
            return detail::amplitude_db(detail::over_full_scale<S>(peak) * scale);
        }
        else {
            return detail::amplitude_db(static_cast<reading_type>(peak));
        }
    }

  private:
    /// The largest magnitude of a frame's four points, from its last 12 frames, oldest first.
    static peak_type largest_point(const value_type* w) noexcept {
        peak_type largest = peak_type{};
        for (std::size_t k = 0; k < 4; ++k) {
            peak_type point = peak_type{};
            for (std::size_t m = 0; m < k_taps; ++m) {
                point += k_weights[k][m] * static_cast<peak_type>(w[m]);
            }
            largest = detail::meter_larger(largest, magnitude(point));
        }
        return largest;
    }

    /// |point|: a floating one's, and an integer sum's, which is far inside its type.
    static peak_type magnitude(peak_type point) noexcept {
        if constexpr (std::is_floating_point<peak_type>::value) {
            return std::fabs(point);
        }
        else {
            return point < 0 ? static_cast<peak_type>(-point) : point;
        }
    }

    /// The hop's peaks into the window, and the window's largest as the result.
    static void close_hop(state& st) noexcept {
        st.hops[st.slot] = st.running;
        st.running       = result_type{};
        st.slot          = st.slot + 1 == k_hops ? 0 : st.slot + 1;
        for (std::size_t c = 0; c < Ch; ++c) {
            peak_type largest = peak_type{};
            for (std::size_t h = 0; h < k_hops; ++h) {
                const std::size_t at = st.slot + h < k_hops ? st.slot + h : st.slot + h - k_hops;
                largest              = detail::meter_larger(largest, st.hops[at][c]);
            }
            st.latest[c] = largest;
        }
        st.frames = 0;
        ++st.ready;
    }
};


template <typename S, std::size_t Ch, std::size_t Hop, std::size_t Window>
struct is_analyzer<true_peak_meter<S, Ch, Hop, Window>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_TRUE_PEAK_METER_H
