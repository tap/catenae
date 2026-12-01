/// @file between_44k1_and_48k.cpp
/// @brief 44.1 kHz and 48 kHz each way: a 44.1 kHz callback into a 48 kHz path, its counts per
/// call and per superblock, a click's delay, and the chain to 96 kHz (guide: Between 44.1 and
/// 48 kHz).
// Copyright 2026 Timothy Place and the catenae contributors
#include "between_44k1_and_48k.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "catenae/compiler.h"

namespace {

    using example::to_48k;
    using example::to_48k_t;

    // ANCHOR: superblock
    // 147 frames at 44.1 kHz are 160 at 48 kHz from any state, so a block of 147 is an array
    // and the compiler checks both sizes. A block of any other length is not.
    CATENAE_CONSTINIT catenae::memory_of<to_48k_t> s_to_48k{};

    void convert_superblock(const std::array<float, 147 * 2>& in, std::array<float, 160 * 2>& out) noexcept {
        static_cast<void>(to_48k.process(s_to_48k, in, out));
    }
    // ANCHOR_END: superblock

    // ANCHOR: callback
    // A 44.1 kHz device's callback of 64 stereo frames: 69 or 70 frames come out, as the ratio's
    // phase falls, never more than the type's bound for 64. The sizes are checked at run time.
    constexpr std::size_t k_most = to_48k_t::max_outputs_for(64);

    std::size_t audio_callback(catenae::span<const float> in, catenae::span<float> out) noexcept {
        return to_48k.process(s_to_48k, in, out); // the frames written
    }
    // ANCHOR_END: callback

    /// 147 callbacks of 64 frames, 9,408 frames at 44.1 kHz: exactly 10,240 at 48 kHz, each call
    /// 69 or 70, and a click on the first frame peaks where the latency puts it.
    bool counts_and_click() noexcept {
        to_48k.reset(s_to_48k.state);
        std::array<float, 64 * 2>     in{};
        std::array<float, k_most * 2> out{};
        std::size_t                   total  = 0;
        std::size_t                   fewest = k_most;
        std::size_t                   most   = 0;
        std::size_t                   peak   = 0;
        float                         height = 0.0f;
        for (std::size_t call = 0; call < 147; ++call) {
            in.fill(0.0f);
            if (call == 0) {
                in[0] = 1.0f;
                in[1] = 1.0f;
            }
            const std::size_t written = audio_callback(catenae::span<const float>(in.data(), in.size()),
                                                       catenae::span<float>(out.data(), out.size()));
            for (std::size_t f = 0; f < written; ++f) {
                if (std::fabs(out[2 * f]) > height) {
                    height = std::fabs(out[2 * f]);
                    peak   = total + f;
                }
            }
            fewest = written < fewest ? written : fewest;
            most   = written > most ? written : most;
            total += written;
        }
        const double latency = static_cast<double>(to_48k_t::exact_latency.up) / to_48k_t::exact_latency.down;
        std::printf("44.1 -> 48 kHz: 9,408 frames in, %zu out, %zu to %zu a call (bound %zu)\n", total, fewest, most,
                    k_most);
        std::printf("a click peaks at output frame %zu; exact latency %.2f frames\n", peak, latency);
        return total == 10240 && fewest == 69 && most == 70 && peak >= 20 && peak <= 21;
    }

    /// DC through both directions in turn: 0.5 in, 0.5 out, within the design's ripple.
    bool round_trip_keeps_dc() noexcept {
        static catenae::memory_of<example::to_44k1_t> back{};
        to_48k.reset(s_to_48k.state);
        example::to_44k1.reset(back.state);
        std::array<float, 64 * 2>     in{};
        std::array<float, k_most * 2> mid{};
        std::array<float, k_most * 2> out{};
        in.fill(0.5f);
        std::size_t written = 0;
        for (int call = 0; call < 16; ++call) {
            const std::size_t up = audio_callback(catenae::span<const float>(in.data(), in.size()),
                                                  catenae::span<float>(mid.data(), mid.size()));
            written              = example::to_44k1.process(back, catenae::span<const float>(mid.data(), 2 * up),
                                                            catenae::span<float>(out.data(), out.size()));
        }
        const float last = out[2 * (written - 1)];
        std::printf("44.1 -> 48 -> 44.1 kHz: DC 0.5 comes back as %.6f\n", static_cast<double>(last));
        return std::fabs(last - 0.5f) < 1e-3f;
    }

    /// A superblock of DC, then another: 160 frames each time, the second all 0.5.
    bool superblock_is_exact() noexcept {
        to_48k.reset(s_to_48k.state);
        std::array<float, 147 * 2> in{};
        std::array<float, 160 * 2> out{};
        in.fill(0.5f);
        convert_superblock(in, out);
        convert_superblock(in, out);
        float worst = 0.0f;
        for (const float v : out) {
            worst = std::fabs(v - 0.5f) > worst ? std::fabs(v - 0.5f) : worst;
        }
        std::printf("a superblock of 147 frames: 160 out; DC 0.5 within %.1e\n", static_cast<double>(worst));
        return worst < 1e-3f;
    }

    /// 147 frames at 44.1 kHz from rest are 320 at 96 kHz through the chain.
    bool chain_doubles_the_bridge() noexcept {
        static catenae::memory_of<example::across_to_96k_t> m{};
        example::across_to_96k.reset(m.state);
        std::array<float, 147 * 2> in{};
        std::array<float, 320 * 2> out{};
        const std::size_t          written = example::across_to_96k.process(m, in, out);
        std::printf("44.1 -> 96 kHz: 147 frames in, %zu out; latency %.2f frames at 96 kHz\n", written,
                    static_cast<double>(example::across_to_96k.latency().nominal));
        return written == 320;
    }

} // namespace

int main() {
    const bool counted = counts_and_click();
    const bool kept    = round_trip_keeps_dc();
    const bool chained = chain_doubles_the_bridge();
    std::printf("the 44.1 -> 48 kHz state: %zu bytes\n", sizeof(catenae::state_of<to_48k_t>));
    const bool ok = counted && kept && chained && superblock_is_exact();
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
