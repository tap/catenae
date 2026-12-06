// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/third-band): the skeleton's designs, written by make_designs_header.py
// from designer.cpp's output. Not library code.

#ifndef CATENAE_SKETCH_THIRDBAND_DESIGNS_H
#define CATENAE_SKETCH_THIRDBAND_DESIGNS_H

#include <array>
#include <cstddef>

namespace sketch {

    template <unsigned A, unsigned PassNum, unsigned PassDen, unsigned Divisor>
    struct thirdband_design;

    /// super_economy at design divisor 1: 6 coefficients, -76.73 dB.
    template <>
    struct thirdband_design<70, 1, 3, 1> {
        static constexpr std::array<std::size_t, 3> split = {{2, 2, 2}};
        static constexpr double delay_dc = 1.314;
        static constexpr double stray = 0.802;
        static constexpr std::array<double, 6> coefficients = {{
            0x1.4c00b538626f9p-5,
            0x1.bfbf2040e2c28p-2,
            0x1.e54e2853e3cccp-4,
            0x1.5b99ca99ee692p-1,
            0x1.1525102912c05p-2,
            0x1.b9de8d4c03f39p-1,
        }};
    };

    /// super_economy at design divisor 2: 4 coefficients, -87.49 dB.
    template <>
    struct thirdband_design<70, 1, 3, 2> {
        static constexpr std::array<std::size_t, 3> split = {{2, 1, 1}};
        static constexpr double delay_dc = 1.045;
        static constexpr double stray = 0.102;
        static constexpr std::array<double, 4> coefficients = {{
            0x1.ed92083e0c732p-5,
            0x1.73fb1c5a5cd50p-1,
            0x1.599cabe4c0119p-3,
            0x1.cd9fe7ce6d459p-2,
        }};
    };

    /// super_economy at design divisor 4: 3 coefficients, -74.84 dB.
    template <>
    struct thirdband_design<70, 1, 3, 4> {
        static constexpr std::array<std::size_t, 3> split = {{1, 1, 1}};
        static constexpr double delay_dc = 0.856;
        static constexpr double stray = 0.018;
        static constexpr std::array<double, 3> coefficients = {{
            0x1.3caafe5ed7f40p-4,
            0x1.42f964205dd69p-2,
            0x1.5c25fd0f32c7fp-1,
        }};
    };

    /// super_economy at design divisor 8: 2 coefficients, -87.44 dB.
    template <>
    struct thirdband_design<70, 1, 3, 8> {
        static constexpr std::array<std::size_t, 3> split = {{1, 1, 0}};
        static constexpr double delay_dc = 0.666;
        static constexpr double stray = 0.004;
        static constexpr std::array<double, 2> coefficients = {{
            0x1.9bf32ceb090c7p-3,
            0x1.00bbcf9c4b648p-1,
        }};
    };

    /// economy at design divisor 1: 7 coefficients, -72.70 dB.
    template <>
    struct thirdband_design<70, 3, 8, 1> {
        static constexpr std::array<std::size_t, 3> split = {{3, 2, 2}};
        static constexpr double delay_dc = 1.424;
        static constexpr double stray = 1.355;
        static constexpr std::array<double, 7> coefficients = {{
            0x1.ef32a6ba12711p-6,
            0x1.90de9bb3d15fep-2,
            0x1.d2ce45b3b2920p-1,
            0x1.a4bfb4cf96aedp-4,
            0x1.229f686d9b704p-1,
            0x1.d866562321dafp-3,
            0x1.885cfaaf47feep-1,
        }};
    };

    /// economy at design divisor 2: 4 coefficients, -82.07 dB.
    template <>
    struct thirdband_design<70, 3, 8, 2> {
        static constexpr std::array<std::size_t, 3> split = {{2, 1, 1}};
        static constexpr double delay_dc = 1.038;
        static constexpr double stray = 0.132;
        static constexpr std::array<double, 4> coefficients = {{
            0x1.fefdbf87a1c5ep-5,
            0x1.767bd9a8ca920p-1,
            0x1.63ae2fc7599e7p-3,
            0x1.d4edce3e4d8b1p-2,
        }};
    };

    /// economy at design divisor 4: 3 coefficients, -71.73 dB.
    template <>
    struct thirdband_design<70, 3, 8, 4> {
        static constexpr std::array<std::size_t, 3> split = {{1, 1, 1}};
        static constexpr double delay_dc = 0.855;
        static constexpr double stray = 0.024;
        static constexpr std::array<double, 3> coefficients = {{
            0x1.3f32d6910e7bfp-4,
            0x1.448d520c357d3p-2,
            0x1.5cc59fa4ff8e8p-1,
        }};
    };

    /// economy at design divisor 8: 2 coefficients, -84.36 dB.
    template <>
    struct thirdband_design<70, 3, 8, 8> {
        static constexpr std::array<std::size_t, 3> split = {{1, 1, 0}};
        static constexpr double delay_dc = 0.665;
        static constexpr double stray = 0.005;
        static constexpr std::array<double, 2> coefficients = {{
            0x1.9c93db08bafc8p-3,
            0x1.00edecbb1ea43p-1,
        }};
    };

    /// balanced at design divisor 1: 8 coefficients, -81.29 dB.
    template <>
    struct thirdband_design<70, 19, 48, 1> {
        static constexpr std::array<std::size_t, 3> split = {{3, 3, 2}};
        static constexpr double delay_dc = 1.547;
        static constexpr double stray = 1.96;
        static constexpr std::array<double, 8> coefficients = {{
            0x1.e7033120acdaep-6,
            0x1.56aa1ace61dd8p-2,
            0x1.9d61a7dee2733p-1,
            0x1.76a5e29c6de9cp-4,
            0x1.f6a96e7461083p-2,
            0x1.d92a54cffa163p-1,
            0x1.a44bed21d9b2cp-3,
            0x1.4674ae4ae4c67p-1,
        }};
    };

    /// balanced at design divisor 2: 4 coefficients, -79.55 dB.
    template <>
    struct thirdband_design<70, 19, 48, 2> {
        static constexpr std::array<std::size_t, 3> split = {{2, 1, 1}};
        static constexpr double delay_dc = 1.034;
        static constexpr double stray = 0.149;
        static constexpr std::array<double, 4> coefficients = {{
            0x1.04994e103e600p-4,
            0x1.77e8104e400dap-1,
            0x1.6987cc32fbd1cp-3,
            0x1.d91f9d904bdd6p-2,
        }};
    };

    /// balanced at design divisor 4: 4 coefficients, -110.84 dB.
    template <>
    struct thirdband_design<70, 19, 48, 4> {
        static constexpr std::array<std::size_t, 3> split = {{2, 1, 1}};
        static constexpr double delay_dc = 1.061;
        static constexpr double stray = 0.034;
        static constexpr std::array<double, 4> coefficients = {{
            0x1.c661aea96b3bbp-5,
            0x1.6e2c57fb9cb2fp-1,
            0x1.42ec3f646da34p-3,
            0x1.bccb4909c9389p-2,
        }};
    };

    /// balanced at design divisor 8: 2 coefficients, -82.94 dB.
    template <>
    struct thirdband_design<70, 19, 48, 8> {
        static constexpr std::array<std::size_t, 3> split = {{1, 1, 0}};
        static constexpr double delay_dc = 0.665;
        static constexpr double stray = 0.005;
        static constexpr std::array<double, 2> coefficients = {{
            0x1.9ceb708c29bb4p-3,
            0x1.01093bc7fbdf6p-1,
        }};
    };

    /// transparent at design divisor 1: 14 coefficients, -126.09 dB.
    template <>
    struct thirdband_design<120, 5, 12, 1> {
        static constexpr std::array<std::size_t, 3> split = {{5, 5, 4}};
        static constexpr double delay_dc = 2.459;
        static constexpr double stray = 4.179;
        static constexpr std::array<double, 14> coefficients = {{
            0x1.24e01cca8b2b4p-7,
            0x1.0d82a7dd92e9dp-3,
            0x1.829f4aa1090d6p-2,
            0x1.4d8e0cac63091p-1,
            0x1.d2335d0c0efe5p-1,
            0x1.faa16ef649770p-6,
            0x1.a4475cde3c94ep-3,
            0x1.e034c21ca089ap-2,
            0x1.7b8325027a518p-1,
            0x1.ef69697e44c0fp-1,
            0x1.2d84333100e79p-4,
            0x1.26b88cf6c045dp-2,
            0x1.1f8934350cc88p-1,
            0x1.a63a9507d1c57p-1,
        }};
    };

    /// transparent at design divisor 2: 8 coefficients, -140.19 dB.
    template <>
    struct thirdband_design<120, 5, 12, 2> {
        static constexpr std::array<std::size_t, 3> split = {{3, 3, 2}};
        static constexpr double delay_dc = 1.822;
        static constexpr double stray = 0.291;
        static constexpr std::array<double, 8> coefficients = {{
            0x1.cde7d7f8a9981p-7,
            0x1.92441a6f252f3p-3,
            0x1.652400c69ad55p-1,
            0x1.72066cbcc1422p-5,
            0x1.4dd09a2e647b9p-2,
            0x1.bfdbd64b68db5p-1,
            0x1.c09feccd5a013p-4,
            0x1.e9e76a22e1bbbp-2,
        }};
    };

    /// transparent at design divisor 4: 6 coefficients, -152.10 dB.
    template <>
    struct thirdband_design<120, 5, 12, 4> {
        static constexpr std::array<std::size_t, 3> split = {{2, 2, 2}};
        static constexpr double delay_dc = 1.465;
        static constexpr double stray = 0.051;
        static constexpr std::array<double, 6> coefficients = {{
            0x1.7d743c63bf4a8p-6,
            0x1.4b6436dcffa7ep-2,
            0x1.24ac6483f385cp-4,
            0x1.2923ecf86bba5p-1,
            0x1.70ee5156d96b8p-3,
            0x1.9f6f7301ecf47p-1,
        }};
    };

    /// transparent at design divisor 8: 4 coefficients, -138.98 dB.
    template <>
    struct thirdband_design<120, 5, 12, 8> {
        static constexpr std::array<std::size_t, 3> split = {{2, 1, 1}};
        static constexpr double delay_dc = 1.067;
        static constexpr double stray = 0.009;
        static constexpr std::array<double, 4> coefficients = {{
            0x1.b82b1858c1663p-5,
            0x1.6bf8cb25c1717p-1,
            0x1.3a9e908c9bc4bp-3,
            0x1.b6801d335699fp-2,
        }};
    };

} // namespace sketch

#endif // CATENAE_SKETCH_THIRDBAND_DESIGNS_H
