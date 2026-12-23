// Copyright 2026 Timothy Place
// Standalone implementation audit. The boundary examples target e755b60.
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>

#include "catenae/schroeder_allpass.h"

#if defined(__SSE__)
#include <xmmintrin.h>
#endif

CATENAE_BEGIN_NAMESPACE
void check_failed(check) noexcept {
    std::abort();
}
CATENAE_END_NAMESPACE

namespace {

    template <typename S, std::size_t M>
    unsigned check_delay() {
        using section = catenae::schroeder_allpass<S, 1, M>;
        std::mt19937 gen(117);
        unsigned     accepted = 0;
        for (unsigned i = 0; i < 200000; ++i) {
            const long double u = static_cast<long double>(gen()) / gen.max();
            const auto v    = static_cast<S>((i % 2 == 1 ? -1.L : 1.L) * (i % 4 >= 2 ? 1.L - std::exp(-20.L * u) : u));
            const auto made = section::from_spec({v});
            if (!made) {
                continue;
            }
            const long double a     = std::abs(v);
            const auto        lo    = M * (1.L - a) / (1.L + a);
            const auto        hi    = M * (1.L + a) / (1.L - a);
            const auto        bound = made->latency();
            const long double dc    = bound.nominal;
            if (!(dc - bound.deviation <= lo && dc + bound.deviation >= hi)) {
                std::abort();
            }
            ++accepted;
        }
        return accepted;
    }


    void steady_input(float x) {
        using section   = catenae::schroeder_allpass<float, 1, 1>;
        const auto made = section::from_spec({-1.F + 64.F * std::numeric_limits<float>::epsilon()});
        if (!made) {
            std::puts("Near-unit gain refused");
            return;
        }
        section::state     st{};
        section::workspace ws{};
        catenae::stage_traits<section>::reset(*made, st);
        float y{};
        for (int j = 0; j < 5000000; ++j) {
            made->run(st, ws, {&x, 1}, {&y, 1});
        }
        std::printf("DC %.9g -> %.9g\n", static_cast<double>(x), static_cast<double>(y));
    }


#if defined(REPRODUCE_OLD_FLUSH)
    // Only for the original revision. On the repaired revision this precondition
    // is enforced by the check handler and the registered test traps the check.
    void composed_tail() {
        using section = catenae::schroeder_allpass<double, 1, 32>;
        const auto a  = section::from_spec({.999998});
        if (!a) {
            std::puts("Long design refused");
            return;
        }
        auto                      pair = *a | *a;
        decltype(pair)::state     st{};
        decltype(pair)::workspace ws{};
        pair.reset(st);
        // A white-box shortcut to the counter boundary after a silent stream.
        // These 16 frames would cross it only for a composed tail above UINT32_MAX.
        st.flushed = 0xfffffff0u;
        std::array<double, 16> dst{};
        const auto             before = pair.flush_remaining(st, catenae::tail::exact);
        const auto             n      = pair.flush(st, ws, dst, catenae::tail::exact);
        const auto             after  = pair.flush_remaining(st, catenae::tail::exact);
        std::printf("Exact tail %zu + %zu = %zu, %zu left before %zu frames and %zu after\n", a->tail_frames(),
                    a->tail_frames(), pair.tail_frames(), before, n, after);
    }

#endif
} // namespace


int main() {
#if defined(__SSE__)
    _mm_setcsr((_mm_getcsr() & ~0x8040u) | (CATENAE_FLUSH_TO_ZERO ? 0x8040u : 0u));
#endif
    const unsigned accepted = check_delay<float, 1>() + check_delay<float, 112>() + check_delay<float, 14913080>()
                              + check_delay<double, 1>() + check_delay<double, 112>() + check_delay<double, 14913080>();
    std::printf("%u accepted designs cover both delay extrema\n", accepted);
    steady_input(1.F);
    steady_input(.1F);
#if defined(REPRODUCE_OLD_FLUSH)
    composed_tail();
#endif
}
