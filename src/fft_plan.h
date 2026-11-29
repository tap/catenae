/// @file fft_plan.h
/// @brief The FFT plans' compiled members and the constant tables' definition, for every format.
// Copyright 2026 Timothy Place and the catenae contributors
//
// A private header of the compiled core. fft.cpp instantiates it for float and double and
// fft_fixed.cpp for q15 and q31, so each format's tables are evaluated in one file and the two
// files compile apart; the definitions are one, so the amalgamation holds them once.
#ifndef CATENAE_SRC_FFT_PLAN_H
#define CATENAE_SRC_FFT_PLAN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/detail/convert.h"
#include "catenae/fft.h"
#include "fft_backends.h"
#include "fft_fixed.h"
#include "fft_srdif.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// Whether S is a fixed-point FFT format.
            template <typename S>
            inline constexpr bool k_fft_fixed = std::is_same<S, q15>::value || std::is_same<S, q31>::value;

            /// The tables of one length in a caller's storage, built by the format's engine.
            template <typename S>
            constexpr void fill_fft_tables(storage_t<S>* t, std::size_t n) noexcept {
                if constexpr (std::is_same<S, q31>::value) {
                    fixed_fft::fill_tables(table_q31{t}, n);
                }
                else if constexpr (std::is_same<S, q15>::value) {
                    fixed_fft::fill_tables(table_q15{t}, n);
                }
                else {
                    srdif<S>::fill_tables(t, n);
                }
            }

            /// The table of one length and format, built by the engine's own statements.
            template <typename S, std::size_t N>
            constexpr std::array<storage_t<S>, fft_table_size<S>(N)> build_fft_table() noexcept {
                std::array<storage_t<S>, fft_table_size<S>(N)> t{};
                fill_fft_tables<S>(t.data(), N);
                return t;
            }

            /// The fixed-point engine's values at length N, evaluated once for q15 and q31.
            template <std::size_t N>
            inline constexpr std::array<std::int32_t, fft_fixed_table_size(N)> k_fixed_fft_values =
                build_fft_table<q31, N>();

            /// The table of one length and format: q15's is q31's values, each split in halves.
            template <typename S, std::size_t N>
            constexpr std::array<storage_t<S>, fft_table_size<S>(N)> make_fft_table() noexcept {
                if constexpr (std::is_same<S, q31>::value) {
                    return k_fixed_fft_values<N>;
                }
                else if constexpr (std::is_same<S, q15>::value) {
                    // fft_table_size<S>, not <q15>: Clang instantiates a constexpr function named
                    // with no dependent argument at once, where q15 may be left out of the build.
                    std::array<storage_t<S>, fft_table_size<S>(N)> t{};
                    const table_q15                                halves{t.data()};
                    for (std::size_t i = 0u; i < k_fixed_fft_values<N>.size(); ++i) {
                        halves.set(i, k_fixed_fft_values<N>[i]);
                    }
                    return t;
                }
                else {
                    return build_fft_table<S, N>();
                }
            }

        } // namespace detail

        template <typename S, std::size_t N>
        CATENAE_CONSTINIT const std::array<storage_t<S>, fft_table_size<S>(N)> fft_tables<S, N>::values =
            detail::make_fft_table<S, N>();

        template <typename S>
        expected<fft_plan<S>, status> fft_plan<S>::make(std::size_t n, span<value_type> workspace) noexcept {
            if (!fft_accepts<S>(n)) {
                return unexpected(status::out_of_range);
            }
            if (workspace.size() < fft_workspace_size<S>(n)) {
                return unexpected(status::size_mismatch);
            }
            if constexpr (detail::fft_engine_traits<S>::k_own) {
                detail::fill_fft_tables<S>(workspace.data(), n);
                return fft_plan(workspace.data(), n);
            }
            else { // a back end's tables are its own
                return fft_plan(nullptr, n);
            }
        }

        template <typename S>
        void fft_plan<S>::run_forward(complex_type* frame) const noexcept {
            if constexpr (std::is_same<S, q31>::value) {
                detail::fixed_forward_q31(m_tables, m_size, frame);
            }
            else {
                static_assert(!detail::k_fft_fixed<S>, "catenae: a q15 forward takes its scratch");
                detail::srdif<value_type>::forward(m_tables, m_size, frame);
            }
        }

        template <typename S>
        void fft_plan<S>::run_forward(complex_type* frame, scratch_type* scratch) const noexcept {
            constexpr detail::fft_engine engine = detail::fft_engine_traits<S>::k_engine;
            if constexpr (engine == detail::fft_engine::cmsis) {
                detail::cmsis_forward(m_size, frame, scratch);
            }
            else if constexpr (engine == detail::fft_engine::vdsp) {
                detail::vdsp_forward(m_size, frame, scratch);
            }
            else {
                static_assert(std::is_same<S, q15>::value,
                              "catenae: of the own engines only q15's forward takes scratch");
                detail::fixed_forward_q15(m_tables, m_size, frame, scratch);
            }
        }

        template <typename S>
        int fft_plan<S>::run_inverse(complex_type* frame) const noexcept {
            if constexpr (std::is_same<S, q31>::value) {
                return detail::fixed_inverse_q31(m_tables, m_size, frame);
            }
            else {
                static_assert(!detail::k_fft_fixed<S>, "catenae: a q15 spectrum has no inverse (D38)");
                detail::srdif<value_type>::inverse(m_tables, m_size, frame);
                return 1;
            }
        }

        template <typename S>
        int fft_plan<S>::run_inverse(complex_type* frame, scratch_type* scratch) const noexcept {
            constexpr detail::fft_engine engine = detail::fft_engine_traits<S>::k_engine;
            if constexpr (engine == detail::fft_engine::cmsis) {
                return detail::cmsis_inverse(m_size, frame, scratch);
            }
            else {
                static_assert(engine == detail::fft_engine::vdsp, "catenae: the own engines' inverse takes no scratch");
                return detail::vdsp_inverse(m_size, frame, scratch);
            }
        }

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_SRC_FFT_PLAN_H
