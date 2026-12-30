/// @file filter_bank_designer.cpp
/// @brief Link a `float` filter bank and a band meter whose designs are made at run time.
//
// Copyright 2026 Timothy Place
//
// CAT-FILTER-BANK-024 says that a `float` design is made with no software double, its latency, its
// tails and its residue with it, and CAT-BAND-METER-011 the same of a meter's, its time constant's
// coefficient with it: this image holds both designers, and the gate reads it. It links the
// maths library's functions of `float`, which shows that the pattern the audio path is read by finds
// them.

#include <array>

#include "catenae/band_meter.h"
#include "catenae/filter_bank.h"

namespace {

    using bank   = catenae::filter_bank<float, 1, 31, 3, catenae::redesign::ramps>;
    using design = bank::design_type;
    using meter  = catenae::band_meter<float, 1, 31, 3>;

    bool made(bank& stage, meter& levels, const bank::spec_type& spec, bank::filter_type::rows_type& table,
              bank::filter_type::rows_type& metered, float rate) noexcept {
        const auto next = design::from_spec(spec, table, 480);
        if (!next) {
            return false;
        }
        stage.set_design(*next);
        const auto weighed = meter::design_type::from_spec({spec, catenae::time_weighting_fast<float>(rate)}, metered);
        if (!weighed) {
            return false;
        }
        levels.set_design(*weighed);
        return true;
    }

} // namespace


int main() {
    // Keep the designers reachable through link-time garbage collection even on bare metal.
    auto* volatile path = &made;
    return path == nullptr ? 1 : 0;
}
