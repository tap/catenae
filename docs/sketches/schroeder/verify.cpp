// Copyright 2026 Timothy Place
// Standalone verification of the public stage. No test framework required.
#include <complex>
#include <cstdio>
#include <cstdlib>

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
    void require(bool ok) {
        if (!ok) {
            std::abort();
        }
    }

    template <typename S, std::size_t M>
    void verify(S gain) {
        using section = catenae::schroeder_allpass<S, 2, M>;
        using traits  = catenae::stage_traits<section>;
        static_assert(traits::opted_in && traits::is_in_place && !traits::has_exact_latency);
        auto result = section::from_spec({gain});
        require(result.has_value());
        const auto&                    filter = *result;
        typename section::state        state{};
        typename section::workspace    work{};
        constexpr std::size_t          frames = 1024;
        std::array<S, 2 * frames>      input{}, output{};
        std::array<double, 2 * frames> ref{};
        for (std::size_t i = 0; i < 2 * frames; ++i) {
            input[i] = static_cast<S>((static_cast<int>((i * 73) % 251) - 125) / 125.);
            ref[i]   = static_cast<double>(gain) * (static_cast<double>(input[i]) - (i >= 2 * M ? ref[i - 2 * M] : 0.))
                     + (i >= 2 * M ? static_cast<double>(input[i - 2 * M]) : 0.);
        }
        traits::reset(filter, state);
        require(filter.run(state, work, input, output) == frames);
        require(filter.run(state, work, {}, {}) == 0);
        traits::reset(filter, state);
        std::size_t start = 0;
        while (start < frames) {
            auto n     = std::min(frames - start, 1 + start % 31);
            auto block = catenae::span<S>(input.data() + 2 * start, n * 2);
            require(filter.run(state, work, block, block) == n);
            start += n;
        }
        for (std::size_t i = 0; i < 2 * frames; ++i) {
            require(std::memcmp(&output[i], &input[i], sizeof(S)) == 0);
            require(std::abs(static_cast<double>(output[i]) - ref[i])
                    < 256 * static_cast<double>(std::numeric_limits<S>::epsilon()));
        }
        const auto   latency = filter.latency();
        const double g       = gain;
        for (int k = 0; k <= 512; ++k) {
            double delay = M * (1 - g * g) / (1 + g * g + 2 * g * std::cos(k * 3.141592653589793 / 512));
            require(std::abs(delay - static_cast<double>(latency.nominal))
                    <= static_cast<double>(latency.deviation) + 1.e-8);
        }
        std::array<S, 2> zero{}, sample{};
        for (std::size_t i = 0; i < filter.tail_frames() + M; ++i) {
            require(filter.run(state, work, zero, sample) == 1);
            for (S v : sample) {
                if (i >= filter.practical_tail_frames()) {
                    require(std::abs(static_cast<double>(v)) <= 1.e-6);
                }
                if (i >= filter.tail_frames()) {
                    require(std::abs(v) <= S{});
                }
            }
        }
    }

    // Check magnitude and phase slope from the actual impulse response.
    // For H(w) = sum h[n] exp(-i w n), group delay is Re(sum n h[n] exp(-i w n) / H).
    template <typename S>
    void spectrum(S gain) {
        constexpr std::size_t delay = 7;
        using section               = catenae::schroeder_allpass<S, 1, delay>;
        const auto made             = section::from_spec({gain});
        require(made.has_value());
        typename section::state     st{};
        typename section::workspace ws{};
        catenae::stage_traits<section>::reset(*made, st);
        std::array<S, 2048> y{S{1}};
        require(made->run(st, ws, y, y) == y.size());
        const double g = static_cast<double>(gain);
        for (int i = 0; i <= 128; ++i) {
            const double         w = i * 3.141592653589793 / 128.;
            std::complex<double> h{}, first{};
            for (std::size_t n = 0; n < y.size(); n += delay) {
                const auto time = static_cast<double>(n);
                const auto v    = static_cast<double>(y[n]) * std::polar(1., -w * time);
                h += v;
                first += time * v;
            }
            const double tau       = delay * (1. - g * g) / (1. + g * g + 2. * g * std::cos(delay * w));
            const double tolerance = std::is_same_v<S, float> ? 2.e-6 : 1.e-12;
            require(std::abs(std::abs(h) - 1.) <= tolerance);
            require(std::abs((first / h).real() - tau) <= tolerance * (1. + tau));
        }
    }

    template <typename S>
    void suite() {
        using section = catenae::schroeder_allpass<S, 1, 112>;
        for (S v : {S{1}, S{-1}, std::nextafter(S{1}, S{}), std::numeric_limits<S>::infinity(),
                    std::numeric_limits<S>::quiet_NaN()}) {
            require(!section::from_spec({v}));
        }
        for (double g : {-.85, -.5, 0., .5, .85}) {
            spectrum(static_cast<S>(g));
        }
        for (double g : {-.99, -.85, -.62, 0., .5, .62, .85, .99}) {
            verify<S, 1>(static_cast<S>(g));
            verify<S, 32>(static_cast<S>(g));
            verify<S, 112>(static_cast<S>(g));
        }
    }
} // namespace

int main() {
#if defined(__SSE__)
    _mm_setcsr((_mm_getcsr() & ~0x8040u) | (CATENAE_FLUSH_TO_ZERO ? 0x8040u : 0u));
#endif
    suite<float>();
    suite<double>();
    std::puts("Passed: design, traits, recurrence, split, reset, in-place, spectrum, group delay and both tails");
}
