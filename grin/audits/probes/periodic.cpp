// Copyright 2026 Timothy Place
// Integer remainders at exact powers of two give a reference independent of fmod.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

#include "grin/adapt.h"
namespace {
    void check(bool ok) {
        if (!ok) {
            std::abort();
        }
    }
    unsigned exact(float step, int lo, int hi) {
        unsigned   count = 0;
        const auto lower = static_cast<float>(lo) * step;
        const auto upper = static_cast<float>(hi) * step;
        const auto width = hi - lo;
        for (int i = -201; i <= 201; ++i) {
            for (auto mode : {grin::cycle::wrap, grin::cycle::fold}) {
                const auto period = mode == grin::cycle::wrap ? width : width * 2;
                int        offset = ((i - lo) % period + period) % period;
                if (offset > width) {
                    offset = period - offset;
                }
                float result{};
                check(grin::periodic(static_cast<float>(i) * step, lower, upper, mode, result));
                check(!grin::differs(result, static_cast<float>(lo + offset) * step) && grin::finite(result));
                ++count;
            }
        }
        return count;
    }
    float draw(std::mt19937& engine) {
        float value{};
        do {
            const auto bits = static_cast<grin::word>(engine());
            static_assert(sizeof value == sizeof bits);
            std::memcpy(&value, &bits, sizeof value);
        } while (!grin::finite(value));
        return value;
    }
    void check_interval(float value, float lower, float upper) {
        for (auto mode : {grin::cycle::wrap, grin::cycle::fold}) {
            float result{};
            check(grin::periodic(value, lower, upper, mode, result) && grin::finite(result));
            check(result >= lower && (mode == grin::cycle::fold ? result <= upper : result < upper));
            if (value >= lower && (mode == grin::cycle::fold ? value <= upper : value < upper)) {
                check(std::memcmp(&value, &result, sizeof value) == 0);
            }
        }
    }
} // namespace

int main() {
    unsigned count = 0;
    for (int exponent = -149; exponent <= 120; exponent += 3) {
        for (int lo = -7; lo < 7; ++lo) {
            for (int hi = lo + 1; hi <= 7; ++hi) {
                count += exact(std::ldexp(1.F, exponent), lo, hi);
            }
        }
    }
    std::mt19937 engine(0x67da704U);
    for (unsigned i = 0; i < 1000000U; ++i) {
        float lo = draw(engine);
        float hi = draw(engine);
        while (!grin::differs(lo, hi)) {
            hi = draw(engine);
        }
        if (lo > hi) {
            std::swap(lo, hi);
        }
        check_interval(draw(engine), lo, hi);
    }
    std::printf("%u exact wrap/fold results and 1000000 finite triples passed\n", count);
}
