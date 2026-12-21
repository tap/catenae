// Copyright 2026 Timothy Place
// Design evidence only. Run from the root as described in docs/design/schroeder.md.
#include "catenae/autocorrelation.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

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

// Same window, different history. The largest absolute nonzero lag changes.
template <typename S>
void boundary() {
    using meter = catenae::autocorrelation<S, 1, 3, 2, 4>;
    using sample = typename meter::value_type;
    const std::array<sample, 4> before{0, -3, 0, 3};
    const std::array<sample, 4> window{1, 0, 1, 0};
    const meter a{};
    typename meter::state stream{};
    typename meter::state replay{};
    a.analyze(stream, before);
    a.analyze(stream, window);
    a.analyze(replay, window);
    const auto& r = a.result(stream)[0];
    const auto& f = a.result(replay)[0];
    require(r[0] == 2 && r[1] == 3 && r[2] == 1 && r[3] == 0);
    require(f[0] == 2 && f[1] == 0 && f[2] == 1 && f[3] == 0);
}

// Check reset and replay against a finite sum, including partial startup windows.
template <std::size_t Hop>
void speech_window() {
    using meter = catenae::autocorrelation<catenae::q15, 1, 112, Hop, 320>;
    std::array<std::int16_t, 960> input{};
    for (std::size_t i = 0; i < input.size(); ++i) {
        input[i] = static_cast<std::int16_t>(static_cast<int>((i * 7919) % 65536) - 32768);
    }
    const meter a{};
    for (std::size_t end = Hop; end <= input.size(); end += Hop) {
        typename meter::state state{};
        const std::size_t start = end > 320 ? end - 320 : 0;
        for (std::size_t i = start; i < end; ++i) {
            a.analyze(state, {input.data() + i, 1});
        }
        require(a.results_ready(state) == (end - start) / Hop);
        for (std::size_t k = 0; k <= 112; ++k) {
            std::int64_t sum = 0;
            for (std::size_t i = start + k; i < end; ++i) {
                sum += static_cast<std::int64_t>(input[i]) * input[i - k];
            }
            require(a.result(state)[0][k] == sum);
        }
    }
}

// Direct and normalized forms, compared to the closed-form impulse response.
template <std::size_t M>
void impulse(double g) {
    std::array<double, M> x_old{}, y_old{}, u{};
    const double s = std::sqrt(1 - g * g);
    double energy = 0;
    double echo = 1 - g * g;
    for (std::size_t n = 0; n < 256 * M; ++n) {
        const std::size_t i = n % M;
        const double x = n == 0 ? 1. : 0.;
        const double y = x_old[i] + g * (x - y_old[i]);
        const double expected = n == 0 ? g : (i == 0 ? echo : 0.);
        require(std::abs(y - expected) < 1e-13);
        require(std::abs(y - (g * x + s * u[i])) < 1e-13);
        energy += y * y;
        if (n && !i) {
            echo *= -g;
        }
        u[i] = s * x - g * u[i];
        x_old[i] = x;
        y_old[i] = y;
    }
    require(std::abs(energy - 1.) < 1e-12);
}

} // namespace

int main() {
    boundary<double>();
    boundary<catenae::q15>();
    speech_window<80>();
    speech_window<160>();
    for (double g : {-.85, -.62, 0., .62, .85}) {
        impulse<1>(g);
        impulse<32>(g);
        impulse<112>(g);
    }
    std::puts("Passed: lag ranking, finite replay, impulse response and energy.");
}
