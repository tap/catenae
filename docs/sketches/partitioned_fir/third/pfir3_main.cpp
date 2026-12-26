// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/third): the workloads the third header's stage is
// counted by, one a binary, chosen at compile time as the ratchet's are (bare-metal targets have
// no argv): ../second/pfir2_main.cpp, copied, over sketch3::partitioned_fir, so that the two
// stages' rows stand beside each other. Every workload is float. Each callback is one call of
// catenae_host_counted(), which holds tools/probe/call_marker.h's two markers around the callback's
// work and nothing else: under QEMU the plugin counts each bracket, on the host callgrind collects
// inside that function and dumps after each call of it (../count.py). The callbacks counted are
// 4,096 frames of them, whole hops, after P + 2 hops that are not counted and fill the ring (P the
// response's partitions), run through the same function's body. The noise, the designs, a design's
// set_design() and the checksum are outside the count. The checksum hashes every value the counted
// callbacks write. The responses, the noise, the paths' order and the designer (from_spec_double())
// are the second sketch's workloads', so a workload whose bits are the second sketch's prints its
// checksum.
//
//   PFIR3_HOP       frames a hop                PFIR3_TAPS   taps a path's response
//   PFIR3_CALL      frames a callback           PFIR3_CH     1 one path, 2 true stereo's four
//   PFIR3_SPREAD    the stage's Spread: 0, all of a hop's work on the call that completes it; else
//                   the frames by whose arrival a hop's older partitions are summed, to PFIR3_HOP
//   PFIR3_CHANGE    the stage's Change: 0 change::step, 1 change::fade
//   PFIR3_SET       0: no design is set. n from 1 to PFIR3_HOP / PFIR3_CALL: before callback n of
//                   a hop the other of two designs is set, so that every counted hop takes a design
//                   up: 1 is before the hop's first callback, and the hop is the counted hop
//                   itself; any later n is inside the hop before, from the last hop that fills the
//                   ring on, since a design set inside a hop waits for the next. Either way counted
//                   hop h goes from design h % 2 to the other, as the second sketch's workloads do.
//   PFIR3_BIG       1: the tables and the ring in the section .bss.pfir_big, which the first
//                   sketch's linker fragment places in memory the tree's linker scripts leave unused
//   PFIR3_VERIFY    1 (a host): two more stages, the second sketch's, step and not spread, each run
//                   one of the two designs alone over the same input, and every counted value is
//                   compared, bit for bit, with what they say it is: the design's own (no design
//                   set), the newly taken design's (step), or old + (new - old) (n + 1) / Hop (fade).
//                   Prints what differs, and counts nothing.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "partitioned_fir_sketch3.h"

#ifndef PFIR3_CALL
#define PFIR3_CALL 64
#endif
#ifndef PFIR3_CH
#define PFIR3_CH 1
#endif
#ifndef PFIR3_SPREAD
#define PFIR3_SPREAD 0
#endif
#ifndef PFIR3_CHANGE
#define PFIR3_CHANGE 0
#endif
#ifndef PFIR3_SET
#define PFIR3_SET 0
#endif
#ifndef PFIR3_BIG
#define PFIR3_BIG 0
#endif
#ifndef PFIR3_VERIFY
#define PFIR3_VERIFY 0
#endif

#if PFIR3_BIG
#define PFIR3_BIG_STORAGE __attribute__((section(".bss.pfir_big")))
#else
#define PFIR3_BIG_STORAGE
#endif

extern "C" void catenae_host_counted() noexcept;

namespace {

    constexpr std::size_t k_hop        = PFIR3_HOP;
    constexpr std::size_t k_taps       = PFIR3_TAPS;
    constexpr std::size_t k_call       = PFIR3_CALL;
    constexpr std::size_t k_ch         = PFIR3_CH;
    constexpr std::size_t k_bins       = k_hop + 1;
    constexpr std::size_t k_partitions = (k_taps + k_hop - 1) / k_hop;
    constexpr std::size_t k_counted    = 4096;                       // frames counted
    constexpr std::size_t k_fill       = (k_partitions + 2) * k_hop; // frames before them
    constexpr std::size_t k_stride     = 997; // a path's response starts this far after the last's
    constexpr long        k_per        = static_cast<long>(k_hop / k_call); // callbacks a hop
    constexpr long        k_set        = PFIR3_SET;

    static_assert(k_hop % k_call == 0, "a hop is a whole number of callbacks");
    static_assert(k_counted % k_hop == 0, "the frames counted are whole hops");
    static_assert(k_set >= 0 && k_set <= k_per, "a design is set before one of a hop's callbacks");

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;

    using bin_t = catenae::complex<float>;

    std::uint32_t g_seed = 12345u;

    float noise() noexcept {
        g_seed = g_seed * 1664525u + 1013904223u;
        return (static_cast<float>(g_seed >> 8) * (1.0f / 8388608.0f) - 1.0f) * 0.5f;
    }

    void mix_in(std::uint64_t& hash, float v) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        for (int i = 0; i < 4; ++i) {
            hash ^= (bits >> (8 * i)) & 0xFFu;
            hash *= 1099511628211ull;
        }
    }

    // The responses, the first sketch's: noise falling about 60 dB over PFIR3_TAPS taps (a factor
    // a tap, no maths library), scaled so a path's gain is near 1; path j's is the k_taps taps from
    // j * k_stride.
    CATENAE_CONSTINIT std::array<float, k_taps + 3 * k_stride> s_taps{};

    void make_taps() noexcept {
        const float   fall  = 1.0f - 6.9078f / static_cast<float>(k_taps);
        float         level = 4.0f / static_cast<float>(k_hop);
        std::uint32_t seed  = 2463534242u;
        for (float& v : s_taps) {
            seed ^= seed << 13u;
            seed ^= seed >> 17u;
            seed ^= seed << 5u;
            v = (static_cast<float>(seed >> 8) * (1.0f / 8388608.0f) - 1.0f) * level;
            level *= fall;
        }
    }

    catenae::span<const float> response(std::size_t path) noexcept {
        return catenae::span<const float>(s_taps.data() + path * k_stride, k_taps);
    }

    // The callback's buffers: what it reads, and what it may write (whole hops).
    CATENAE_CONSTINIT std::array<float, k_call * k_ch> s_in{};
    CATENAE_CONSTINIT std::array<float, k_hop * k_ch> s_out{};
    std::size_t                                       g_values = 0; // what the last callback wrote

} // namespace


namespace {

    using stage_t  = sketch3::partitioned_fir<float, k_ch, k_ch, k_hop, PFIR3_SPREAD,
                                              PFIR3_CHANGE ? sketch3::change::fade : sketch3::change::step>;
    using design_t = stage_t::design_type;

    static_assert(design_t::scratch_size == 0, "the own engine: no scratch");

    constexpr std::size_t k_tables = PFIR3_SET != 0 ? 2 : 1;

    PFIR3_BIG_STORAGE bin_t s_table[k_tables][k_ch * k_ch * k_partitions * k_bins];
    PFIR3_BIG_STORAGE stage_t::backing_value s_ring[stage_t::backing_size_for(k_partitions)];
    CATENAE_CONSTINIT std::array<catenae::complex<double>, design_t::double_workspace_size> s_design_work{};
    CATENAE_CONSTINIT stage_t::state s_state{};
    CATENAE_CONSTINIT stage_t::workspace s_ws{};
    stage_t*                             g_stage = nullptr;

    /// Table `which`'s design: every path's response, the second table's responses the first's in
    /// the other order (the first sketch's two designs).
    design_t design(std::size_t which, bin_t* table) noexcept {
        design_t::spec_type spec{};
        for (std::size_t i = 0; i < k_ch; ++i) {
            for (std::size_t o = 0; o < k_ch; ++o) {
                const std::size_t path = i * k_ch + o;
                spec                   = spec.with_response(i, o, response(which == 0 ? path : 3u - path));
            }
        }
        spec = spec.with_most_partitions(static_cast<std::uint32_t>(k_partitions));
        const catenae::span<bin_t> storage(table, k_ch * k_ch * k_partitions * k_bins);
        return design_t::from_spec_double(
                   spec, storage,
                   catenae::span<catenae::complex<double>, design_t::double_workspace_size>(s_design_work))
            .value();
    }

    std::size_t callback() noexcept {
        return g_stage->run(s_state, s_ws, catenae::span<const float>(s_in), catenae::span<float>(s_out)) * k_ch;
    }

} // namespace


// The counted region: the plugin's two markers, and callgrind's --toggle-collect and --dump-after.
extern "C" CATENAE_PROBE_NOINLINE void catenae_host_counted() noexcept {
    catenae_call_begin();
    g_values = callback();
    catenae_call_end();
}


int main() {
    std::uint64_t hash = k_fnv_basis;
    make_taps();
#if PFIR3_SET
    const design_t designs[2] = {design(0, s_table[0]), design(1, s_table[1])};
#else
    const design_t designs[1] = {design(0, s_table[0])};
#endif
    stage_t stage(designs[0]);
    stage.reset(s_state, catenae::span<stage_t::backing_value>(s_ring));
    g_stage = &stage;
#if PFIR3_VERIFY
    // Each design alone, from its reset, the second sketch's stage, step and not spread, over the
    // same input.
    using alone_t = sketch2::partitioned_fir<float, k_ch, k_ch, k_hop>;
    static alone_t::backing_value alone_ring[2][alone_t::backing_size_for(k_partitions)];
    static alone_t::state         alone_state[2];
    static alone_t::workspace     alone_ws;
    static float                  alone_out[2][k_hop * k_ch];
    const alone_t                 alone[2] = {alone_t(designs[0]), alone_t(designs[k_tables - 1])};
    alone[0].reset(alone_state[0], catenae::span<alone_t::backing_value>(alone_ring[0]));
    alone[1].reset(alone_state[1], catenae::span<alone_t::backing_value>(alone_ring[1]));
    std::size_t differ   = 0;
    std::size_t values   = 0;
    std::size_t unlike   = 0; // values in which the two designs' outputs differ: the check has teeth
    bool        settled  = true;
    std::size_t unsettled = 0; // counted callbacks after which the state still reads the design before
#endif
    const long fill    = static_cast<long>(k_fill / k_call);
    const long counted = static_cast<long>(k_counted / k_call);
    for (long call = -fill; call < counted; ++call) {
        for (float& v : s_in) {
            v = noise();
        }
#if PFIR3_SET
        // Before callback k_set of a hop, the other design: of each counted hop where that is the
        // hop's first callback, and of the hop before each counted hop where it is a later one.
        // `at` counts callbacks from the first that fills the ring, a whole number of hops.
        {
            const long at    = call + fill;
            const long hop   = at / k_per - fill / k_per; // -1: the last hop that fills the ring
            const long first = k_set == 1 ? 0 : -1;
            if (hop >= first && at % k_per == k_set - 1) {
                stage.set_design(designs[static_cast<std::size_t>(hop + (k_set == 1 ? 1 : 2)) % 2]);
            }
        }
#endif
        if (call >= 0) {
            catenae_host_counted();
            for (std::size_t n = 0; n < g_values; ++n) {
                mix_in(hash, s_out[n]);
            }
        }
        else {
            g_values = callback();
        }
#if PFIR3_VERIFY
        alone[0].run(alone_state[0], alone_ws, catenae::span<const float>(s_in), catenae::span<float>(alone_out[0]));
        alone[1].run(alone_state[1], alone_ws, catenae::span<const float>(s_in), catenae::span<float>(alone_out[1]));
        if (call >= 0) {
            settled   = stage.settled(s_state);
            unsettled += settled ? 0u : 1u;
        }
        if (call >= 0 && g_values != 0) {
            // Counted hop h goes from design h % 2 and, where a design is set, to the other.
            const std::size_t was = PFIR3_SET != 0 ? static_cast<std::size_t>(call / k_per) % 2 : 0u;
            const std::size_t now = PFIR3_SET != 0 ? 1u - was : 0u;
            for (std::size_t n = 0; n < k_hop; ++n) {
                const float w = static_cast<float>(n + 1) / static_cast<float>(k_hop);
                for (std::size_t c = 0; c < k_ch; ++c) {
                    const float before = alone_out[was][n * k_ch + c];
                    const float after  = alone_out[now][n * k_ch + c];
                    const float d      = after - before;
                    const float m      = d * w;
                    const float expect = PFIR3_CHANGE != 0 ? before + m : after;
                    values += 1;
                    differ += std::memcmp(&s_out[n * k_ch + c], &expect, sizeof(float)) != 0 ? 1u : 0u;
                    unlike += std::memcmp(&before, &after, sizeof(float)) != 0 ? 1u : 0u;
                }
            }
        }
#endif
    }
#if PFIR3_VERIFY
    std::printf("the third header: hop %zu, %zu taps, %zu by %zu, spread %d, %s, a design set before callback %d of "
                "%ld: %zu of %zu counted values differ from what the two designs' own stages say (the two designs' outputs differ "
                "in %zu); settled() false after %zu of %ld counted callbacks, and %s after the last\n",
                k_hop, k_taps, k_ch, k_ch, PFIR3_SPREAD, PFIR3_CHANGE != 0 ? "fade" : "step", PFIR3_SET, k_per,
                differ, values, unlike, unsettled, counted, settled ? "true" : "false");
    std::printf("%s: every counted value is what the two designs' own stages say\n", differ == 0 ? "PASS" : "FAIL");
#endif
    const bool ok = hash != k_fnv_basis;
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 "\n", ok ? 1 : 0, high, low);
#if PFIR3_VERIFY
    return differ == 0 ? 0 : 1;
#else
    return 0;
#endif
}
