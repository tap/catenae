// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/second): the revised header with every variant
// instantiated, each member of each, for the library's warning sets (warn.sh): float and double,
// not spread, spread and spread over the hop, step and fade, the latch by the serial alone, a mono
// stage, a matrix that is not square and a hop that is no power of two; the design, both designers,
// both checked tables, the sizes in 32 and 64 bits, the two shares and the view.

#include "partitioned_fir_sketch2.h"

template class sketch2::partitioned_fir<float, 2, 2, 64>;
template class sketch2::partitioned_fir<float, 2, 2, 64, 32>;
template class sketch2::partitioned_fir<float, 2, 2, 64, 64>;
template class sketch2::partitioned_fir<float, 2, 2, 64, 0, sketch2::exchange::fade>;
template class sketch2::partitioned_fir<float, 2, 2, 64, 63, sketch2::exchange::fade>;
template class sketch2::partitioned_fir<float, 1, 1, 480, 240, sketch2::exchange::step, sketch2::latch_by::serial_only>;
template class sketch2::partitioned_fir<double, 2, 2, 64>;
template class sketch2::partitioned_fir<double, 3, 2, 16, 7>;
template class sketch2::partitioned_fir<double, 1, 2, 480, 480, sketch2::exchange::fade>;
template class sketch2::partitioned_fir<double, 1, 1, 12, 0, sketch2::exchange::fade>;
template class sketch2::partitioned_fir_design<float, 2, 2, 64>;
template class sketch2::partitioned_fir_design<double, 3, 2, 16>;
template class sketch2::sized_table_view<catenae::complex<float>>;
template struct sketch2::partitioned_fir_spec<float, 2, 2>;

namespace sketch2_warnings {

    /// The members that are templates of their own, each called once.
    std::uint64_t every_template(std::uint32_t terms, std::uint32_t count) noexcept;

    std::uint64_t every_template(std::uint32_t terms, std::uint32_t count) noexcept {
        using design_t = sketch2::partitioned_fir_design<float, 2, 2, 64>;
        const design_t::counts_type counts{{terms, 0u, 1u, count}};
        sketch2::share_steps        steps = sketch2::share_steps_start<63u>();
        sketch2::share_step_to<63u>(steps, terms, count);
        const float  f = static_cast<float>(count);
        const double d = static_cast<double>(terms);
        return static_cast<std::uint64_t>(design_t::table_size<std::uint32_t>(counts))
               + design_t::table_size<std::uint64_t>(counts) + design_t::ring_size_for<std::uint32_t>(terms)
               + design_t::ring_size_for<std::uint64_t>(terms)
               + sketch2::share_due<63u>(sketch2::share_of<63u>(terms), terms, count) + steps.due
               + (sketch2::is_finite(f) ? 1u : 0u) + (sketch2::is_zero(f) ? 1u : 0u)
               + (sketch2::is_finite(d) ? 1u : 0u) + (sketch2::is_zero(d) ? 1u : 0u)
               + sketch2::saturating_product<std::uint32_t>(terms, count)
               + sketch2::saturating_sum<std::uint32_t>(terms, count);
    }

} // namespace sketch2_warnings
