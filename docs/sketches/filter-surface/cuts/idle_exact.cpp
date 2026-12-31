// Copyright 2026 Timothy Place
// Whether a section that passes its input is exact under the compiler and flags this program is built with: an
// order N asked in the spec of a type of four sections against the same order in the type of its own sections,
// bit for bit, over 140,000 frames of noise and 60,000 of silence, in which the tail is flushed to zero, orders
// 1 to 8, a high-pass at 20 Hz and a low-pass at 1 kHz, at rest and through two ramps of the cutoff at that order
// (to five times it over 1,024 frames, and back). A frame that is a zero of the other sign is counted apart.
// The designers are built with contraction off, as the library's compiled core is; the stages by the flags given.
//
//   ./build.sh TREE OUT/idle_exact idle_exact.cpp && OUT/idle_exact
//   CONTRACT=-ffp-contract=fast ./build.sh TREE OUT/idle_exact_fma idle_exact.cpp -mfma && OUT/idle_exact_fma
//   CXX=clang++-18 CONTRACT= ./build.sh TREE OUT/idle_exact_clang idle_exact.cpp -mfma && OUT/idle_exact_clang
#include "candidates.h"
#include "cuts_support.h"
using namespace cuts;

static bool same(const void* a, const void* b, std::size_t bytes) {
    return std::memcmp(a, b, bytes) == 0;
}

struct count {
    long cases = 0, differing_cases = 0, frames = 0, differing_frames = 0, zeros = 0;
    double largest = 0;
    template <typename V>
    void add(const std::vector<V>& a, const std::vector<V>& b) {
        ++cases;
        long d = 0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (a[i] != b[i]) {
                ++d;
                largest = std::max(largest, std::fabs(double(a[i]) - double(b[i])));
            }
            else if (!same(&a[i], &b[i], sizeof(V))) {
                ++zeros;
            }
        }
        frames += long(a.size());
        differing_frames += d;
        differing_cases += d != 0;
    }
    void print(const char* format, const char* what) const {
        std::printf("%-6s %-58s %3ld cases, %ld frames: %ld cases and %ld frames differ, by %.3g at most; %ld frames "
                    "are a zero of the other sign\n",
                    format, what, cases, frames, differing_cases, differing_frames, largest, zeros);
    }
};

constexpr std::size_t n = 200000, first = 60000, second = 130000;

/// A candidate over `x`, its design `a`, then `b` from `first`, then `a` again from `second`, the ramp `r`.
template <typename V, std::size_t K, form F>
std::vector<V> candidate(const std::array<cd::biquad_row<V>, K>& a, const std::array<cd::biquad_row<V>, K>& b,
                         const std::vector<V>& x, std::uint32_t r) {
    order_ramp<V, K, 1, F> stage{a, r};
    auto st = std::make_unique<typename order_ramp<V, K, 1, F>::state>();
    stage.reset(*st);
    std::vector<V> y(x.size());
    for (std::size_t i = 0; i < x.size(); i += 40) {
        if (i == first) {
            stage.set_design(b, r);
        }
        if (i == second) {
            stage.set_design(a, r);
        }
        stage.run(*st, x.data() + i, y.data() + i, 40);
    }
    return y;
}

template <typename T, typename D, typename V>
std::vector<V> library(const D& a, const D& b, const std::vector<V>& x) {
    T stage{a};
    auto st = std::make_unique<typename T::state>();
    typename T::workspace w{};
    stage_traits<T>::reset(stage, *st);
    std::vector<V> y(x.size());
    for (std::size_t i = 0; i < x.size(); i += 40) {
        if (i == first) {
            stage.set_design(b);
        }
        if (i == second) {
            stage.set_design(a);
        }
        stage.run(*st, w, span<const V>(x.data() + i, 40), span<V>(y.data() + i, 40));
    }
    return y;
}

struct counts {
    count rest, ramped, plain, bridge, direct, ahead, cancelled;
};

template <typename S, std::size_t N>
void order(counts& c) {
    using V = storage_t<S>;
    constexpr std::size_t K = (N + 1) / 2;
    std::vector<V> x = noise<S>(n, 0.5, 7);
    std::fill(x.begin() + 140000, x.end(), V{});
    for (const double f : {20.0 / 48000, 1000.0 / 48000}) {
        const int hp = f < 0.001;
        const auto wide = butterworth_design<S, 8>::from_spec(bq(f, hp, N));
        const auto wide2 = butterworth_design<S, 8>::from_spec(bq(5 * f, hp, N));
        const auto own = butterworth_design<S, N>::from_spec(bq(f, hp, 0));
        const auto own2 = butterworth_design<S, N>::from_spec(bq(5 * f, hp, 0));
        c.rest.add(library<biquad<S, 1, 4>, biquad_design<S, 4>, V>(*wide, *wide, x),
                   library<biquad<S, 1, K>, biquad_design<S, K>, V>(*own, *own, x));
        c.ramped.add(library<ramped_biquad<S, 1, 4>, ramped_biquad_design<S, 4>, V>({*wide, 1024}, {*wide2, 1024}, x),
                     library<ramped_biquad<S, 1, K>, ramped_biquad_design<S, K>, V>({*own, 1024}, {*own2, 1024}, x));
        c.plain.add(candidate<V, 4, form::plain>(wide->table(), wide2->table(), x, 1024),
                    candidate<V, K, form::plain>(own->table(), own2->table(), x, 1024));
        c.bridge.add(candidate<V, 4, form::bridge>(wide->table(), wide2->table(), x, 1024),
                     candidate<V, K, form::bridge>(own->table(), own2->table(), x, 1024));
        c.direct.add(candidate<V, 4, form::direct>(wide->table(), wide2->table(), x, 1024),
                     candidate<V, K, form::direct>(own->table(), own2->table(), x, 1024));
        c.ahead.add(candidate<V, 4, form::ahead>(wide->table(), wide2->table(), x, 1024),
                    candidate<V, K, form::ahead>(own->table(), own2->table(), x, 1024));
        // The first-order row as two poles where the order is the spec's, against the plain row of the type's own.
        c.cancelled.add(candidate<V, 4, form::plain>(cancelled(wide->table()), cancelled(wide2->table()), x, 1024),
                        candidate<V, K, form::plain>(own->table(), own2->table(), x, 1024));
    }
}

template <typename S>
void format(const char* name) {
    counts c;
    order<S, 1>(c);
    order<S, 2>(c);
    order<S, 3>(c);
    order<S, 4>(c);
    order<S, 5>(c);
    order<S, 6>(c);
    order<S, 7>(c);
    order<S, 8>(c);
    c.rest.print(name, "biquad, at rest");
    c.ramped.print(name, "ramped_biquad, two ramps of the cutoff");
    c.plain.print(name, "candidates.h plain, the same two ramps");
    c.bridge.print(name, "candidates.h bridge");
    c.direct.print(name, "candidates.h direct");
    c.ahead.print(name, "candidates.h ahead");
    c.cancelled.print(name, "first-order rows cancelled against the plain row");
}

int main() {
    flush_to_zero();
#if defined(__clang__)
    std::printf("clang %s", __clang_version__);
#else
    std::printf("g++ %s", __VERSION__);
#endif
#if defined(__FMA__)
    std::printf(", -mfma");
#endif
#if defined(__FP_FAST_FMA)
    std::printf(", fused multiply-adds formed across statements (__FP_FAST_FMA)");
#endif
    std::puts("");
    format<float>("float");
    format<double>("double");
}
