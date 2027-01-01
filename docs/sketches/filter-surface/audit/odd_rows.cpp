// Copyright 2026 Timothy Place
//
// odd_rows.cpp: three odd rows through the rows designers in each format: a row whose numerator is all zeros,
// real poles at 0.999 and -0.999, and an svf row of k 0.01.
#include "rows_support.h"

template <typename S>
void go(const char* f) {
    const auto show = [&](const char* n, const row5& r) {
        const auto d = biquad_design<S>::from_spec(biquad_rows<1>{{{r}}, 0.0, latency_band::everywhere});
        if (!d)
            std::printf("biquad %-5s %-36s %s\n", f, n, said(d));
        else
            std::printf("biquad %-5s %-36s made, latency %g +- %g, tails %zu and %zu\n", f, n, static_cast<double>(d->latency().nominal),
                        static_cast<double>(d->latency().deviation), d->tail_frames(), d->practical_tail_frames());
    };
    show("a numerator of zeros", {0, 0, 0, -1.2, 0.5});
    show("real poles at 0.999 and -0.999", {1, 0, 0, 0, -0.998001});
    using real = typename svf_rows<S, 1>::real;
    const auto s = svf_design<S>::from_spec(svf_rows<S, 1>{{{{real(0.1), real(0.01), 0, 0, 1}}}, 0, latency_band::everywhere, 0});
    if (!s)
        std::printf("svf    %-5s %-36s %s\n", f, "g 0.1, k 0.01, a low-pass", said(s));
    else
        std::printf("svf    %-5s %-36s made, latency %g +- %g, tails %zu and %zu\n", f, "g 0.1, k 0.01, a low-pass",
                    static_cast<double>(s->latency().nominal), static_cast<double>(s->latency().deviation), s->tail_frames(), s->practical_tail_frames());
}
int main() {
    go<double>("f64"), go<float>("f32"), go<q31>("q31"), go<q4_27>("q4.27"), go<q15>("q15");
}
