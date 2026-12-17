/// @file cancellers_main.cpp
/// @brief The cancellers in the ratchet: the echo side's canceller, its suppressor and the two as a
/// chain at 48 and 16 kHz, the NLMS and coupled cores, the feedback canceller on the speech cascade
/// and the warped predictor, its shadow and its howl guard at hops of 256 and 64, and the loop
/// (guides: Echo, Feedback).
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv). Each design is
// a constant of examples/echo_tables.h or examples/feedback_tables.h:
//
//   catenae_icount_canceller_echo_48k_f32    CATENAE_CANCELLERS_KIND=0: the Kalman core, 256 by 8, the echo preset
//   catenae_icount_canceller_echo_16k_f32    1: the same at 16 kHz, 256 by 4
//   catenae_icount_canceller_nlms_48k_f32    2: the NLMS core, 256 by 8
//   catenae_icount_canceller_coupled_48k_f32 3: the coupled Kalman core over two far ends, 256 by 8
//   catenae_icount_suppressor_48k_f32        4: the residual suppressor at 48 kHz, hop 256
//   catenae_icount_suppressor_16k_f32        5: at 16 kHz
//   catenae_icount_echo_chain_48k_f32        6: the canceller and the suppressor, a chain, at 48 kHz
//   catenae_icount_echo_chain_16k_f32        7: at 16 kHz
//   catenae_icount_afc_speech_256_f32        8: the feedback core on the speech cascade, 256 by 8
//   catenae_icount_afc_speech_64_f32         9: 64 by 16
//   catenae_icount_afc_warped_256_f32        10: on the warped predictor
//   catenae_icount_afc_warped_64_f32         11
//   catenae_icount_howl_detector_256_f32     12: the guard's detector alone, in a tap, deciding every 256 frames
//   catenae_icount_howl_detector_64_f32      13: every 64
//   catenae_icount_afc_guard_256_f32         14: the speech cascade under the howl guard, its shadow of 2
//   catenae_icount_afc_guard_64_f32          15
//   catenae_icount_feedback_loop_64_f32      16: the guarded canceller at 64 in a loop, a room of three taps
//
// Each runs 8192 frames, 32 hops of 256 or 128 of 64: 0.17 s at 48 kHz, 0.51 s at 16 kHz. The
// corpus is MuTap's ratchet's (its bench/icount/icount_main.cpp at c6ce7a7): a far end of uniform
// noise at 0.1 RMS from a xorshift sequence, and a microphone of its echo along three taps, 0.25,
// -0.12 and 0.06 at half a hop, a hop and a hop and a half, over a near end at 0.001 from a second
// sequence; the second far end of the coupled core is a third sequence, its echo 0.2 and -0.1 at a
// hop and a hop and a half. The suppressor alone reads the far end, a residual of a tenth of the
// echo over the near end, and an estimate of the rest; the detector alone reads the microphone, as
// MuTap's guard scenario reads it as the residual. A canceller's shadow runs only under its guard,
// so the guard's count less the speech cascade's is the guard's, its shadow, detector and policy. The loop's singer is
// the far end's sequence; its microphone is the singer and the feeds along three taps, 0.3, -0.15 and 0.05 at 128, 200
// and 300 frames, its forward a gain of 0.5 on the residual, its delay 95 frames, a round trip of 191 less a hop and
// 32, its period 159. Every hop's first and last output are folded into a checksum.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "catenae/feedback_loop.h"
#include "catenae/mix.h"
#include "catenae/tap.h"
#include "echo_tables.h"
#include "feedback_tables.h"

#ifndef CATENAE_CANCELLERS_KIND
#define CATENAE_CANCELLERS_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr std::size_t   k_frames    = 8192;

    constexpr int k_kind = CATENAE_CANCELLERS_KIND;

    /// The hop: 64 for the feedback scenarios at 64, 256 for every other.
    constexpr std::size_t k_hop = (k_kind == 9 || k_kind == 11 || k_kind == 13 || k_kind == 15 || k_kind == 16)
                                      ? std::size_t{64}
                                      : std::size_t{256};

#if CATENAE_CANCELLERS_KIND >= 8 && CATENAE_CANCELLERS_KIND <= 11
    using catenae::kalman;
    using catenae::no_guard;

    /// The feedback core under no guard and no shadow, its hop's partitions.
    template <std::size_t Hop, typename Whitening>
    using afc = catenae::canceller<float, 1, 1, Hop, Hop == 64 ? 16 : 8, kalman, Whitening, no_guard, 0>;

    /// The feedback core under no guard from the feedback tables (in the four cascades' kinds alone,
    /// so that no other kind holds an unused template).
    template <typename C>
    constexpr C afc_of(const catenae::prewhitening_numbers<float>& whitening) noexcept {
        return C{C::design_type::from_table(example::core_numbers, whitening)};
    }
#endif

    /// The loop's forward chain: a gain of 0.5 on the residual.
    using forward_t = catenae::mix<float, 3, 1>;

    /// The loop's design: a delay of 95 frames, closed.
    using loop_t = catenae::feedback_loop<example::feedback_canceller, forward_t, 512>;

#if CATENAE_CANCELLERS_KIND == 0
    constexpr auto k_path = catenae::chain(example::echo_canceller_48k{example::canceller_48k});
#elif CATENAE_CANCELLERS_KIND == 1
    constexpr auto k_path = catenae::chain(example::echo_canceller_16k{example::canceller_16k});
#elif CATENAE_CANCELLERS_KIND == 2
    constexpr auto k_path = catenae::chain(example::echo_nlms_48k{example::nlms_48k});
#elif CATENAE_CANCELLERS_KIND == 3
    using coupled_t = catenae::canceller<float, 2, 1, 256, 8, catenae::coupled_kalman>;
    constexpr auto k_path =
        catenae::chain(coupled_t{coupled_t::design_type::from_table(example::canceller_48k_numbers)});
#elif CATENAE_CANCELLERS_KIND == 4
    constexpr auto k_path = catenae::chain(example::echo_suppressor{example::suppressor_48k});
#elif CATENAE_CANCELLERS_KIND == 5
    constexpr auto k_path = catenae::chain(example::echo_suppressor{example::suppressor_16k});
#elif CATENAE_CANCELLERS_KIND == 6
    constexpr auto k_path =
        example::echo_canceller_48k{example::canceller_48k} | example::echo_suppressor{example::suppressor_48k};
#elif CATENAE_CANCELLERS_KIND == 7
    constexpr auto k_path =
        example::echo_canceller_16k{example::canceller_16k} | example::echo_suppressor{example::suppressor_16k};
#elif CATENAE_CANCELLERS_KIND == 8 || CATENAE_CANCELLERS_KIND == 9
    constexpr auto k_path = catenae::chain(afc_of<afc<k_hop, example::speech>>(example::speech_numbers));
#elif CATENAE_CANCELLERS_KIND == 10 || CATENAE_CANCELLERS_KIND == 11
    constexpr auto k_path = catenae::chain(afc_of<afc<k_hop, example::warped>>(example::warped_numbers));
#elif CATENAE_CANCELLERS_KIND == 12
    constexpr auto k_path = catenae::chain(
        catenae::tap{catenae::howl_detector<float, 1, 32, 256>::from_table(example::detector_256_numbers)});
#elif CATENAE_CANCELLERS_KIND == 13
    constexpr auto k_path =
        catenae::chain(catenae::tap{catenae::howl_detector<float, 1>::from_table(example::detector_64_numbers)});
#elif CATENAE_CANCELLERS_KIND == 14
    constexpr auto k_path = catenae::chain(example::feedback_canceller_256{example::feedback_256_design});
#elif CATENAE_CANCELLERS_KIND == 15
    constexpr auto k_path = catenae::chain(example::feedback_canceller{example::feedback_design});
#elif CATENAE_CANCELLERS_KIND == 16
    constexpr std::uint32_t k_delay  = 95;
    constexpr std::uint32_t k_period = 64 + k_delay;
    constexpr auto          k_path =
        catenae::chain(loop_t{loop_t::design_type{k_delay, true},
                              example::feedback_canceller{example::feedback_design.with_loop_period(k_period)},
                              forward_t{catenae::mix_design<float, 3, 1>{{0.0f, 0.5f, 0.0f}, 0u}}});
#else
#error "CATENAE_CANCELLERS_KIND: 0 to 16, as the file's comment lists"
#endif

    using path_t = decltype(k_path);

    constexpr std::size_t k_in   = path_t::input_port::channels;
    constexpr std::size_t k_out  = path_t::output_port::channels;
    constexpr bool        k_two  = k_kind == 3;                // two far ends
    constexpr bool        k_sup  = k_kind == 4 || k_kind == 5; // the suppressor alone
    constexpr bool        k_loop = k_kind == 16;
    constexpr bool        k_mono = k_kind == 12 || k_kind == 13; // the detector alone: the microphone
    constexpr std::size_t k_ring = 512;                          // the history: 1.5 hops, or the room's 300 frames

    /// Where the first and last output a hop folds sit: a residual, or the one channel.
    constexpr std::size_t k_first = k_out == 1 ? 0 : (k_two ? 2 : 1);
    constexpr std::size_t k_last  = k_out == 1 ? k_hop - 1 : (k_hop - 1) * k_out + k_first;

    CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};


    /// A xorshift sequence: uniform in [-0.1, 0.1).
    struct xorshift {
        std::uint32_t s;

        float next() noexcept {
            s ^= s << 13u;
            s ^= s >> 17u;
            s ^= s << 5u;
            return (static_cast<float>(s) / 2147483648.0f - 1.0f) * 0.1f;
        }
    };


    /// One hop through `path`: a frame-synchronous chain given a fixed extent returns nothing, a
    /// segmented one the frames it wrote, which are the hop's.
    template <typename Path, typename Memory, typename In, typename Out>
    void run_hop(const Path& path, Memory& memory, const In& in, Out& out) noexcept {
        if constexpr (std::is_void<decltype(path.process(memory, in, out))>::value) {
            path.process(memory, in, out);
        }
        else {
            static_cast<void>(path.process(memory, in, out));
        }
    }


    /// `hash` with `value`'s bits folded in, FNV-1a.
    std::uint64_t fold(std::uint64_t hash, float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof bits);
        hash ^= bits;
        hash *= k_fnv_prime;
        return hash;
    }

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<float, k_hop * k_in>  in{};
    std::array<float, k_hop * k_out> out{};
    std::array<float, k_ring>        far{};    // the far end, or the loop's feeds
    std::array<float, k_ring>        second{}; // the second far end
    xorshift                         x{0x9E3779B9u};
    xorshift                         near{0x2545F491u};
    xorshift                         x2{0x6A09E667u};
    std::uint64_t                    hash = k_fnv_basis;
    constexpr std::size_t            d1 = k_hop / 2, d2 = k_hop, d3 = 3 * k_hop / 2;
    k_path.reset(s_memory.state);
    for (std::size_t at = 0; at < k_frames; at += k_hop) {
        for (std::size_t i = 0; i < k_hop; ++i) {
            const std::size_t n = at + i;
            if constexpr (k_loop) {
                // The feeds up to the last hop are written below; the room reads 128 frames back or more.
                const float room =
                    0.3f * far[(n - 128) % k_ring] - 0.15f * far[(n - 200) % k_ring] + 0.05f * far[(n - 300) % k_ring];
                in[i] = x.next() + room;
            }
            else {
                const float v   = x.next();
                far[n % k_ring] = v;
                float echo =
                    0.25f * far[(n - d1) % k_ring] - 0.12f * far[(n - d2) % k_ring] + 0.06f * far[(n - d3) % k_ring];
                if constexpr (k_two) {
                    const float w      = x2.next();
                    second[n % k_ring] = w;
                    echo += 0.2f * second[(n - d2) % k_ring] - 0.1f * second[(n - d3) % k_ring];
                    in[3 * i]     = v;
                    in[3 * i + 1] = w;
                    in[3 * i + 2] = echo + 0.001f * near.next();
                }
                else if constexpr (k_mono) {
                    in[i] = echo + 0.001f * near.next();
                }
                else if constexpr (k_sup) {
                    in[3 * i]     = v;
                    in[3 * i + 1] = 0.1f * echo + 0.001f * near.next();
                    in[3 * i + 2] = 0.9f * echo;
                }
                else {
                    in[2 * i]     = v;
                    in[2 * i + 1] = echo + 0.001f * near.next();
                }
            }
        }
        run_hop(k_path, s_memory, in, out);
        if constexpr (k_loop) {
            for (std::size_t i = 0; i < k_hop; ++i) {
                far[(at + i) % k_ring] = out[i];
            }
        }
        hash = fold(fold(hash, out[k_first]), out[k_last]);
    }
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
