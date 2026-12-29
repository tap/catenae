// Copyright 2026 Timothy Place

/// @file tables_main.cpp
/// @brief Writes bank_tables.h: the banks' tables as the sketch's designer makes them on the host.
///
/// Throwaway (docs/sketches/multiband). A counted row under QEMU is the whole run, start-up included,
/// so a design made there would be in the count. Each table is written in hexadecimal, every bit.

#include <cstdio>

#include "sketch/band_meter.h"
#include "sketch/bands.h"
#include "sketch/filter_bank.h"

namespace {

    template <std::size_t Bands, std::size_t Sections>
    bool write(const char* name, const char* what, const sketch::normalized_bands<float, Bands>& list,
               sketch::band_fit fit) {
        using table  = sketch::filter_bank_table<float, Bands, Sections>;
        const auto t = table::from_spec({list, fit});
        if (!t) {
            return false;
        }
        std::printf(
            "    /// %s, at 48 kHz.\n    inline constexpr sketch::filter_bank_table<float, %zu, %zu> %s{\n        {{\n",
            what, Bands, Sections, name);
        for (const auto& s : t->sections) {
            std::printf("            {%af, %af, %af, %af, %af},\n", static_cast<double>(s.g), static_cast<double>(s.k),
                        static_cast<double>(s.m1), static_cast<double>(s.a1), static_cast<double>(s.a2));
        }
        std::printf("        }},\n        {%af, %af, %lu, %lu, %af}};\n\n",
                    static_cast<double>(t->numbers.nominal_latency), static_cast<double>(t->numbers.latency_deviation),
                    static_cast<unsigned long>(t->numbers.tail_frames),
                    static_cast<unsigned long>(t->numbers.practical_tail_frames),
                    static_cast<double>(t->numbers.flush_residue));
        return true;
    }

} // namespace

int main() {
    using sketch::band_fit;
    const auto octaves    = *sketch::at_rate<float>(*sketch::standard_bands<10>(31.5f, 16000.0f), 48000.0f);
    const auto thirds     = *sketch::at_rate<float>(*sketch::standard_bands<31>(20.0f, 20000.0f), 48000.0f);
    const auto q20        = *sketch::at_rate<float>(sketch::spaced_bands<24>(50.0f, 12000.0f)->with_q(20.0f), 48000.0f);
    const auto octaves_q8 = octaves.with_q(8.0f);
    const auto thirds_q8  = thirds.with_q(8.0f);
    const auto f = sketch::band_meter_design<float, 31>::coefficient_of(sketch::time_weighting_fast<float>(48000));
    std::printf("// Copyright 2026 Timothy Place\n\n"
                "/// @file bank_tables.h\n"
                "/// @brief The counted banks' tables, written by tables_main.cpp (tables.sh); not edited by hand.\n"
                "///\n/// Throwaway (docs/sketches/multiband).\n\n"
                "#ifndef SKETCH_BENCH_BANK_TABLES_H\n#define SKETCH_BENCH_BANK_TABLES_H\n\n"
                "#include \"sketch/filter_bank.h\"\n\nnamespace shapes {\n\n");
    bool ok = f.has_value();
    ok &= write<10, 1>("octaves_10x1", "Ten octave bands, 31.5 Hz to 16 kHz, by their edges", octaves, band_fit::edges);
    ok &=
        write<31, 1>("thirds_31x1", "31 third-octave bands, 20 Hz to 20 kHz, by their edges", thirds, band_fit::edges);
    ok &= write<31, 3>("thirds_31x3", "The same at three sections a band", thirds, band_fit::edges);
    ok &= write<24, 1>("q20_24x1", "24 bands of Q 20, 50 Hz to 12 kHz, by their centres", q20, band_fit::centre);
    // What the ramping rows move to.
    ok &= write<10, 1>("octaves_10x1_q8", "The ten octave bands' centres at a Q of 8", octaves_q8, band_fit::centre);
    ok &= write<31, 1>("thirds_31x1_q8", "The 31 third-octave bands' centres at a Q of 8", thirds_q8, band_fit::centre);
    ok &= write<31, 3>("thirds_31x3_q8", "The same at three sections a band", thirds_q8, band_fit::centre);
    if (ok) {
        std::printf("    /// The meter's coefficient for F, 125 ms at 48 kHz.\n"
                    "    inline constexpr float meter_fast = %af;\n",
                    static_cast<double>(*f));
    }
    std::printf("\n} // namespace shapes\n\n#endif // SKETCH_BENCH_BANK_TABLES_H\n");
    return ok ? 0 : 1;
}
