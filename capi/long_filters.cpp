/// @file long_filters.cpp
/// @brief The C ABI's section for notebooks/long_filters.ipynb: the 255-tap low-pass of
/// examples/long_filter.h, direct and by fast convolution, bare and in steady<>, and in double
/// and q31.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/fft_fir.h"
#include "catenae/fft_fir_design.h"
#include "catenae/fir.h"
#include "catenae/fir_design.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae_c_definitions.h"
#include "long_filter.h"

namespace catenae_c_types {

    namespace long_filters {

        /// The block stage's spectrum in S, made from the low-pass's specification (0.1 of the
        /// rate, 80 dB down) into tables the library holds: the taps, then their spectrum.
        template <typename S>
        catenae::fir_design<S, 255> taps() noexcept {
            using taps_t = catenae::fir_design<S, 255>;
            using coeff  = typename taps_t::coefficient_type;
            static std::array<coeff, 255>                     table{};
            static std::array<double, taps_t::workspace_size> work{};
            return *taps_t::from_spec(catenae::fir_lowpass{0.1, 80.0}, catenae::span<coeff, 255>(table),
                                      catenae::span<double, taps_t::workspace_size>(work));
        }

        template <typename S>
        catenae::fft_fir_design<S, 255, 256> spectrum() noexcept {
            using design_t = catenae::fft_fir_design<S, 255, 256>;
            using bin      = typename design_t::bin_type;
            static std::array<bin, design_t::bins>                                table{};
            static std::array<catenae::complex<double>, design_t::workspace_size> work{};
            return *design_t::from_taps(taps<S>(), catenae::span<bin, design_t::bins>(table),
                                        catenae::span<catenae::complex<double>, design_t::workspace_size>(work));
        }

        /// The design's 255 taps, as its format holds them.
        template <typename S, typename V>
        void copy_taps(V* out) noexcept {
            const auto h = taps<S>();
            for (std::size_t k = 0; k < 255; ++k) {
                out[k] = h.table()[k];
            }
        }

    } // namespace long_filters

    /// What one would naturally write: 255 taps on every frame.
    struct long_direct {
        using type = example::long_direct_t;

        static type shipped() noexcept {
            return example::long_direct;
        }
    };

    /// The same filter by fast convolution, bare: blocks of 256 frames.
    struct long_blocks {
        using type = decltype(catenae::chain(example::long_blocks));

        static type shipped() noexcept {
            return catenae::chain(example::long_blocks);
        }
    };

    /// In steady<>: 64 a call, 255 frames later.
    struct long_filter {
        using type = example::long_filter_t;

        static type shipped() noexcept {
            return example::long_filter;
        }
    };

    /// In double, its spectrum made at run time.
    struct long_blocks_f64 {
        using type = decltype(catenae::chain(catenae::fft_fir<double, 2, 255, 256>{long_filters::spectrum<double>()}));

        static type shipped() noexcept {
            return catenae::chain(catenae::fft_fir<double, 2, 255, 256>{long_filters::spectrum<double>()});
        }

        static void taps(const type&, const catenae::state_of<type>&, double* out) noexcept {
            long_filters::copy_taps<double>(out);
        }
    };

    /// In q31: its spectrum Q2.29, each block's product block floating.
    struct long_blocks_q31 {
        using type = decltype(catenae::chain(
            catenae::fft_fir<catenae::q31, 1, 255, 256>{long_filters::spectrum<catenae::q31>()}));

        static type shipped() noexcept {
            return catenae::chain(catenae::fft_fir<catenae::q31, 1, 255, 256>{long_filters::spectrum<catenae::q31>()});
        }

        /// Its taps in Q1.30.
        static void taps(const type&, const catenae::state_of<type>&, std::int32_t* out) noexcept {
            long_filters::copy_taps<catenae::q31>(out);
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_LONG_FILTERS)
