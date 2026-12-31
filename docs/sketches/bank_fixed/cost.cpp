// Copyright 2026 Timothy Place

/// @file cost.cpp
/// @brief The filter bank and the band meter in integers, counted as bench/icount/filter_bank_main.cpp counts the
/// float ones: 1000 buffers of 64 frames of noise, one channel, the same bands.
///
/// Throwaway (docs/sketches/bank_fixed). COST_KIND: 0 the static form, 1 the moving one at rest, 2 the moving one
/// with a design before every buffer, a third of an octave down and back over the buffer's 64 frames, 3 the meter,
/// a result every 480 frames; 4 the library's float bank between two converts, 5 its float meter in a tap after one;
/// 6 and 7 the bank and the meter in bank.h's other form, `direct`; 8 the meter with its level's step rounded; 9 the
/// meter of a q15 input in q15's own kernel. COST_S is the format, or a meter's input's. 4 and 5 are chains, the rest
/// the stage called bare.

#include <array>
#include <cinttypes>
#include <cstdio>
#include <type_traits>

#include "bank.h"
#include "call_marker.h"
#include "catenae/catenae.h"
#include "design.h"

extern "C" std::uint64_t catenae_host_counted() noexcept;

namespace {

    constexpr int         k_buffers  = 1000;
    constexpr std::size_t k_frames   = 64;
    constexpr std::size_t k_bands    = COST_BANDS;
    constexpr std::size_t k_sections = COST_SECTIONS;
    using sample                     = catenae::storage_t<COST_S>;
    using rows_type                  = std::array<sketch::fixed_5, k_bands * k_sections>;

    /// What a section is to its band: its corner over the band's centre, its damping and its scale.
    struct part {
        double corner, k, m1;
    };

#if COST_BANDS == 10
    constexpr double k_lowest = 31.622776601683793; ///< the lowest centre
    constexpr double k_step   = 1.9952623149688795; ///< from a centre to the next, 10^0.3
#if COST_SECTIONS == 1
    constexpr std::array<part, 1> k_parts = {{{1.0, 0.7045917602386165, 0.7045917602386165}}};
#else
    constexpr std::array<part, 3> k_parts = {{{1.0, 0.7045917602386165, 0.7045917602386165},
                                              {0.7372925167768748, 0.3365445363360848, 0.9556475133082701},
                                              {1.3563137794637725, 0.3365445363360848, 0.5194902322065779}}};
#endif
#elif COST_BANDS == 31
    constexpr double k_lowest = 19.952623149688797; ///< the lowest centre
    constexpr double k_step   = 1.2589254117941673; ///< from a centre to the next, 10^0.1
#if COST_SECTIONS == 1
    constexpr std::array<part, 1> k_parts = {{{1.0, 0.23076751616821778, 0.23076751616821778}}};
#else
    constexpr std::array<part, 3> k_parts = {{{1.0, 0.23076751616821778, 0.23076751616821778},
                                              {0.9049062354817268, 0.11481010331043207, 0.25501815228996483},
                                              {1.1050868706498085, 0.11481010331043205, 0.20882296432725045}}};
#endif
#else
#error "COST_BANDS: 10 or 31"
#endif

    constexpr std::int32_t near(double x) noexcept {
        return static_cast<std::int32_t>(x * 67108864.0 + 0.5);
    }

    constexpr rows_type rows_at(double down) noexcept {
        rows_type words{};
        double    centre = k_lowest * down;
        for (std::size_t b = 0; b < k_bands; ++b) {
            for (std::size_t s = 0; s < k_sections; ++s) {
                const part&        p = k_parts[s];
                const std::int32_t g = near(
                    static_cast<double>(catenae::svf_fit_g(static_cast<float>(2.0 * p.corner * centre / 48000.0))));
                const std::int32_t k = near(p.k);
                const auto         a = catenae::detail::svf_derived(g, k);

                words[b * k_sections + s] = {g, k, near(p.m1), a[0], a[1]};
            }
            centre *= k_step;
        }
        return words;
    }

    constexpr rows_type k_rows = rows_at(1.0);

#if COST_KIND == 4 || COST_KIND == 5
    using table  = catenae::filter_bank_table<float, k_bands, k_sections>;
    using filter = catenae::filter_bank_design<float, k_bands, k_sections>;
    using meter  = catenae::band_meter<float, 1, k_bands, k_sections>;

    constexpr table table_of() noexcept {
        table  words{};
        double centre = k_lowest;
        for (std::size_t b = 0; b < k_bands; ++b) {
            for (std::size_t s = 0; s < k_sections; ++s) {
                const part& p = k_parts[s];
                const float g = catenae::svf_fit_g(static_cast<float>(2.0 * p.corner * centre / 48000.0));
                const auto  k = static_cast<float>(p.k);
                const float a = 1.0f / (1.0f + g * (g + k));

                words.sections[b * k_sections + s] = {g, k, static_cast<float>(p.m1), a, g * a};
            }
            centre *= k_step;
        }
        words.numbers = {1600.0f, 1600.0f, 500000, 50000, 1.0e-33f};
        return words;
    }

    constexpr table  k_table  = table_of();
    constexpr filter k_filter = filter::from_table(k_table.sections, k_table.numbers);
#if COST_KIND == 4
    constexpr auto k_path = catenae::convert<COST_S, float, 1>{}
                            | catenae::filter_bank<float, 1, k_bands, k_sections>{k_filter}
                            | catenae::convert<float, COST_S, k_bands>{};
#else
    constexpr float k_fast = (1.0f / 6000.0f) * (1.0f - 1.0f / 12000.0f);
    constexpr auto  k_path =
        catenae::convert<COST_S, float, 1>{} | catenae::tap{meter{meter::design_type::from_table(k_filter, k_fast)}};
#endif
    using stage             = std::remove_const_t<decltype(k_path)>;
    constexpr stage k_stage = k_path;
#elif COST_KIND == 6 || COST_KIND == 7
    static_assert(std::is_same<COST_S, catenae::q4_27>::value, "the other form is Q4.27's");
    using stage = sketch::direct_bank<1, k_bands, k_sections>;

    /// The words, made as the board starts and not counted: no other row makes any.
    stage made() noexcept {
        stage  out{};
        double centre = k_lowest;
        for (std::size_t b = 0; b < k_bands; ++b) {
            for (std::size_t s = 0; s < k_sections; ++s) {
                const part& p = k_parts[s];
                const float g = catenae::svf_fit_g(static_cast<float>(2.0 * p.corner * centre / 48000.0));
                out.rows[b * k_sections + s] =
                    sketch::direct_of(sketch::section<float>{g, static_cast<float>(p.k), static_cast<float>(p.m1)});
            }
            centre *= k_step;
        }
        out.a = 715768u;
        return out;
    }
    const stage k_stage = made();
#elif COST_KIND == 3
    using stage = sketch::meter<COST_S, 1, k_bands, k_sections>;
    constexpr stage k_stage{k_rows, 715768u}; // 1 - exp(-1 / 6000) in Q0.32
#elif COST_KIND == 8
    using stage = sketch::meter<COST_S, 1, k_bands, k_sections, 480, catenae::q4_27, false>;
    constexpr stage k_stage{k_rows, 715768u};
#elif COST_KIND == 9
    using stage = sketch::meter<COST_S, 1, k_bands, k_sections, 480, catenae::q15>;
    constexpr stage k_stage{k_rows, 715768u};
#else
    using stage = sketch::moving<COST_S, 1, k_bands, k_sections>;
    constexpr stage k_stage{k_rows, k_frames};
#endif
#if COST_KIND == 2
    constexpr rows_type k_third_down = rows_at(0.7943282347242815);
#endif

    stage s_stage = k_stage;
#if COST_KIND == 4 || COST_KIND == 5
    catenae::memory_of<stage> s_state;
#else
    stage::state s_state;
#endif
    std::array<sample, k_frames> s_in;
#if COST_KIND != 3 && COST_KIND != 5 && COST_KIND < 7
    std::array<sample, k_frames * k_bands> s_out;
#endif
#if COST_KIND == 5
    std::array<float, k_frames> s_through;
#endif

    /// The next buffer's input, on [-0.5, 0.5).
    CATENAE_PROBE_NOINLINE void fill(std::uint32_t& seed) noexcept {
        constexpr int k_down = 32 - catenae::format_traits<COST_S>::fraction_bits;
        std::uint32_t next   = seed;
        for (sample& v : s_in) {
            next = next * 1664525u + 1013904223u;
            v    = static_cast<sample>(static_cast<std::int32_t>(next >> k_down) - (std::int32_t{1} << (31 - k_down)));
        }
        seed = next;
    }

    // Out of line, as a chain's process() is to the ratchet's own workloads.
    CATENAE_PROBE_NOINLINE void process() noexcept {
#if COST_KIND == 0
        sketch::bank_rest<COST_S, 1, k_bands, k_sections>(s_stage.rows.data(), s_state.ic, s_in.data(), s_out.data(),
                                                          k_frames);
#elif COST_KIND == 4
        s_stage.process(s_state, s_in, s_out);
#elif COST_KIND == 5
        s_stage.process(s_state, s_in, s_through);
#elif COST_KIND == 6
        s_stage.split(s_state, s_in.data(), s_out.data(), k_frames);
#elif COST_KIND == 3 || COST_KIND >= 7
        s_stage.analyze(s_state, s_in.data(), k_frames);
#else
        s_stage.run(s_state, s_in.data(), s_out.data(), k_frames);
#endif
    }

    std::uint64_t fold(std::uint64_t hash, std::int64_t v) noexcept {
        return (hash ^ static_cast<std::uint64_t>(v)) * 1099511628211ull;
    }

} // namespace

extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    std::uint32_t seed = 1;
    for (int buffer = 0; buffer < k_buffers; ++buffer) {
        fill(seed);
#if COST_KIND == 2
        s_stage.rows = buffer % 2 == 0 ? k_third_down : k_rows;
#endif
        process();
#if COST_KIND == 5
        for (const float level : {catenae::stage<1>(s_stage).result(stage::stage_state<1>(s_state.state)).front(),
                                  catenae::stage<1>(s_stage).result(stage::stage_state<1>(s_state.state)).back()}) {
            hash = fold(hash, static_cast<std::int64_t>(level * 1073741824.0f));
        }
#elif COST_KIND == 3 || COST_KIND >= 7
        hash = fold(fold(hash, s_state.latest.front()), s_state.latest.back());
#else
        hash = fold(fold(hash, s_out.front()), s_out.back());
#endif
    }
    return hash;
}

int main() {
#if COST_KIND < 3
    s_stage.reset(s_state);
#elif COST_KIND == 4 || COST_KIND == 5
    s_stage.reset(s_state.state);
#endif
    const std::uint64_t hash = catenae_host_counted();
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n",
                static_cast<std::uint32_t>(hash >> 32u), static_cast<std::uint32_t>(hash));
    return 0;
}
