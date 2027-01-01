// Copyright 2026 Timothy Place
//
// residue_rows.cpp: the residue's bound and the exact tail on a caller's float rows, under flush-to-zero: poles
// at a radius of 1 - {1e-3, 1e-4, 1e-5} and three angles, one section and eight the same, driven by an impulse
// and by a tone of 1e30 at the pole's angle for 4,096 frames. The largest output over 20,000 frames after the
// stated exact tail, as a part of the stated residue.
#include "rows_support.h"

template <std::size_t K>
double after_tail(const biquad_design<float, K>& d, double angle) {
    const biquad<float, 1, K> stage{d};
    const std::size_t         len = d.tail_frames();
    double                    most = 0;
    for (int kind = 0; kind < 2; ++kind) {
        const std::size_t  lead = kind == 0 ? 1 : 4096;
        std::vector<float> x(lead + len + 20000, 0.0f);
        for (std::size_t n = 0; n < lead; ++n) x[n] = kind == 0 ? 1.0f : static_cast<float>(1e30 * std::cos(angle * static_cast<double>(n)));
        typename biquad<float, 1, K>::state     st{};
        typename biquad<float, 1, K>::workspace ws{};
        stage_traits<biquad<float, 1, K>>::reset(stage, st);
        stage.run(st, ws, span<const float>(x.data(), x.size()), span<float>(x.data(), x.size()));
        for (std::size_t n = lead + len; n < x.size(); ++n) most = std::fmax(most, std::fabs(static_cast<double>(x[n])));
    }
    return most;
}
template <std::size_t K>
void go(double worst[2]) {
    for (double inside : {1e-3, 1e-4, 1e-5})
        for (double angle : {0.02, 0.7, 3.0}) {
            const double        radius = 1 - inside;
            std::array<row5, K> rows;
            rows.fill({1, 0, 0, -2 * radius * std::cos(angle), radius * radius});
            const auto d = biquad_design<float, K>::from_spec(biquad_rows<K>{rows, 0.0, latency_band::everywhere});
            if (!d) {
                std::printf("%zu sections, radius 1 - %g, angle %g: %s\n", K, inside, angle, said(d));
                continue;
            }
            if (d->tail_frames() > 400000000) {
                std::printf("%zu sections, radius 1 - %g, angle %g: made, an exact tail of %zu frames, not run\n", K, inside, angle, d->tail_frames());
                continue;
            }
            const double held = after_tail(*d, angle), stated = static_cast<double>(d->flush_residue());
            std::printf("%zu sections, radius 1 - %g, angle %-4g exact tail %-9zu residue stated %-10.3g after the tail %-10.3g a part of %.3g\n", K, inside,
                        angle, d->tail_frames(), stated, held, held / stated);
            worst[K > 1] = std::fmax(worst[K > 1], held / stated);
        }
}
int main() {
    _mm_setcsr(_mm_getcsr() | 0x8040);
    double worst[2] = {0, 0};
    go<1>(worst);
    go<8>(worst);
    std::printf("the largest part of the stated residue left after the exact tail: one section %.3g, eight %.3g\n", worst[0], worst[1]);
}
