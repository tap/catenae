/// @file transform_domain.cpp
/// @brief The C ABI's section for notebooks/transform_domain.ipynb: the spectral gate's region of
/// examples/spectral_gate.h, bare and in steady<>, and the STFT pair at 512 by three hops and at 960
/// by two in float and double under any of the five named windows or Kaiser's.
//
// Copyright 2026 Timothy Place

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/span.h"
#include "catenae/stft.h"
#include "catenae/window.h"
#include "catenae_c_definitions.h"
#include "spectral_gate.h"

namespace catenae_c_types {

    namespace transform {

        template <typename S, std::size_t N, std::size_t Hop>
        using pair_t = decltype(catenae::stft<S, N, Hop, 1>{catenae::window::hann}
                                | catenae::istft<S, N, Hop, 1>{catenae::window::hann});

        /// The pair over one window: the analysis and the synthesis both use it.
        template <typename S, std::size_t N, std::size_t Hop>
        pair_t<S, N, Hop> pair_over(const catenae::window_design<S, N>& w) noexcept {
            return catenae::stft<S, N, Hop, 1>{w} | catenae::istft<S, N, Hop, 1>{w};
        }

        /// A named window's constant, by its catenae::window_shape.
        template <typename S, std::size_t N>
        catenae::expected<catenae::window_design<S, N>, catenae::status> named(std::uint8_t shape) noexcept {
            using w = catenae::window_design<S, N>;
            switch (static_cast<catenae::window_shape>(shape)) {
            case catenae::window_shape::hann:
                return w(catenae::window::hann);
            case catenae::window_shape::sqrt_hann:
                return w(catenae::window::sqrt_hann);
            case catenae::window_shape::hamming:
                return w(catenae::window::hamming);
            case catenae::window_shape::blackman:
                return w(catenae::window::blackman);
            case catenae::window_shape::blackman_harris:
                return w(catenae::window::blackman_harris);
            }
            return catenae::unexpected(catenae::status::invalid_argument);
        }

        /// One pair's entry: shipped under Hann; `window` chooses a named one, `kaiser` makes
        /// Kaiser's into the caller's table.
        template <typename S, std::size_t N, std::size_t Hop>
        struct pair_entry {
            using type   = pair_t<S, N, Hop>;
            using design = catenae::window_design<S, N>;
            using value  = typename design::value_type;

            static type shipped() noexcept {
                return pair_over<S, N, Hop>(design(catenae::window::hann));
            }

            static catenae::expected<type, catenae::status> window(std::uint8_t shape) noexcept {
                const auto w = named<S, N>(shape);
                if (!w) {
                    return catenae::unexpected(w.error());
                }
                return pair_over<S, N, Hop>(*w);
            }

            static constexpr catenae_c_design_layout kaiser_layout() noexcept {
                return {sizeof(value) * design::half_size, alignof(value), 0, 1};
            }

            static catenae::expected<type, catenae::status> kaiser(void*  table, std::size_t, void*, std::size_t,
                                                                   double beta) noexcept {
                const auto w = design::from_spec(
                    catenae::window::kaiser{beta},
                    catenae::span<value, design::half_size>(static_cast<value*>(table), design::half_size));
                if (!w) {
                    return catenae::unexpected(w.error());
                }
                return pair_over<S, N, Hop>(*w);
            }
        };

    } // namespace transform

    /// The region bare: 128 out for 128 in.
    struct gate {
        using type = example::gate_t;

        static type shipped() noexcept {
            return example::gate;
        }
    };

    /// The region in steady<>: n out for n in, 127 frames later.
    struct denoise {
        using type = example::denoise_t;

        static type shipped() noexcept {
            return example::denoise;
        }
    };

    struct pair_256 : transform::pair_entry<float, 512, 256> {};

    struct pair_128 : transform::pair_entry<float, 512, 128> {};

    struct pair_64 : transform::pair_entry<float, 512, 64> {};

    struct pair_256_f64 : transform::pair_entry<double, 512, 256> {};

    struct pair_128_f64 : transform::pair_entry<double, 512, 128> {};

    struct pair_64_f64 : transform::pair_entry<double, 512, 64> {};

    /// 20 ms at 48 kHz, a segment of the FFT's set, by a hop of half and of a third.
    struct pair_960_480 : transform::pair_entry<float, 960, 480> {};

    struct pair_960_320 : transform::pair_entry<float, 960, 320> {};

    struct pair_960_480_f64 : transform::pair_entry<double, 960, 480> {};

    struct pair_960_320_f64 : transform::pair_entry<double, 960, 320> {};

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_TRANSFORM_DOMAIN)
