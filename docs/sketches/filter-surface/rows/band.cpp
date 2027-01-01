// Copyright 2026 Timothy Place
//
// band.cpp: a design's deviation read over "everywhere" and over "passband", on cuts and on boosts: matched
// bells and the cookbook's bells and shelves, as biquad rows and as state-variable rows, with the largest
// departure of the given rows' delay from the nominal over 20,000 points, all of them and those within 3 dB
// of the largest gain. The last column says whether "everywhere" is at least "passband".
#include "rows_support.h"

int    g_less = 0, g_all = 0;
double g_under = 0, g_under_band = 0, g_cut = 0, g_boost = 0;
template <typename S>
void one(const char* format, const char* name, const row5& b) {
    using real   = typename svf_rows<S, 1>::real;
    const auto E = latency_band::everywhere, P = latency_band::passband;
    const auto be = biquad_design<S>::from_spec(biquad_rows<1>{{{b}}, 0.0, E});
    const auto bp = biquad_design<S>::from_spec(biquad_rows<1>{{{b}}, 0.0, P});
    const std::array<row5, 1> v{as_svf(b)};
    const auto se = svf_design<S>::from_spec(svf_rows<S, 1>{cast_rows<real>(v), real(0), E, 0});
    const auto sp = svf_design<S>::from_spec(svf_rows<S, 1>{cast_rows<real>(v), real(0), P, 0});
    if (!be || !bp || !se || !sp) {
        std::printf("%-4s %-34s biquad %s, svf %s\n", format, name, said(be), said(se));
        return;
    }
    const std::array<row5, 1> r{b};
    const double nominal = delay_at(r, 1e-9);
    const bool   ok      = be->latency().deviation >= bp->latency().deviation && se->latency().deviation >= sp->latency().deviation;
    ++g_all;
    const double dense = dense_deviation(r, nominal), within = dense_deviation(r, nominal, 0.7015625);
    for (double have : {double(be->latency().deviation), double(se->latency().deviation)}) g_under = std::fmax(g_under, (dense - have) / dense);
    for (double have : {double(bp->latency().deviation), double(sp->latency().deviation)}) {
        g_under_band = std::fmax(g_under_band, (within - have) / within);
        double& side = std::strstr(name, " -") ? g_cut : g_boost;
        side         = std::fmax(side, dense / have);
    }
    g_less += ok ? 0 : 1;
    std::printf("%-4s %-34s nominal %8.4f | biquad everywhere %8.4f passband %8.4f | svf %8.4f %8.4f | dense, all %8.4f, within 3 dB %8.4f | %s\n",
                format, name, double(be->latency().nominal), double(be->latency().deviation), double(bp->latency().deviation),
                double(se->latency().deviation), double(sp->latency().deviation), dense, within, ok ? "" : "EVERYWHERE IS LESS");
}
template <typename S>
void all(const char* format) {
    char n[80];
    for (double db : {-18.0, -12.0, -6.0, -3.0, 3.0, 6.0, 12.0, 18.0}) {
        std::snprintf(n, 80, "matched bell 1/48 Q 2 %+g dB", db);
        one<S>(format, n, matched_bell(1 / 48.0, 2, db));
        std::snprintf(n, 80, "cookbook bell 1/48 Q 2 %+g dB", db);
        one<S>(format, n, bell(1 / 48.0, 2, db));
        std::snprintf(n, 80, "cookbook bell 0.2 Q 0.7 %+g dB", db);
        one<S>(format, n, bell(0.2, 0.7071, db));
        std::snprintf(n, 80, "low shelf 0.01 %+g dB", db);
        one<S>(format, n, low_shelf(0.01, 0.7071, db));
        std::snprintf(n, 80, "high shelf 0.1 %+g dB", db);
        one<S>(format, n, high_shelf(0.1, 0.7071, db));
    }
}
int main() {
    all<double>("f64");
    all<float>("f32");
    all<q31>("q31");
    std::printf("%d designs, everywhere less than passband in %d\n", g_all, g_less);
    std::printf("the most 'everywhere' is under the dense search over all points: %.2f %% of it\n", 100 * g_under);
    std::printf("the most 'passband' is under the dense search within 3 dB: %.2f %% of it\n", 100 * g_under_band);
    std::printf("the dense search over all points over what 'passband' states, at most: %.2f times on a cut, %.2f on a boost\n", g_cut, g_boost);
}
