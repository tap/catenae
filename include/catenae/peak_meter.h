/// @file peak_meter.h
/// @brief `peak_meter`: each channel's largest sample magnitude over a window of whole hops.
///
/// A peak meter takes each channel's largest magnitude over the last `Window` frames, a whole
/// number of its `Hop`-frame hops, and gives a result every hop. It keeps each hop's largest per
/// channel and, at each hop's end, takes the largest of the window's hops, oldest first, a NaN
/// winning and then staying, so a NaN shows wherever in the window it is. Frames before reset count
/// as silence. A fixed-point magnitude saturates, so the most negative value reads as the most
/// positive. Its reading, `dbfs(peak)`, is 20 log10 of the peak over full scale, off the audio path
/// through a compiled log10: full scale is 1, or 2^F raw for a fixed-point format, so Q4.27 reads
/// above 0 dBFS in its headroom, and silence reads minus infinity. It is an analyzer:
/// `tap<Ch, peak_meter<S, ...>>` puts it in a chain.
///
/// | Contract   |                                                                                                    |
/// |------------|----------------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in, none out                                                                         |
/// | Configured | by its template arguments: `Hop` and `Window`, a whole number of hops                              |
/// | Results    | every `Hop` frames, each channel's largest \|x\| over the last `Window` frames                     |
/// | Result     | `std::array<storage, Ch>`, in the format's own units                                               |
/// | Reading    | `dbfs(peak)`: 20 log10 of the peak over full scale, off the audio path                             |
/// | State      | each hop's peak per channel, the hop so far, the latest result; at rest all zero (`rests_at_zero`) |
/// | Formats    | float, double, q15, q31, Q4.27                                                                     |
/// | Cost       | per frame and channel a magnitude and a comparison; per hop `Window / Hop` hops compared a channel |
/// | Limits     | a NaN in the window                                                                                |
///
/// Its requirements, @reqref{CAT-PEAK-METER-001} to @reqref{CAT-PEAK-METER-005}, are in
/// `requirements/peak_meter.sdoc`, its limit @reqref{CAT-PEAK-METER-005}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_PEAK_METER_H
#define CATENAE_PEAK_METER_H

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


/// Each channel's largest magnitude over `Window` frames of a `port<S, Ch>`, every `Hop`.
template <typename S, std::size_t Ch, std::size_t Hop, std::size_t Window = Hop>
class peak_meter {
    static_assert(Hop >= 1 && Window >= Hop && Window % Hop == 0,
                  "catenae: a meter's window is a whole number of its hops");
    static_assert(Window <= std::size_t{1} << 31u, "catenae: a meter's window is at most 2^31 frames");
    static constexpr std::size_t k_hops = Window / Hop;

  public:
    using input_port                           = port<S, Ch>;                ///< what it reads
    using value_type                           = storage_t<S>;               ///< a sample, and a peak
    using result_type                          = std::array<value_type, Ch>; ///< each channel's peak
    using reading_type                         = detail::reading_t<S>;       ///< what a reading is in
    static constexpr std::size_t hop_frames    = Hop;                        ///< a result every Hop frames
    static constexpr std::size_t window_frames = Window;                     ///< over the last Window
    static constexpr bool        rests_at_zero = true;                       ///< all zero is at rest

    /// Each hop's peaks, the hop so far and the latest result.
    struct state {
        std::array<result_type, k_hops> hops;    ///< the window's hops, slot by slot
        result_type                     running; ///< the hop so far
        result_type                     latest;  ///< the latest result
        std::uint32_t                   frames;  ///< frames into the hop
        std::uint32_t                   slot;    ///< where the next hop's peaks go
        std::uint32_t                   ready;   ///< results since reset, wrapping
    };

    /// Each frame's magnitudes into the hop; a result at each hop's end.
    void analyze(state& st, span<const value_type> in) const noexcept {
        const std::size_t       frames = in.size() / Ch;
        const value_type* const x      = in.data();
        std::size_t             done   = 0;
        while (done < frames) {
            const std::size_t n = frames - done < Hop - st.frames ? frames - done : Hop - st.frames;
            for (std::size_t f = done; f < done + n; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    st.running[c] = detail::meter_larger(st.running[c], detail::meter_magnitude<S>(x[f * Ch + c]));
                }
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

    /// 20 log10 of a peak over full scale. Off the audio path.
    static reading_type dbfs(value_type peak) noexcept {
        return detail::amplitude_db(detail::over_full_scale<S>(peak));
    }

  private:
    /// The hop's peaks into the window, and the window's largest as the result.
    static void close_hop(state& st) noexcept {
        st.hops[st.slot] = st.running;
        st.running       = result_type{};
        st.slot          = st.slot + 1 == k_hops ? 0 : st.slot + 1;
        // The oldest hop is in the slot the next will take; each channel's largest is
        // taken oldest first, so a NaN stays wherever in the window it is.
        for (std::size_t c = 0; c < Ch; ++c) {
            value_type largest = value_type{};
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
struct is_analyzer<peak_meter<S, Ch, Hop, Window>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_PEAK_METER_H
