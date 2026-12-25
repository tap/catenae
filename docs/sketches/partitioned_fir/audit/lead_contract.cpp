// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/audit): whether the bits of a table the own-type
// designer writes follow the contraction of the unit that calls it. The designer is a header
// template (second/partitioned_fir_sketch2.h, from_spec), so it is compiled under its caller's
// flags; the transform it calls is the compiled core's, at contraction off. checks.sh builds this
// twice with -mfma, at -ffp-contract=fast and at -ffp-contract=off, and compares what they print.

#include "lead.h"

namespace {

    template <typename T>
    std::uint64_t hash_of(const std::vector<T>& values) {
        std::uint64_t        h = 0xCBF29CE484222325ull;
        const unsigned char* p = reinterpret_cast<const unsigned char*>(values.data());
        for (std::size_t k = 0; k < values.size() * sizeof(T); ++k) {
            h = (h ^ p[k]) * 0x100000001B3ull;
        }
        return h;
    }

    template <typename S, std::size_t Hop>
    void row(const char* format, std::size_t partitions) {
        using stage_t  = sketch3::partitioned_fir<S, 1, 1, Hop>;
        using design_t = typename stage_t::design_type;
        const std::vector<S>             h = lead::taps_of<S>(partitions * Hop - Hop / 3, 41);
        const std::array<std::size_t, 1> lengths{{h.size()}};
        std::vector<typename design_t::bin_type> table(design_t::table_size_for(lengths));
        const design_t made = lead::design_in<design_t>(typename design_t::spec_type{}.with_response(0, 0, h), table);
        std::printf("%s, Hop %zu, %u partitions: taps %016llx, table of %zu bins %016llx\n", format, Hop,
                    static_cast<unsigned>(made.most_partitions()), static_cast<unsigned long long>(hash_of(h)), table.size(),
                    static_cast<unsigned long long>(hash_of(table)));
    }

} // namespace


int main() {
    row<float, 64>("float", 6);
    row<float, 480>("float", 3);
    row<float, 512>("float", 47);
    row<double, 64>("double", 6);
    row<double, 480>("double", 3);
    return 0;
}
