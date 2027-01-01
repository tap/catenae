// Copyright 2026 Timothy Place
//
// roundtrip.cpp: the rows of from_spec()'s own designs given back as rows, at the spec's reference and
// band, and which of the numbers come back the same bits. The rows given are the double design's, as a
// caller would have them; for float also the float design's own words. A line counts, of the specs
// made: rows or gain shift that differ, a latency that differs (with the largest difference), an exact
// tail, a practical tail, a residue, and the specs the rows entry gives another status for. Then the same
// designs padded with a row that passes its input, with the latency stated, and through the ramped design.
#include "catenae/loudness_design.h"
#include "rows_support.h"

struct tally {
    int    all = 0, rows = 0, latency = 0, exact = 0, longer = 0, practical = 0, residue = 0, status = 0;
    double worst = 0;
    char   first[80] = "";
};
template <typename D>
void judge(const D& want, const D& got, tally& t) {
    ++t.all;
    t.rows += same_bits(want.table(), got.table()) && want.gain_shift() == got.gain_shift() ? 0 : 1;
    const auto x = want.numbers(), y = got.numbers();
    t.latency += same_bits(x.nominal_latency, y.nominal_latency) && same_bits(x.latency_deviation, y.latency_deviation) ? 0 : 1;
    t.worst = std::fmax(t.worst, std::fmax(std::fabs(double(x.nominal_latency) - double(y.nominal_latency)),
                                           std::fabs(double(x.latency_deviation) - double(y.latency_deviation))));
    t.exact += x.tail_frames == y.tail_frames ? 0 : 1;
    t.longer += y.tail_frames > x.tail_frames ? 1 : 0;
    t.practical += x.practical_tail_frames == y.practical_tail_frames ? 0 : 1;
    t.residue += same_bits(x.flush_residue, y.flush_residue) ? 0 : 1;
}
template <typename D>
void judge_svf(const D& want, const D& got, tally& t) {
    ++t.all;
    t.rows += same_bits(want.rows(), got.rows()) ? 0 : 1;
    const auto x = want.numbers(), y = got.numbers();
    t.latency += same_bits(x.nominal_latency, y.nominal_latency) && same_bits(x.latency_deviation, y.latency_deviation) ? 0 : 1;
    t.worst = std::fmax(t.worst, std::fmax(std::fabs(double(x.nominal_latency) - double(y.nominal_latency)),
                                           std::fabs(double(x.latency_deviation) - double(y.latency_deviation))));
    t.exact += x.tail_frames == y.tail_frames ? 0 : 1;
    t.longer += y.tail_frames > x.tail_frames ? 1 : 0;
    t.practical += x.practical_tail_frames == y.practical_tail_frames ? 0 : 1;
    t.residue += same_bits(x.flush_residue, y.flush_residue) ? 0 : 1;
}
void print(const char* n, const tally& t) {
    std::printf("%-40s %5d made: rows %d, latency %d (largest %.3g), exact tail %d (longer %d), practical tail %d, residue %d, status %d%s%s\n", n,
                t.all, t.rows, t.latency, t.worst, t.exact, t.longer, t.practical, t.residue, t.status, t.first[0] ? ", first: " : "", t.first);
}
template <typename S>
void cookbook(const char* name) {
    tally  given, own, padded, stated, ramped;
    double m = min_frequency<S>;
    for (int r = 0; r < 9; ++r)
        for (double f : {m, 2 * m, 10 * m, 0.004, 0.02, 0.0625, 0.25, 0.41, 0.48, 0.5 - m})
            for (double q : {0.3, 0.7071067811865476, 4.0, 40.0})
                for (double e : {-12.0, -3.0, 0.0, 3.0, 6.0}) {
                    const auto        resp = static_cast<biquad_response>(r);
                    const biquad_spec spec{resp, f, q, e};
                    const auto        want = biquad_design<S>::from_spec(spec);
                    const auto        gold = biquad_design<double>::from_spec(spec);
                    if (!want || !gold) continue;
                    const bool        band = resp == biquad_response::bandpass_skirt || resp == biquad_response::bandpass_peak;
                    const double      ref  = resp == biquad_response::highpass ? 0.5 : band ? f : 0.0;
                    const auto        where = resp >= biquad_response::allpass ? latency_band::everywhere : latency_band::passband;
                    const biquad_rows<1> rows{gold->table(), ref, where};
                    const auto        got = biquad_design<S>::from_spec(rows);
                    if (!got) {
                        if (!given.status++) std::snprintf(given.first, 80, "response %d f %.3g Q %.3g %+g dB, %.12s", r, f, q, e, said(got));
                        continue;
                    }
                    judge(*want, *got, given);
                    if constexpr (!format_traits<S>::is_fixed_point) {
                        const auto again = biquad_design<S>::from_spec(biquad_rows<1>{held_rows(*want), ref, where});
                        if (again) judge(*want, *again, own); else ++own.status;
                    }
                    const auto two = biquad_design<S, 2>::from_spec(biquad_rows<2>{{{gold->table()[0], {1, 0, 0, 0, 0}}}, ref, where});
                    if (two) {
                        ++padded.all;
                        const auto x = got->numbers(), y = two->numbers();
                        padded.rows += same_bits(got->table()[0], two->table()[0]) && got->gain_shift() == two->gain_shift()
                                       && two->table()[1][0] == (format_traits<S>::is_fixed_point ? 1073741824 : 1) ? 0 : 1;
                        padded.latency += same_bits(x.nominal_latency, y.nominal_latency) && same_bits(x.latency_deviation, y.latency_deviation) ? 0 : 1;
                        padded.exact += x.tail_frames == y.tail_frames ? 0 : 1;
                        padded.practical += x.practical_tail_frames == y.practical_tail_frames ? 0 : 1;
                        padded.residue += same_bits(x.flush_residue, y.flush_residue) ? 0 : 1;
                    } else ++padded.status;
                    const auto said_latency = biquad_design<S>::from_spec(rows, got->latency());
                    if (said_latency) judge(*got, *said_latency, stated); else ++stated.status;
                    const auto ramp = ramped_biquad_design<S>::from_spec(rows, 480);
                    if (ramp && ramp->ramp_frames == 480) judge(*got, ramp->filter, ramped); else ++ramped.status;
                }
    char b[80];
    std::snprintf(b, 80, "biquad %s, the double design's rows", name);
    print(b, given);
    if (own.all) {
        std::snprintf(b, 80, "biquad %s, its own words", name);
        print(b, own);
    }
    std::snprintf(b, 80, "biquad %s, padded with an idle row", name);
    print(b, padded);
    std::snprintf(b, 80, "biquad %s, the latency stated", name);
    print(b, stated);
    std::snprintf(b, 80, "biquad %s, ramped_biquad_design", name);
    print(b, ramped);
}
template <typename S, std::size_t N>
void butter(const char* name) {
    tally  t;
    double m = min_frequency<S>;
    for (double f : {m, 2 * m, 10 * m, 0.004, 0.02, 0.0625, 0.25, 0.41, 0.48, 0.5 - m}) {
        const auto want = butterworth_design<S, N>::from_spec({f});
        const auto gold = butterworth_design<double, N>::from_spec({f});
        if (!want || !gold) continue;
        const auto got = biquad_design<S, N / 2>::from_spec(biquad_rows<N / 2>{gold->table(), 0.0, latency_band::passband});
        if (!got) {
            if (!t.status++) std::snprintf(t.first, 80, "cutoff %.3g, %.12s", f, said(got));
            continue;
        }
        judge(*want, *got, t);
    }
    char b[80];
    std::snprintf(b, 80, "butterworth %zu %s", N, name);
    print(b, t);
}
template <typename S>
void weighting(const char* name) {
    tally t;
    for (double rate : {8000.0, 16000.0, 32000.0, 44100.0, 48000.0, 96000.0, 192000.0}) {
        const auto want = k_weighting_design<S>::from_spec(loudness_spec{rate});
        const auto gold = k_weighting_design<double>::from_spec(loudness_spec{rate});
        if (!want || !gold) continue;
        const auto got = biquad_design<S, 2>::from_spec(biquad_rows<2>{gold->table(), 997.0 / rate, latency_band::passband});
        if (!got) {
            if (!t.status++) std::snprintf(t.first, 80, "rate %g, %.12s", rate, said(got));
            continue;
        }
        judge(*want, *got, t);
    }
    char b[80];
    std::snprintf(b, 80, "K-weighting %s", name);
    print(b, t);
}
template <typename S, std::size_t K>
void svfs(const char* name) {
    using real = typename svf_spec<S>::real;
    using G    = std::conditional_t<std::is_same<S, double>::value, double, float>;
    tally all, late, stated;
    for (int r = 0; r < 10; ++r)
        for (double f : {0.0002, 0.001, 0.02, 0.0625, 0.25, 0.41, 0.48})
            for (double q : {0.3, 0.7071067811865476, 4.0, 40.0})
                for (double e : {-12.0, -5.0, 0.0, 3.0, 7.0, 11.0}) {
                    const auto resp = static_cast<svf_response>(r);
                    const auto spec = svf_spec<S>{}.with_response(resp).with_frequency(real(f)).with_q(real(q)).with_resonance(real(q / 50)).with_position(real((e + 12) / 24)).with_gain_db(real(e)).with_ramp_frames(7);
                    const auto want = svf_design<S, K>::from_spec(spec);
                    const auto gold = svf_design<G, K>::from_spec({resp, real(f), real(q), real(q / 50), real((e + 12) / 24), real(e), 7});
                    if (!gold || !want) continue;
                    const bool corner = resp == svf_response::bandpass || (resp == svf_response::morph && (e + 12) / 24 <= 0.5);
                    const real ref    = resp == svf_response::highpass ? real(0.5) : corner ? real(f) : real(0);
                    const bool gained = resp == svf_response::bell || resp == svf_response::low_shelf || resp == svf_response::high_shelf;
                    const auto band   = gained || resp == svf_response::allpass ? latency_band::everywhere : latency_band::passband;
                    const svf_rows<S, K> rows{gold->rows(), ref, band, 7};
                    const auto got = svf_design<S, K>::from_spec(rows);
                    tally&     t   = resp == svf_response::morph ? late : all;
                    if (!got) {
                        if (!t.status++) std::snprintf(t.first, 80, "response %d f %.3g Q %.3g %+g dB, %.12s", r, f, q, e, said(got));
                        continue;
                    }
                    judge_svf(*want, *got, t);
                    const auto again = svf_design<S, K>::from_spec(rows, got->latency());
                    if (again) judge_svf(*got, *again, stated); else ++stated.status;
                }
    char b[80];
    std::snprintf(b, 80, "svf %s x%zu", name, K);
    print(b, all);
    std::snprintf(b, 80, "svf %s x%zu, morph", name, K);
    print(b, late);
    std::snprintf(b, 80, "svf %s x%zu, the latency stated", name, K);
    print(b, stated);
}
int main() {
    cookbook<double>("f64"); cookbook<float>("f32"); cookbook<q31>("q31"); cookbook<q15>("q15"); cookbook<q4_27>("q4.27");
    butter<float, 4>("f32"); butter<double, 8>("f64"); butter<float, 16>("f32"); butter<q31, 8>("q31"); butter<q15, 8>("q15");
    weighting<double>("f64"); weighting<float>("f32"); weighting<q31>("q31");
    svfs<float, 1>("f32"); svfs<float, 2>("f32"); svfs<float, 4>("f32"); svfs<double, 1>("f64"); svfs<double, 4>("f64");
    svfs<q31, 1>("q31"); svfs<q31, 2>("q31"); svfs<q31, 4>("q31"); svfs<q15, 1>("q15"); svfs<q4_27, 1>("q4.27");
}
