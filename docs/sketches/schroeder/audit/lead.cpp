// Copyright 2026 Timothy Place
// Independent design probes. See docs/audits/2026-12-22-schroeder-design.md.
#include "catenae/autocorrelation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>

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

void rails(int g) {
    int past = 0;
    int out = 0;
    std::int64_t wide = 0;
    for (int i = 0; i <= 24; ++i) {
        const int x = (i % 2 == 1 || i == 24) ? 32767 : -32768;
        const std::int64_t p = std::int64_t{g} * (x - out);
        require(std::abs(p) <= INT32_MAX);
        wide = 32768LL * past + p;
        out = std::clamp(static_cast<int>(std::floor(wide / 32768. + .5)), -32768, 32767);
        past = x;
    }
    require(wide > INT32_MAX);
    std::printf("rails %d: %lld\n", g, static_cast<long long>(wide));

    // Start at rest, feed one word, then silence. A nonzero cycle is reachable.
    past = out = 0;
    for (int i = 0; i < 50; ++i) {
        const int x = i == 0 ? 16 : 0;
        out = past + static_cast<int>(std::round(g * (x - out) / 32768.));
        past = x;
    }
    require(out != 0);
    std::printf("silence %d: %d words after 49 zeros\n", g, out);
}

void tail() {
    const double g = std::nextafter(1., 0.);
    const double q = std::ceil((std::log(1e-6) - std::log1p(g)) / std::log(g));
    require(q * 112 > UINT32_MAX);
    require(q * 256 > static_cast<double>(UINT64_MAX));
    std::printf("tail: %.0f echoes, 112*q %.6g, 256*q %.6g\n", q, 112*q, 256*q);

    // One impulse, then a coefficient sign change. Sum only emitted energy.
    double prev = 0;
    double y = 0;
    double energy = 0;
    for (int i = 0; i < 64; ++i) {
        const double x = i == 0 ? 1. : 0.;
        const double gain = i == 0 ? .85 : -.85;
        y = prev + gain * (x - y);
        energy += y*y;
        prev = x;
    }
    require(energy > 10.);
    std::printf("live replacement: %.6f output energy for unit input\n", energy);
}

// Compare chronological pair enumeration with the public analyzer in two channels.
template <std::size_t Hop>
void finite() {
    using meter = catenae::autocorrelation<catenae::q15, 2, 319, Hop, 320>;
    const meter a{};
    std::array<std::int16_t, 640> input{};
    for (std::size_t i = 0; i < 320; ++i) {
        input[2*i] = -32768;
        input[2*i+1] = i % 2 ? 32767 : -32768;
    }
    typename meter::state st{};
    a.analyze(st, {input.data(), 14});
    a.analyze(st, {input.data()+14, input.size()-14});
    for (std::size_t k = 0; k < 320; ++k) {
        for (std::size_t c = 0; c < 2; ++c) {
            std::int64_t sum = 0;
            for (std::size_t i = 0; i+k < 320; ++i) {
                sum += std::int64_t{input[2*i+c]} * input[2*(i+k)+c];
            }
            require(a.result(st)[c][k] == sum);
        }
    }
    std::printf("stereo hop %zu: %zu bytes\n", Hop, sizeof(st));
}

template <std::size_t K, std::size_t Hop>
void cost() {
    using meter = catenae::autocorrelation<catenae::q15, 1, K, Hop, 320>;
    std::printf("mono lag %zu hop %zu: %zu bytes, %zu products per second\n",
                K, Hop, sizeof(typename meter::state), (K+1)*320*16000/Hop);
}

} // namespace

int main() {
    rails(20316);
    rails(27853);
    tail();
    finite<80>();
    finite<160>();
    cost<112,80>();
    cost<112,160>();
    cost<319,80>();
    cost<319,160>();
}
