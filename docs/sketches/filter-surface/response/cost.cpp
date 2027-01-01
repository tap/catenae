// Copyright 2026 Timothy Place
//
// cost.cpp: one point's cost on a Cortex-M. CASE chooses what runs; the program brackets 41 calls, at 41
// frequencies from 0 to 1/2, and QEMU's counting plugin prints the worst (cost.sh). The designs are tables,
// so no designer is linked and what the image links is the reading's own.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/response.h"

using namespace catenae;

#ifndef REAL
#define REAL float
#endif
#ifndef FORMAT
#define FORMAT REAL
#endif
using R = REAL;
using S = FORMAT;

namespace {
    constexpr biquad_numbers k_bn = {1.0f, 1.0f, 100, 50, 0.0f};
    constexpr svf_numbers    k_sn = {1.0f, 1.0f, 100, 50, 0.0f};
    template <typename T>
    struct tables;
    template <>
    struct tables<float> {
        static inline auto b = biquad_design<float, 1>::from_table({{{1.01f, -1.97f, 0.965f, -1.97f, 0.975f}}}, k_bn);
        static inline auto s = svf_design<float, 1>::from_table({{{0.02f, 0.5f, 1.0f, 0.5f, 0.0f}}}, k_sn);
    };
    template <>
    struct tables<double> {
        static inline auto b = biquad_design<double, 1>::from_table({{{1.01, -1.97, 0.965, -1.97, 0.975}}}, k_bn);
        static inline auto s = svf_design<double, 1>::from_table({{{0.02, 0.5, 1.0, 0.5, 0.0}}}, k_sn);
    };
    template <>
    struct tables<q31> {
        static inline auto b =
            biquad_design<q31, 1>::from_table({{{1084479242, -2115271557, 1036160860, -2115271557, 1046898278}}}, k_bn);
        static inline auto s = svf_design<q31, 1>::from_table({{{1342177, 33554432, 67108864, 33554432, 0}}}, k_sn);
    };
    volatile R                    s_scale = R(1) / R(100);
    std::array<R, 63>             s_taps{};
    std::array<complex<R>, 65>    s_bins{};  // an FFT FIR of hop 64
    std::array<complex<R>, 513>   s_bins2{}; // and of hop 512

    __attribute__((noinline)) complex<R> work(R f) {
#if CASE == 0 // nothing: the bracket's own
        return {f, f};
#elif CASE == 1
        return response_at(tables<S>::b, f);
#elif CASE == 2
        return response_at(tables<S>::s, f);
#elif CASE == 3
        return {group_delay_at(tables<S>::b, f), R(0)};
#elif CASE == 4
        return {group_delay_at(tables<S>::s, f), R(0)};
#elif CASE == 5 // an FIR of 63 taps: its response
        return detail::fir_response<R>(s_taps.data(), 63, detail::response_point_at(f));
#elif CASE == 6 // and its delay, read from its taps
        return {detail::fir_delay<R>(s_taps.data(), 63, detail::response_point_at(f)), R(0)};
#elif CASE == 7 // an FFT FIR of hop 64, from its 65 bins
        using D = fft_fir_design<R, 65, 64, fir_phase::any>;
        return response_at(D::from_table(table_view<D::bin_type, D::bins>(s_bins), stage_latency{0.0f, 0.0f}), f);
#elif CASE == 8 // an FFT FIR of hop 512, from its 513 bins
        using D = fft_fir_design<R, 513, 512, fir_phase::any>;
        return response_at(D::from_table(table_view<D::bin_type, D::bins>(s_bins2), stage_latency{0.0f, 0.0f}), f);
#elif CASE == 9 // a gain
        return response_at(gain_design<R>{s_scale, 0}, f);
#elif CASE == 10 // the point alone
        const auto at = detail::response_point_at(f);
        return {at.p, at.q};
#endif
    }
} // namespace

int main() {
    std::uint64_t sum = 0;
    {
        void* p = &tables<S>::b;
        void* q = &tables<S>::s;
        __asm__ volatile("" : : "r"(p), "r"(q) : "memory");
    }
    for (std::size_t i = 0; i < 63; ++i) {
        s_taps[i] = s_scale * R(i);
    }
    for (std::size_t i = 0; i < 65; ++i) {
        s_bins[i] = {s_scale * R(i), i == 0 || i == 64 ? R(0) : s_scale};
    }
    for (std::size_t i = 0; i < 513; ++i) {
        s_bins2[i] = {s_scale * R(i), i == 0 || i == 512 ? R(0) : s_scale};
    }
    for (int i = 0; i <= 40; ++i) {
        const R f = R(i) * R(0.5) / R(40);
        catenae_call_begin();
        const auto h = work(f);
        catenae_call_end();
        std::uint32_t bits[2] = {};
        std::memcpy(bits, &h, sizeof bits < sizeof h ? sizeof bits : sizeof h);
        sum = sum * 31 + bits[0] + bits[1];
    }
#ifdef QUIET
    static volatile std::uint32_t kept = 0;
    kept                               = std::uint32_t(sum);
#else
    std::printf("done %08lx\n", static_cast<unsigned long>(sum));
#endif
}
