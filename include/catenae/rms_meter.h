/// @file rms_meter.h
/// @brief `rms_meter`: each channel's energy over a window of whole hops, read as the RMS level.
///
/// An RMS meter sums each channel's squares over the last `Window` frames, a whole number of its
/// `Hop`-frame hops, and gives that energy every hop; its reading is the RMS level. Each hop is
/// summed in frame order, then the window's hops oldest first, in the format's own type, so float
/// sums in float. A fixed-point format sums in 64 bits: Q15's squares exactly, a 32-bit format's
/// each rounded half up to s = floor(log2 Window) fewer bits, so a window of full-scale squares
/// fits. Frames before reset count as silence. Its reading, `dbfs(energy)`, is 10 log10 of the mean
/// square over full scale squared, off the audio path: a full-scale sine reads -3.01 dBFS, silence
/// minus infinity. It is an analyzer: `tap<Ch, rms_meter<S, ...>>` puts it in a chain.
///
/// | Contract    |                                                                                                    |
/// |-------------|----------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in, none out                                                                         |
/// | Configured  | by its template arguments: `Hop` and `Window`, a whole number of hops                              |
/// | Results     | every `Hop` frames, each channel's sum of x^2 over the last `Window` frames                        |
/// | Result      | `std::array<sum, Ch>`: float, double, or `std::int64_t` in units of 2^s raw^2                      |
/// | Reading     | `dbfs(energy)`: 10 log10 of the mean square over full scale squared, off the audio path            |
/// | State       | each hop's sums per channel, the hop so far, the latest result; at rest all zero (`rests_at_zero`) |
/// | Formats     | float, double, q15, q31, Q4.27                                                                     |
/// | Cost        | per frame and channel a square and an add; per hop `Window / Hop` adds a channel                   |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add can move a float sum by an ULP     |
/// | Limits      | a sample that is not finite                                                                        |
///
/// Its requirements, @reqref{CAT-RMS-METER-001} to @reqref{CAT-RMS-METER-005}, are in
/// `requirements/rms_meter.sdoc`, its limit @reqref{CAT-RMS-METER-005}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_RMS_METER_H
#define CATENAE_RMS_METER_H

#include <array>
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


/// Each channel's sum of squares over `Window` frames of a `port<S, Ch>`, every `Hop`.
template <typename S, std::size_t Ch, std::size_t Hop, std::size_t Window = Hop>
class rms_meter {
    static_assert(Hop >= 1 && Window >= Hop && Window % Hop == 0,
                  "catenae: a meter's window is a whole number of its hops");
    static_assert(Window <= std::size_t{1} << 31u, "catenae: a meter's window is at most 2^31 frames");
    static constexpr std::size_t k_hops  = Window / Hop;
    static constexpr int         k_shift = detail::meter_shift<S, Window>();

  public:
    using input_port                           = port<S, Ch>;              ///< what it reads
    using value_type                           = storage_t<S>;             ///< a sample
    using sum_type                             = detail::meter_sum_t<S>;   ///< what squares sum in
    using result_type                          = std::array<sum_type, Ch>; ///< each channel's energy
    using reading_type                         = detail::reading_t<S>;     ///< what a reading is in
    static constexpr std::size_t hop_frames    = Hop;                      ///< a result every Hop frames
    static constexpr std::size_t window_frames = Window;                   ///< over the last Window
    static constexpr bool        rests_at_zero = true;                     ///< all zero is at rest

    /// The bits each square is shifted right by: s for a 32-bit format, else 0.
    static constexpr int shift = k_shift;

    /// Each hop's sums, the hop so far and the latest result.
    struct state {
        std::array<result_type, k_hops> hops;    ///< the window's hops, slot by slot
        result_type                     running; ///< the hop so far
        result_type                     latest;  ///< the latest result
        std::uint32_t                   frames;  ///< frames into the hop
        std::uint32_t                   slot;    ///< where the next hop's sums go
        std::uint32_t                   ready;   ///< results since reset, wrapping
    };

    /// Each frame's squares into the hop; a result at each hop's end.
    void analyze(state& st, span<const value_type> in) const noexcept {
        const std::size_t       frames = in.size() / Ch;
        const value_type* const x      = in.data();
        std::size_t             done   = 0;
        while (done < frames) {
            const std::size_t n = frames - done < Hop - st.frames ? frames - done : Hop - st.frames;
            for (std::size_t c = 0; c < Ch; ++c) {
                sum_type sum = st.running[c];
                for (std::size_t f = done; f < done + n; ++f) {
                    const value_type v = x[f * Ch + c];
                    sum += detail::meter_product<S, k_shift>(v, v);
                }
                st.running[c] = sum;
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

    /// The mean square over full scale squared of a window's energy.
    static reading_type mean_square(sum_type energy) noexcept {
        // 2^(s - 2F) / Window, a constant: the units of a sum over the window's frames.
        constexpr reading_type per_unit =
            detail::power_of_two<reading_type>(k_shift - 2 * format_traits<S>::fraction_bits)
            / static_cast<reading_type>(Window);
        return static_cast<reading_type>(energy) * per_unit;
    }

    /// 10 log10 of the mean square over full scale squared. Off the audio path.
    static reading_type dbfs(sum_type energy) noexcept {
        return detail::power_db(mean_square(energy));
    }

  private:
    /// The hop's sums into the window, and the window's sums as the result.
    static void close_hop(state& st) noexcept {
        st.hops[st.slot] = st.running;
        st.running       = result_type{};
        st.slot          = st.slot + 1 == k_hops ? 0 : st.slot + 1;
        for (std::size_t c = 0; c < Ch; ++c) {
            sum_type sum = sum_type{};
            for (std::size_t h = 0; h < k_hops; ++h) {
                const std::size_t at = st.slot + h < k_hops ? st.slot + h : st.slot + h - k_hops;
                sum += st.hops[at][c];
            }
            st.latest[c] = sum;
        }
        st.frames = 0;
        ++st.ready;
    }
};


template <typename S, std::size_t Ch, std::size_t Hop, std::size_t Window>
struct is_analyzer<rms_meter<S, Ch, Hop, Window>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_RMS_METER_H
