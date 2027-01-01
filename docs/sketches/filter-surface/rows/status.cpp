// Copyright 2026 Timothy Place
//
// status.cpp: rows that no design is made from, and the status each gives: not a number, a reference or a
// band that is none, unstable, below the format's lowest frequency, too large for the format's words, a
// ramp too long, a stated latency that is not one. The last lines are rows that are made.
#include <limits>

#include "rows_support.h"

template <typename E>
const char* word(const E& e) {
    return e ? "made" : e.error() == status::invalid_argument ? "invalid_argument" : e.error() == status::out_of_range ? "out_of_range" : "another";
}
template <typename S>
void biquads(const char* f) {
    const double nan = std::nan(""), inf = std::numeric_limits<double>::infinity();
    const row5   ok  = bell(0.05, 1, 6);
    const auto   E   = latency_band::everywhere;
    const auto   go  = [&](const char* n, const row5& r, double ref = 0.0, latency_band b = latency_band::everywhere) {
        std::printf("biquad %-5s %-52s %s\n", f, n, word(biquad_design<S>::from_spec(biquad_rows<1>{{{r}}, ref, b})));
    };
    go("a NaN word", {ok[0], nan, ok[2], ok[3], ok[4]});
    go("an infinite word", {ok[0], ok[1], ok[2], inf, ok[4]});
    go("a NaN reference", ok, nan);
    go("a band that names none (7)", ok, 0.0, static_cast<latency_band>(7));
    go("a reference of -0.1", ok, -0.1);
    go("a reference of 0.6", ok, 0.6);
    go("poles outside the circle (a2 = 1.01)", {1, 0, 0, -1.2, 1.01});
    go("poles on the circle (a2 = 1)", {1, 0, 0, -1.2, 1.0});
    go("a real pole outside (a1 = -2.5, a2 = 1.2)", {1, 0, 0, -2.5, 1.2});
    go("a pole at 1 - 1e-12", {1e-12, 0, 0, -(1 - 1e-12), 0});
    go("a low-pass at a tenth of the format's lowest", lowpass(0.1 * min_frequency<S>, 0.7071));
    go("a high-pass a tenth of it under 1/2", highpass(0.5 - 0.1 * min_frequency<S>, 0.7071), 0.5);
    go("b0 = 5 (past Q2.30 in fixed point)", {5, 0, 0, ok[3], ok[4]});
    go("b0 = 1e39 (past float)", {1e39, 0, 0, ok[3], ok[4]});
    go("a bell of +40 dB (a peak of 100)", bell(0.05, 1, 40));
    go("a1 = 1e39", {1, 0, 0, 1e39, 0});
    const auto st = [&](const char* n, stage_latency l) {
        std::printf("biquad %-5s %-52s %s\n", f, n, word(biquad_design<S>::from_spec(biquad_rows<1>{{{ok}}, 0.0, E}, l)));
    };
    st("stated: a NaN nominal", {std::nanf(""), 0.0f});
    st("stated: an infinite deviation", {0.0f, std::numeric_limits<float>::infinity()});
    st("stated: a deviation of -1", {0.0f, -1.0f});
    st("stated: a nominal of -3.5, a deviation of 2", {-3.5f, 2.0f});
    go("a bell at 0.05, +6 dB", ok);
    go("the rows of biquad_rows<1>{}", {1, 0, 0, 0, 0});
    go("(1 - z^-1) / 2, no pole", {0.5, -0.5, 0, 0, 0});
    std::printf("biquad %-5s %-52s %s\n", f, "8 rows, 7 of them idle",
                word(biquad_design<S, 8>::from_spec(biquad_rows<8>{}.with_rows([&] { auto t = biquad_rows<8>::unity(); t[0] = ok; return t; }()))));
}
template <typename S>
void svfs(const char* f) {
    using real      = typename svf_rows<S, 1>::real;
    using row       = std::array<real, 5>;
    const real nan  = std::numeric_limits<real>::quiet_NaN();
    const row  ok   = cast_rows<real>(std::array<row5, 1>{as_svf(bell(0.05, 1, 6))})[0];
    const auto go   = [&](const char* n, const row& r, real ref = 0, latency_band b = latency_band::everywhere, std::uint32_t ramp = 0) {
        std::printf("svf    %-5s %-52s %s\n", f, n, word(svf_design<S>::from_spec(svf_rows<S, 1>{{{r}}, ref, b, ramp})));
    };
    go("a NaN word", {ok[0], ok[1], nan, ok[3], ok[4]});
    go("a NaN reference", ok, nan);
    go("a band that names none (7)", ok, 0, static_cast<latency_band>(7));
    go("a reference of 0.6", ok, real(0.6));
    go("g = 0", {0, ok[1], ok[2], ok[3], ok[4]});
    go("g = 1e-9", {real(1e-9), ok[1], ok[2], ok[3], ok[4]});
    go("g = 1e6", {real(1e6), ok[1], ok[2], ok[3], ok[4]});
    go("k = 0 (no damping)", {ok[0], 0, ok[2], ok[3], ok[4]});
    go("k = -0.5", {ok[0], real(-0.5), ok[2], ok[3], ok[4]});
    go("k = 100", {ok[0], 100, ok[2], ok[3], ok[4]});
    go("m1 = 40 (past Q5.26 in fixed point)", {ok[0], ok[1], ok[2], 40, ok[4]});
    go("mixes of 30, 30, 30 (a sum past the word)", {ok[0], ok[1], 30, 30, 30});
    go("a ramp of 2^24 + 1 frames", ok, 0, latency_band::everywhere, 16777217);
    std::printf("svf    %-5s %-52s %s\n", f, "stated: a NaN nominal",
                word(svf_design<S>::from_spec(svf_rows<S, 1>{{{ok}}, 0, latency_band::everywhere, 0}, stage_latency{std::nanf(""), 0.0f})));
    std::printf("svf    %-5s %-52s %s\n", f, "stated: a deviation of -1",
                word(svf_design<S>::from_spec(svf_rows<S, 1>{{{ok}}, 0, latency_band::everywhere, 0}, stage_latency{0.0f, -1.0f})));
    std::printf("svf    %-5s %-52s %s\n", f, "stated: a nominal of -3.5, a deviation of 2",
                word(svf_design<S>::from_spec(svf_rows<S, 1>{{{ok}}, 0, latency_band::everywhere, 0}, stage_latency{-3.5f, 2.0f})));
    go("a bell at 0.05, +6 dB", ok);
    go("the rows of svf_rows<S, 1>{}", {1, 2, 1, 0, 0});
    const auto four = svf_design<S, 4>::from_spec(svf_rows<S, 4>{}.with_rows([&] { auto t = svf_rows<S, 4>::unity(); t[0] = ok; return t; }()));
    const auto one  = svf_design<S, 1>::from_spec(svf_rows<S, 1>{{{ok}}, 0, latency_band::everywhere, 0});
    std::printf("svf    %-5s %-52s %s", f, "4 rows, 3 of them idle", word(four));
    if (four && one)
        std::printf("; tails %zu and %zu, one row alone %zu and %zu; latency the same bits: %s", four->tail_frames(), four->practical_tail_frames(),
                    one->tail_frames(), one->practical_tail_frames(), same_bits(four->latency(), one->latency()) ? "yes" : "no");
    std::printf("\n");
}
int main() {
    biquads<double>("f64"); biquads<float>("f32"); biquads<q31>("q31"); biquads<q15>("q15");
    svfs<double>("f64"); svfs<float>("f32"); svfs<q31>("q31"); svfs<q15>("q15");
}
