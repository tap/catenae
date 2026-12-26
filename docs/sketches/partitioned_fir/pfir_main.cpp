/// @file pfir_main.cpp
/// The workloads a design of the partitioned convolution counts, one a binary, chosen at compile
/// time as the ratchet's are (bare-metal targets have no argv). Throwaway. Every workload is float.
/// Each callback is one call of catenae_host_counted(), which holds tools/probe/call_marker.h's two
/// markers around the callback's work and nothing else: under QEMU the plugin counts each bracket,
/// on the host callgrind collects inside that function and dumps after each call of it (count.py).
/// The callbacks counted are 4,096 frames of them, whole hops, after P + 2 hops that are not
/// counted and fill the ring (P the response's partitions), run through the same function's body.
/// The noise and the checksum are outside the count. The checksum hashes every value the counted
/// callbacks write.
///
///   PFIR_HOP     frames a hop                PFIR_TAPS    taps a path's response
///   PFIR_CALL    frames a callback           PFIR_CH      1 mono, 2 stereo
///   PFIR_SPREAD  0, all of a hop's work on the call that completes it; else sketch::variant's
///                Spread, the frames by whose arrival a hop's older partitions are summed
///   PFIR_ORDER   0 sum_order::older_first, 1 by_input     PFIR_RING  0 ring_form::bins, 1 scalars
///   PFIR_BIG     1: the tables and the rings in the section .bss.pfir_big, which the sketch's
///                linker fragment places in memory the tree's linker scripts leave unused
///   PFIR_KIND    0  bare       sketch::partitioned_fir<float, CH, CH, HOP>, every path a response
///                               of PFIR_TAPS taps (one path, or true stereo's four), called bare
///                1  four       true stereo composed: the callback's two channels copied apart,
///                               four mono stages (L to L, L to R, R to L, R to R), each with its
///                               own ring, their outputs added two and two; called bare
///                2  fft_fir    catenae::fft_fir_any<float, CH, TAPS, HOP>, the library's, one
///                               response on every channel
///                3  diagonal   the sketch CH by CH with that response on each channel's own path
///                               and no other path: fft_fir's arithmetic
///                4  steady     chain(steady{the stage of 0}): frame-synchronous, Hop - 1 later
///                5  chain_four mix<float, 2, 4> | parallel of four steady{mono} | mix<float, 4, 2>:
///                               true stereo as a caller composes it from the library's stages
///                6  xfade      the stage of 0 with a new design before every hop, and the hop
///                               faded: the old design's sum made again here over the stage's ring,
///                               transformed back, and a linear fade of the hop from it to the new
///                               design's output (the sketch's stage has no fade)
///                7  design     a call is one from_spec() of a mono response of PFIR_TAPS taps
///   PFIR_VERIFY  1 (host, kind 6): the old design's hop made here is compared, bit for bit, with
///                a second stage's that ran the old design alone; prints what differs, counts nothing
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/fft_fir.h"
#include "catenae/mix.h"
#include "catenae/named.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "partitioned_fir_sketch.h"

#ifndef PFIR_CALL
#define PFIR_CALL 64
#endif
#ifndef PFIR_CH
#define PFIR_CH 1
#endif
#ifndef PFIR_SPREAD
#define PFIR_SPREAD 0
#endif
#ifndef PFIR_ORDER
#define PFIR_ORDER 0
#endif
#ifndef PFIR_RING
#define PFIR_RING 0
#endif
#ifndef PFIR_BIG
#define PFIR_BIG 0
#endif
#ifndef PFIR_VERIFY
#define PFIR_VERIFY 0
#endif

#if PFIR_BIG
#define PFIR_BIG_STORAGE __attribute__((section(".bss.pfir_big")))
#else
#define PFIR_BIG_STORAGE
#endif

extern "C" void catenae_host_counted() noexcept;

namespace {

    constexpr std::size_t k_hop        = PFIR_HOP;
    constexpr std::size_t k_taps       = PFIR_TAPS;
    constexpr std::size_t k_call       = PFIR_CALL;
    constexpr std::size_t k_ch         = PFIR_CH;
    constexpr std::size_t k_bins       = k_hop + 1;
    constexpr std::size_t k_partitions = (k_taps + k_hop - 1) / k_hop;
    constexpr std::size_t k_counted    = 4096;                       // frames counted
    constexpr std::size_t k_fill       = (k_partitions + 2) * k_hop; // frames before them
    constexpr std::size_t k_stride     = 997; // a path's response starts this far after the last's

    static_assert(k_hop % k_call == 0, "a hop is a whole number of callbacks");
    static_assert(k_counted % k_hop == 0, "the frames counted are whole hops");

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;

    using variant_t =
        sketch::variant<PFIR_SPREAD, PFIR_ORDER ? sketch::sum_order::by_input : sketch::sum_order::older_first,
                        PFIR_RING ? sketch::ring_form::scalars : sketch::ring_form::bins>;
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

    // The responses: noise falling about 60 dB over PFIR_TAPS taps (a factor a tap, no maths library),
    // scaled so a path's gain is near 1; path j's is the k_taps taps from j * k_stride.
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


// --- Each kind's storage, its set-up and its callback -------------------------------------------

#if PFIR_KIND == 0 || PFIR_KIND == 3 || PFIR_KIND == 4 || PFIR_KIND == 6

namespace {

    using stage_t  = sketch::partitioned_fir<float, k_ch, k_ch, k_hop, variant_t>;
    using design_t = stage_t::design_type;

    constexpr std::size_t k_tables = PFIR_KIND == 6 ? 2 : 1;

    PFIR_BIG_STORAGE bin_t s_table[k_tables][k_ch * k_ch * k_partitions * k_bins];
    PFIR_BIG_STORAGE stage_t::backing_value s_ring[stage_t::backing_size_for(k_partitions)];
    CATENAE_CONSTINIT std::array<catenae::complex<double>, design_t::workspace_size> s_design_work{};

    /// Table `which`'s design: every path's response (kind 3: each channel's own path alone, one
    /// response), the second table's responses the first's in the other order.
    design_t design(std::size_t which) noexcept {
        design_t::spec_type spec{};
        for (std::size_t i = 0; i < k_ch; ++i) {
            for (std::size_t o = 0; o < k_ch; ++o) {
#if PFIR_KIND == 3
                if (i == o) {
                    spec = spec.with_response(i, o, response(0));
                }
#else
                const std::size_t path = i * k_ch + o;
                spec                   = spec.with_response(i, o, response(which == 0 ? path : 3u - path));
#endif
            }
        }
        spec = spec.with_most_partitions(static_cast<std::uint32_t>(k_partitions));
        return design_t::from_spec(spec, catenae::span<bin_t>(s_table[which]),
                                   catenae::span<catenae::complex<double>, design_t::workspace_size>(s_design_work))
            .value();
    }

} // namespace

#endif

#if PFIR_KIND == 0 || PFIR_KIND == 3

namespace {

    CATENAE_CONSTINIT stage_t::state s_state{};
    CATENAE_CONSTINIT stage_t::workspace s_ws{};
    stage_t*                             g_stage = nullptr;

    std::size_t callback() noexcept {
        return g_stage->run(s_state, s_ws, catenae::span<const float>(s_in), catenae::span<float>(s_out)) * k_ch;
    }

} // namespace

#elif PFIR_KIND == 1

namespace {

    static_assert(k_ch == 2, "four mono stages are true stereo");
    using mono_t   = sketch::partitioned_fir<float, 1, 1, k_hop, variant_t>;
    using design_t = mono_t::design_type;

    PFIR_BIG_STORAGE bin_t s_table[4][k_partitions * k_bins];
    PFIR_BIG_STORAGE mono_t::backing_value s_ring[4][mono_t::backing_size_for(k_partitions)];
    CATENAE_CONSTINIT std::array<catenae::complex<double>, design_t::workspace_size> s_design_work{};
    CATENAE_CONSTINIT mono_t::state s_state[4]{};
    CATENAE_CONSTINIT mono_t::workspace s_ws{};
    CATENAE_CONSTINIT std::array<float, k_call> s_apart[2]{};
    CATENAE_CONSTINIT std::array<float, k_hop> s_each[4]{};
    mono_t*                                    g_four = nullptr;

    mono_t mono(std::size_t path) noexcept {
        const auto spec = design_t::spec_type{}
                              .with_response(0, 0, response(path))
                              .with_most_partitions(static_cast<std::uint32_t>(k_partitions));
        return mono_t(
            design_t::from_spec(spec, catenae::span<bin_t>(s_table[path]),
                                catenae::span<catenae::complex<double>, design_t::workspace_size>(s_design_work))
                .value());
    }

    /// Path (i, o) is stage 2 i + o: the copy apart, the four stages, the two sums.
    std::size_t callback() noexcept {
        for (std::size_t n = 0; n < k_call; ++n) {
            s_apart[0][n] = s_in[2 * n];
            s_apart[1][n] = s_in[2 * n + 1];
        }
        std::size_t frames = 0;
        for (std::size_t path = 0; path < 4; ++path) {
            frames = g_four[path].run(s_state[path], s_ws, catenae::span<const float>(s_apart[path / 2]),
                                      catenae::span<float>(s_each[path]));
        }
        for (std::size_t n = 0; n < frames; ++n) {
            s_out[2 * n]     = s_each[0][n] + s_each[2][n];
            s_out[2 * n + 1] = s_each[1][n] + s_each[3][n];
        }
        return frames * 2;
    }

} // namespace

#elif PFIR_KIND == 2

namespace {

    using fir_t    = catenae::fir_design<float, k_taps, catenae::fir_phase::any>;
    using design_t = catenae::fft_fir_design<float, k_taps, k_hop, catenae::fir_phase::any>;
    using stage_t  = catenae::fft_fir<float, k_ch, k_taps, k_hop, catenae::fir_phase::any>;

    CATENAE_CONSTINIT fir_t::table_type s_held{};
    CATENAE_CONSTINIT design_t::table_type s_spectrum{};
    CATENAE_CONSTINIT std::array<catenae::complex<double>, design_t::workspace_size> s_design_work{};
    CATENAE_CONSTINIT stage_t::state s_state{};
    CATENAE_CONSTINIT stage_t::workspace s_ws{};
    stage_t*                             g_stage = nullptr;

    std::size_t callback() noexcept {
        return g_stage->run(s_state, s_ws, catenae::span<const float>(s_in), catenae::span<float>(s_out)) * k_ch;
    }

} // namespace

#elif PFIR_KIND == 4

namespace {

    using chain_t = decltype(catenae::chain(catenae::steady{std::declval<stage_t>()}));
    CATENAE_CONSTINIT catenae::memory_of<chain_t> s_memory{};
    chain_t*                                      g_chain = nullptr;

    std::size_t callback() noexcept {
        return g_chain->process(s_memory, catenae::span<const float>(s_in),
                                catenae::span<float>(s_out.data(), s_in.size()))
               * k_ch;
    }

} // namespace

#elif PFIR_KIND == 5

namespace {

    static_assert(k_ch == 2, "four mono stages are true stereo");
    using mono_t   = sketch::partitioned_fir<float, 1, 1, k_hop, variant_t>;
    using design_t = mono_t::design_type;

    struct left_to_left;
    struct left_to_right;
    struct right_to_left;
    struct right_to_right;
    template <typename Name>
    using arm_t   = catenae::steady<catenae::named<Name, mono_t>>;
    using left_t  = catenae::parallel<arm_t<left_to_left>, arm_t<left_to_right>, catenae::align::by_caller>;
    using right_t = catenae::parallel<arm_t<right_to_left>, arm_t<right_to_right>, catenae::align::by_caller>;
    using both_t  = catenae::parallel<left_t, right_t, catenae::align::by_caller>;

    PFIR_BIG_STORAGE bin_t s_table[4][k_partitions * k_bins];
    PFIR_BIG_STORAGE mono_t::backing_value s_ring[4][mono_t::backing_size_for(k_partitions)];
    CATENAE_CONSTINIT std::array<catenae::complex<double>, design_t::workspace_size> s_design_work{};

    mono_t mono(std::size_t path) noexcept {
        const auto spec = design_t::spec_type{}
                              .with_response(0, 0, response(path))
                              .with_most_partitions(static_cast<std::uint32_t>(k_partitions));
        return mono_t(
            design_t::from_spec(spec, catenae::span<bin_t>(s_table[path]),
                                catenae::span<catenae::complex<double>, design_t::workspace_size>(s_design_work))
                .value());
    }

    template <typename Name>
    arm_t<Name> arm(std::size_t path) noexcept {
        return arm_t<Name>(catenae::name<Name>(mono(path)));
    }

    auto composed() noexcept {
        // L, R to L, L, R, R; then the four outputs to L (paths 0 and 2) and R (paths 1 and 3).
        const catenae::mix_design<float, 2, 4> apart{{1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f}, 0};
        const catenae::mix_design<float, 4, 2> summed{{1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f}, 0};
        return catenae::chain(catenae::mix<float, 2, 4>(apart))
               | both_t(left_t(arm<left_to_left>(0), arm<left_to_right>(1)),
                        right_t(arm<right_to_left>(2), arm<right_to_right>(3)))
               | catenae::mix<float, 4, 2>(summed);
    }

    using chain_t = decltype(composed());
    CATENAE_CONSTINIT catenae::memory_of<chain_t> s_memory{};
    chain_t*                                      g_chain = nullptr;

    std::size_t callback() noexcept {
        return g_chain->process(s_memory, catenae::span<const float>(s_in),
                                catenae::span<float>(s_out.data(), s_in.size()))
               * k_ch;
    }

} // namespace

#elif PFIR_KIND == 6

namespace {

    static_assert(PFIR_SPREAD == 0 && PFIR_RING == 0,
                  "the fade here is of the stage whose work is on the completing call");
    static_assert(catenae::fft_scratch_size<float>(2 * k_hop) == 0, "the own engine: no scratch");

    CATENAE_CONSTINIT stage_t::state s_state{};
    CATENAE_CONSTINIT stage_t::workspace s_ws{};
    CATENAE_CONSTINIT std::array<float, k_hop * k_ch> s_old{};
    stage_t*                                          g_stage = nullptr;
    const design_t*                                   g_old   = nullptr; // the design the hop fades from

    /// Input i's spectrum `age` hops behind the newest in the stage's ring.
    const bin_t* spectrum(std::size_t i, std::size_t age) noexcept {
        const std::size_t newest = s_state.newest;
        const std::size_t slot   = newest >= age ? newest - age : newest + s_state.bound - age;
        return s_state.ring + (i * s_state.bound + slot) * k_bins;
    }

    /// The hop just completed as `d` gives it, into `to` interleaved: the stage's own sum, in its
    /// order (every partition p >= 1, then partition 0), over the ring the stage just wrote, and
    /// the inverse transform. What a stage with a fade would do for the design it fades from.
    void hop_of(const design_t& d, float* to) noexcept {
        constexpr auto    plan    = catenae::fft_plan<float>::of<2 * k_hop>();
        constexpr auto    half    = k_hop / 2;
        const std::size_t longest = d.longest_partitions();
        for (std::size_t o = 0; o < k_ch; ++o) {
            bin_t* const y     = s_ws.frame.data();
            bool         fresh = true;
            for (std::size_t i = 0; i < k_ch; ++i) {
                const bin_t* const h = d.data() + (i * k_ch + o) * longest * k_bins;
                for (std::size_t p = d.partitions(i, o); p-- > 1;) {
                    if (fresh) {
                        sketch::partitioned_fir_first(y, h + p * k_bins, spectrum(i, p), k_bins);
                    }
                    else {
                        sketch::partitioned_fir_add(y, h + p * k_bins, spectrum(i, p), k_bins);
                    }
                    fresh = false;
                }
            }
            for (std::size_t i = 0; i < k_ch; ++i) {
                const bin_t* const h = d.data() + (i * k_ch + o) * longest * k_bins;
                if (fresh) {
                    sketch::partitioned_fir_first(y, h, spectrum(i, 0), k_bins);
                }
                else {
                    sketch::partitioned_fir_add(y, h, spectrum(i, 0), k_bins);
                }
                fresh = false;
            }
            static_cast<void>(
                plan.inverse(catenae::span<bin_t, k_bins>(y, k_bins))); // its exponent is 1: the scale is the table's
            for (std::size_t n = 0; n < half; ++n) {
                to[2 * n * k_ch + o]       = y[half + n].re;
                to[(2 * n + 1) * k_ch + o] = y[half + n].im;
            }
        }
    }

    /// The stage's call; and, where it completes a hop, the old design's hop and the fade: frame n
    /// of the hop is the old output times 1 - (n + 1)/Hop and the new times (n + 1)/Hop.
    std::size_t callback() noexcept {
        const std::size_t frames =
            g_stage->run(s_state, s_ws, catenae::span<const float>(s_in), catenae::span<float>(s_out));
        if (frames != 0) {
            hop_of(*g_old, s_old.data());
            constexpr float step = 1.0f / static_cast<float>(k_hop);
            for (std::size_t n = 0; n < k_hop; ++n) {
                const float up = static_cast<float>(n + 1) * step;
                for (std::size_t c = 0; c < k_ch; ++c) {
                    s_out[n * k_ch + c] = s_old[n * k_ch + c] * (1.0f - up) + s_out[n * k_ch + c] * up;
                }
            }
        }
        return frames * k_ch;
    }

} // namespace

#elif PFIR_KIND == 7

namespace {

    using design_t = sketch::partitioned_fir_design<float, 1, 1, k_hop>;
    PFIR_BIG_STORAGE bin_t s_table[k_partitions * k_bins];
    CATENAE_CONSTINIT std::array<catenae::complex<double>, design_t::workspace_size> s_design_work{};
    bool                                                                             g_made = false;

    std::size_t callback() noexcept {
        const auto spec = design_t::spec_type{}
                              .with_response(0, 0, response(0))
                              .with_most_partitions(static_cast<std::uint32_t>(k_partitions));
        const auto made =
            design_t::from_spec(spec, catenae::span<bin_t>(s_table),
                                catenae::span<catenae::complex<double>, design_t::workspace_size>(s_design_work));
        g_made = made.has_value() && made->longest_partitions() == k_partitions;
        return 0;
    }

} // namespace

#else
#error "PFIR_KIND: 0 bare, 1 four, 2 fft_fir, 3 diagonal, 4 steady, 5 chain_four, 6 xfade or 7 design"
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
#if PFIR_KIND == 7
    catenae_host_counted();
    for (const bin_t& b : s_table) {
        mix_in(hash, b.re);
        mix_in(hash, b.im);
    }
    const bool ok = g_made;
#else
#if PFIR_KIND == 0 || PFIR_KIND == 3
    stage_t stage(design(0));
    stage.reset(s_state, catenae::span<stage_t::backing_value>(s_ring));
    g_stage = &stage;
#elif PFIR_KIND == 1
    mono_t four[4] = {mono(0), mono(1), mono(2), mono(3)};
    for (std::size_t path = 0; path < 4; ++path) {
        four[path].reset(s_state[path], catenae::span<mono_t::backing_value>(s_ring[path]));
    }
    g_four = four;
#elif PFIR_KIND == 2
    for (std::size_t n = 0; n < k_taps; ++n) {
        s_held[n] = response(0)[n];
    }
    const fir_t fir = fir_t::from_table(s_held, catenae::stage_latency{0.0f, 0.0f});
    stage_t     stage(design_t::from_taps(fir, s_spectrum, s_design_work).value());
    g_stage = &stage;
#elif PFIR_KIND == 4
    chain_t path = catenae::chain(catenae::steady{stage_t(design(0))});
    path.reset(s_memory.state, catenae::backing<stage_t>(s_ring));
    g_chain = &path;
#elif PFIR_KIND == 5
    chain_t path = composed();
    path.reset(s_memory.state, catenae::backing<left_to_left>(s_ring[0]), catenae::backing<left_to_right>(s_ring[1]),
               catenae::backing<right_to_left>(s_ring[2]), catenae::backing<right_to_right>(s_ring[3]));
    g_chain = &path;
#elif PFIR_KIND == 6
    const design_t designs[2] = {design(0), design(1)};
    stage_t        stage(designs[0]);
    stage.reset(s_state, catenae::span<stage_t::backing_value>(s_ring));
    g_stage = &stage;
#if PFIR_VERIFY
    static stage_t::backing_value alone_ring[2][stage_t::backing_size_for(k_partitions)];
    static stage_t::state         alone_state[2];
    static stage_t::workspace     alone_ws;
    static float                  alone_out[2][k_hop * k_ch];
    const stage_t                 alone[2] = {stage_t(designs[0]), stage_t(designs[1])};
    alone[0].reset(alone_state[0], catenae::span<stage_t::backing_value>(alone_ring[0]));
    alone[1].reset(alone_state[1], catenae::span<stage_t::backing_value>(alone_ring[1]));
    std::size_t differ = 0;
    std::size_t values = 0;
#endif
#endif
    const long fill    = static_cast<long>(k_fill / k_call);
    const long counted = static_cast<long>(k_counted / k_call);
    for (long call = -fill; call < counted; ++call) {
        for (float& v : s_in) {
            v = noise();
        }
#if PFIR_KIND == 6
        // Before each counted hop's first callback: the design it fades to, the other of the two.
        const long        at    = call + fill;
        const std::size_t hop_n = static_cast<std::size_t>(at) / (k_hop / k_call);
        if (static_cast<std::size_t>(at) % (k_hop / k_call) == 0) {
            g_old = &designs[hop_n % 2];
            stage.set_design(designs[(hop_n + 1) % 2]);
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
#if PFIR_KIND == 6 && PFIR_VERIFY
        // The stages that ran one design alone, over the same input: the hop faded from is theirs.
        alone[0].run(alone_state[0], alone_ws, catenae::span<const float>(s_in), catenae::span<float>(alone_out[0]));
        alone[1].run(alone_state[1], alone_ws, catenae::span<const float>(s_in), catenae::span<float>(alone_out[1]));
        if (g_values != 0) { // s_old is the callback's hop of the design faded from
            for (std::size_t n = 0; n < k_hop * k_ch; ++n) {
                values += 1;
                differ += std::memcmp(&s_old[n], &alone_out[hop_n % 2][n], sizeof(float)) != 0 ? 1u : 0u;
            }
        }
#endif
    }
#if PFIR_KIND == 6 && PFIR_VERIFY
    std::printf("the hop faded from, made over the stage's ring, against a stage that ran that design alone: "
                "%zu of %zu values differ\n",
                differ, values);
#endif
    const bool ok = hash != k_fnv_basis;
#endif
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 "\n", ok ? 1 : 0, high, low);
    return 0;
}
