/// @file tone.h
/// @brief `tone`: a sine of a set frequency, amplitude and starting phase on every channel, a
/// generator (D55).
///
/// | Contract   |                                                                                |
/// |------------|--------------------------------------------------------------------------------|
/// | Port       | `port<S, Ch>` out, the same sample on every channel                           |
/// | Signal     | frame n is amplitude x sin(2 pi (n f + phase)), f in cycles per sample and    |
/// |            | the phase in cycles                                                            |
/// | Configured | a `tone_design<S>`: frequency, amplitude and phase; `set_design()` between    |
/// |            | calls. A frequency is taken modulo 1, so one above 1/2 is its alias, and is   |
/// |            | realised to a step of 2^-32 of the rate (11 uHz at 48 kHz): `design()` and    |
/// |            | `frequency()` report the one realised. Not finite, or of 1e9 or more in       |
/// |            | magnitude, is 0. A design's phase is where the next `reset` starts: a design  |
/// |            | set between calls leaves the running phase alone, so the tone is continuous   |
/// | State      | the phase, 32 bits; at rest at the configured phase (`reset`)                 |
/// | Exact      | the phase is an integer that wraps, so the tone never drifts: after any       |
/// |            | number of frames it is where n f puts it, and its period is exact where f is |
/// |            | a multiple of 2^-32                                                            |
/// | Bound      | no sample exceeds the amplitude in magnitude                                  |
/// | Purity     | what is not the tone is at least 140 dB below it in `float`, and in `double` |
/// |            | at least 220 dB, the floor of the least-squares fit that measures it         |
/// | Method     | a phase accumulator folded to a quarter wave, there the sine's Taylor series |
/// |            | in the fraction of the quarter: 7 terms in `float`, 13 in `double`            |
/// | Formats    | float and double; a fixed format is reached through `convert`                 |
/// | Rationale  | D55, D36, D12                                                                  |
///
/// @req{CAT-TONE-001} Frame n is amplitude x sin(2 pi (n f + phase)) to 2.5e-7 of the amplitude
/// in `float` and 1e-15 in `double`, at every frame from reset, on every channel alike.
/// @req{CAT-TONE-002} The phase does not drift: 2^32 / step frames after reset the output
/// repeats bit for bit, and a tone run for 10^7 frames matches the formula as closely as its
/// first frames do.
/// @req{CAT-TONE-003} No sample exceeds the amplitude in magnitude, at any frequency and phase.
/// @req{CAT-TONE-004} A frequency is taken modulo 1 and `frequency()` is the one realised: 0.75
/// gives the samples of -0.25's sine, and a frequency that is not finite gives silence at phase 0.
/// @req{CAT-TONE-005} Fitted by least squares over 2^16 frames, what is not the tone is at least
/// 140 dB below it in `float` and 220 dB in `double`.
/// @req{CAT-TONE-006} `design()` is the frequency and phase realised and the amplitude, and a
/// tone given its own design again is the same tone, bit for bit. A design set between calls
/// changes the frequency and the amplitude from the next frame and leaves the running phase
/// where it is; its phase is where the next reset starts.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TONE_H
#define CATENAE_TONE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/detail/with.h"
#include "catenae/generator_traits.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE

namespace detail {

    /// A count of cycles as a 32-bit phase: its fraction times 2^32, rounded, wrapping. 0
    /// for a count that is not finite or is 1e9 or more in magnitude.
    constexpr std::uint32_t tone_phase(double cycles) noexcept {
        if (!(cycles > -1.0e9 && cycles < 1.0e9)) {
            return 0;
        }
        const double whole    = static_cast<double>(static_cast<std::int64_t>(cycles));
        const double fraction = cycles - whole < 0.0 ? cycles - whole + 1.0 : cycles - whole;
        return static_cast<std::uint32_t>(static_cast<std::uint64_t>(fraction * 4294967296.0 + 0.5));
    }

    /// The terms of the quarter-wave series a format evaluates.
    template <typename T>
    inline constexpr std::size_t k_tone_terms = std::is_same<T, float>::value ? 7 : 13;

    /// sin(pi/2 t)'s Taylor coefficients in t^2, from the t term: (-1)^k (pi/2)^(2k+1) / (2k+1)!.
    template <typename T>
    constexpr std::array<T, k_tone_terms<T>> tone_series() noexcept {
        constexpr double               half_pi = 1.57079632679489661923132169163975144;
        std::array<T, k_tone_terms<T>> c{};
        double                         term = half_pi;
        for (std::size_t k = 0; k < k_tone_terms<T>; ++k) {
            c[k] = static_cast<T>(term);
            term = -term * half_pi * half_pi / static_cast<double>((2 * k + 2) * (2 * k + 3));
        }
        return c;
    }

    /// sin(2 pi phase / 2^32), within [-1, 1]: the phase's quadrant folds it to a quarter
    /// wave, t in [0, 1], where the series is summed from its smallest term.
    template <typename T>
    constexpr T tone_sine(std::uint32_t phase) noexcept {
        constexpr std::array<T, k_tone_terms<T>> c       = tone_series<T>();
        constexpr std::uint32_t                  quarter = 0x40000000u;
        const std::uint32_t                      within  = phase & (quarter - 1u);
        const bool                               falling = (phase & quarter) != 0;
        const std::uint32_t                      folded  = falling ? quarter - within : within;
        const T                                  t       = static_cast<T>(folded) * static_cast<T>(1.0 / 1073741824.0);
        const T                                  t2      = t * t;
        T                                        s       = c[k_tone_terms<T> - 1];
        for (std::size_t k = k_tone_terms<T> - 1; k-- > 0;) {
            s = s * t2 + c[k];
        }
        s *= t;
        s = s > T{1} ? T{1} : s;
        return (phase & 0x80000000u) != 0 ? -s : s;
    }

} // namespace detail

/// @brief What a tone is configured with: its frequency, amplitude and starting phase.
///
/// An aggregate, `{frequency, amplitude, phase}`, a frequency of 0, an amplitude of 1 and a
/// phase of 0 unless given, and what `basic_tone<S, Ch>::design()` returns and `set_design()`
/// takes.
template <typename S>
struct tone_design {
    double frequency = 0.0;  ///< cycles per sample, taken modulo 1
    S      amplitude = S{1}; ///< the peak
    double phase     = 0.0;  ///< cycles, where a reset starts

    /// A copy with this `frequency`.
    constexpr tone_design with_frequency(double value) const noexcept {
        return detail::with(*this, &tone_design::frequency, value);
    }

    /// A copy with this `amplitude`.
    constexpr tone_design with_amplitude(S value) const noexcept {
        return detail::with(*this, &tone_design::amplitude, value);
    }

    /// A copy with this `phase`.
    constexpr tone_design with_phase(double value) const noexcept {
        return detail::with(*this, &tone_design::phase, value);
    }
};

/// @brief A sine on every channel of a `port<S, Ch>`, from a phase that never drifts.
template <typename S, std::size_t Ch>
class basic_tone {
  public:
    using output_port = port<S, Ch>;    ///< what it writes
    using value_type  = S;              ///< float or double
    using design_type = tone_design<S>; ///< what it is configured with

    /// Where the tone is.
    struct state {
        std::uint32_t phase; ///< 2^32 to a cycle
    };

    /// A tone of `frequency` cycles per sample, `amplitude`, starting at `phase` cycles.
    explicit constexpr basic_tone(double frequency, S amplitude = S{1}, double phase = 0.0) noexcept
        : m_step(detail::tone_phase(frequency))
        , m_start(detail::tone_phase(phase))
        , m_amplitude(amplitude) {}
    /// A tone of a design's frequency, amplitude and phase.
    explicit constexpr basic_tone(const design_type& design) noexcept
        : basic_tone(design.frequency, design.amplitude, design.phase) {}

    /// The design as realised: its frequency and phase multiples of 2^-32 below 1.
    constexpr design_type design() const noexcept {
        return {frequency(), m_amplitude, static_cast<double>(m_start) / 4294967296.0};
    }
    /// A new design, between calls: the frequency and the amplitude from the next frame, the
    /// running phase carrying on so the tone is continuous, and the phase the next reset's.
    constexpr void set_design(const design_type& design) noexcept {
        m_step      = detail::tone_phase(design.frequency);
        m_start     = detail::tone_phase(design.phase);
        m_amplitude = design.amplitude;
    }
    /// The frequency realised, in cycles per sample: a multiple of 2^-32 below 1.
    constexpr double frequency() const noexcept { return static_cast<double>(m_step) / 4294967296.0; }
    /// The amplitude.
    constexpr S amplitude() const noexcept { return m_amplitude; }

    /// At the configured phase.
    void reset(state& st) const noexcept { st.phase = m_start; }

    /// Fills `out` with the tone's next frames.
    void generate(state& st, span<S> out) const noexcept {
        const std::size_t frames = out.size() / Ch;
        std::uint32_t     phase  = st.phase;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const S v = m_amplitude * detail::tone_sine<S>(phase);
            for (std::size_t c = 0; c < Ch; ++c) {
                out[frame * Ch + c] = v;
            }
            phase += m_step;
        }
        st.phase = phase;
    }

  private:
    std::uint32_t m_step;      ///< the phase a frame adds
    std::uint32_t m_start;     ///< the phase at rest
    S             m_amplitude; ///< the peak
};

template <std::size_t Ch>
using tone = basic_tone<float, Ch>; ///< in float (D24)
template <std::size_t Ch>
using tone_f64 = basic_tone<double, Ch>; ///< in double

template <typename S, std::size_t Ch>
struct is_generator<basic_tone<S, Ch>> : std::bool_constant<std::is_floating_point<S>::value> {};

CATENAE_END_NAMESPACE

#endif // CATENAE_TONE_H
