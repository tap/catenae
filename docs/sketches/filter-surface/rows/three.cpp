// Copyright 2026 Timothy Place
//
// three.cpp: svf_rows<S, 3> under -DSKETCH_SVF_SECTIONS_TO_4, the count the cuts' sketch gives svf: the two
// rows of a low-pass cascade and a third that passes its input ({g, 2, 1, 0, 0}, as the cuts' patch writes
// an idle section), beside the design of two sections. The idle row is not counted in a tail.
#include "rows_support.h"

template <typename S>
void run(const char* f) {
    using G        = std::conditional_t<std::is_same<S, double>::value, double, float>;
    const auto two = svf_design<S, 2>::from_spec(svf_spec<S>{}.with_response(svf_response::lowpass).with_frequency(G(0.05)).with_resonance(G(0.2)));
    const auto g2  = svf_design<G, 2>::from_spec(svf_spec<G>{}.with_response(svf_response::lowpass).with_frequency(G(0.05)).with_resonance(G(0.2)));
    if (!two || !g2) return;
    auto rows = svf_rows<S, 3>::unity();
    rows[0]   = g2->rows()[0];
    rows[1]   = g2->rows()[1];
    rows[2]   = {g2->rows()[0][0], 2, 1, 0, 0};
    const auto three = svf_design<S, 3>::from_spec(svf_rows<S, 3>{rows, 0, latency_band::passband, 0});
    if (!three) {
        std::printf("%s: three sections %s\n", f, said(three));
        return;
    }
    const auto x = two->numbers(), y = three->numbers();
    std::printf("%s: two sections {%.9g, %.6g} tails %zu and %zu residue %g; three, one idle {%.9g, %.6g} tails %zu and %zu residue %g; latency the same bits: %s\n", f,
                double(x.nominal_latency), double(x.latency_deviation), x.tail_frames, x.practical_tail_frames, double(x.flush_residue), double(y.nominal_latency),
                double(y.latency_deviation), y.tail_frames, y.practical_tail_frames, double(y.flush_residue),
                same_bits(x.nominal_latency, y.nominal_latency) && same_bits(x.latency_deviation, y.latency_deviation) ? "yes" : "no");
}
int main() {
    run<double>("f64"); run<float>("f32"); run<q31>("q31"); run<q15>("q15"); run<q4_27>("q4.27");
}
