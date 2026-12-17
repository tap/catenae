/// @file slapback.cpp
/// @brief The slapback of slapback.h at a rate learnt at run time, 44.1 kHz: its line sized from
/// the chain, an impulse heard again 90 ms later at half its level, then the host's new time of
/// 125 ms taken by a crossfade and an impulse heard again at that (guide: A line the caller owns).
//
// Copyright 2026 Timothy Place

#include "slapback.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "catenae/span.h"
#include "flush_to_zero.h"

namespace {

    // ANCHOR: line
    /// The line's storage, the caller's: two seconds of stereo at up to 48 kHz and the read's
    /// three frames of reach. A host would take it from its own arena when it learns its rate.
    constexpr std::size_t k_line_values = 2 * (96000 + 3);
    CATENAE_CONSTINIT std::array<float, k_line_values> s_line{};

    /// The chain's memory, static.
    CATENAE_CONSTINIT catenae::memory_of<example::slapback_t> s_memory{};
    // ANCHOR_END: line

    // ANCHOR: callback
    /// A callback of 64 frames.
    void callback(const example::slapback_t& path, const std::array<float, 64 * 2>& in,
                  std::array<float, 64 * 2>& out) noexcept {
        path.process(s_memory, in, out);
    }
    // ANCHOR_END: callback

    /// Whether `a` and `b` are the same bits.
    bool same(float a, float b) noexcept {
        return std::memcmp(&a, &b, sizeof(float)) == 0;
    }

    /// An impulse's frame that no run of `left` reaches: a run of silence.
    constexpr std::size_t k_silence = static_cast<std::size_t>(-1);

    /// What the host says its rate is, read where the compiler cannot see it.
    volatile double s_host_rate = 44100.0;

    /// Runs `calls` callbacks of silence but for an impulse of 1 in both channels at `impulse`, a
    /// frame counted from the first, and gives the left channel of the output from `from` on.
    template <std::size_t N>
    std::array<float, N> left(const example::slapback_t& path, std::size_t calls, std::size_t impulse,
                              std::size_t from) noexcept {
        std::array<float, N>      got{};
        std::array<float, 64 * 2> in{};
        std::array<float, 64 * 2> out{};
        for (std::size_t call = 0; call < calls; ++call) {
            in.fill(0.0f);
            if (impulse / 64 == call) {
                in[2 * (impulse % 64)]     = 1.0f;
                in[2 * (impulse % 64) + 1] = 1.0f;
            }
            callback(path, in, out);
            for (std::size_t f = 0; f < 64; ++f) {
                const std::size_t frame = call * 64 + f;
                if (frame >= from && frame - from < N) {
                    got[frame - from] = out[2 * f];
                }
            }
        }
        return got;
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    bool         ok   = true;
    const double rate = s_host_rate;

    // ANCHOR: reset
    // The host's rate is known: make the chain, ask it how long its line is, and reset it over
    // that much of the caller's storage.
    auto made = example::slapback(rate, 90.0, 0.5f);
    if (!made) {
        std::printf("CATENAE_EXAMPLE_DONE ok=0\n");
        return 1;
    }
    example::slapback_t& path  = *made;
    const std::size_t    sized = path.backing_sizes()[0];
    if (sized > s_line.size()) {
        std::printf("CATENAE_EXAMPLE_DONE ok=0\n");
        return 1;
    }
    path.reset(s_memory.state, catenae::backing<example::slap_line_t>(catenae::span<float>(s_line.data(), sized)));
    // ANCHOR_END: reset
    std::printf("at %.0f Hz the line is %zu values, %zu frames of stereo\n", rate, sized, sized / 2);
    ok = ok && sized == 2 * (88200 + 3);

    // 90 ms at 44.1 kHz is 3969 frames exactly, where Hermite's cubic reads the frame itself.
    std::printf("the chain's latency: %.1f frames, the later arm's\n", static_cast<double>(path.latency().nominal));
    const auto first = left<1>(path, 64, 0, 3969);
    std::printf("an impulse at frame 0 returns at 3969 at %.4f\n", static_cast<double>(first[0]));
    ok = ok && same(first[0], 0.5f);

    // ANCHOR: retime
    // The host's new time, between calls: 125 ms, 5512.5 frames. The line crossfades from the old
    // read to the new over 10 ms; the backing stays bound, its length the design's.
    const auto retimed = example::slap_design(rate, 125.0);
    if (retimed) {
        path.stage<1>().arm<1>().set_design(*retimed);
    }
    // ANCHOR_END: retime
    ok = ok && retimed.has_value();

    // Half a second of silence, 345 callbacks, the fade long done; then an impulse at its first
    // frame comes back 5512.5 frames late, between two, which Hermite's cubic shares as 9/16 each
    // and -1/16 on either side.
    (void)left<1>(path, 345, k_silence, 0);
    const auto second = left<4>(path, 128, 0, 5511);
    std::printf("an impulse returns 125 ms later as %.5f %.5f %.5f %.5f\n", static_cast<double>(second[0]),
                static_cast<double>(second[1]), static_cast<double>(second[2]), static_cast<double>(second[3]));
    ok = ok && std::fabs(second[0] + 0.03125f) < 1e-6f && std::fabs(second[1] - 0.28125f) < 1e-6f
         && std::fabs(second[2] - 0.28125f) < 1e-6f && std::fabs(second[3] + 0.03125f) < 1e-6f;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
