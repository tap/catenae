// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/audit): a constant design over a long table in ROM,
// which section 4.6 says is not tried. LEAD_ROM_HOP, LEAD_ROM_PARTITIONS and LEAD_ROM_PATHS (1 or
// 4, a 2 by 2) say the table lead_rom_gen.py wrote as table.inc. LEAD_ROM_FORM 0: the second
// sketch's from_constant_table(), whose comparisons are written in line. LEAD_ROM_FORM 1: the same
// check through the library's private helpers, fir_finite and fir_same, the ones
// fft_fir_design::from_table() checks by, as section 4.6 words the library's factory. Compiled
// with -fsyntax-only: whether the constant is one is the result.

#include "lead.h"

namespace {

    constexpr std::size_t k_ch = LEAD_ROM_PATHS == 4 ? 2 : 1;
    using design_t = sketch2::partitioned_fir_design<float, k_ch, k_ch, LEAD_ROM_HOP>;
    using bin      = catenae::complex<float>;

    constexpr std::size_t k_bins = static_cast<std::size_t>(LEAD_ROM_PARTITIONS) * LEAD_ROM_PATHS * (LEAD_ROM_HOP + 1);

    constexpr std::array<bin, k_bins> k_table{{
#include "table.inc"
    }};

    constexpr design_t::counts_type counts_of() noexcept {
        design_t::counts_type counts{};
        for (std::uint32_t& c : counts) {
            c = LEAD_ROM_PARTITIONS;
        }
        return counts;
    }

#if LEAD_ROM_FORM == 0
    constexpr design_t k_design = design_t::from_constant_table(k_table, counts_of(), 0u);
    static_assert(k_design.longest_partitions() == LEAD_ROM_PARTITIONS, "the design is a constant");
#else
    constexpr bool table_ok(const bin* table, std::size_t terms) noexcept {
        bool ok = true;
        for (std::size_t p = 0; ok && p < terms; ++p) {
            const bin* const h = table + p * (LEAD_ROM_HOP + 1);
            for (std::size_t k = 0; k < LEAD_ROM_HOP + 1; ++k) {
                ok = ok && catenae::detail::fir_finite(h[k].re) && catenae::detail::fir_finite(h[k].im);
            }
            ok = ok && catenae::detail::fir_same(h[0].im, 0.0f) && catenae::detail::fir_same(h[LEAD_ROM_HOP].im, 0.0f);
        }
        return ok;
    }
    constexpr bool k_ok = table_ok(k_table.data(), static_cast<std::size_t>(LEAD_ROM_PARTITIONS) * LEAD_ROM_PATHS);
    static_assert(k_ok, "the table passes");
#endif

} // namespace


int main() {
    return 0;
}
