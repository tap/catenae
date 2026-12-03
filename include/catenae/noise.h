/// @file noise.h
/// @brief `noise`: white noise, uniform within an amplitude, each channel its own sequence; a
/// generator (D55).
///
/// | Contract   |                                                                                |
/// |------------|--------------------------------------------------------------------------------|
/// | Port       | `port<S, Ch>` out                                                              |
/// | Signal     | per sample one draw, uniform over the 2^24 odd multiples of 2^-24 inside       |
/// |            | (-1, 1), times the amplitude: mean exactly 0, RMS amplitude / sqrt(3), a       |
/// |            | crest factor of 4.77 dB, white to the Nyquist frequency                        |
/// | Configured | a `noise_design<S>`, the amplitude (`set_design()` between calls, the          |
/// |            | sequence carrying on), and a seed (noise's own default unless given)           |
/// | Source     | xorshift32 (13, 17, 5; Marsaglia 2003), one sequence a channel; channel c      |
/// |            | starts at seed + c x 0x9E3779B9 (0x9E3779B9 where that is 0)                   |
/// | State      | a word a channel; at rest, seeded (`reset`, not zero: xorshift cannot rest at 0) |
/// | Bound      | every sample is inside (-amplitude, amplitude)                                 |
/// | Limits     | the noise repeats after 2^32 - 1 samples (24.9 hours at 48 kHz); xorshift32 is |
/// |            | not a cryptographic source and fails some statistical batteries (Marsaglia).   |
/// |            | Two generators given one seed draw one sequence, by design, so that a seed     |
/// |            | reproduces: give each of two that must differ a seed of its own                |
/// | Formats    | float and double, the same draws; a fixed format is reached through `convert`  |
/// | Method     | xorshift (Marsaglia, "Xorshift RNGs", J. Stat. Softw. 8(14), 2003)             |
/// | Rationale  | D55, D12                                                                       |
///
/// @req{CAT-NOISE-001} Every sample is an odd multiple of amplitude x 2^-24 inside (-amplitude,
/// amplitude); over 2^20 samples the mean is 0 and the RMS amplitude / sqrt(3) within the
/// statistical tolerance the test states, and the histogram is flat.
///
/// @req{CAT-NOISE-002} The noise is a function of the seed alone: one seed gives one sequence
/// after every reset, in any chunking, the same draws in `float` and `double`; channels run
/// their own sequences, uncorrelated.
///
/// @req{CAT-NOISE-004} `noise`, `pink_noise` and `dither` each have a default seed of their own,
/// and none of the first 64 channels of one starts at the word a channel of another starts at:
/// default-constructed, a noise's and a pink noise's samples correlate within 5 / sqrt(n) of 0
/// over 2^16 frames. Two generators given one seed draw one sequence.
///
/// @req{CAT-NOISE-005} `design()` is the amplitude as configured, and a design set between
/// calls scales the draws that follow and leaves the sequence where it is.
///
/// @req{CAT-NOISE-003} The noise is white: over 2^20 samples its autocorrelation at every lag
/// from 1 to 64, as a fraction of its variance, is within 5 / sqrt(n) of 0.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_NOISE_H
#define CATENAE_NOISE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/detail/with.h"
#include "catenae/detail/xorshift.h"
#include "catenae/generator_traits.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE


/// What a noise is configured with: its amplitude.
/// An aggregate, `{amplitude}`, 1 unless given, and what `noise<S, Ch>::design()` returns
/// and `set_design()` takes. The seed is the generator's own, as `pink_noise`'s is: it says
/// which sequence an instance draws, not what the noise is.
template <typename S>
struct noise_design {
    S amplitude = S{1}; ///< the bound no sample reaches

    /// A copy with this `amplitude`.
    constexpr noise_design with_amplitude(S value) const noexcept {
        return detail::with(*this, &noise_design::amplitude, value);
    }
};


/// Uniform white noise on each channel of a `port<S, Ch>`, each from its own sequence.
template <typename S, std::size_t Ch>
class noise {
  public:
    using output_port = port<S, Ch>;     ///< what it writes
    using value_type  = S;               ///< float or double
    using design_type = noise_design<S>; ///< what it is configured with

    /// Each channel's xorshift word.
    struct state {
        std::array<std::uint32_t, Ch> word; ///< xorshift32's, never 0 once reset
    };

    /// Noise inside (-`amplitude`, `amplitude`), its sequence started from `seed`.
    explicit constexpr noise(S amplitude = S{1}, std::uint32_t seed = k_default_seed) noexcept
    : m_scale(amplitude * static_cast<S>(detail::k_xorshift_unit))
    , m_design{amplitude}
    , m_seed(seed) {}

    /// Noise of a design's amplitude, its sequence started from `seed`.
    explicit constexpr noise(const design_type& design, std::uint32_t seed = k_default_seed) noexcept
    : noise(design.amplitude, seed) {}

    /// The amplitude, as configured.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, between calls; the sequence carries on.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
        m_scale  = design.amplitude * static_cast<S>(detail::k_xorshift_unit);
    }

    /// The amplitude: the bound no sample reaches.
    constexpr S amplitude() const noexcept {
        return m_design.amplitude;
    }

    /// The configured seed.
    constexpr std::uint32_t seed() const noexcept {
        return m_seed;
    }

    /// Each channel's sequence at its start.
    void reset(state& st) const noexcept {
        for (std::size_t c = 0; c < Ch; ++c) {
            st.word[c] = detail::xorshift32_start(m_seed, c);
        }
    }

    /// Fills `out` with each channel's next draws.
    void generate(state& st, span<S> out) const noexcept {
        const std::size_t frames = out.size() / Ch;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            for (std::size_t c = 0; c < Ch; ++c) {
                out[frame * Ch + c] = static_cast<S>(detail::xorshift32_centred(st.word[c])) * m_scale;
            }
        }
    }

  private:
    /// The seed a noise has unless it is given one: the fraction of the square root of 2,
    /// and not `dither`'s or `pink_noise`'s (CAT-NOISE-004).
    static constexpr std::uint32_t k_default_seed = 0x6A09E667u;

    S             m_scale;  ///< the amplitude times 2^-24
    design_type   m_design; ///< the bound
    std::uint32_t m_seed;   ///< where the sequence starts
};


template <typename S, std::size_t Ch>
struct is_generator<noise<S, Ch>> : std::bool_constant<std::is_floating_point<S>::value> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_NOISE_H
