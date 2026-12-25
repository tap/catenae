// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): a constant design over a table in ROM of
// ROM4_PARTITIONS partitions at Hop 128, `from_table()` a constant expression. Compiled with
// -fsyntax-only by rom4.sh, which finds the longest table a compiler's limits pass. The table is
// zeros: what is evaluated for a value does not depend on it.

#include "partitioned_fir_sketch4.h"

namespace {

    using design = sketch4::partitioned_fir_design<float, 1, 1, 128>;

    constexpr std::array<design::bin_type, design::bins * ROM4_PARTITIONS> k_table{};
    constexpr auto k_made = design::from_table(k_table, {{ROM4_PARTITIONS}});
    static_assert(k_made.has_value(), "the design is a constant");
    constexpr sketch4::partitioned_fir<float, 1, 1, 128> k_stage{*k_made};
    static_assert(k_stage.design().longest_partitions() == ROM4_PARTITIONS, "and so is the stage");

} // namespace


int main() {
    return 0;
}
