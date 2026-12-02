/// @file pink_noise.h
/// @brief `pink_noise`: noise of equal power in every octave, at a set RMS level and a set
/// crest factor from 3 to 12 dB, each channel its own sequence; a generator (D55).
///
/// | Contract   |                                                                                |
/// |------------|--------------------------------------------------------------------------------|
/// | Port       | `port<S, Ch>` out                                                              |
/// | Spectrum   | power falling 3.01 dB an octave from `low_edge` to the Nyquist frequency,     |
/// |            | within 0.07 dB peak to peak; flat (white) well below `low_edge`               |
/// | `low_edge` | 1.306264 x 4^-(Sections - 1) of the rate: at the default 7 sections 3.19e-4,  |
/// |            | which is 15.3 Hz at 48 kHz; a section more is two octaves lower                |
/// | Level      | the design's RMS, full scale 1: within 0.1 dB over 2^22 frames (87 s at 48    |
/// |            | kHz); a shorter stretch varies as noise does, by 0.3 dB over 2^18             |
/// | Crest      | the design's crest factor, 3 to 12 dB, within 0.1 dB over 2^22 frames: every |
/// |            | sample is within `peak()` = RMS x 10^(crest / 20), and the peaks reach it     |
/// | Configured | `pink_noise_design<S, Sections>::make({rms, crest_db})`, which can fail; a    |
/// |            | default design is 0.1 RMS (-20 dB re full scale) at 12 dB; a seed             |
/// | Method     | white draws (`noise`'s) through `Sections` + 2 first-order sections, their    |
/// |            | poles a factor of 4 apart and each zero between two poles (Keshner 1982;      |
/// |            | Plaszczynski 2007), the two highest fitted so the slope holds to Nyquist;     |
/// |            | then one gain and a clip at `peak()`. The clip level for a crest factor is   |
/// |            | the Gaussian's (Van Vleck and Middleton 1966)                                 |
/// | State      | per channel an xorshift word and a value a section; at rest seeded (`reset`)  |
/// | Limits     | a clip tilts the spectrum up: against the noise at 12 dB, the octaves move by |
/// |            | at most +0.03 dB at 9 dB, +0.25 and -0.1 dB at 6 dB (the top octave most),    |
/// |            | and +1.1 and -0.5 dB at 3 dB; a filter after it raises the crest factor       |
/// |            | again, so shape the spectrum first and clip last                              |
/// | Starts     | at rest: the lowest octaves reach their level after about 1 / `lowest_pole`   |
/// |            | frames (0.26 s at 48 kHz at 7 sections)                                       |
/// | Formats    | float and double; a fixed format is reached through `convert`                 |
/// | Rationale  | D55, D37, D12                                                                  |
///
/// @req{CAT-PINK-001} The sections' response is 1 / sqrt(f) from `low_edge` to the Nyquist
/// frequency within 0.07 dB peak to peak, at every section count from 3 to 10; the stored poles
/// are exp(-2 pi f) at 0.326566 x 4^-k of the rate to the last bit and each zero its pole's square.
/// @req{CAT-PINK-002} The output is the channel's white draws through those sections, times
/// the design's gain, clipped at `peak()`: a reference recursion in the test reproduces it to
/// 2e-4 of the RMS in `float` and 1e-12 in `double`, on every channel, in any chunking, and one
/// seed gives one sequence after every reset.
/// @req{CAT-PINK-003} Over 2^22 frames the RMS is the design's within 0.1 dB and the crest factor
/// the design's within 0.1 dB, at 12, 9, 6 and 3 dB; over 2^18 frames both are within 0.3 dB; no
/// sample exceeds `peak()`, and the largest is `peak()`.
/// @req{CAT-PINK-004} `make()` refuses an RMS that is not finite or not above 0
/// (`invalid_argument`) and a crest factor below 3 dB, above 12 dB or not finite (`out_of_range`);
/// the default design is `make({0.1, 12.0})`'s.
/// @req{CAT-PINK-005} Over 2^22 frames at 12 dB, the power in each of the nine octaves below a
/// quarter of the rate is their mean's within 0.2 dB. A clip's effect is within the card's
/// limits: against the same noise at 12 dB the power in each of the ten octaves below the
/// Nyquist frequency moves by at most +0.03 dB at 9 dB, +0.25 and -0.1 dB at 6 dB, and +1.1 and
/// -0.5 dB at 3 dB.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_PINK_NOISE_H
#define CATENAE_PINK_NOISE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/detail/abi.h"
#include "catenae/detail/xorshift.h"
#include "catenae/expected.h"
#include "catenae/generator_traits.h"
#include "catenae/port.h"
#include "catenae/span.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// What a pink noise is designed from.
        struct pink_noise_spec {
            double rms;      ///< the RMS level, full scale 1 (0.1 is -20 dB re full scale)
            double crest_db; ///< the crest factor, peak over RMS, 3 to 12 dB
        };

        namespace detail {

            /// The ladder's poles: exp(-2 pi f) at f = 0.326566 x 4^-k of the rate, k from 0. A
            /// section's zero is its pole's square, exp(-2 pi 2 f): halfway to the next pole up.
            inline constexpr std::array<double, 10> k_pink_ladder = {
                0.12849379123848517, 0.5987155471205653, 0.8796403323328614, 0.9684479484525901, 0.9920169000321721,
                0.9979982223547681,  0.9994991794825066, 0.9998747713492679, 0.999968691367002,  0.9999921727498522,
            };
            /// The frequency of the ladder's first pole, as a fraction of the rate.
            inline constexpr double k_pink_anchor = 0.326566;
            /// The two sections above the ladder, fitted (minimax, with the ladder) so that the
            /// slope holds to the Nyquist frequency: their poles and their zeros.
            inline constexpr std::array<double, 2> k_pink_top_poles = {-0.816195, -0.188995};
            inline constexpr std::array<double, 2> k_pink_top_zeros = {-0.823947, -0.272342};

            /// The clip, in standard deviations, that leaves a Gaussian a crest factor of 12 dB,
            /// and the RMS it leaves, as a fraction of the one before it.
            inline constexpr double k_pink_clip_12db     = 3.980811717401206;
            inline constexpr double k_pink_rms_kept_12db = 0.999934693933444;

            /// The square root of a positive number, by Newton's iteration: a constant expression.
            constexpr double pink_sqrt(double x) noexcept {
                double r = x > 1.0 ? x : 1.0;
                for (int i = 0; i < 64; ++i) {
                    r = 0.5 * (r + x / r);
                }
                return r;
            }

            /// The sum of the squares of the impulse response of sections with distinct real
            /// `poles` and `zeros`, from its partial fractions: c0 + sum r_i / (1 - p_i z^-1).
            template <std::size_t N>
            constexpr double pink_energy(const std::array<double, N>& poles,
                                         const std::array<double, N>& zeros) noexcept {
                std::array<double, N> r{};
                double                c0 = 1.0;
                for (std::size_t i = 0; i < N; ++i) {
                    c0 *= zeros[i] / poles[i];
                    double num = 1.0;
                    double den = 1.0;
                    for (std::size_t k = 0; k < N; ++k) {
                        num *= 1.0 - zeros[k] / poles[i];
                        den *= k == i ? 1.0 : 1.0 - poles[k] / poles[i];
                    }
                    r[i] = num / den;
                }
                double energy = c0 * c0;
                for (std::size_t i = 0; i < N; ++i) {
                    energy += 2.0 * c0 * r[i];
                    for (std::size_t j = 0; j < N; ++j) {
                        energy += r[i] * r[j] / (1.0 - poles[i] * poles[j]);
                    }
                }
                return energy;
            }

            /// What `make()` computes: the gain after the sections and the clip level.
            struct pink_noise_numbers {
                double gain; ///< what the sections' output is multiplied by
                double peak; ///< where the product is clipped
            };

            /// The numbers of a pink noise of `spec` whose sections' output has the standard
            /// deviation `sigma`, or why there are none (the compiled core, in double).
            expected<pink_noise_numbers, status> pink_noise_design_numbers(const pink_noise_spec& spec,
                                                                           double                 sigma) noexcept;

        } // namespace detail

        /// @brief The level and the clip of a pink noise over `Sections` ladder sections, in the
        /// generator's sample type. A class, not an aggregate: only `make()` and the default
        /// produce one.
        template <typename S, std::size_t Sections = 7>
        class pink_noise_design {
            static_assert(Sections >= 3 && Sections <= 10, "catenae: a pink noise has 3 to 10 ladder sections");

          public:
            /// Every first-order section: the two fitted ones, then the ladder from its top.
            static constexpr std::size_t sections = Sections + 2;

          private:
            static constexpr std::array<double, sections> make_poles() noexcept {
                std::array<double, sections> p{};
                p[0] = detail::k_pink_top_poles[0];
                p[1] = detail::k_pink_top_poles[1];
                for (std::size_t k = 0; k < Sections; ++k) {
                    p[2 + k] = detail::k_pink_ladder[k];
                }
                return p;
            }
            static constexpr std::array<double, sections> make_zeros() noexcept {
                std::array<double, sections> z{};
                z[0] = detail::k_pink_top_zeros[0];
                z[1] = detail::k_pink_top_zeros[1];
                for (std::size_t k = 0; k < Sections; ++k) {
                    z[2 + k] = detail::k_pink_ladder[k] * detail::k_pink_ladder[k];
                }
                return z;
            }
            static constexpr double make_lowest_pole() noexcept {
                double f = detail::k_pink_anchor;
                for (std::size_t k = 1; k < Sections; ++k) {
                    f *= 0.25;
                }
                return f;
            }

          public:
            /// The sections' poles, each section (1 - zero z^-1) / (1 - pole z^-1).
            static constexpr std::array<double, sections> poles = make_poles();
            /// The sections' zeros, in the poles' order.
            static constexpr std::array<double, sections> zeros = make_zeros();
            /// The lowest pole's frequency, as a fraction of the rate: the spectrum is flat below it.
            static constexpr double lowest_pole = make_lowest_pole();
            /// Where the spectrum is pink from, as a fraction of the rate: four times the lowest pole.
            static constexpr double low_edge = 4.0 * make_lowest_pole();
            /// The standard deviation of the sections' output for draws inside (-1, 1): the root of
            /// the response's energy over 3, less the 2^-48 the draws' variance is short of 1/3.
            static constexpr double sigma =
                detail::pink_sqrt(detail::pink_energy(poles, zeros) * (1.0 - 1.0 / 281474976710656.0) / 3.0);

            /// 0.1 RMS (-20 dB re full scale) at a crest factor of 12 dB: `make({0.1, 12.0})`'s.
            constexpr pink_noise_design() noexcept
                : m_gain(static_cast<S>(0.1 / (sigma * detail::k_pink_rms_kept_12db)))
                , m_peak(static_cast<S>(0.1 * detail::k_pink_clip_12db / detail::k_pink_rms_kept_12db))
                , m_rms(0.1f)
                , m_crest_db(12.0f) {}

            /// The design of `spec`, or why there is none (CAT-PINK-004). Off the audio path: it
            /// runs a bisection in `double` through `erfc` and `exp`.
            static expected<pink_noise_design, status> make(const pink_noise_spec& spec) noexcept {
                const auto numbers = detail::pink_noise_design_numbers(spec, sigma);
                if (!numbers) {
                    return unexpected<status>(numbers.error());
                }
                return pink_noise_design(static_cast<S>(numbers->gain), static_cast<S>(numbers->peak),
                                         static_cast<float>(spec.rms), static_cast<float>(spec.crest_db));
            }

            /// What the sections' output is multiplied by.
            constexpr S gain() const noexcept { return m_gain; }
            /// The clip level: no sample exceeds it in magnitude.
            constexpr S peak() const noexcept { return m_peak; }
            /// The RMS level designed for.
            constexpr float rms() const noexcept { return m_rms; }
            /// The crest factor designed for, in dB.
            constexpr float crest_db() const noexcept { return m_crest_db; }

          private:
            constexpr pink_noise_design(S gain, S peak, float rms, float crest_db) noexcept
                : m_gain(gain)
                , m_peak(peak)
                , m_rms(rms)
                , m_crest_db(crest_db) {}

            S     m_gain;
            S     m_peak;
            float m_rms;
            float m_crest_db;
        };

        /// @brief Pink noise at a design's level and crest factor on each channel of a
        /// `port<S, Ch>`, each from its own sequence, over `Sections` ladder sections.
        template <typename S, std::size_t Ch, std::size_t Sections = 7>
        class basic_pink_noise {
          public:
            using output_port = port<S, Ch>;                    ///< what it writes
            using value_type  = S;                              ///< float or double
            using design_type = pink_noise_design<S, Sections>; ///< what it runs

            /// The first-order sections a sample passes through.
            static constexpr std::size_t sections = design_type::sections;
            /// Where the spectrum is pink from, as a fraction of the rate.
            static constexpr double low_edge = design_type::low_edge;
            /// The lowest pole's frequency, as a fraction of the rate.
            static constexpr double lowest_pole = design_type::lowest_pole;

            /// Each channel's xorshift word and its sections' memory.
            struct state {
                std::array<std::uint32_t, Ch>           word;    ///< xorshift32's, never 0 once reset
                std::array<std::array<S, sections>, Ch> history; ///< one value a section, a channel
            };

            /// A pink noise of `design`, its sequence started from `seed`.
            explicit constexpr basic_pink_noise(const design_type& design, std::uint32_t seed = k_default_seed) noexcept
                : m_design(design)
                , m_seed(seed) {}
            /// The default design's pink noise: 0.1 RMS at a crest factor of 12 dB.
            constexpr basic_pink_noise() noexcept
                : m_design()
                , m_seed(k_default_seed) {}

            /// The design.
            constexpr const design_type& design() const noexcept { return m_design; }
            /// A new design, between calls: the level and the clip change at once, the noise carries on.
            constexpr void set_design(const design_type& design) noexcept { m_design = design; }
            /// The configured seed.
            constexpr std::uint32_t seed() const noexcept { return m_seed; }
            /// The clip level: no sample exceeds it in magnitude.
            constexpr S peak() const noexcept { return m_design.peak(); }

            /// Each channel's sequence at its start and its sections empty.
            void reset(state& st) const noexcept {
                for (std::size_t c = 0; c < Ch; ++c) {
                    st.word[c] = detail::xorshift32_start(m_seed, c);
                    for (std::size_t k = 0; k < sections; ++k) {
                        st.history[c][k] = S{0};
                    }
                }
            }

            /// Fills `out` with each channel's next samples.
            void generate(state& st, span<S> out) const noexcept {
                const std::size_t frames = out.size() / Ch;
                const S           gain   = m_design.gain();
                const S           peak   = m_design.peak();
                for (std::size_t c = 0; c < Ch; ++c) {
                    std::uint32_t           word    = st.word[c];
                    std::array<S, sections> history = st.history[c];
                    for (std::size_t frame = 0; frame < frames; ++frame) {
                        S x =
                            static_cast<S>(detail::xorshift32_centred(word)) * static_cast<S>(detail::k_xorshift_unit);
                        for (std::size_t k = 0; k < sections; ++k) {
                            const S y  = x + history[k];
                            history[k] = k_poles[k] * y - k_zeros[k] * x;
                            x          = y;
                        }
                        const S v           = x * gain;
                        out[frame * Ch + c] = v > peak ? peak : (v < -peak ? -peak : v);
                    }
                    st.word[c]    = word;
                    st.history[c] = history;
                }
            }

          private:
            /// The seed a pink noise has unless it is given one: the fraction of the square root of
            /// 3, and not `noise`'s or `dither`'s (CAT-NOISE-004).
            static constexpr std::uint32_t k_default_seed = 0xBB67AE85u;

            static constexpr std::array<S, sections> narrowed(const std::array<double, sections>& from) noexcept {
                std::array<S, sections> to{};
                for (std::size_t k = 0; k < sections; ++k) {
                    to[k] = static_cast<S>(from[k]);
                }
                return to;
            }
            static constexpr std::array<S, sections> k_poles = narrowed(design_type::poles);
            static constexpr std::array<S, sections> k_zeros = narrowed(design_type::zeros);

            design_type   m_design; ///< the level and the clip
            std::uint32_t m_seed;   ///< where the sequence starts
        };

        template <std::size_t Ch, std::size_t Sections = 7>
        using pink_noise = basic_pink_noise<float, Ch, Sections>; ///< in float (D24)
        template <std::size_t Ch, std::size_t Sections = 7>
        using pink_noise_f64 = basic_pink_noise<double, Ch, Sections>; ///< in double

        template <typename S, std::size_t Ch, std::size_t Sections>
        struct is_generator<basic_pink_noise<S, Ch, Sections>> : std::bool_constant<std::is_floating_point<S>::value> {
        };

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_PINK_NOISE_H
