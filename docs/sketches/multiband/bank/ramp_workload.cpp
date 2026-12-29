// Copyright 2026 Timothy Place

/// @file ramp_workload.cpp
/// @brief The ramping bank's counted rows: a call at rest beside the static form's, a frame of a
/// running ramp, a ramp started, and the ways a new design could be noticed.
///
/// Throwaway (docs/sketches/multiband). One scenario a binary, chosen at compile time, as
/// workload.cpp's are; `BxN` is SKETCH_RAMP_BANDS and SKETCH_RAMP_SECTIONS:
///
///   sketch_icount_bank_static_BxN_f32      SKETCH_RAMP_FORM=0: 1000 buffers of 64 mono frames through
///                                          the static form
///   sketch_icount_bank_resting_BxN_f32     1: the same through the ramping form at rest
///   sketch_icount_bank_running_BxN_f32     2: the same through the ramping form inside one ramp of
///                                          64,001 frames, started before the counted region
///   sketch_icount_bank_starting_BxN_f32    3: 1000 calls of one frame, a design of other words set
///                                          before each, so each starts a ramp and runs its first frame
///   sketch_icount_bank_notice_*_31x3_f32   4 and on: 1000 askings whether a design viewed is the one
///                                          held, with none changed, each way (`notice` below)
///
/// bank/cost.py reads the counts and prints what each comes to.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "host_thread.h"
#include "sketch/bands.h"
#include "sketch/filter_bank.h"

#ifndef SKETCH_RAMP_FORM
#define SKETCH_RAMP_FORM 0
#endif
#ifndef SKETCH_RAMP_BANDS
#define SKETCH_RAMP_BANDS 31
#endif
#ifndef SKETCH_RAMP_SECTIONS
#define SKETCH_RAMP_SECTIONS 3
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::size_t   k_bands     = SKETCH_RAMP_BANDS;
    constexpr std::size_t   k_sections  = SKETCH_RAMP_SECTIONS;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using table_t  = sketch::filter_bank_table<float, k_bands, k_sections>;
    using filter_t = sketch::filter_bank_design<float, k_bands, k_sections>;
    using fixed_t  = sketch::filter_bank<float, 1, k_bands, k_sections>;
    using moving_t = sketch::filter_bank<float, 1, k_bands, k_sections, sketch::redesign::ramps>;

#if SKETCH_RAMP_FORM == 0
    using bank_t = fixed_t;
#else
    using bank_t = moving_t;
#endif

    table_t                                          s_first{};
    table_t                                          s_second{};
    [[maybe_unused]] bank_t::state                   s_state{};
    [[maybe_unused]] std::array<float, 64>           s_in{};
    [[maybe_unused]] std::array<float, 64 * k_bands> s_out{};

    std::uint64_t mixed(std::uint64_t hash, float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(float));
        hash ^= bits;
        return hash * k_fnv_prime;
    }

    [[maybe_unused]] void fill(std::uint32_t& seed) noexcept {
        for (float& v : s_in) {
            seed = seed * 1664525u + 1013904223u;
            v    = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
        }
    }

    [[maybe_unused]] filter_t filter_of(const table_t& table) noexcept {
        return filter_t::from_table(table.sections, table.numbers);
    }

#if SKETCH_RAMP_FORM >= 4
    constexpr std::size_t k_all = k_bands * k_sections;

    [[maybe_unused]] std::array<std::array<float, 3>, k_all>                    s_goal{};
    [[maybe_unused]] std::array<sketch::band_section<float>, k_all>             s_copy{};
    [[maybe_unused]] std::uint64_t                                              s_stamp = 0;
    [[maybe_unused]] sketch::detail::bank_memory<float, 1, k_bands, k_sections> s_ic{};

    /// A fingerprint of a table, as a design could hold one made by whatever makes the design.
    [[maybe_unused]] std::uint64_t stamp_of(const sketch::band_section<float>* rows) noexcept {
        std::uint64_t hash = k_fnv_basis;
        for (std::size_t i = 0; i < k_all; ++i) {
            hash = mixed(mixed(mixed(hash, rows[i].g), rows[i].k), rows[i].m1);
        }
        return hash;
    }

    /// Whether the design is another than the state's, asked one way.
    CATENAE_PROBE_NOINLINE bool notice(const sketch::band_section<float>* rows, std::uint64_t stamp) noexcept {
#if SKETCH_RAMP_FORM == 4
        // The three words of every section, a section at a time: what the bank does.
        static_cast<void>(stamp);
        for (std::size_t i = 0; i < k_all; ++i) {
            if (!sketch::detail::band_same_words(s_goal[i], sketch::detail::band_moving(rows[i]))) {
                return true;
            }
        }
        return false;
#elif SKETCH_RAMP_FORM == 5
        // The three words of every section, with one answer at the end.
        static_cast<void>(stamp);
        std::uint32_t differing = 0;
        for (std::size_t i = 0; i < k_all; ++i) {
            std::array<std::uint32_t, 3> a{};
            std::array<std::uint32_t, 3> b{};
            std::memcpy(a.data(), &s_goal[i], sizeof(a));
            std::memcpy(b.data(), &rows[i], sizeof(b));
            differing |= (a[0] ^ b[0]) | (a[1] ^ b[1]) | (a[2] ^ b[2]);
        }
        return differing != 0;
#elif SKETCH_RAMP_FORM == 6
        // Every byte of a copy of the table, by the C library: five words a section held.
        static_cast<void>(stamp);
        return std::memcmp(s_copy.data(), rows, sizeof(s_copy)) != 0;
#elif SKETCH_RAMP_FORM == 7
        // One word that the design's maker hashed: it says nothing of a table written again.
        static_cast<void>(rows);
        return stamp != s_stamp;
#else
        // The resting loop itself, 64 frames, its bands' words compared as it loads them (9) and not (8).
        static_cast<void>(stamp);
        bool is_new = false;
        for (std::size_t b = 0; b < k_bands; ++b) {
            std::array<sketch::band_section<float>, k_sections> words{};
            for (std::size_t s = 0; s < k_sections; ++s) {
                words[s] = rows[b * k_sections + s];
#if SKETCH_RAMP_FORM == 9
                is_new = is_new
                         || !sketch::detail::band_same_words(s_goal[b * k_sections + s],
                                                             sketch::detail::band_moving(words[s]));
#endif
            }
#if SKETCH_RAMP_FORM == 9
            if (is_new) {
                return true;
            }
#endif
            auto ic = s_ic[b][0];
            for (std::size_t f = 0; f < 64; ++f) {
                s_out[f * k_bands + b] = sketch::detail::band_frame(words, ic, s_in[f]);
            }
            s_ic[b][0] = ic;
        }
        return is_new;
#endif
    }
#endif

} // namespace


extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
#if SKETCH_RAMP_FORM >= 4
    for (int call = 0; call < 1000; ++call) {
        // The tables may have been written since the last asking, for all the compiler knows.
        __asm__ volatile("" : : : "memory");
        hash = mixed(hash, notice(s_first.sections.data(), s_stamp) ? 1.0F : 0.0F);
    }
#else
    std::uint32_t         seed = 1;
    catenae::no_workspace ws{};
#if SKETCH_RAMP_FORM == 0
    bank_t bank{filter_of(s_first)};
#elif SKETCH_RAMP_FORM == 1
    bank_t bank(filter_of(s_first), 480);
    bank.reset(s_state);
#elif SKETCH_RAMP_FORM == 2
    // Before the counted buffers the ramp was started from the other table (main).
    bank_t bank(filter_of(s_second), 64001);
#else
    bank_t                                   bank(filter_of(s_first), 480);
    const std::array<bank_t::design_type, 2> designs = {{{filter_of(s_second), 480}, {filter_of(s_first), 480}}};
    bank.reset(s_state);
#endif
#if SKETCH_RAMP_FORM == 3
    for (std::size_t call = 0; call < 1000; ++call) {
        bank.set_design(designs[call % 2]);
        seed    = seed * 1664525u + 1013904223u;
        s_in[0] = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
        static_cast<void>(bank.run(s_state, ws, catenae::span<const float>(s_in.data(), 1),
                                   catenae::span<float>(s_out.data(), k_bands)));
        hash = mixed(mixed(hash, s_out[0]), s_out[k_bands - 1]);
    }
#else
    for (int buffer = 0; buffer < 1000; ++buffer) {
        fill(seed);
        static_cast<void>(bank.run(s_state, ws, s_in, s_out));
        hash = mixed(mixed(hash, s_out[0]), s_out[s_out.size() - 1]);
    }
#endif
#endif
    return hash;
}


int main() {
    bank_host::flush_subnormals_on_this_thread();
    const auto list = sketch::at_rate<float>(
        *sketch::standard_bands<k_bands>(k_bands == 31 ? 20.0F : 31.5F, k_bands == 31 ? 20000.0F : 16000.0F), 48000.0F);
    const auto    a    = table_t::from_spec({*list, sketch::band_fit::edges});
    const auto    b    = table_t::from_spec({list->with_q(8.0F), sketch::band_fit::centre});
    const int     ok   = a.has_value() && b.has_value() ? 1 : 0;
    std::uint64_t hash = 0;
    if (ok != 0) {
        s_first  = *a;
        s_second = *b;
#if SKETCH_RAMP_FORM == 2
        // At rest on the first table, and one frame into the ramp to the second.
        bank_t                bank(filter_of(s_first), 64001);
        catenae::no_workspace ws{};
        bank.reset(s_state);
        bank.set_design({filter_of(s_second), 64001});
        static_cast<void>(bank.run(s_state, ws, catenae::span<const float>(s_in.data(), 1),
                                   catenae::span<float>(s_out.data(), k_bands)));
#elif SKETCH_RAMP_FORM >= 4
        for (std::size_t i = 0; i < k_all; ++i) {
            s_goal[i] = sketch::detail::band_moving(s_first.sections[i]);
        }
        s_copy             = s_first.sections;
        s_stamp            = stamp_of(s_first.sections.data());
        std::uint32_t seed = 1;
        fill(seed);
#endif
        catenae_call_begin();
        hash = catenae_host_counted();
        catenae_call_end();
    }
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 " brackets=1\n", ok, high, low);
    return 0;
}
