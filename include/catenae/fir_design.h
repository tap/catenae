/// @file fir_design.h
/// @brief Direct-form FIR designs: a Kaiser-windowed low-pass, high-pass, band-pass or band-stop, and a checked table.
///
/// A design is what a `fir` runs: the impulse response h[0] to h[Taps - 1] in `sample_traits`'
/// coefficient type, made only by `from_spec()` or `from_table()`, held by value while it fits 512
/// bytes and otherwise viewed (`table_view`). At `fir_phase::linear` h is symmetric or
/// antisymmetric, a delay of exactly (Taps - 1) / 2 frames; at `fir_phase::any`
/// (`fir_any_design`) it is any h, with the latency its generator states, a group delay and so of
/// either sign: a minimum-phase bell that boosts has one below 0 at DC. `from_spec()` takes the
/// ideal response's impulse response times a Kaiser window, its beta from the attenuation (Kaiser
/// 1974; Oppenheim and Schafer, 3rd ed., 7.5-7.6): `fir_lowpass{cutoff, attenuation_db}` at unity
/// gain at DC, `fir_highpass` delta less the low-pass, `fir_bandpass{low, high, attenuation_db}`
/// the difference of two low-passes, and `fir_bandstop` delta less the band-pass. Each edge is at
/// half amplitude (-6 dB), and the taps set the width. A high-pass or a band-stop passes Nyquist,
/// where an even count has a zero, so an even count of either is a static_assert.
/// `fir_taps_estimate(attenuation_db, transition)` is Kaiser and harris's (A - 8) / (2.285 2 pi
/// df), rounded up, at least 4 (DspTap). The taps are designed in double, half of them and
/// mirrored, so h is symmetric bit for bit; float and double round each once, and q15, q31 and
/// Q4.27 take Q1.14 or Q1.30 by DspTap's row-sum-preserving quantisation of the first half, the
/// centre of an odd count taking what makes the row sum the design's, rounded. `from_spec(spec)` makes
/// a design held by value; a longer one is `from_spec(spec, table, workspace)`, its taps written into
/// the caller's table, which it then views, through `workspace_size` doubles of the caller's.
/// `from_spec()` runs on the caller's stack, outside the audio path. On the Cortex-M33 its worst call
/// (Bench run 45866666441) is 0.80 M instructions and 2,084 B of stack for 63 float taps, 3.29 M
/// and 3,708 B for 255 Q15 taps, and 12.7 M and 1,076 B for 1,023 float taps into a table.
///
/// | Contract  |                                                                                                   |
/// |-----------|---------------------------------------------------------------------------------------------------|
/// | Design    | `fir_design<S, Taps, Phase>`: h[0] to h[Taps - 1] in the coefficient type, by value to 512 bytes  |
/// | Phase     | `fir_phase::linear`: h symmetric or antisymmetric, (Taps - 1) / 2 frames; `fir_phase::any`: any h |
/// | Responses | `fir_lowpass`, `fir_highpass`, `fir_bandpass`, `fir_bandstop`: each edge at half amplitude        |
/// | Odd taps  | a high-pass or a band-stop of an even count does not compile                                      |
/// | Estimate  | `fir_taps_estimate(attenuation_db, transition)`, constexpr: rounded up, at least 4                |
/// | Rejects   | `invalid_argument`: a NaN, an infinity, a low edge not below the high; `out_of_range`: the bounds |
/// | Taps      | symmetric bit for bit; q15, q31 and Q4.27 in Q1.14 or Q1.30, the row sum preserved                |
/// | Storage   | `from_spec(spec)` by value; `from_spec(spec, table, workspace)` into the caller's table, a view   |
/// | Table     | `from_table`: taps finite and, at linear phase, symmetric or antisymmetric exactly, by their bits |
/// | Latency   | (Taps - 1) / 2 frames at linear phase; else as stated: finite, of either sign                     |
/// | Deviation | 0 at linear phase; else as stated: finite and not below 0 by its bits; -0 is stated as 0          |
/// | Read at   | `response_at()` and `group_delay_at()`, at any frequency (`catenae/response.h`)                   |
/// | Formats   | float, double, q15, q31, Q4.27                                                                    |
///
/// Its requirements, @reqref{CAT-FIR-DESIGN-001} to @reqref{CAT-FIR-DESIGN-006}, are in
/// `requirements/fir_design.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FIR_DESIGN_H
#define CATENAE_FIR_DESIGN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/detail/float_bits.h"
#include "catenae/detail/stated_bound.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/table_view.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// Whether an FIR's delay is a constant of its type.
enum class fir_phase : std::uint8_t {
    linear, ///< symmetric or antisymmetric taps: exactly (Taps - 1) / 2 frames
    any,    ///< any taps: the latency the design states
};


/// A low-pass: unity below `cutoff`, cycles per sample, its half-amplitude point. `fir_lowpass{}`
/// is at 1 kHz at a rate of 48 kHz, its stopband 60 dB down.
struct fir_lowpass {
    double cutoff         = 1.0 / 48.0; ///< the edge, in (0, 1/2)
    double attenuation_db = 60.0;       ///< the stopband's depth, which sets the window's beta

    /// A copy with this `cutoff`.
    constexpr fir_lowpass with_cutoff(double value) const noexcept {
        return with(*this, &fir_lowpass::cutoff, value);
    }

    /// A copy with this `attenuation_db`.
    constexpr fir_lowpass with_attenuation_db(double value) const noexcept {
        return with(*this, &fir_lowpass::attenuation_db, value);
    }
};


/// A high-pass: unity above `cutoff`. `fir_highpass{}` is at 1 kHz at a rate of 48 kHz, its
/// stopband 60 dB down.
struct fir_highpass {
    double cutoff         = 1.0 / 48.0; ///< the edge, in (0, 1/2)
    double attenuation_db = 60.0;       ///< the stopband's depth

    /// A copy with this `cutoff`.
    constexpr fir_highpass with_cutoff(double value) const noexcept {
        return with(*this, &fir_highpass::cutoff, value);
    }

    /// A copy with this `attenuation_db`.
    constexpr fir_highpass with_attenuation_db(double value) const noexcept {
        return with(*this, &fir_highpass::attenuation_db, value);
    }
};


/// A band-pass: unity from `low` to `high`. `fir_bandpass{}` is 1 kHz to 4 kHz at a rate of
/// 48 kHz, its stopbands 60 dB down.
struct fir_bandpass {
    double low            = 1.0 / 48.0; ///< the lower edge
    double high           = 1.0 / 12.0; ///< the upper edge, above `low` and below 1/2
    double attenuation_db = 60.0;       ///< the stopbands' depth

    /// A copy with this `low`.
    constexpr fir_bandpass with_low(double value) const noexcept {
        return with(*this, &fir_bandpass::low, value);
    }

    /// A copy with this `high`.
    constexpr fir_bandpass with_high(double value) const noexcept {
        return with(*this, &fir_bandpass::high, value);
    }

    /// A copy with this `attenuation_db`.
    constexpr fir_bandpass with_attenuation_db(double value) const noexcept {
        return with(*this, &fir_bandpass::attenuation_db, value);
    }
};


/// A band-stop: zero from `low` to `high`, unity outside. `fir_bandstop{}` is 1 kHz to 4 kHz at a
/// rate of 48 kHz, its stopband 60 dB down.
struct fir_bandstop {
    double low            = 1.0 / 48.0; ///< the lower edge
    double high           = 1.0 / 12.0; ///< the upper edge, above `low` and below 1/2
    double attenuation_db = 60.0;       ///< the stopband's depth

    /// A copy with this `low`.
    constexpr fir_bandstop with_low(double value) const noexcept {
        return with(*this, &fir_bandstop::low, value);
    }

    /// A copy with this `high`.
    constexpr fir_bandstop with_high(double value) const noexcept {
        return with(*this, &fir_bandstop::high, value);
    }

    /// A copy with this `attenuation_db`.
    constexpr fir_bandstop with_attenuation_db(double value) const noexcept {
        return with(*this, &fir_bandstop::attenuation_db, value);
    }
};


/// The taps a Kaiser-windowed design needs for `attenuation_db` over a transition of
/// `transition` cycles per sample: (A - 8) / (2.285 2 pi df), rounded up, at least 4, at
/// most 2^31. A high-pass or band-stop takes the next odd count.
constexpr std::size_t fir_taps_estimate(double attenuation_db, double transition) noexcept {
    if (!(transition > 0.0)) {
        return 4;
    }
    const double n = (attenuation_db - 8.0) / (2.285 * 2.0 * 3.141592653589793 * transition);
    if (!(n > 4.0)) {
        return 4; // and a NaN
    }
    constexpr double most = 2147483648.0;
    if (n >= most) {
        return static_cast<std::size_t>(most);
    }
    const auto whole = static_cast<std::size_t>(n);
    return static_cast<double>(whole) < n ? whole + 1 : whole;
}


namespace detail {

    /// A tap: sample_traits' coefficient type for the format's storage.
    template <typename S>
    using fir_coefficient_t = typename sample_traits<storage_t<S>>::coeff;

    /// The four responses, as the compiled designer sees them.
    enum class fir_response : std::uint8_t { lowpass, highpass, bandpass, bandstop };

    /// A response and its edges: a low-pass or high-pass has one, as `low` and `high`.
    struct fir_request {
        fir_response response;
        double       low;
        double       high;
        double       attenuation_db;
    };

    /// What from_spec() takes: the four specs, and whether each needs an odd count.
    template <typename Spec>
    struct fir_spec {
        static constexpr bool k_is_spec   = false;
        static constexpr bool k_needs_odd = false;
    };

    template <>
    struct fir_spec<fir_lowpass> {
        static constexpr bool k_is_spec   = true;
        static constexpr bool k_needs_odd = false;

        static constexpr fir_request request(const fir_lowpass& s) noexcept {
            return {fir_response::lowpass, s.cutoff, s.cutoff, s.attenuation_db};
        }
    };

    template <>
    struct fir_spec<fir_highpass> {
        static constexpr bool k_is_spec   = true;
        static constexpr bool k_needs_odd = true;

        static constexpr fir_request request(const fir_highpass& s) noexcept {
            return {fir_response::highpass, s.cutoff, s.cutoff, s.attenuation_db};
        }
    };

    template <>
    struct fir_spec<fir_bandpass> {
        static constexpr bool k_is_spec   = true;
        static constexpr bool k_needs_odd = false;

        static constexpr fir_request request(const fir_bandpass& s) noexcept {
            return {fir_response::bandpass, s.low, s.high, s.attenuation_db};
        }
    };

    template <>
    struct fir_spec<fir_bandstop> {
        static constexpr bool k_is_spec   = true;
        static constexpr bool k_needs_odd = true;

        static constexpr fir_request request(const fir_bandstop& s) noexcept {
            return {fir_response::bandstop, s.low, s.high, s.attenuation_db};
        }
    };

    // The compiled designer (src/fir_design.cpp): design-time arithmetic in double.

    /// The request if a design can be made from it; the card's statuses otherwise.
    expected<fir_request, status> fir_checked(const fir_request& request) noexcept;

    /// The first (taps + 1) / 2 taps of the windowed design, in double, into `half`
    /// (h[i] for i up to the centre; the rest mirror them). Precondition: a request
    /// fir_checked accepted, taps from 1, half.size() == (taps + 1) / 2.
    void fir_half_design(const fir_request& request, std::size_t taps, span<double> half) noexcept;

    /// DspTap's correction: `residual` steps of one, each to the tap of the largest
    /// remainder that can still move that way (the lowest index on a tie), none past a
    /// rail; the net of the steps it took.
    template <typename C>
    std::int64_t fir_spread(span<double> remainder, C* q, std::int64_t residual) noexcept {
        const std::size_t n     = remainder.size();
        std::int64_t      taken = 0;
        while (residual != 0) {
            const double sgn  = residual > 0 ? 1.0 : -1.0;
            const C      rail = residual > 0 ? std::numeric_limits<C>::max() : std::numeric_limits<C>::min();
            std::size_t  best = n;
            for (std::size_t u = 0; u < n; ++u) {
                if (q[u] != rail && (best == n || sgn * remainder[u] > sgn * remainder[best])) {
                    best = u;
                }
            }
            if (best == n) {
                break; // every tap at this rail: DspTap's exception
            }
            const std::int64_t step = residual > 0 ? 1 : -1;
            q[best]                 = narrow<C>(q[best] + step);
            remainder[best] -= sgn;
            residual -= step;
            taken += step;
        }
        return taken;
    }

    /// The taps of a symmetric design from its double half, into `out` (`taps` of them):
    /// each rounded once in a floating format; in a fixed one the first taps / 2 by
    /// DspTap's row-sum-preserving quantization, the centre of an odd count what makes
    /// the row sum the scaled design's sum, rounded, then mirrored. `half` is overwritten.
    template <typename T>
    void fir_quantize(span<double> half, typename sample_traits<T>::coeff* out, std::size_t taps) noexcept {
        using traits         = sample_traits<T>;
        using coeff          = typename traits::coeff;
        const std::size_t np = taps / 2; // the pairs
        if constexpr (!traits::is_fixed_point) {
            for (std::size_t i = 0; i < half.size(); ++i) {
                out[i] = traits::make_coeff(half[i]);
            }
        }
        else {
            double       exact_sum = 0.0;
            std::int64_t quant_sum = 0;
            for (std::size_t u = 0; u < np; ++u) {
                const double scaled = half[u] * traits::coeff_scale;
                const coeff  q      = traits::make_coeff(half[u]);
                out[u]              = q;
                half[u]             = scaled - static_cast<double>(q); // now its remainder
                exact_sum += scaled;
                quant_sum += q;
            }
            quant_sum += fir_spread<coeff>(half.first(np), out, round_sat<std::int64_t>(exact_sum) - quant_sum);
            if (taps % 2 == 1) {
                const double whole = 2.0 * exact_sum + half[np] * traits::coeff_scale;
                out[np]            = clamp_sat<coeff>(round_sat<std::int64_t>(whole) - 2 * quant_sum);
            }
        }
        for (std::size_t u = 0; u < np; ++u) {
            out[taps - 1 - u] = out[u];
        }
    }

    /// Whether a floating tap is finite (false for a NaN); a fixed one always is.
    template <typename C>
    constexpr bool fir_finite(C c) noexcept {
        if constexpr (std::is_floating_point<C>::value) {
            return c <= std::numeric_limits<C>::max() && c >= -std::numeric_limits<C>::max();
        }
        else {
            return true;
        }
    }

    /// Whether two taps are one value (-0 and +0 alike): a floating pair by their bits
    /// (`detail/float_bits.h`), so that a thread that flushes subnormals to zero, which reads a
    /// subnormal tap as zero, tells it from zero and from another as any thread does.
    template <typename C>
    constexpr bool fir_same(C a, C b) noexcept {
        if constexpr (std::is_floating_point<C>::value) {
            return detail::float_same(a, b);
        }
        else {
            return static_cast<std::int64_t>(a) == static_cast<std::int64_t>(b);
        }
    }

    /// Whether one tap is the other with its sign turned (-0 and +0 alike), told the same way.
    template <typename C>
    constexpr bool fir_opposite(C a, C b) noexcept {
        if constexpr (std::is_floating_point<C>::value) {
            return detail::float_opposite(a, b);
        }
        else {
            return static_cast<std::int64_t>(a) == -static_cast<std::int64_t>(b);
        }
    }

    /// Whether every tap of `h` is finite and, for linear phase, h is symmetric or
    /// antisymmetric, exactly.
    template <typename C, std::size_t N>
    constexpr bool fir_table_ok(const C* h, bool linear) noexcept {
        bool finite        = true;
        bool symmetric     = true;
        bool antisymmetric = true;
        for (std::size_t k = 0; k < N; ++k) {
            const C a     = h[k];
            const C b     = h[N - 1 - k];
            finite        = finite && fir_finite(a);
            symmetric     = symmetric && fir_same(a, b);
            antisymmetric = antisymmetric && fir_opposite(a, b);
        }
        return finite && (!linear || symmetric || antisymmetric);
    }

    /// Whether a latency is one a table may state: its nominal finite, of either sign, and its
    /// deviation finite and not below 0 (false for a NaN), the deviation by its bits
    /// (`detail/stated_bound.h`), so a subnormal one below 0 is refused whatever the thread's
    /// flush-to-zero setting.
    constexpr bool fir_latency_ok(stage_latency latency) noexcept {
        return fir_finite(latency.nominal) && stated_bound_ok(latency.deviation);
    }

    /// The latency a table's design states: the nominal as given, and the deviation as given where
    /// it is not zero and 0 where it is, so that -0 is stated as 0 and no design states one below 0.
    constexpr stage_latency fir_latency_stated(stage_latency latency) noexcept {
        return {latency.nominal, stated_bound(latency.deviation)};
    }

    /// What a design stores beside its taps: nothing for linear phase, whose latency is
    /// its type's.
    template <fir_phase Phase>
    struct fir_stored_latency {
        explicit constexpr fir_stored_latency(stage_latency) noexcept {}
    };

    template <>
    struct fir_stored_latency<fir_phase::any> {
        explicit constexpr fir_stored_latency(stage_latency latency) noexcept
        : stored(latency) {}

        stage_latency stored; ///< as the design states it
    };

    /// Whether a design of these sizes is held by value: its latency, if it stores one,
    /// and its taps, within the 512 bytes a stage may be.
    template <typename S, std::size_t Taps, fir_phase Phase>
    struct fir_by_value {
        struct probe : fir_stored_latency<Phase> {
            std::array<fir_coefficient_t<S>, Taps> taps;
        };

        static constexpr bool k_value = sizeof(probe) <= max_configuration_bytes;
    };

} // namespace detail


/// The longest direct-form FIR: longer ones are the FFT FIR's (`fft_fir`).
inline constexpr std::size_t max_fir_taps = 65536;


/// An FIR's impulse response in S's coefficient type, by value or viewed. A class,
/// not an aggregate: only `from_spec()` and `from_table()` produce one.
template <typename S, std::size_t Taps, fir_phase Phase = fir_phase::linear>
class fir_design : private detail::fir_stored_latency<Phase> {
    static_assert(Taps >= 1 && Taps <= max_fir_taps, "catenae: a direct-form FIR has 1 to 65,536 taps");
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                  "catenae: an FIR design is float, double, q15, q31 or q4_27");
    using stored_latency = detail::fir_stored_latency<Phase>;

  public:
    using coefficient_type                 = detail::fir_coefficient_t<S>;       ///< one tap
    using table_type                       = std::array<coefficient_type, Taps>; ///< h[0] to h[Taps - 1]
    static constexpr std::size_t tap_count = Taps;                               ///< how many
    static constexpr fir_phase   phase     = Phase;                              ///< linear or any

    /// True when the taps are held by value, false when viewed (CAT-FIR-DESIGN-003).
    static constexpr bool holds_by_value = detail::fir_by_value<S, Taps, Phase>::k_value;

    /// What the design holds: the taps, or a view of the caller's.
    using table_holder = std::conditional_t<holds_by_value, table_type, table_view<coefficient_type, Taps>>;

    /// The doubles of the caller's a longer design's from_spec() works in.
    static constexpr std::size_t workspace_size = (Taps + 1) / 2;

    /// A design held by value, from one of the four specs (the card's statuses). Outside
    /// the audio path.
    template <typename Spec>
    static expected<fir_design, status> from_spec(const Spec& spec) noexcept {
        static_assert(holds_by_value, "catenae: a design this long is a table: from_spec(spec, table, workspace)");
        const expected<detail::fir_request, status> request = checked(spec);
        if (!request) {
            return unexpected(request.error());
        }
        std::array<double, workspace_size> half{};
        table_type                         taps{};
        detail::fir_half_design(*request, Taps, span<double>(half));
        detail::fir_quantize<storage_t<S>>(span<double>(half), taps.data(), Taps);
        return fir_design(taps, made_latency());
    }

    /// A longer design, its taps written into `table`, which it views, through
    /// `workspace`. Outside the audio path.
    template <typename Spec>
    static expected<fir_design, status> from_spec(const Spec& spec, span<coefficient_type, Taps> table,
                                                  span<double, workspace_size> workspace) noexcept {
        static_assert(!holds_by_value, "catenae: a design this short is held by value: from_spec(spec)");
        const expected<detail::fir_request, status> request = checked(spec);
        if (!request) {
            return unexpected(request.error());
        }
        detail::fir_half_design(*request, Taps, span<double>(workspace));
        detail::fir_quantize<storage_t<S>>(span<double>(workspace), table.data(), Taps);
        return fir_design(table_view<coefficient_type, Taps>(table), made_latency());
    }

    /// A linear-phase design from its taps, checked: finite, symmetric or antisymmetric
    /// exactly. A table that fails does not initialise a constant; at run time it reaches
    /// the handler.
    static constexpr fir_design from_table(const table_holder& taps) noexcept {
        static_assert(Phase == fir_phase::linear,
                      "catenae: an fir_any_design's table states its latency: from_table(taps, latency)");
        check_always(detail::fir_table_ok<coefficient_type, Taps>(taps.data(), true), check::table_rejected);
        return fir_design(taps, made_latency());
    }

    /// Any FIR from its taps and the latency its generator measured, checked: finite taps, a
    /// finite nominal latency, negative where the group delay is, and a deviation finite and not
    /// below 0. The deviation is read by its bits, whatever the thread's flush-to-zero setting: a
    /// subnormal one below 0 is refused, one above 0 is stated as given, and -0 is stated as 0.
    static constexpr fir_design from_table(const table_holder& taps, stage_latency latency) noexcept {
        static_assert(Phase == fir_phase::any,
                      "catenae: a linear-phase design's latency is its type's: from_table(taps)");
        check_always(detail::fir_table_ok<coefficient_type, Taps>(taps.data(), false)
                         && detail::fir_latency_ok(latency),
                     check::table_rejected);
        return fir_design(taps, detail::fir_latency_stated(latency));
    }

    /// h[0] to h[Taps - 1].
    constexpr span<const coefficient_type, Taps> table() const noexcept {
        return span<const coefficient_type, Taps>(m_taps.data(), Taps);
    }

    /// The first tap, for a kernel.
    constexpr const coefficient_type* data() const noexcept {
        return m_taps.data();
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
    constexpr fir_design(const table_holder& taps, stage_latency latency) noexcept
    : stored_latency(latency)
    , m_taps(taps) {}

    /// A linear-phase design's latency.
    static constexpr stage_latency made_latency() noexcept {
        return {static_cast<float>(Taps - 1) * 0.5f, 0.0f};
    }

    /// The spec as the designer's request, checked (the card's statuses).
    template <typename Spec>
    static expected<detail::fir_request, status> checked(const Spec& spec) noexcept {
        static_assert(detail::fir_spec<Spec>::k_is_spec,
                      "catenae: an FIR's from_spec() takes fir_lowpass, fir_highpass, fir_bandpass or fir_bandstop");
        static_assert(!detail::fir_spec<Spec>::k_needs_odd || Taps % 2 == 1,
                      "catenae: a high-pass or band-stop passes Nyquist, where an even tap count has a zero: "
                      "an odd Taps");
        return detail::fir_checked(detail::fir_spec<Spec>::request(spec));
    }

    table_holder m_taps;
};


/// Any FIR: its latency the design's, not its type's.
template <typename S, std::size_t Taps>
using fir_any_design = fir_design<S, Taps, fir_phase::any>;

/// A design whose taps are too many to hold by value views the caller's, so a mailbox refuses it.
template <typename S, std::size_t Taps, fir_phase Phase>
struct holds_view<fir_design<S, Taps, Phase>> : std::bool_constant<!fir_design<S, Taps, Phase>::holds_by_value> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_FIR_DESIGN_H
