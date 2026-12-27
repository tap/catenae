// Copyright 2026 Timothy Place

/// @file sketch_main.cpp
/// @brief The sketch's counted rows, one scenario a binary, chosen at compile time as the ratchet's are.
///
/// Throwaway (docs/sketches/multiband). 1000 calls of SK_FRAMES frames of SK_CH channels of the
/// ratchet's noise (bench/icount/svf_main.cpp's: the same generator, seed and fold), and a checksum of
/// the first and the last value of every call's output. SK_WHAT names what runs; rows.h names
/// them and CMakeLists.txt lists the rows. Every design is a constant expression, so nothing is designed in the count,
/// held by a stage the compiler cannot see through: the stage, its state and each call's buffers pass through an empty
/// `asm`, so no word is folded into the code and no sample left unwritten. SK_FORM 3 alone holds the
/// static form's stage as a constant the compiler does see.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "rows.h"
#include "shapes.h"

// Whether the row runs a stage's run() alone, with no chain.
#define SK_BARE (SK_WHAT == SK_CROSSOVER || SK_WHAT == SK_BANK_BARE)

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr int           k_calls     = 1000;

    [[maybe_unused]] constexpr shapes::redesign k_form =
        SK_FORM == 0 || SK_FORM == 3 ? shapes::redesign::steps : shapes::redesign::ramps;

    /// What runs: a chain, or the bare crossover or bank.
    constexpr auto path() noexcept {
#if SK_WHAT == SK_HARNESS
        return catenae::chain(shapes::half); // never run
#elif SK_WHAT == SK_CROSSOVER
        return shapes::split<SK_CH, SK_BANDS, SK_ORDER, k_form>{
            shapes::split_design<SK_CH, SK_BANDS, SK_ORDER, k_form>()};
#elif SK_WHAT == SK_CROSSOVER_CHAIN
        return catenae::chain(shapes::split<SK_CH, SK_BANDS, SK_ORDER, k_form>{
            shapes::split_design<SK_CH, SK_BANDS, SK_ORDER, k_form>()});
#elif SK_WHAT == SK_SPLIT_SUM
        return shapes::split_sum<SK_CH, SK_BANDS, SK_ORDER, k_form>();
#elif SK_WHAT == SK_MULTIBAND_GAINS
        return shapes::multiband<SK_CH, SK_BANDS, SK_ORDER, k_form>(shapes::half);
#elif SK_WHAT == SK_MULTIBAND_COMPRESSORS
        return shapes::multiband<SK_CH, SK_BANDS, SK_ORDER, k_form>(catedyn::compressor<float, 2>{example::bus_design});
#elif SK_WHAT == SK_COMPRESSOR
        return catenae::chain(catedyn::compressor<float, 2>{example::bus_design});
#elif SK_WHAT == SK_TODAY
        return shapes::today(shapes::half);
#elif SK_WHAT == SK_EACH_BAND
        return catenae::chain(shapes::flat(shapes::half, std::make_index_sequence<SK_BANDS>{}));
#elif SK_WHAT == SK_NESTED
        return catenae::chain(shapes::nested<SK_BANDS>(shapes::half));
#elif SK_WHAT == SK_TODAY_TWO
        return shapes::today_two(shapes::half);
#elif SK_WHAT == SK_BALANCED
        return catenae::chain(shapes::balanced<SK_BANDS>(shapes::half));
#elif SK_WHAT == SK_SVF4
        return shapes::svf_4();
#elif SK_WHAT == SK_BANK
        return catenae::chain(shapes::bank<SK_CH, SK_BANDS, SK_SECTIONS, k_form>{
            shapes::bank_design_of<SK_CH, SK_BANDS, SK_SECTIONS, k_form>()});
#elif SK_WHAT == SK_BANK_BARE
        return shapes::bank<SK_CH, SK_BANDS, SK_SECTIONS, k_form>{
            shapes::bank_design_of<SK_CH, SK_BANDS, SK_SECTIONS, k_form>()};
#elif SK_WHAT == SK_METER
        return catenae::chain(shapes::metered<SK_CH, SK_BANDS, SK_SECTIONS>());
#else
#error "SK_WHAT: one of the names above"
#endif
    }

    using path_t = decltype(path());

#if SK_FORM == 2
    /// The two designs a ramping row sets in turn.
    constexpr auto design(int which) noexcept {
#if SK_WHAT == SK_BANK || SK_WHAT == SK_BANK_BARE
        return shapes::bank_design_of<SK_CH, SK_BANDS, SK_SECTIONS, k_form>(which);
#else
        return shapes::split_design<SK_CH, SK_BANDS, SK_ORDER, k_form>(which);
#endif
    }
#endif

    constexpr std::size_t k_in = SK_WHAT == SK_HARNESS ? std::size_t{SK_CH} : path_t::input_port::values_per_frame;
    [[maybe_unused]] constexpr std::size_t k_out =
        SK_WHAT == SK_HARNESS ? std::size_t{SK_CH} : path_t::output_port::values_per_frame;

#if SK_FORM == 3
    constexpr path_t s_path = path();
#else
    path_t s_path = path();
#endif
    std::array<float, SK_FRAMES * k_in> s_in{};
#if SK_WHAT != SK_HARNESS
    std::array<float, SK_FRAMES * k_out> s_out{};
#endif
    CATENAE_CONSTINIT catenae::state_of<path_t> s_state{};
#if !SK_BARE && SK_WHAT != SK_HARNESS
    catenae::workspace_of<path_t> s_workspace{};
#endif

    /// Nothing, but the compiler takes what `at` points to as read and written here.
    template <typename T>
    void opaque(T& at) noexcept {
        __asm__ volatile("" : : "r"(&at) : "memory");
    }

    /// The next call's input. Out of line, so every row of a length runs the same code for it and what the
    /// harness's row counts is what each holds.
    CATENAE_PROBE_NOINLINE void fill(std::uint32_t& seed) noexcept {
        std::uint32_t at = seed;
        for (float& v : s_in) {
            at = at * 1664525u + 1013904223u;
            v  = static_cast<float>(at / 256u) / 16777216.0f - 0.5f;
        }
        seed = at;
    }

    void fold(std::uint64_t& hash, float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(float));
        hash ^= bits;
        hash *= k_fnv_prime;
    }

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
    std::uint32_t seed = 1;
#if SK_FORM == 2
    static constexpr auto k_first  = design(0);
    static constexpr auto k_second = design(1);
#endif
#if SK_FORM != 3
    opaque(s_path);
#endif
    opaque(s_state);
    for (int call = 0; call < k_calls; ++call) {
        fill(seed);
        opaque(s_in);
#if SK_WHAT == SK_HARNESS
        fold(hash, s_in.front());
        fold(hash, s_in.back());
#else
#if SK_FORM == 2 && SK_BARE
        s_path.set_design(call % 2 == 0 ? k_second : k_first);
#elif SK_FORM == 2
        catenae::apply_design<0>(s_path, call % 2 == 0 ? k_second : k_first);
#endif
#if SK_FORM == 2
        opaque(s_path); // the new design hidden as the first is
#endif
#if SK_BARE
        catenae::no_workspace none{};
        static_cast<void>(s_path.run(s_state, none, catenae::span<const float>(s_in), catenae::span<float>(s_out)));
#else
        s_path.process(s_state, s_workspace, s_in, s_out);
#endif
        opaque(s_out);
        fold(hash, s_out.front());
        fold(hash, s_out.back());
#endif
    }
#if SK_WHAT == SK_METER
    // What the meter read, folded once: its output is its input.
    for (const float v : s_path.stage<0>().result(path_t::stage_state<0>(s_state))) {
        fold(hash, v);
    }
#endif
    return hash;
}


int main() {
#if SK_BARE
    catenae::stage_traits<path_t>::reset(s_path, s_state);
#else
    s_path.reset(s_state);
#endif
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
