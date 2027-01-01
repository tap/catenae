// Copyright 2026 Timothy Place
//
// float.cpp: the float-path prototype (float_path.h) beside the library's rows entry, which works in
// double, over the same float words: the held words of float designs from_spec() makes today (the cookbook
// over a grid; Butterworths of orders 4, 8 and 16). For each family it prints how many the two paths both
// make, how many only one makes, and over those both make: the nominal latency's and the deviation's
// largest difference in frames and how many are the same bits, the exact and practical tails' counts that
// differ, how many the float search gives no end where the double search gives one, the others' largest
// ratio either way, and the residue's largest ratio either way.
#include "float_path.h"
#include "rows_support.h"

struct tally {
    int    both = 0, only_double = 0, only_float = 0, nominal_same = 0, deviation_same = 0, exact_differs = 0, practical_differs = 0, residue_same = 0, exact_endless = 0, practical_endless = 0;
    double nominal = 0, deviation = 0, deviation_relative = 0, exact_up = 1, exact_down = 1, practical_up = 1, practical_down = 1, residue_up = 1, residue_down = 1;
};
template <std::size_t K>
void judge(const std::array<std::array<float, 5>, K>& words, double ref, bool everywhere, tally& t) {
    std::array<row5, K> wide{};
    for (std::size_t s = 0; s < K; ++s)
        for (int i = 0; i < 5; ++i) wide[s][i] = static_cast<double>(words[s][i]);
    const auto a = biquad_design<float, K>::from_spec(biquad_rows<K>{wide, ref, everywhere ? latency_band::everywhere : latency_band::passband});
    const auto b = floated::from_rows<K>(words, static_cast<float>(ref), everywhere);
    if (!a || !b) {
        t.only_double += a && !b;
        t.only_float += b && !a;
        return;
    }
    ++t.both;
    const auto x = a->numbers(), y = b->numbers();
    t.nominal_same += same_bits(x.nominal_latency, y.nominal_latency);
    t.deviation_same += same_bits(x.latency_deviation, y.latency_deviation);
    t.nominal   = std::fmax(t.nominal, std::fabs(double(x.nominal_latency) - double(y.nominal_latency)));
    t.deviation = std::fmax(t.deviation, std::fabs(double(x.latency_deviation) - double(y.latency_deviation)));
    if (x.latency_deviation > 0) t.deviation_relative = std::fmax(t.deviation_relative, std::fabs(double(x.latency_deviation) - double(y.latency_deviation)) / double(x.latency_deviation));
    const std::size_t endless = std::numeric_limits<std::size_t>::max();
    t.exact_endless += y.tail_frames == endless && x.tail_frames != endless;
    t.practical_endless += y.practical_tail_frames == endless && x.practical_tail_frames != endless;
    const auto ratio = [](double p, double q, double& up, double& down) {
        if (p > 0 && q > 0 && p < 1e18 && q < 1e18) {
            up   = std::fmax(up, q / p);
            down = std::fmin(down, q / p);
        }
    };
    t.exact_differs += x.tail_frames != y.tail_frames;
    t.practical_differs += x.practical_tail_frames != y.practical_tail_frames;
    ratio(double(x.tail_frames), double(y.tail_frames), t.exact_up, t.exact_down);
    ratio(double(x.practical_tail_frames), double(y.practical_tail_frames), t.practical_up, t.practical_down);
    t.residue_same += same_bits(x.flush_residue, y.flush_residue);
    ratio(double(x.flush_residue), double(y.flush_residue), t.residue_up, t.residue_down);
}
void print(const char* n, const tally& t) {
    std::printf("%s: both make %d, the double path alone %d, the float path alone %d\n", n, t.both, t.only_double, t.only_float);
    std::printf("  nominal: same bits %d, largest difference %.3g frames; deviation: same bits %d, largest difference %.3g frames, %.3g of itself\n", t.nominal_same,
                t.nominal, t.deviation_same, t.deviation, t.deviation_relative);
    std::printf("  exact tail: %d differ, %d without end in float alone, the others from %.4g to %.4g of the double path's; practical tail: %d differ, %d without end in "
                "float alone, the others from %.4g to %.4g\n",
                t.exact_differs, t.exact_endless, t.exact_down, t.exact_up, t.practical_differs, t.practical_endless, t.practical_down, t.practical_up);
    std::printf("  residue: same bits %d, the float path's from %.6g to %.6g of the double path's\n", t.residue_same, t.residue_down, t.residue_up);
}
template <std::size_t N>
void butter(tally& t) {
    for (double f : {1e-4, 2e-4, 1e-3, 0.004, 0.02, 0.0625, 0.25, 0.41, 0.48, 0.4999}) {
        const auto d = butterworth_design<float, N>::from_spec({f});
        if (d) judge<N / 2>(d->table(), 0.0, false, t);
    }
}
int main() {
    tally cook, shelves, low;
    for (int r = 0; r < 9; ++r)
        for (double f : {1e-4, 2e-4, 5e-4, 1e-3, 0.004, 0.02, 0.0625, 0.25, 0.41, 0.48, 0.4999})
            for (double q : {0.3, 0.7071067811865476, 4.0, 40.0})
                for (double e : {-12.0, -3.0, 0.0, 3.0, 6.0}) {
                    const auto resp = static_cast<biquad_response>(r);
                    const auto d    = biquad_design<float>::from_spec(biquad_spec{resp, f, q, e});
                    if (!d) continue;
                    const bool   band = resp == biquad_response::bandpass_skirt || resp == biquad_response::bandpass_peak;
                    const double ref  = resp == biquad_response::highpass ? 0.5 : band ? f : 0.0;
                    judge<1>(d->table(), ref, resp >= biquad_response::allpass, f < 1e-3 ? low : resp >= biquad_response::peaking ? shelves : cook);
                }
    print("cookbook, f from 0.001: low-pass, high-pass, band-pass, notch, all-pass", cook);
    print("cookbook, f from 0.001: bell and shelves", shelves);
    print("cookbook, f under 0.001", low);
    tally b4, b8, b16;
    butter<4>(b4); butter<8>(b8); butter<16>(b16);
    print("butterworth 4", b4);
    print("butterworth 8", b8);
    print("butterworth 16", b16);
}
