/// @file fft_fir_design.h
/// @brief The FFT FIR's design: its taps' spectrum, made in double into the caller's table, or a checked table.
///
/// An `fft_fir_design<S, Taps, Hop, Phase>` is the Hop + 1 bins an FFT FIR multiplies by: the
/// spectrum of a `fir_design<S, Taps, Phase>`'s taps zero-padded to N = 2 Hop samples, times 2/N
/// in float and double and unscaled in Q2.29 in q31 and Q4.27, each part below 4 (+12 dB). Only
/// `from_taps()` and `from_table()` produce one, and it is always a view of the caller's table: its bins
/// pass a configuration's 512 bytes from Hop = 64 in float, and a shorter FIR runs cheaper direct.
/// `from_taps()` widens the taps to double (from Q1.30 in q31 and Q4.27), runs the double engine's
/// forward over N, so it needs the double FFT (`CATENAE_FFT_F64`), scales by 2/N, exact since N is
/// a power of two, or to Q2.29, and rounds each part once into the table, half away from zero in
/// Q2.29, through `workspace_size` complex doubles of the caller's: the frame, and the double FFT's
/// scratch on a back end. It runs on the caller's stack, software double on a single-precision FPU:
/// on a Cortex-M33 (Bench run 46028066821), 255 float taps in hops of 256 take 0.59 M
/// instructions and 872 B of stack at worst. It assumes that the table outlives the design, and
/// that a table given to a linear-phase design is of linear-phase taps, which no check without the
/// maths library can see; `tools/tablegen`'s tables are, as CTest checks.
///
/// | Contract |                                                                                                       |
/// |----------|-------------------------------------------------------------------------------------------------------|
/// | A design | `fft_fir_design<S, Taps, Hop, Phase>`: Hop + 1 bins of `complex<S>`, a view of a table                |
/// | Spectrum | the taps' over N = 2 Hop: times 2/N in float and double, in Q2.29 in q31 and Q4.27, below 4           |
/// | Hop      | a power of two from 2 to 32,768, at least Taps - 1; `fft_fir_hop_for(taps)` the default               |
/// | Made     | `from_taps(taps, table, workspace)`: in double, into `table`;                                         |
/// |          | `status::out_of_range` if a bin does not fit                                                          |
/// | Table    | `from_table`: every part finite, DC and Nyquist real; a constant does not compile, else the handler   |
/// | By bits  | a table's zero imaginary part and its latency's deviation are read by their bits, whatever the thread |
/// | Latency  | the taps design's: (Taps - 1)/2 frames at linear phase, else as stated: finite, of either sign        |
/// | Read at  | `response_at()`, at any frequency (`catenae/fft_fir_response.h`)                                      |
/// | Cost     | `from_taps()`: one double transform of N, on the caller's stack, outside the audio path               |
/// | Formats  | float, double, q31 and Q4.27: one integer design, Q4.27 being q31's integers read 24 dB higher        |
///
/// Its requirements, @reqref{CAT-FFT-FIR-DESIGN-001} to @reqref{CAT-FFT-FIR-DESIGN-005}, are in
/// `requirements/fft_fir_design.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FFT_FIR_DESIGN_H
#define CATENAE_FFT_FIR_DESIGN_H

#include <array>
#include <cstddef>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/expected.h"
#include "catenae/fft.h"
#include "catenae/fir_design.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/table_view.h"

CATENAE_BEGIN_NAMESPACE


CATENAE_BEGIN_FFT_NAMESPACE


/// The longest hop an FFT FIR runs: its transform of twice that is the longest with
/// constant tables (`fft_max_table_size`).
inline constexpr std::size_t max_fft_fir_hop = fft_max_table_size / 2;


/// The default hop for `taps` taps: the smallest power of two at least
/// max(taps - 1, 16) (DspTap's).
constexpr std::size_t fft_fir_hop_for(std::size_t taps) noexcept {
    const std::size_t least = taps > 17 ? taps - 1 : 16;
    std::size_t       block = 16;
    while (block < least) {
        block *= 2;
    }
    return block;
}


CATENAE_END_FFT_NAMESPACE


namespace detail {

    CATENAE_BEGIN_FFT_NAMESPACE

    /// Whether a part, in units of 2^-29, rounds half away from zero into int32: below 4.
    constexpr bool fft_fir_fits_q229(double scaled) noexcept {
        return scaled > -2147483648.5 && scaled < 2147483647.5;
    }

    /// Whether a hop is one an FFT FIR of `taps` taps runs.
    constexpr bool fft_fir_hop_ok(std::size_t taps, std::size_t block) noexcept {
        return block >= 2 && block <= max_fft_fir_hop && (block & (block - 1u)) == 0u && block + 1 >= taps;
    }

    /// Whether every part of `h` is finite and its DC and Nyquist bins are real: a floating
    /// imaginary part zero by its bits, so a subnormal one is not, whatever the thread.
    template <typename C, std::size_t Bins>
    constexpr bool fft_fir_table_ok(const complex<C>* h) noexcept {
        bool finite = true;
        for (std::size_t k = 0; k < Bins; ++k) {
            finite = finite && fir_finite(h[k].re) && fir_finite(h[k].im);
        }
        return finite && fir_same(h[0].im, C{}) && fir_same(h[Bins - 1].im, C{});
    }

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


CATENAE_BEGIN_FFT_NAMESPACE


/// The spectrum an FFT FIR multiplies by: of a `fir_design<S, Taps, Phase>`'s taps
/// over a transform of 2 Hop, times 2 / (2 Hop), viewed. A class, not an aggregate:
/// only `from_taps()` and `from_table()` produce one.
template <typename S, std::size_t Taps, std::size_t Hop, fir_phase Phase = fir_phase::linear>
class fft_fir_design : private detail::fir_stored_latency<Phase> {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q31>::value
                      || std::is_same<S, q4_27>::value,
                  "catenae: an FFT FIR design is float, double, q31 or q4_27");
    static_assert(Taps >= 1, "catenae: an FFT FIR has at least one tap");
    static_assert(detail::fft_fir_hop_ok(Taps, Hop),
                  "catenae: an FFT FIR's hop is a power of two from 2 to 32,768, at least Taps - 1");
    using stored_latency = detail::fir_stored_latency<Phase>;

  public:
    using value_type                       = storage_t<S>;               ///< one part of a bin
    using bin_type                         = complex<value_type>;        ///< one bin
    using taps_type                        = fir_design<S, Taps, Phase>; ///< what from_taps() takes
    static constexpr std::size_t tap_count = Taps;                       ///< the FIR's taps
    static constexpr std::size_t hop       = Hop;                        ///< frames a hop
    static constexpr std::size_t length    = 2 * Hop;                    ///< the transform's N
    static constexpr std::size_t bins      = Hop + 1;                    ///< N/2 + 1, DC to Nyquist
    static constexpr fir_phase   phase     = Phase;                      ///< linear or any
    using table_type                       = std::array<bin_type, bins>; ///< the spectrum

    /// The complex doubles of the caller's from_taps() works in: the frame, and the double
    /// transform's scratch where its engine takes some (`fft_scratch_size<double>`).
    static constexpr std::size_t workspace_size = bins + fft_scratch_size<double>(length);

    /// The spectrum of `taps`, written into `table`, which the design views, through
    /// `workspace`: `status::out_of_range` if a bin does not fit S. Outside the audio path.
    static expected<fft_fir_design, status> from_taps(const taps_type& taps, span<bin_type, bins> table,
                                                      span<complex<double>, workspace_size> workspace) noexcept {
        using traits = sample_traits<value_type>;
        for (complex<double>& v : workspace) {
            v = complex<double>{0.0, 0.0};
        }
        const typename taps_type::coefficient_type* const h = taps.data();
        for (std::size_t k = 0; k < Taps; ++k) { // the forward reads {x[2n], x[2n + 1]}
            const double v = format_traits<S>::is_fixed_point ? static_cast<double>(h[k]) / traits::coeff_scale
                                                              : static_cast<double>(h[k]);
            if (k % 2 == 0) {
                workspace[k / 2].re = v;
            }
            else {
                workspace[k / 2].im = v;
            }
        }
        if constexpr (workspace_size > bins) {
            fft_plan<double>::of<length>().forward(workspace.template first<bins>(),
                                                   workspace.template subspan<bins>());
        }
        else {
            fft_plan<double>::of<length>().forward(workspace);
        }
        bool fits = true;
        if constexpr (format_traits<S>::is_fixed_point) {
            constexpr double q229 = 536870912.0; // Q2.29: 2^29 a unit, each part below 4
            for (std::size_t k = 0; k < bins; ++k) {
                const double re = workspace[k].re * q229;
                const double im = workspace[k].im * q229;
                fits            = fits && detail::fft_fir_fits_q229(re) && detail::fft_fir_fits_q229(im);
                table[k]        = bin_type{round_sat<value_type>(re), round_sat<value_type>(im)};
            }
        }
        else {
            const double scale = 1.0 / static_cast<double>(Hop); // 2/N, a power of two: exact
            for (std::size_t k = 0; k < bins; ++k) {
                const value_type re = traits::make_coeff(workspace[k].re * scale);
                const value_type im = traits::make_coeff(workspace[k].im * scale);
                fits                = fits && detail::fir_finite(re) && detail::fir_finite(im);
                table[k]            = bin_type{re, im};
            }
        }
        if (!fits) {
            return unexpected(status::out_of_range);
        }
        return fft_fir_design(table_view<bin_type, bins>(table), taps.latency());
    }

    /// A linear-phase FFT FIR from its spectrum, checked: finite, DC and Nyquist real. A
    /// table that fails does not initialise a constant; at run time it reaches the handler.
    static constexpr fft_fir_design from_table(const table_view<bin_type, bins>& spectrum) noexcept {
        static_assert(Phase == fir_phase::linear,
                      "catenae: an FFT FIR of any taps states its latency: from_table(spectrum, latency)");
        check_always(detail::fft_fir_table_ok<value_type, bins>(spectrum.data()), check::table_rejected);
        return fft_fir_design(spectrum, made_latency());
    }

    /// Any FFT FIR from its spectrum and the latency its generator measured, checked as the linear
    /// one is, its nominal latency finite, negative where the group delay is, and its deviation
    /// finite and not below 0, each as an FIR design's table's is: the deviation by its bits, -0
    /// stated as 0.
    static constexpr fft_fir_design from_table(const table_view<bin_type, bins>& spectrum,
                                               stage_latency                     latency) noexcept {
        static_assert(Phase == fir_phase::any,
                      "catenae: a linear-phase FFT FIR's latency is its type's: from_table(spectrum)");
        check_always(detail::fft_fir_table_ok<value_type, bins>(spectrum.data()) && detail::fir_latency_ok(latency),
                     check::table_rejected);
        return fft_fir_design(spectrum, detail::fir_latency_stated(latency));
    }

    /// Bins 0 to Hop.
    constexpr span<const bin_type, bins> table() const noexcept {
        return m_spectrum.values();
    }

    /// The first bin, for a kernel.
    constexpr const bin_type* data() const noexcept {
        return m_spectrum.data();
    }

    /// `{nominal, deviation}`, in frames: (Taps - 1) / 2 and 0 for linear phase.
    constexpr stage_latency latency() const noexcept {
        if constexpr (Phase == fir_phase::linear) {
            return made_latency();
        }
        else {
            return this->stored;
        }
    }

  private:
    constexpr fft_fir_design(const table_view<bin_type, bins>& spectrum, stage_latency latency) noexcept
    : stored_latency(latency)
    , m_spectrum(spectrum) {}

    /// A linear-phase design's latency.
    static constexpr stage_latency made_latency() noexcept {
        return {static_cast<float>(Taps - 1) * 0.5f, 0.0f};
    }

    table_view<bin_type, bins> m_spectrum;
};


/// Any FIR's spectrum: its latency the design's, not its type's.
template <typename S, std::size_t Taps, std::size_t Hop>
using fft_fir_any_design = fft_fir_design<S, Taps, Hop, fir_phase::any>;


CATENAE_END_FFT_NAMESPACE


/// A design always views its spectrum.
template <typename S, std::size_t Taps, std::size_t Hop, fir_phase Phase>
struct holds_view<fft_fir_design<S, Taps, Hop, Phase>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_FFT_FIR_DESIGN_H
