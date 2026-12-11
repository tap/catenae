/// @file test_signals.cpp
/// @brief The C ABI's section for notebooks/test_signals.ipynb: the four chains of
/// examples/test_signals.h, the source's design made from numbers and its clip read back, and a
/// tone and a white noise alone, each made from numbers.
//
// Copyright 2026 Timothy Place

#include "test_signals.h"

#include <cstdint>
#include <type_traits>

#include "catenae/catenae.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace test_signals {

        /// A tone alone, mono: its emit in a chain.
        template <typename S>
        using tone_t = decltype(catenae::chain(catenae::emit{catenae::tone<S, 1>{0.0}}));

        /// A tone of `frequency` cycles a frame and `amplitude`, from a phase of 0.
        template <typename S>
        tone_t<S> tone_of(double frequency, double amplitude) noexcept {
            return catenae::chain(catenae::emit{catenae::tone<S, 1>{frequency, static_cast<S>(amplitude)}});
        }

    } // namespace test_signals

    /// The example's source: pink noise, then a level that ramps; from_spec() sets the noise's design
    /// from its RMS and crest factor, as the example's design_the_source() does.
    struct pink_source {
        using type = std::remove_const_t<example::noise_source_t>; // a copy whose design it sets

        static type shipped() noexcept {
            return example::noise_source;
        }

        static catenae::expected<type, catenae::status> from_spec(double rms, double crest_db) noexcept {
            const auto made = catenae::pink_noise_design<float>::from_spec(
                catenae::pink_noise_spec{}.with_rms(rms).with_crest_db(crest_db));
            if (!made) {
                return catenae::unexpected(made.error());
            }
            type source = shipped();
            source.stage<example::noise>().generator().set_design(*made);
            return source;
        }

        /// The design's clip level: no sample exceeds it in magnitude.
        static void peak(const type& c, const catenae::state_of<type>&, float* out) noexcept {
            out[0] = c.stage<example::noise>().generator().peak();
        }
    };

    /// The pilot under a programme: half the programme, and a tone of 0.001 added.
    struct pilot {
        using type = example::with_pilot_t;

        static type shipped() noexcept {
            return example::with_pilot;
        }
    };

    /// One impulse through a delay of 32 frames.
    struct click {
        using type = example::clicked_t;

        static type shipped() noexcept {
            return example::clicked;
        }
    };

    /// A full-scale tone onto a 16-bit path: float frames in, as its clock, and q15 out.
    struct tone_to_sixteen {
        using type = example::to_sixteen_t;

        static type shipped() noexcept {
            return example::to_sixteen;
        }
    };

    /// A tone alone in float, 1 kHz at 48 kHz and full scale unless from_spec() is given others.
    struct tone {
        using type = test_signals::tone_t<float>;

        static type shipped() noexcept {
            return test_signals::tone_of<float>(1000.0 / 48000.0, 1.0);
        }

        static catenae::expected<type, catenae::status> from_spec(double frequency, double amplitude) noexcept {
            return test_signals::tone_of<float>(frequency, amplitude);
        }
    };

    /// A tone alone in double, as `tone` is in float.
    struct tone_f64 {
        using type = test_signals::tone_t<double>;

        static type shipped() noexcept {
            return test_signals::tone_of<double>(1000.0 / 48000.0, 1.0);
        }

        static catenae::expected<type, catenae::status> from_spec(double frequency, double amplitude) noexcept {
            return test_signals::tone_of<double>(frequency, amplitude);
        }
    };

    /// White noise alone, mono, at full scale from noise's own seed unless from_spec() is given others.
    struct white {
        using type = decltype(catenae::chain(catenae::emit{catenae::noise<float, 1>{}}));

        static type shipped() noexcept {
            return catenae::chain(catenae::emit{catenae::noise<float, 1>{}});
        }

        static catenae::expected<type, catenae::status> from_spec(double amplitude, std::uint32_t seed) noexcept {
            return catenae::chain(catenae::emit{catenae::noise<float, 1>{static_cast<float>(amplitude), seed}});
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_TEST_SIGNALS)
