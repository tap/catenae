/// @file host_writes.cpp
/// @brief What a host writes around a steady<>: with STEADY_AFTER as it would, without it as it
/// does today. Both print the same checksum.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "catenae/catenae.h"
#include "fft_fir_tables.h"

using catenae::steady;
using catenae::operator|;
using filter_t = catenae::fft_fir<float, 2, 255>;
using echo_t   = catenae::delay_line<float, 2>;

struct early;
struct late;


int main() {
    // A long filter in steady<>, its design changed between two calls.
    auto strip   = catenae::delay<float, 2, 7>{} | steady(filter_t{example::long_lowpass_fft});
    using bins_t = filter_t::design_type::table_type;
    static bins_t s_half;
    const bins_t& full = example::long_lowpass_spectrum;
    for (std::size_t k = 0; k < s_half.size(); ++k) {
        s_half[k] = {full[k].re * 0.5f, full[k].im * 0.5f};
    }
    const auto half = filter_t::design_type::from_table(s_half);

    // Two echoes, each ahead of a segmented stage in a steady<>, each on a line of the caller's.
    const echo_t echo = *echo_t::from_spec(
        catenae::delay_line_spec<float>{}.with_frames(100).with_longest_frames(200));
    const filter_t     filter{example::long_lowpass_fft};
    std::vector<float> a(echo.backing_size()), b(echo.backing_size());
#ifdef STEADY_AFTER
    catenae::apply_design<filter_t>(strip, half);
    const float ahead = strip.latency_before<filter_t>().nominal;
    const auto  rooms =
        catenae::name<early>(steady(echo | filter)) | catenae::name<late>(steady(echo | filter));
#else
    catenae::stage<steady<filter_t>>(strip).inner().set_design(half);
    const float ahead = strip.latency_before<steady<filter_t>>().nominal;
    const auto  rooms =
        steady(catenae::name<early>(echo) | filter) | steady(catenae::name<late>(echo) | filter);
#endif

    const auto chain = catenae::with_chunk<64>(strip) | rooms;
    auto       m     = std::make_unique<catenae::memory_of<decltype(chain)>>();
    chain.reset(*m, catenae::backing<early>(a), catenae::backing<late>(b));

    std::uint32_t sum = 2166136261u;
    std::uint32_t x   = 1;
    for (int call = 0; call < 64; ++call) {
        std::array<float, 128> v;
        for (float& s : v) {
            x = x * 1664525u + 1013904223u;
            s = static_cast<float>(static_cast<std::int32_t>(x)) * 0x1p-32f;
        }
        chain.process(*m, v, v);
        for (const float s : v) {
            std::uint32_t u;
            std::memcpy(&u, &s, sizeof u);
            sum = (sum ^ u) * 16777619u;
        }
    }
    std::printf("latency before the filter %g, checksum %08x\n", static_cast<double>(ahead),
                static_cast<unsigned>(sum));
    return 0;
}
