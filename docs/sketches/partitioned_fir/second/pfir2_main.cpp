// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/second): the workloads the revised partitioned
// convolution is counted by, one a binary, chosen at compile time as the ratchet's are (bare-metal
// targets have no argv), in the first sketch's method (../pfir_main.cpp) so that the two stages'
// rows stand beside each other. Every workload is float. Each callback is one call of
// catenae_host_counted(), which holds tools/probe/call_marker.h's two markers around the callback's
// work and nothing else: under QEMU the plugin counts each bracket, on the host callgrind collects
// inside that function and dumps after each call of it (../count.py). The callbacks counted are
// 4,096 frames of them, whole hops, after P + 2 hops that are not counted and fill the ring (P the
// response's partitions), run through the same function's body. The noise, the designs, a design's
// set_design() and the checksum are outside the count. The checksum hashes every value the counted
// callbacks write. The responses, the noise and the paths' order are the first sketch's, and a
// design is made by the first sketch's designer unless PFIR2_DESIGNER says otherwise, so a stage
// that is not exchanged prints the first sketch's checksum where its bits are the first sketch's.
//
//   PFIR2_HOP       frames a hop                PFIR2_TAPS   taps a path's response
//   PFIR2_CALL      frames a callback           PFIR2_CH     1 one path, 2 true stereo's four
//   PFIR2_SPREAD    the stage's Spread: 0, all of a hop's work on the call that completes it; else
//                   the frames by whose arrival a hop's older partitions are summed, to PFIR2_HOP
//   PFIR2_EXCHANGE  the stage's Exchange: 0 exchange::step, 1 exchange::fade
//   PFIR2_SET       0: no design is set. n from 1 to PFIR2_HOP / PFIR2_CALL: before callback n of
//                   every counted hop the other of two designs is set, so each counted hop is
//                   exchanged; 1 is before the hop's first callback, the last before the callback
//                   that completes it. No design is set while the ring fills.
//   PFIR2_DESIGNER  0 from_spec_double(), the first sketch's designer; 1 from_spec(), the stage's
//                   own type
//   PFIR2_KIND      0  stage   sketch2::partitioned_fir<float, CH, CH, HOP, SPREAD, EXCHANGE>, every
//                              path a response of PFIR2_TAPS taps, called bare
//                   1  design  a call is one design of a mono response of PFIR2_TAPS taps, by the
//                              designer PFIR2_DESIGNER names; the checksum is the table's
//   PFIR2_BIG       1: the tables and the ring in the section .bss.pfir_big, which the first
//                   sketch's linker fragment places in memory the tree's linker scripts leave unused
//   PFIR2_VERIFY    1 (a host, kind 0): two more stages, exchange::step and not spread, each run one
//                   of the two designs alone over the same input, and every counted value is
//                   compared, bit for bit, with what they say it is: the design's own (no design
//                   set), the newly set design's (step), or old + (new - old) (n + 1) / Hop (fade).
//                   Prints what differs, and counts nothing.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "partitioned_fir_sketch2.h"

#ifndef PFIR2_CALL
#define PFIR2_CALL 64
#endif
#ifndef PFIR2_CH
#define PFIR2_CH 1
#endif
#ifndef PFIR2_SPREAD
#define PFIR2_SPREAD 0
#endif
#ifndef PFIR2_EXCHANGE
#define PFIR2_EXCHANGE 0
#endif
#ifndef PFIR2_SET
#define PFIR2_SET 0
#endif
#ifndef PFIR2_DESIGNER
#define PFIR2_DESIGNER 0
#endif
#ifndef PFIR2_KIND
#define PFIR2_KIND 0
#endif
#ifndef PFIR2_BIG
#define PFIR2_BIG 0
#endif
#ifndef PFIR2_VERIFY
#define PFIR2_VERIFY 0
#endif

#if PFIR2_BIG
#define PFIR2_BIG_STORAGE __attribute__((section(".bss.pfir_big")))
#else
#define PFIR2_BIG_STORAGE
#endif

extern "C" void catenae_host_counted() noexcept;

namespace {

    constexpr std::size_t k_hop        = PFIR2_HOP;
    constexpr std::size_t k_taps       = PFIR2_TAPS;
    constexpr std::size_t k_call       = PFIR2_CALL;
    constexpr std::size_t k_ch         = PFIR2_CH;
    constexpr std::size_t k_bins       = k_hop + 1;
    constexpr std::size_t k_partitions = (k_taps + k_hop - 1) / k_hop;
    constexpr std::size_t k_counted    = 4096;                       // frames counted
    constexpr std::size_t k_fill       = (k_partitions + 2) * k_hop; // frames before them
    constexpr std::size_t k_stride     = 997; // a path's response starts this far after the last's
    constexpr long        k_per        = static_cast<long>(k_hop / k_call); // callbacks a hop
    constexpr long        k_set        = PFIR2_SET;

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

    // The responses, the first sketch's: noise falling about 60 dB over PFIR2_TAPS taps (a factor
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


#if PFIR2_KIND == 0

namespace {

    using stage_t  = sketch2::partitioned_fir<float, k_ch, k_ch, k_hop, PFIR2_SPREAD,
                                              PFIR2_EXCHANGE ? sketch2::exchange::fade : sketch2::exchange::step>;
    using design_t = stage_t::design_type;

    static_assert(design_t::scratch_size == 0, "the own engine: no scratch");

    constexpr std::size_t k_tables = PFIR2_SET != 0 ? 2 : 1;

    PFIR2_BIG_STORAGE bin_t s_table[k_tables][k_ch * k_ch * k_partitions * k_bins];
    PFIR2_BIG_STORAGE stage_t::backing_value s_ring[stage_t::backing_size_for(k_partitions)];
#if !PFIR2_DESIGNER
    CATENAE_CONSTINIT std::array<catenae::complex<double>, design_t::double_workspace_size> s_design_work{};
#endif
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
#if PFIR2_DESIGNER
        return design_t::from_spec(
                   spec, storage,
                   catenae::span<design_t::scratch_type, design_t::scratch_size>(nullptr, std::size_t{0}))
            .value();
#else
        return design_t::from_spec_double(
                   spec, storage,
                   catenae::span<catenae::complex<double>, design_t::double_workspace_size>(s_design_work))
            .value();
#endif
    }

    std::size_t callback() noexcept {
        return g_stage->run(s_state, s_ws, catenae::span<const float>(s_in), catenae::span<float>(s_out)) * k_ch;
    }

} // namespace

#elif PFIR2_KIND == 1

namespace {

    using design_t = sketch2::partitioned_fir_design<float, 1, 1, k_hop>;

    static_assert(design_t::scratch_size == 0, "the own engine: no scratch");

    PFIR2_BIG_STORAGE bin_t s_table[k_partitions * k_bins];
#if !PFIR2_DESIGNER
    CATENAE_CONSTINIT std::array<catenae::complex<double>, design_t::double_workspace_size> s_design_work{};
#endif
    bool g_made = false;

    std::size_t callback() noexcept {
        const auto spec = design_t::spec_type{}
                              .with_response(0, 0, response(0))
                              .with_most_partitions(static_cast<std::uint32_t>(k_partitions));
#if PFIR2_DESIGNER
        const auto made = design_t::from_spec(
            spec, catenae::span<bin_t>(s_table),
            catenae::span<design_t::scratch_type, design_t::scratch_size>(nullptr, std::size_t{0}));
#else
        const auto made = design_t::from_spec_double(
            spec, catenae::span<bin_t>(s_table),
            catenae::span<catenae::complex<double>, design_t::double_workspace_size>(s_design_work));
#endif
        g_made = made.has_value() && made->longest_partitions() == k_partitions;
        return 0;
    }

} // namespace

#else
#error "PFIR2_KIND: 0 stage or 1 design"
#endif


// The counted region: the plugin's two markers, and callgrind's --toggle-collect and --dump-after.
extern "C" CATENAE_PROBE_NOINLINE void catenae_host_counted() noexcept {
    catenae_call_begin();
    g_values = callback();
    catenae_call_end();
}


int main() {
    std::uint64_t hash = k_fnv_basis;
    make_taps();
#if PFIR2_KIND == 1
    catenae_host_counted();
    for (const bin_t& b : s_table) {
        mix_in(hash, b.re);
        mix_in(hash, b.im);
    }
    const bool ok = g_made;
#else
#if PFIR2_SET
    const design_t designs[2] = {design(0, s_table[0]), design(1, s_table[1])};
#else
    const design_t designs[1] = {design(0, s_table[0])};
#endif
    stage_t stage(designs[0]);
    stage.reset(s_state, catenae::span<stage_t::backing_value>(s_ring));
    g_stage = &stage;
#if PFIR2_VERIFY
    // Each design alone, from its reset, step and not spread, over the same input.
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
#if PFIR2_SET
        // Before callback k_set of each counted hop: the other design.
        if (call >= 0 && call % k_per == k_set - 1) {
            stage.set_design(designs[static_cast<std::size_t>(call / k_per + 1) % 2]);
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
#if PFIR2_VERIFY
        alone[0].run(alone_state[0], alone_ws, catenae::span<const float>(s_in), catenae::span<float>(alone_out[0]));
        alone[1].run(alone_state[1], alone_ws, catenae::span<const float>(s_in), catenae::span<float>(alone_out[1]));
        if (call >= 0) {
            settled   = stage.settled(s_state);
            unsettled += settled ? 0u : 1u;
        }
        if (call >= 0 && g_values != 0) {
            // Counted hop h was made by design h % 2 and, where a design is set, exchanged to the other.
            const std::size_t was = PFIR2_SET != 0 ? static_cast<std::size_t>(call / k_per) % 2 : 0u;
            const std::size_t now = PFIR2_SET != 0 ? 1u - was : 0u;
            for (std::size_t n = 0; n < k_hop; ++n) {
                const float w = static_cast<float>(n + 1) / static_cast<float>(k_hop);
                for (std::size_t c = 0; c < k_ch; ++c) {
                    const float before = alone_out[was][n * k_ch + c];
                    const float after  = alone_out[now][n * k_ch + c];
                    const float d      = after - before;
                    const float m      = d * w;
                    const float expect = PFIR2_EXCHANGE != 0 ? before + m : after;
                    values += 1;
                    differ += std::memcmp(&s_out[n * k_ch + c], &expect, sizeof(float)) != 0 ? 1u : 0u;
                    unlike += std::memcmp(&before, &after, sizeof(float)) != 0 ? 1u : 0u;
                }
            }
        }
#endif
    }
#if PFIR2_VERIFY
    std::printf("hop %zu, %zu taps, %zu by %zu, spread %d, %s, a design set before callback %d of %ld: %zu of %zu "
                "counted values differ from what the two designs' own stages say (the two designs' outputs differ "
                "in %zu); settled() false after %zu of %ld counted callbacks, and %s after the last\n",
                k_hop, k_taps, k_ch, k_ch, PFIR2_SPREAD, PFIR2_EXCHANGE != 0 ? "fade" : "step", PFIR2_SET, k_per,
                differ, values, unlike, unsettled, counted, settled ? "true" : "false");
#endif
    const bool ok = hash != k_fnv_basis;
#endif
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 "\n", ok ? 1 : 0, high, low);
    return 0;
}
