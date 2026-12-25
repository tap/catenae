// Copyright 2026 Timothy Place

/// @file shapes.cpp
/// @brief Every type a counted row is asked of, built from constants, run once in chunks of 64 and its
/// output's checksum printed: the shape to copy into a workload.
///
/// Throwaway (docs/sketches/multiband). The rows: `each_band` of gains against nested `parallel`s at 4 and
/// 8 stereo bands; a multiband of gains at 2, 3, 4 and 8 bands, LR4, either form; and catedyn's
/// compressor in the bands at 3 and 4, where catedyn is there. It returns 1 where the flat holder and
/// the nested one differ, or where the two forms do at rest.

#include <cstdint>
#include <cstdio>
#include <cstring>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif

#include "multiband_support.h"
#if defined(SKETCH_HAS_CATEDYN)
#include "catedyn/compressor.h"
#include "dynamics_tables.h"
#endif

namespace {

    using holder_test::level;
    using sketch::crossover;
    using sketch::each_band;
    using sketch::redesign;

    constexpr std::size_t k_chunk  = 64;
    constexpr std::size_t k_chunks = 32;

    /// A constant multiband crossover of `Bands` at LR4: 120 Hz and every octave up, `g` = tan(pi f)
    /// by the seam's fit, the reported numbers any that are finite.
    template <typename Split>
    constexpr Split split() {
        typename sketch::crossover_design<float, Split::bands, 4>::gs_type g{};
        float                                                              f = 120.0f / 48000.0f;
        for (float& at : g) {
            at = sketch::g_fit(f);
            f *= 2.0f;
        }
        using design_type = typename Split::design_type;
        constexpr catenae::svf_numbers numbers{8.0f, 8.0f, 1600, 210, 1.0e-33f};
        if constexpr (holder_test::form_of<Split>::value == redesign::ramps) {
            return Split{design_type::from_table(g, numbers, 480)};
        }
        else {
            return Split{design_type::from_table(g, numbers)};
        }
    }

    template <typename Stage, std::size_t... I>
    constexpr auto flat(const Stage& stage, std::index_sequence<I...>) {
        return each_band{(static_cast<void>(I), stage)...};
    }

    template <typename Stage, std::size_t... I>
    constexpr auto deep(const Stage& stage, std::index_sequence<I...>) {
        return holder_test::nested((static_cast<void>(I), stage)...);
    }

    /// What a workload does: static memory, a reset, a buffer of 64 frames at a time.
    template <typename C>
    std::uint32_t run_once(const char* what, const C& c) {
        constexpr std::size_t                      in_ch  = C::input_port::values_per_frame;
        constexpr std::size_t                      out_ch = C::output_port::values_per_frame;
        static catenae::memory_of<C>               memory;
        static std::array<float, k_chunk * in_ch>  in;
        static std::array<float, k_chunk * out_ch> out;
        std::uint32_t                              sum = 2166136261u;
        std::uint32_t                              x   = 0x9E3779B9u;
        c.reset(memory.state);
        for (std::size_t n = 0; n < k_chunks; ++n) {
            for (float& v : in) {
                x ^= x << 13;
                x ^= x >> 17;
                x ^= x << 5;
                v = static_cast<float>(static_cast<std::int32_t>(x)) * 0x1p-32f;
            }
            c.process(memory, in, out); // a fixed extent: its count is its type's
            for (const float v : out) {
                std::uint32_t bits = 0;
                std::memcpy(&bits, &v, sizeof bits);
                sum = (sum ^ bits) * 16777619u;
            }
        }
        std::printf("  %-44s %08lx\n", what, static_cast<unsigned long>(sum));
        return sum;
    }

    template <std::size_t Bands>
    bool holder_row(const char* a, const char* b) {
        constexpr std::make_index_sequence<Bands> all{};
        static constexpr auto                     x = catenae::chain(flat(level<float, 2>(0.5), all));
        static constexpr auto                     y = catenae::chain(deep(level<float, 2>(0.5), all));
        return run_once(a, x) == run_once(b, y);
    }

    template <std::size_t Bands, typename Stage>
    bool multiband_row(const char* a, const char* b, const Stage& stage) {
        const auto x = holder_test::alike(split<crossover<float, 2, Bands, 4, redesign::steps>>(), stage);
        const auto y = holder_test::alike(split<crossover<float, 2, Bands, 4, redesign::ramps>>(), stage);
        return run_once(a, x) == run_once(b, y);
    }

} // namespace

int main() {
#if defined(__SSE__)
    // The build states that its threads flush subnormals to zero, and at the audit level a chain checks it.
    _mm_setcsr(_mm_getcsr() | 0x8040U);
#endif
    bool ok = true;
    std::printf("each shape's output, 2,048 frames of a noise of half full scale, FNV-1a\n");
    ok &= holder_row<4>("each_band of 4 stereo gains", "nested parallel of 4 stereo gains");
    ok &= holder_row<8>("each_band of 8 stereo gains", "nested parallel of 8 stereo gains");
    constexpr auto g = level<float, 2>(0.5);
    ok &= multiband_row<2>("multiband of 2 gains, steps", "multiband of 2 gains, ramps at rest", g);
    ok &= multiband_row<3>("multiband of 3 gains, steps", "multiband of 3 gains, ramps at rest", g);
    ok &= multiband_row<4>("multiband of 4 gains, steps", "multiband of 4 gains, ramps at rest", g);
    ok &= multiband_row<8>("multiband of 8 gains, steps", "multiband of 8 gains, ramps at rest", g);
#if defined(SKETCH_HAS_CATEDYN)
    constexpr catedyn::compressor<float, 2> comp{example::bus_design};
    ok &= multiband_row<3>("multiband compressor of 3, steps", "multiband compressor of 3, ramps at rest", comp);
    ok &= multiband_row<4>("multiband compressor of 4, steps", "multiband compressor of 4, ramps at rest", comp);
#endif
    std::printf(ok ? "each pair is the same bits\n" : "a pair DIFFERS\n");
    return ok ? 0 : 1;
}
