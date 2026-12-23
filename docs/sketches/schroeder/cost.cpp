// Copyright 2026 Timothy Place
// Isolate the arithmetic and delay traffic. No tiny-value clearing in this comparison.
template <bool Direct>
struct line {
    float    w[112], x[Direct ? 112 : 1];
    unsigned at;
    void     run(const float* in, float* out, float g) {
        for (unsigned i = 0; i < 80; ++i) {
            const float v = in[i];
            if constexpr (Direct) {
                out[i] = x[at] + g * (v - w[at]);
                w[at]  = out[i];
                x[at]  = v;
            }
            else {
                out[i] = g * v + w[at];
                w[at]  = v - g * out[i];
            }
            at = at == 111 ? 0 : at + 1;
        }
    }
};
extern "C" __attribute__((noinline)) void one(line<false>& l, const float* x, float* y, float g) {
    l.run(x, y, g);
}
extern "C" __attribute__((noinline)) void two(line<true>& l, const float* x, float* y, float g) {
    l.run(x, y, g);
}
extern "C" int direct_q15(short x, short prev, short y, short g) {
    int v = (static_cast<int>(x) - y) * g;
    int r = prev + v / 32768;
    return r > 32767 ? 32767 : r < -32768 ? -32768 : r;
}
#ifndef TARGET_ONLY
#include <chrono>
#include <cmath>
#include <cstdio>
int main() {
    line<false> a{};
    line<true>  b{};
    float       x[80]{}, y[80]{}, z[80]{};
    double      worst[2]{}, err = 0.;
    using clock = std::chrono::steady_clock;
    for (int k = 0; k < 10000; ++k) {
        for (int i = 0; i < 80; ++i)
            x[i] = static_cast<float>(((k * 80 + i) * 73 % 251 - 125) / 125.);
        auto t = clock::now();
        one(a, x, y, .85f);
        auto u = clock::now();
        two(b, x, z, .85f);
        auto   v       = clock::now();
        double times[] = {std::chrono::duration<double, std::nano>(u - t).count(),
                          std::chrono::duration<double, std::nano>(v - u).count()};
        for (int j = 0; j < 2; ++j)
            if (times[j] > worst[j])
                worst[j] = times[j];
        for (int i = 0; i < 80; ++i)
            if (std::abs(y[i] - z[i]) > err)
                err = std::abs(y[i] - z[i]);
    }
    std::printf("one/two max %.0f %.0f ns, delta %.9g\n", worst[0], worst[1], err);
}
#endif
