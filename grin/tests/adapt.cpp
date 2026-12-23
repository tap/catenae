// Copyright 2026 Timothy Place
#include "grin/adapt.h"

#include <cmath>
#include <cstdlib>
#include <limits>
namespace {
    void require(bool ok) noexcept {
        if (!ok) {
            std::abort();
        }
    }
    void periodic_edges() {
        using namespace grin;
        constexpr float hi = 1.e-20F;
        constexpr float lo = -1.F;
        float           result{};
        for (const auto mode : {cycle::wrap, cycle::fold}) {
            for (const float value : {lo, std::nextafter(lo, hi), -0.F, 0.F, std::nextafter(hi, lo)}) {
                require(periodic(value, lo, hi, mode, result) && !differs(result, value)
                        && std::signbit(result) == std::signbit(value));
            }
        }
        require(periodic(hi, lo, hi, cycle::wrap, result) && !differs(result, lo));
        require(periodic(hi, lo, hi, cycle::fold, result) && !differs(result, hi));
        const float above = std::nextafter(hi, 1.F);
        require(periodic(above, lo, hi, cycle::fold, result) && !differs(result, std::nextafter(hi, lo)));
        require(periodic(-above, -hi, -lo, cycle::fold, result) && !differs(result, std::nextafter(-hi, -lo)));
        // The distance from either endpoint loses the units digit at this magnitude.
        constexpr float far = 0x1p80F;
        require(periodic(far, 1.F, 4.F, cycle::wrap, result) && !differs(result, 1.F));
        require(periodic(-far, 1.F, 4.F, cycle::wrap, result) && !differs(result, 2.F));
        require(periodic(far, 1.F, 4.F, cycle::fold, result) && !differs(result, 4.F));
        require(periodic(-far, 1.F, 4.F, cycle::fold, result) && !differs(result, 2.F));
        constexpr float huge = std::numeric_limits<float>::max();
        require(periodic(huge, -huge, huge, cycle::wrap, result) && !differs(result, -huge));
        require(periodic(huge, -huge, huge, cycle::fold, result) && !differs(result, huge));
        require(periodic(0.F, -huge, -hi, cycle::fold, result) && !differs(result, -2.F * hi));
        constexpr auto inf = std::numeric_limits<float>::infinity();
        result             = 7.F;
        require(!periodic(0.F, lo, hi, static_cast<cycle>(255), result));
        require(!periodic(0.F, hi, lo, cycle::wrap, result));
        require(!periodic(0.F, lo, inf, cycle::fold, result));
        require(!periodic(0.F, -inf, hi, cycle::wrap, result));
        require(!periodic(std::numeric_limits<float>::quiet_NaN(), lo, hi, cycle::fold, result));
        require(!differs(result, 7.F));
    }
} // namespace
int main() {
    using namespace grin;
    periodic_edges();
    float        x = 1.F;
    std::int32_t i = 0;
    require(!exact_float(16777217, x) && !differs(x, 1.F));
    require(exact_float(16777216, x) && exact_integer(x, i) && i == 16777216);
    require(!exact_integer(2147483648.F, i) && !exact_integer(-0.5F, i));
    require(!exact_integer(std::numeric_limits<float>::infinity(), i));
    require(periodic(-1.F, 0.F, 4.F, cycle::wrap, x) && !differs(x, 3.F));
    require(periodic(4.F, 0.F, 4.F, cycle::wrap, x) && !differs(x, 0.F));
    require(periodic(-1.F, 0.F, 4.F, cycle::fold, x) && !differs(x, 1.F));
    require(periodic(4.F, 0.F, 4.F, cycle::fold, x) && !differs(x, 4.F));
    require(!periodic(1.F, 2.F, 2.F, cycle::fold, x));
    require(normalized_frequency(12000.F, 48000.F, x) && !differs(x, 0.5F));
    require(!normalized_frequency(24001.F, 48000.F, x));
    constexpr byte  p[] = "/a";
    const parameter gain{{p, 2}, unit::linear, 0, 1, 0, range_policy::reject, true};
    const auto      percent = [](float value, float& result_value) noexcept {
        result_value = value * 0.01F;
        return true;
    };
    require(transform(50.F, gain, percent, x) && !differs(x, 0.5F));
    require(!transform(150.F, gain, percent, x) && !differs(x, 0.5F));
}
