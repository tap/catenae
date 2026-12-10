/// @file noise.h
/// @brief `noise`: white noise, uniform within an amplitude, each channel its own sequence; a generator.
///
/// `noise<S, Ch>` is a generator: it reads no audio and takes no control, and writes per sample
/// one draw, uniform over the 2^24 odd multiples of 2^-24 inside (-1, 1), times the amplitude,
/// white to the Nyquist frequency. Its source is xorshift32 with the triple 13, 17, 5 (Marsaglia,
/// "Xorshift RNGs", J. Stat. Softw. 8(14), 2003), one sequence a channel, each started at a word of
/// its own from the seed, which is noise's own unless one is given. A design set between calls
/// changes the amplitude of the draws that follow, and the sequence carries on.
///
/// | Contract   |                                                                                               |
/// |------------|-----------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` out                                                                             |
/// | Configured | a `noise_design<S>`, the amplitude, `set_design()` between calls; a seed                      |
/// | Signal     | inside (-amplitude, amplitude): mean exactly 0, RMS amplitude / sqrt(3), crest factor 4.77 dB |
/// | State      | a word a channel; at rest, seeded (`reset`, not zero: xorshift cannot rest at 0)              |
/// | Formats    | float and double, the same draws; a fixed format is reached through `convert`                 |
/// | Limits     | a channel's period, a source that is not cryptographic, two generators given one seed         |
///
/// Its requirements, @reqref{CAT-NOISE-001} to @reqref{CAT-NOISE-008}, are in
/// `requirements/noise.sdoc`, its three limits @reqref{CAT-NOISE-006} to @reqref{CAT-NOISE-008}.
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
    /// and not `dither`'s or `pink_noise`'s, so that default generators do not draw one sequence.
    static constexpr std::uint32_t k_default_seed = 0x6A09E667u;

    S             m_scale;  ///< the amplitude times 2^-24
    design_type   m_design; ///< the bound
    std::uint32_t m_seed;   ///< where the sequence starts
};


template <typename S, std::size_t Ch>
struct is_generator<noise<S, Ch>> : std::bool_constant<std::is_floating_point<S>::value> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_NOISE_H
