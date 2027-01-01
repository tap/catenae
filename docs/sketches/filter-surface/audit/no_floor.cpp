// Copyright 2026 Timothy Place
//
// no_floor.cpp: the deviation a q31 low-pass at 0.05 would state read `everywhere` with no floor, which no kept
// output of rows/ printed: the scan itself (src/latency_scan.h of the patched copy) over the design's held words,
// with the fraction of the largest power a point must reach at the rows entry's 1e-12 and at 0.
#include "latency_scan.h"
#include "rows_support.h"

int main() {
    const auto d = biquad_design<q31, 1>::from_spec(biquad_rows<1>{{{lowpass(0.05, 0.7071)}}, 0.0, latency_band::everywhere});
    if (!d) return 1;
    const std::array<detail::s_section<double>, 1> held = {detail::section_of<double>(d->table()[0])};
    for (double fraction : {1e-12, 0.0}) {
        bool       passes = false;
        const auto l      = detail::scanned_latency_above<double>(span<const detail::s_section<double>>(held.data(), 1),
                                                                  detail::response_point_of(0.0), fraction, passes);
        std::printf("q31 rows, low-pass 0.05, read at DC, a point kept from %g of the largest power: latency {%g, %g}\n", fraction,
                    static_cast<double>(l.nominal), static_cast<double>(l.deviation));
    }
    std::printf("the design states {%g, %g}\n", static_cast<double>(d->latency().nominal), static_cast<double>(d->latency().deviation));
}
