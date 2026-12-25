// Copyright 2026 Timothy Place

/// @file workload.cpp
/// @brief The crossover's counted rows, one scenario a binary, chosen at compile time (../README.md).
///
/// Throwaway (docs/sketches/multiband). 1000 buffers of 64 frames through one crossover and nothing
/// else, its designs constants made by `from_table()` from the fit's `g` (sketch::g_fit), so no row
/// calls the maths library:
///
///   SKETCH_X_BANDS    how many bands (4)
///   SKETCH_X_ORDER    each split's order (4)
///   SKETCH_X_CH       channels (2)
///   SKETCH_X_DOUBLE   1 for double (0, float)
///   SKETCH_X_FORM     0 the static form; 1 the moving form at rest; 2 the moving form with a new
///                     design before every buffer and a ramp of the buffer's 64 frames, so that every
///                     frame is a ramp's; 3 the static form as a constant expression, its design in
///                     read-only memory (rest_loop.sh); 4 the static form with its design hidden
///                     from the compiler, which sees that of form 0 to be a constant (rest_board.py)
///
/// The bands are spaced evenly in the logarithm: the crossovers of forms 0, 1, 3 and 4, and of form 2's
/// first design, run from 100 Hz to 8 kHz at 48 kHz, and form 2's second design is a third of an
/// octave above. Each prints a checksum of the first and the last value of every buffer written;
/// forms 0, 1, 3 and 4 of one shape print one checksum.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "sketch/crossover.h"

#ifndef SKETCH_X_BANDS
#define SKETCH_X_BANDS 4
#endif
#ifndef SKETCH_X_ORDER
#define SKETCH_X_ORDER 4
#endif
#ifndef SKETCH_X_CH
#define SKETCH_X_CH 2
#endif
#ifndef SKETCH_X_DOUBLE
#define SKETCH_X_DOUBLE 0
#endif
#ifndef SKETCH_X_FORM
#define SKETCH_X_FORM 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

#if SKETCH_X_DOUBLE
    using sample = double;
    using word   = std::uint64_t;
#else
    using sample = float;
    using word   = std::uint32_t;
#endif

    constexpr int           k_buffers   = 1000;
    constexpr std::size_t   k_frames    = 64;
    constexpr std::size_t   k_bands     = SKETCH_X_BANDS;
    constexpr std::size_t   k_order     = SKETCH_X_ORDER;
    constexpr std::size_t   k_ch        = SKETCH_X_CH;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using filter = sketch::crossover_design<sample, k_bands, k_order>;

    /// A step of a third of an octave, 2^(1/3), and `count` crossovers evenly in the logarithm from
    /// 100 Hz to 8 kHz at 48 kHz, each `shift` thirds of an octave up, by products alone.
    constexpr double k_third = 1.2599210498948732;

    constexpr double root_of(double x, std::size_t n) noexcept {
        // The n-th root by Newton's steps: a constant expression has no maths library.
        double r = 1.0;
        for (int pass = 0; pass < 200; ++pass) {
            double power = 1.0;
            for (std::size_t i = 0; i + 1 < n; ++i) {
                power *= r;
            }
            r -= (power * r - x) / (static_cast<double>(n) * power);
        }
        return r;
    }

    constexpr filter design_at(int shift) noexcept {
        typename filter::gs_type g{};
        const double             ratio = k_bands > 2 ? root_of(80.0, k_bands - 2) : 1.0;
        double                   hertz = k_bands > 2 ? 100.0 : 1000.0;
        for (int i = 0; i < shift; ++i) {
            hertz *= k_third;
        }
        for (std::size_t s = 0; s + 1 < k_bands; ++s) {
            g[s] = sketch::g_fit(static_cast<sample>(hertz / 48000.0));
            hertz *= ratio;
        }
        // The numbers beside the words are nothing this workload reads.
        return filter::from_table(g, {8.0f, 8.0f, 1600, 210, 1.0e-33f});
    }

    constexpr filter k_first = design_at(0);
#if SKETCH_X_FORM == 2
    constexpr filter k_second = design_at(1);
#endif

#if SKETCH_X_FORM == 0 || SKETCH_X_FORM == 4
    using stage_t = sketch::crossover<sample, k_ch, k_bands, k_order, sketch::redesign::steps>;
    stage_t s_stage{k_first};
#elif SKETCH_X_FORM == 3
    using stage_t = sketch::crossover<sample, k_ch, k_bands, k_order, sketch::redesign::steps>;
    constexpr stage_t s_stage{k_first};
#else
    using stage_t = sketch::crossover<sample, k_ch, k_bands, k_order, sketch::redesign::ramps>;
    stage_t s_stage{stage_t::design_type{k_first, static_cast<std::uint32_t>(k_frames)}};
#endif

    CATENAE_CONSTINIT stage_t::state s_state{};

} // namespace


extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::array<sample, k_frames * k_ch>           in{};
    std::array<sample, k_frames * k_ch * k_bands> out{};
    catenae::no_workspace                         ws{};
    std::uint64_t                                 hash = k_fnv_basis;
    std::uint32_t                                 seed = 1;
    for (int buffer = 0; buffer < k_buffers; ++buffer) {
        for (sample& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = static_cast<sample>(static_cast<float>(seed / 256u) / 16777216.0f - 0.5f);
        }
#if SKETCH_X_FORM == 2
        s_stage.set_design({buffer % 2 == 0 ? k_second : k_first, static_cast<std::uint32_t>(k_frames)});
#endif
        static_cast<void>(s_stage.run(s_state, ws, catenae::span<const sample>(in.data(), in.size()),
                                      catenae::span<sample>(out.data(), out.size())));
        for (const std::size_t at : {std::size_t{0}, out.size() - 1}) {
            word bits = 0;
            std::memcpy(&bits, &out[at], sizeof(sample));
            hash ^= bits;
            hash *= k_fnv_prime;
        }
    }
    return hash;
}


int main() {
#if SKETCH_X_FORM == 4
    __asm__ volatile("" : "+m"(s_stage)); // written, for all the compiler knows: no word of it is folded
#endif
    catenae::stage_traits<stage_t>::reset(s_stage, s_state);
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
