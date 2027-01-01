// Copyright 2026 Timothy Place
//
// scan.cpp: the audit's two major findings, run again. What a designer states as its deviation against a dense
// search of the same held words by the reader in double, 512 points an octave of the tangent from 2^-24 to 2^24
// with DC and Nyquist, in the band the scan's own rule finds there.
//   (a) the cookbook in double at Q from 0.5 down to 0.001, where a section's two poles are real and far apart;
//   (b) a caller's rows, band `everywhere`, whose first-order factors are paired into rows near and far.
#include "rows_support.h"

template <typename D>
double dense(const D& d, double nominal, double fraction, double* at = nullptr) {
    constexpr int              per = 512;
    static std::vector<double> gain, delay, where;
    gain.clear(), delay.clear(), where.clear();
    double     most = 0;
    const auto add  = [&](double f) {
        const auto h = response_at(d, f);
        gain.push_back(h.re * h.re + h.im * h.im), delay.push_back(group_delay_at(d, f)), where.push_back(f);
        most = std::fmax(most, gain.back());
    };
    add(0.0);
    for (int i = -24 * per; i <= 24 * per; ++i) add(std::atan(std::exp2(static_cast<double>(i) / per)) / k_pi);
    add(0.5);
    double worst = 0;
    for (std::size_t i = 0; i < gain.size(); ++i)
        if (gain[i] >= fraction * most && std::fabs(delay[i] - nominal) > worst) {
            worst = std::fabs(delay[i] - nominal);
            if (at) *at = where[i];
        }
    return worst;
}

// (1 + w) + (w - 1) z^-1: the factor s + w under s = (1 - z^-1) / (1 + z^-1), w a tangent.
struct first {
    double zero, pole;
};
row5 merged(first a, first b) {
    const double n0 = (1 + a.zero) * (1 + b.zero), n1 = (1 + a.zero) * (b.zero - 1) + (a.zero - 1) * (1 + b.zero),
                 n2 = (a.zero - 1) * (b.zero - 1);
    const double d0 = (1 + a.pole) * (1 + b.pole), d1 = (1 + a.pole) * (b.pole - 1) + (a.pole - 1) * (1 + b.pole),
                 d2 = (a.pole - 1) * (b.pole - 1);
    return {n0 / d0, n1 / d0, n2 / d0, d1 / d0, d2 / d0};
}
template <std::size_t K>
double rows_case(const char* name, const std::array<row5, K>& rows, bool print = true) {
    const auto d = biquad_design<double, K>::from_spec(biquad_rows<K>{rows, 0.0, latency_band::everywhere});
    if (!d) {
        if (print) std::printf("(b) %-34s %s\n", name, said(d));
        return -1;
    }
    double       at       = 0;
    const double nominal  = static_cast<double>(d->latency().nominal), stated = static_cast<double>(d->latency().deviation);
    const double searched = dense(*d, nominal, 1e-12, &at);
    if (print)
        std::printf("(b) %-34s nominal %-12.6g stated deviation %-10.6g dense search %-10.6g at f %-11.6g stated/search %.4f\n", name,
                    nominal, stated, searched, at, stated / searched);
    return searched > 1e-9 ? stated / searched : 1.0;
}

int main() {
    const double qs[]  = {0.5, 0.3, 0.1, 0.0625, 0.03, 0.01, 0.003, 0.001};
    const double fs[]  = {1e-3, 0.01, 0.1, 0.3};
    const char*  names[] = {"lowpass", "highpass", "bandpass_skirt", "bandpass_peak", "notch", "allpass", "peaking", "low_shelf", "high_shelf"};
    int          all = 0, under_all = 0;
    double       least_all = 1;
    for (double q : qs) {
        int    made = 0, under = 0;
        double least = 1;
        char   at[200] = "";
        for (int r = 0; r < 9; ++r)
            for (double f : fs)
                for (double db : {-12.0, 12.0}) {
                    if (r < 6 && db > 0) continue; // the gain is read by the peaking section and the shelves alone
                    const auto response = static_cast<biquad_response>(r);
                    const auto d = biquad_design<double, 1>::from_spec(biquad_spec{}.with_response(response).with_frequency(f).with_q(q).with_gain_db(db));
                    if (!d) continue;
                    ++made;
                    double       where    = 0;
                    const double nominal  = static_cast<double>(d->latency().nominal), stated = static_cast<double>(d->latency().deviation);
                    const double searched = dense(*d, nominal, r >= 5 ? 0.0 : 0.4921875, &where);
                    const double ratio    = searched > 1e-9 ? stated / searched : 1.0;
                    under += ratio < 0.95;
                    if (ratio < least) {
                        least = ratio;
                        std::snprintf(at, sizeof at, "%s f %g gain %g dB: nominal %g, stated %g, searched %g at %g", names[r], f, db, nominal, stated,
                                      searched, where);
                    }
                }
        std::printf("(a) Q %-6g %3d designs made, %3d state under 0.95 of the search; the least stated/searched %.4f (%s)\n", q, made, under, least, at);
        all += made, under_all += under, least_all = std::fmin(least_all, least);
    }
    std::printf("(a) the cookbook in double, Q 0.5 to 0.001: %d designs, %d under 0.95, the least stated/searched %.4f\n", all, under_all, least_all);

    // (b) four first-order shelves, two near DC and two near Nyquist, paired into two rows far and near.
    const first a{1.0e-4, 2.0e-4}, b{4.0e-4, 2.0e-4 * 1.5}, c{1 / 3.0e-4, 1 / 6.0e-4}, e{1 / 9.0e-4, 1 / 4.5e-4};
    rows_case<2>("two low and two high shelves, far", {merged(a, c), merged(b, e)});
    rows_case<2>("the same filter, paired near", {merged(a, b), merged(c, e)});
    const first low{1e-4, 3e-4}, high{1 / 6e-4, 1 / 2e-4};
    rows_case<1>("one low and one high shelf, a row", {merged(low, high)});
    std::mt19937                           gen(11);
    std::uniform_real_distribution<double> u(0, 1);
    const auto                             any = [&] { return std::exp(std::log(1e-5) + u(gen) * (std::log(1e5) - std::log(1e-5))); };
    double least = 1, least1 = 1;
    int    tried = 0, tried1 = 0, under = 0, under1 = 0;
    for (int i = 0; i < 400; ++i) {
        const double r = rows_case<2>("", {merged({any(), any()}, {any(), any()}), merged({any(), any()}, {any(), any()})}, false);
        if (r < 0) continue;
        ++tried, under += r < 0.95, least = std::fmin(least, r);
    }
    for (int i = 0; i < 2000; ++i) {
        const double r = rows_case<1>("", {merged({any(), any()}, {any(), any()})}, false);
        if (r < 0) continue;
        ++tried1, under1 += r < 0.95, least1 = std::fmin(least1, r);
    }
    std::printf("(b) random real pairs, two rows: %d made, %d under 0.95 of the search, the least stated/search %.4f\n", tried, under, least);
    std::printf("(b) random real pairs, one row:  %d made, %d under 0.95 of the search, the least stated/search %.4f\n", tried1, under1, least1);
}
