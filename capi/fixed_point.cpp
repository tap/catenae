/// @file fixed_point.cpp
/// @brief The C ABI's section for notebooks/fixed_point.ipynb: examples/fixed_point.h's codec
/// path in q31 and in float, its octaves taken to a frequency in q31, and one high-pass section in
/// float, q15 and q31, each made at any frequency and read back as its rows, beside a double model
/// made from given rows.
//
// Copyright 2026 Timothy Place

#include "fixed_point.h"

#include <cstddef>
#include <type_traits>

#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/sample_format.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace fixed {

        /// The cookbook's high-pass at `frequency` cycles a sample, Q 1/sqrt(2).
        constexpr catenae::biquad_spec highpass_at(double frequency) noexcept {
            return {catenae::biquad_response::highpass, frequency, 0.7071067811865476, 0.0};
        }

        template <typename S>
        using section_t =
            decltype(catenae::chain(catenae::biquad<S, 1, 1>{std::declval<catenae::biquad_design<S, 1>>()}));

        /// One section in S: shipped at 20 Hz of 48 kHz (q15 at 0.01, above its lowest), made at
        /// any frequency, read back as its rows in units of 1 (Q2.30's 2^30 for fixed point).
        template <typename S>
        struct section {
            using type = section_t<S>;

            static type shipped() noexcept {
                return catenae::chain(catenae::biquad<S, 1, 1>{*catenae::biquad_design<S, 1>::from_spec(
                    highpass_at(std::is_same<S, catenae::q15>::value ? 0.01 : 20.0 / 48000.0))});
            }

            static catenae::expected<type, catenae::status> make(double frequency) noexcept {
                const auto d = catenae::biquad_design<S, 1>::from_spec(highpass_at(frequency));
                if (!d) {
                    return catenae::unexpected(d.error());
                }
                return catenae::chain(catenae::biquad<S, 1, 1>{*d});
            }

            static void rows(const type& c, const catenae::state_of<type>&, double* out) noexcept {
                constexpr double unit = catenae::format_traits<S>::is_fixed_point ? 1073741824.0 : 1.0;
                const auto&      r    = catenae::stage<0>(c).design().table()[0];
                for (std::size_t j = 0; j < 5; ++j) {
                    out[j] = static_cast<double>(r[j]) / unit;
                }
            }
        };

    } // namespace fixed

    struct codec_path_q31 {
        using type = example::codec_path_q31_t;

        static type shipped() noexcept {
            return example::codec_path_q31;
        }
    };

    struct codec_path {
        using type = example::codec_path_t;

        static type shipped() noexcept {
            return example::codec_path;
        }
    };

    struct octaves_q31 {
        using type = example::octaves_q31_t;

        static type shipped() noexcept {
            return example::octaves_q31;
        }
    };

    struct highpass : fixed::section<float> {};

    struct highpass_q15 : fixed::section<catenae::q15> {};

    struct highpass_q31 : fixed::section<catenae::q31> {};

    /// The golden model of a section: its rows given, in double.
    struct highpass_f64 : fixed::section<double> {
        static catenae::expected<type, catenae::status> rows_of(double b0, double b1, double b2, double a1,
                                                                double a2) noexcept {
            const auto exact = catenae::biquad_design<double, 1>::from_spec(fixed::highpass_at(0.01));
            if (!exact) {
                return catenae::unexpected(exact.error());
            }
            return catenae::chain(catenae::biquad<double, 1, 1>{
                catenae::biquad_design<double, 1>::from_table({{{b0, b1, b2, a1, a2}}}, exact->numbers())});
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_FIXED_POINT)
