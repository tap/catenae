/// @file test_rational_quality.h
/// @brief What rational's quality batteries share (tests/test_rational_*.cpp): the sixteen
/// ratios and the four profiles as lists to visit, a format's full scale, and a stage run from
/// rest over a stream in full-scale units.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_TEST_RATIONAL_QUALITY_H
#define CATENAE_TESTS_TEST_RATIONAL_QUALITY_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/profile.h"
#include "catenae/resample.h"
#include "rational_vectors.h"

namespace catenae_test {

    namespace rational_quality {

#if defined(CATENAE_TEST_EMULATED)
        constexpr bool emulated = true; // under an emulator the batteries stride (each says where)
#else
        constexpr bool emulated = false;
#endif

        constexpr double pi = 3.14159265358979323846;

        /// The four profiles' names, in the order of the coverage matrix's costs.
        constexpr const char* profile_names[4] = {"super_economy", "economy", "balanced", "transparent"};

        /// A profile's index in profile_names.
        template <typename Profile>
        constexpr std::size_t profile_index() noexcept {
            return std::is_same<Profile, catenae::super_economy>::value ? 0u
                   : std::is_same<Profile, catenae::economy>::value     ? 1u
                   : std::is_same<Profile, catenae::balanced>::value    ? 2u
                                                                        : 3u;
        }

        /// A count as printf's %u takes it: newlib's printf on the bare-metal legs parses no %zu,
        /// and where size_t is unsigned a cast written at the call is one GCC calls useless.
        inline unsigned printable(std::size_t n) noexcept {
            return static_cast<unsigned>(n);
        }

        /// A type as a value: what a visitor is called with.
        template <typename T>
        struct tag {
            using type = T; ///< the type
        };

        /// Calls f(tag<ratio_t<L, M>>{}) for each of the charter's sixteen single ratios.
        template <typename F>
        void for_each_ratio(F&& f) {
            using catenae::ratio_t;
            f(tag<ratio_t<2, 1>>{});
            f(tag<ratio_t<1, 2>>{});
            f(tag<ratio_t<3, 1>>{});
            f(tag<ratio_t<1, 3>>{});
            f(tag<ratio_t<4, 1>>{});
            f(tag<ratio_t<1, 4>>{});
            f(tag<ratio_t<6, 1>>{});
            f(tag<ratio_t<1, 6>>{});
            f(tag<ratio_t<8, 1>>{});
            f(tag<ratio_t<1, 8>>{});
            f(tag<ratio_t<3, 2>>{});
            f(tag<ratio_t<2, 3>>{});
            f(tag<ratio_t<4, 3>>{});
            f(tag<ratio_t<3, 4>>{});
            f(tag<ratio_t<8, 3>>{});
            f(tag<ratio_t<3, 8>>{});
        }

        /// Calls f(tag<Profile>{}) for each of the four profiles.
        template <typename F>
        void for_each_profile(F&& f) {
            f(tag<catenae::super_economy>{});
            f(tag<catenae::economy>{});
            f(tag<catenae::balanced>{});
            f(tag<catenae::transparent>{});
        }

        /// A format's full scale as a double: 1 in float and double, the largest word in fixed
        /// point (SampleRateTap's batteries' unit).
        template <typename V>
        constexpr double full_scale() noexcept {
            return std::is_floating_point<V>::value ? 1.0 : static_cast<double>(std::numeric_limits<V>::max());
        }

        /// A value in full-scale units as a sample: rounded to the nearest word and saturated in
        /// fixed point.
        template <typename V>
        V to_sample(double v) noexcept {
            if constexpr (std::is_floating_point<V>::value) {
                return static_cast<V>(v);
            }
            else {
                const double scaled = std::round(v * full_scale<V>());
                const double low    = static_cast<double>(std::numeric_limits<V>::min());
                return static_cast<V>(std::fmin(std::fmax(scaled, low), full_scale<V>()));
            }
        }

        /// The scipy reference's input (tests/support/rational_vectors.h): 480 frames of noise at
        /// 0.9 of full scale, the stream SampleRateTap's batteries state their floors on.
        inline std::vector<double> reference_noise() {
            std::vector<double> x;
            for (const float v : rational_vectors::input) {
                x.push_back(static_cast<double>(v));
            }
            return x;
        }

        /// A mono stage from rest over `x` in one call.
        template <typename Stage>
        std::vector<typename Stage::input_port::value_type>
        run_words(const std::vector<typename Stage::input_port::value_type>& x) {
            using v = typename Stage::input_port::value_type;
            const Stage           stage{};
            const auto            st = std::make_unique<typename Stage::state>();
            catenae::no_workspace ws{};
            stage.reset(*st);
            std::vector<v>    y(Stage::outputs_from_rest(x.size()));
            const std::size_t made =
                stage.run(*st, ws, catenae::span<const v>(x.data(), x.size()), catenae::span<v>(y.data(), y.size()));
            EXPECT_EQ(made, y.size());
            return y;
        }

        /// A mono stage from rest over a stream in full-scale units: the input rounded to the
        /// format, the output back in full-scale units.
        template <typename Stage>
        std::vector<double> run_units(const std::vector<double>& x) {
            using v = typename Stage::input_port::value_type;
            std::vector<v> words(x.size());
            for (std::size_t i = 0; i < x.size(); ++i) {
                words[i] = to_sample<v>(x[i]);
            }
            const std::vector<v> y = run_words<Stage>(words);
            std::vector<double>  out(y.size());
            for (std::size_t i = 0; i < y.size(); ++i) {
                out[i] = static_cast<double>(y[i]) / full_scale<v>();
            }
            return out;
        }

        /// A mono chain from rest over `x` in one call.
        template <typename Chain>
        std::vector<typename Chain::input_port::value_type>
        run_chain_words(const std::vector<typename Chain::input_port::value_type>& x) {
            using v = typename Chain::input_port::value_type;
            const Chain c{};
            const auto  m = std::make_unique<catenae::memory_of<Chain>>();
            c.reset(m->state);
            std::vector<v>    y(c.outputs_for(m->state, x.size()));
            const std::size_t made =
                c.process(*m, catenae::span<const v>(x.data(), x.size()), catenae::span<v>(y.data(), y.size()));
            EXPECT_EQ(made, y.size());
            return y;
        }

    } // namespace rational_quality

} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_RATIONAL_QUALITY_H
