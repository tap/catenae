// Copyright 2026 Timothy Place

/// @file list_bits.cpp
/// @brief A fingerprint of the words and the numbers of both of an analyzer's lists, by rate, format,
/// order and fit: what bank/same_bits.sh prints of the designer as it stands and as a commit had it.
/// With an argument, of three sharp bands by themselves in place of the lists.
///
/// Throwaway (docs/sketches/multiband). It includes only what both trees have.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "sketch/bands.h"
#include "sketch/filter_bank.h"

namespace {

    /// FNV-1a over some bytes, carried on from `h`.
    template <typename T>
    std::uint64_t over(const T& value, std::uint64_t h) {
        unsigned char bytes[sizeof(T)];
        std::memcpy(bytes, &value, sizeof(T));
        for (const unsigned char byte : bytes) {
            h = (h ^ byte) * std::uint64_t{1099511628211u};
        }
        return h;
    }

    /// A spec's table's fingerprint, or which band it is refused at.
    template <typename Table, typename Spec>
    void answer(const Spec& spec) {
        const auto made = Table::from_spec(spec);
        if (!made.has_value()) {
            std::printf("  refused at band %d\n", static_cast<int>(Table::refused_band(spec)));
            return;
        }
        const std::uint64_t h = over(made->numbers, over(made->sections, std::uint64_t{14695981039346656037u}));
        std::printf("  %016llx\n", static_cast<unsigned long long>(h));
    }

    template <typename S, std::size_t Bands, std::size_t Sections>
    void row(S low, S high, S rate, sketch::band_fit fit) {
        using table_t   = sketch::filter_bank_table<S, Bands, Sections>;
        const auto list = sketch::standard_bands<Bands>(low, high);
        const auto at   = sketch::at_rate<S>(*list, rate);
        std::printf("%-6s %2d bands x %d at %6.0f Hz by %-7s", sizeof(S) == 4 ? "float" : "double",
                    static_cast<int>(Bands), static_cast<int>(Sections), static_cast<double>(rate),
                    fit == sketch::band_fit::edges ? "edges" : "centres");
        answer<table_t>(sketch::filter_bank_spec<S, Bands>{*at, fit});
    }

    /// Bands so sharp that their centre is past 0.49 of the rate and both their edges under the format's
    /// highest frequency, by their edges.
    template <typename S>
    void sharp() {
        using table_t         = sketch::filter_bank_table<S, 1, 1>;
        const S band_of[3][2] = {{S(0.490245), S(87.7)}, {S(0.491018), S(55.5)}, {S(0.4925), S(100)}};
        for (const auto& band : band_of) {
            std::printf("%-6s a band at %.6f of the rate, Q %5.1f, by edges", sizeof(S) == 4 ? "float" : "double",
                        static_cast<double>(band[0]), static_cast<double>(band[1]));
            answer<table_t>(sketch::filter_bank_spec<S, 1>{{{band[0]}, {band[1]}}, sketch::band_fit::edges});
        }
    }

    template <typename S, std::size_t Sections>
    void rows() {
        for (const S rate : {S(44100), S(48000), S(88200), S(96000)}) {
            for (const auto fit : {sketch::band_fit::edges, sketch::band_fit::centre}) {
                row<S, 31, Sections>(S(20), S(20000), rate, fit);
                row<S, 10, Sections>(S(31.5), S(16000), rate, fit);
            }
        }
    }

} // namespace


int main(int argc, char**) {
    if (argc > 1) {
        sharp<float>();
        sharp<double>();
        return 0;
    }
    rows<float, 1>();
    rows<float, 2>();
    rows<float, 3>();
    rows<double, 1>();
    rows<double, 2>();
    rows<double, 3>();
    return 0;
}
