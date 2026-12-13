//
// Copyright 2026 Timothy Place

// The residual suppressor's clamps over a frame of bins, one bin a NaN: C++ gives the NaN back.

#include <cstdio>
#include <limits>

template <typename T>
__attribute__((noinline)) void clamp(T* g, int n, T floor) {
    for (int k = 0; k < n; ++k) {
        const T x = g[k];
        g[k]      = x < floor ? floor : (x > T(1) ? T(1) : x);
    }
}


template <typename T>
__attribute__((noinline)) T upper(T x) {
    return x > T(1) ? T(1) : x;
}


template <typename T>
void run(const char* name) {
    T g[129];
    for (T& v : g) {
        v = T(0.5);
    }
    volatile T nan = std::numeric_limits<T>::quiet_NaN();
    g[40]          = nan;
    clamp(g, 129, T(0.1));
    std::printf("%s: the gain's clamp of a NaN %g, x > 1 ? 1 : x of a NaN %g\n", name, double(g[40]),
                double(upper<T>(nan)));
}


int main() {
    run<float>("float");
    run<double>("double");
}
