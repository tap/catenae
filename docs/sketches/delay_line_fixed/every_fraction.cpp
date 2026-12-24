// Throwaway (docs/sketches/delay_line_fixed): how far Hermite's four Q1.30 weights are from Keys'
// values, in Q1.30's last bit, summed over the four, at every one of the 2^32 fractions a design
// can hold. CAT-DELAY-LINE-027's bounds are this sum times the input's peak and the half bit of the
// one rounding. The weights are the library's; Keys' are in double, within 1e-6 of a bit. Four
// threads, about three minutes of processor time.
//
//   cmake -S . -B build && cmake --build build --target catenae
//   g++ -std=c++17 -O3 -ffp-contract=off -pthread -Iinclude -Ibuild/generated/include
//       docs/sketches/delay_line_fixed/every_fraction.cpp -o build/every_fraction
//   build/every_fraction
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

#include "catenae/line.h"

struct largest {
    double        sum      = 0.0;
    std::uint32_t fraction = 0;
};

static double distance(std::uint32_t q) {
    const auto                  w = catenae::delay_weights<catenae::q31, catenae::delay_read::hermite>(1u, q).weights;
    const double                f = std::ldexp(static_cast<double>(q), -32);
    const std::array<double, 4> keys{(f - 1.0) * f * f, (((4.0 - (3.0 * f)) * f) + 1.0) * f,
                                     (((3.0 * f) - 5.0) * f * f) + 2.0, (((2.0 - f) * f) - 1.0) * f};
    double                      sum = 0.0;
    for (std::size_t j = 0; j < 4u; ++j) {
        sum += std::fabs(static_cast<double>(w[j]) - std::ldexp(keys[j], 29));
    }
    return sum;
}

int main() {
    std::array<largest, 4>   found{};
    std::vector<std::thread> threads;
    for (std::uint64_t t = 0; t < 4u; ++t) {
        threads.emplace_back([t, &found] {
            largest most;
            for (std::uint64_t q = t << 30u; q < (t + 1u) << 30u; ++q) {
                const double sum = distance(static_cast<std::uint32_t>(q));
                if (sum > most.sum) {
                    most = largest{sum, static_cast<std::uint32_t>(q)};
                }
            }
            found[t] = most;
        });
    }
    largest most;
    for (std::size_t t = 0; t < 4u; ++t) {
        threads[t].join();
        most = found[t].sum > most.sum ? found[t] : most;
    }
    std::printf("the largest sum over 2^32 fractions: %.6f of 2^-30, at %u / 2^32\n", most.sum, most.fraction);
}
