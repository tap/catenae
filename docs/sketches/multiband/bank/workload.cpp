// Copyright 2026 Timothy Place

/// @file workload.cpp
/// @brief The bank's counted rows: a frame of the bank, a table taken on the audio thread, and a table
/// made.
///
/// Throwaway (docs/sketches/multiband). One scenario a binary, chosen at compile time, as the
/// ratchet's are:
///
///   sketch_icount_bank_frames_31x3_f32      SKETCH_BANK_FORM=0: 1000 buffers of 64 mono frames
///                                           through filter_bank<float, 1, 31, 3>, the 31
///                                           third-octave bands at 48 kHz, 93 sections a frame
///   sketch_icount_bank_take_table_31x3_f32  SKETCH_BANK_FORM=1: 1000 times, a design taken from
///                                           one of two tables by from_table(), which checks each
///                                           of its 93 rows, and set by set_design(), then one
///                                           frame through the bank
///   sketch_icount_design_bank_BxN_f32       SKETCH_BANK_FORM=2, SKETCH_BANK_BANDS=B (31) and
///                                           SKETCH_BANK_SECTIONS=N (3): 32 tables made by
///                                           from_spec(), the third-octave bands from 20 Hz or the
///                                           octaves from 31.5 Hz, the odd ones at a Q of 8
///
/// A frame's checksum is of the first band's and the last's outputs; a made table's is of every word of
/// every section, taken after the counted region, so a row says which table it made.
///
/// Both tables of the first two are designed before the counted region, by from_spec(spec, table), and the
/// region is bracketed, so a board counts it alone as the host does and not the whole run. bank/cost.py
/// reads the counts and prints a frame's cost and a taken table's, the second row's less its
/// thousand frames.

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

#ifndef SKETCH_BANK_FORM
#define SKETCH_BANK_FORM 0
#endif
#ifndef SKETCH_BANK_BANDS
#define SKETCH_BANK_BANDS 31
#endif
#ifndef SKETCH_BANK_SECTIONS
#define SKETCH_BANK_SECTIONS 3
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using bank_t   = sketch::filter_bank<float, 1, 31, 3>;
    using design_t = bank_t::design_type;
    using table_t  = sketch::filter_bank_table<float, 31, 3>;

    table_t                        s_first{};
    table_t                        s_second{};
    [[maybe_unused]] bank_t::state s_state{}; // the row that makes tables runs none

    std::uint64_t mixed(std::uint64_t hash, float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(float));
        hash ^= bits;
        return hash * k_fnv_prime;
    }

#if SKETCH_BANK_FORM == 2
    using made_t = sketch::filter_bank_table<float, SKETCH_BANK_BANDS, SKETCH_BANK_SECTIONS>;
    std::array<sketch::filter_bank_spec<float, SKETCH_BANK_BANDS>, 2> s_specs{};
    std::array<made_t, 2>                                             s_made{};
#endif

#if SKETCH_BANK_FORM == 1
    /// What a host does with a table that has crossed to the audio thread: the design over it,
    /// checked, and set.
    CATENAE_PROBE_NOINLINE void take(bank_t& bank, const table_t& table) noexcept {
        bank.set_design(design_t::from_table(table.sections, table.numbers));
    }
#endif

} // namespace


extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    bank_t                bank{design_t::from_table(s_first.sections, s_first.numbers)};
    catenae::no_workspace workspace{};
    std::uint64_t         hash = k_fnv_basis;
    std::uint32_t         seed = 1;
#if SKETCH_BANK_FORM == 2
    for (std::size_t i = 0; i < 32; ++i) {
        const auto made = made_t::from_spec(s_specs[i % 2]);
        if (made) {
            s_made[i % 2] = *made;
        }
    }
    static_cast<void>(bank);
    static_cast<void>(workspace);
    static_cast<void>(seed);
#elif SKETCH_BANK_FORM == 1
    std::array<float, 1>  in{};
    std::array<float, 31> out{};
    for (int call = 0; call < 1000; ++call) {
        take(bank, (call & 1) != 0 ? s_first : s_second);
        seed  = seed * 1664525u + 1013904223u;
        in[0] = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
        static_cast<void>(bank.run(s_state, workspace, in, out));
        hash = mixed(mixed(hash, out[0]), out[30]);
    }
#else
    std::array<float, 64>      in{};
    std::array<float, 64 * 31> out{};
    for (int buffer = 0; buffer < 1000; ++buffer) {
        for (float& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
        }
        static_cast<void>(bank.run(s_state, workspace, in, out));
        hash = mixed(mixed(hash, out[0]), out[out.size() - 1]);
    }
#endif
    return hash;
}


int main() {
    bank_host::flush_subnormals_on_this_thread();
    const auto    list = sketch::at_rate<float>(*sketch::standard_bands<31>(20.0f, 20000.0f), 48000.0f);
    const auto    a    = table_t::from_spec({*list, sketch::band_fit::edges});
    const auto    b    = table_t::from_spec({list->with_q(8.0f), sketch::band_fit::centre});
    int           ok   = a.has_value() && b.has_value() ? 1 : 0;
    std::uint64_t hash = 0;
    if (ok != 0) {
        s_first  = *a;
        s_second = *b;
#if SKETCH_BANK_FORM == 2
        const auto made = sketch::at_rate<float>(
            *sketch::standard_bands<SKETCH_BANK_BANDS>(SKETCH_BANK_BANDS == 31 ? 20.0F : 31.5F,
                                                       SKETCH_BANK_BANDS == 31 ? 20000.0F : 16000.0F),
            48000.0F);
        s_specs = {{{*made, sketch::band_fit::edges}, {made->with_q(8.0F), sketch::band_fit::centre}}};
#endif
        catenae_call_begin();
        hash = catenae_host_counted();
        catenae_call_end();
#if SKETCH_BANK_FORM == 2
        for (const made_t& made_table : s_made) {
            for (const auto& s : made_table.sections) {
                for (const float word : {s.g, s.k, s.m1, s.a1, s.a2}) {
                    hash = mixed(hash, word);
                }
            }
        }
#endif
    }
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 " brackets=1\n", ok, high, low);
    return 0;
}
