/// @file yin_main.cpp
/// Throwaway (docs/sketches/yin): the counted workload: the analysis chain in 160 calls of 48 frames at
/// `YIN_FACTOR` times the detector's rate, each between the counting plugin's markers: a whole number of
/// hops at every factor, after 240 calls that fill the window and its lags. `YIN_PART` 0 is the whole
/// chain, 1 the chain with no detector, 2 a detector designed from numbers read when it runs, which
/// count.sh scans for software double. `YIN_HERTZ` is the saw it hears, at a detector's rate of 12 kHz, or
/// 0 for white noise, in which every lag is searched and none taken; with `YIN_AGAIN` that noise comes
/// again every `YIN_AGAIN` frames of the detector's input, so many dips are read before a long one is taken.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstdint>
#include <cstdio>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/iir_cascade.h"
#include "catenae/sanitize.h"
#include "catenae/tap.h"

#if YIN_PART != 2
#include "catenae/biquad.h"
#endif

#include "yin_sketch.h"

#ifndef YIN_AGAIN
#define YIN_AGAIN 0
#endif

#ifndef YIN_SMALL
#define YIN_SMALL 0
#endif

namespace {

#if YIN_SMALL
    using detector = sketch::yin<float, 1, 219, 64, 256>;
#else
    using detector = sketch::yin<float, 1, 300, 120, 360>;
#endif

#if YIN_PART == 2
    detector::state g_state;
    volatile float  g_number = 0.175F;
#else
    constexpr detector k_detector = *detector::from_spec(sketch::yin_spec<float>{}.with_highest(0.175F));
    const auto         s_low      = catenae::butterworth<float, 1, 2>{
        *catenae::butterworth_design<float, 2>::from_spec(catenae::butterworth_spec{}.with_cutoff(0.2))};
    const auto s_start = catenae::sanitize<float, 1>{} | catenae::iir_down_by<float, 1, YIN_FACTOR, catenae::economy>{};
#if YIN_PART == 0
    const auto s_chain = s_start | s_low | catenae::tap{k_detector};
#else
    const auto s_chain = s_start | s_low;
#endif
    using chain_type = std::remove_const_t<decltype(s_chain)>;

    constexpr std::size_t          k_call    = 48;
    constexpr std::size_t          k_calls   = 400;
    constexpr std::size_t          k_counted = 160;
    catenae::memory_of<chain_type> s_memory;
    std::array<float, k_call>      s_in;
    std::array<float, k_call>      s_out;

    void make(std::uint32_t& seed, float& phase) {
#if YIN_AGAIN
        static std::uint32_t frame = 0;
#endif
        for (float& v : s_in) {
#if YIN_AGAIN
            seed = frame++ % (YIN_AGAIN * YIN_FACTOR) == 0 ? 1U : seed;
#endif
            if (YIN_HERTZ != 0) {
                v = 0.5F * (phase - 0.5F);
                phase += static_cast<float>(YIN_HERTZ) / (12000.0F * static_cast<float>(YIN_FACTOR));
                phase -= phase >= 1.0F ? 1.0F : 0.0F;
            }
            else {
                seed = seed * 1664525U + 1013904223U;
                v    = 0.5F * (static_cast<float>(seed >> 8U) / 8388608.0F - 1.0F);
            }
        }
    }
#endif

} // namespace


int main() {
#if YIN_PART == 2
    const auto made = detector::from_spec(sketch::yin_spec<float>{}.with_highest(g_number));
    if (made) {
        std::array<float, 48> x{};
        made->analyze(g_state, catenae::span<const float>(x.data(), x.size()));
    }
    return made ? static_cast<int>(made->result(g_state)[0].period) : 1;
#else
    std::uint32_t seed  = 1;
    std::uint32_t sum   = 0;
    float         phase = 0.0F;
    s_chain.reset(s_memory.state);
    for (std::size_t c = 0; c < k_calls; ++c) {
        make(seed, phase);
        const catenae::span<const float> in(s_in.data(), k_call);
        const catenae::span<float>       out(s_out.data(), s_chain.max_outputs_for(k_call));
        if (c >= k_calls - k_counted) {
            catenae_call_begin();
            static_cast<void>(s_chain.process(s_memory.state, s_memory.workspace, in, out));
            catenae_call_end();
        }
        else {
            static_cast<void>(s_chain.process(s_memory.state, s_memory.workspace, in, out));
        }
        sum = sum * 31U + static_cast<std::uint32_t>(static_cast<std::int32_t>(s_out[0] * 1e6F));
    }
    long period = -1;
#if YIN_PART == 0
    period = static_cast<long>(
        catenae::stage<detector>(s_chain).analyzer().result(chain_type::stage_state<detector>(s_memory.state))[0].period
        * 1000.0F);
#endif
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08lx memory=%lu period=%ld\n", static_cast<unsigned long>(sum),
                static_cast<unsigned long>(sizeof(s_memory)), period);
#endif
}
