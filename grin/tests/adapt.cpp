// Copyright 2026 Timothy Place
#include "grin/adapt.h"

#include <cstdlib>
namespace {
    void require(bool ok) noexcept {
        if (!ok) {
            std::abort();
        }
    }
} // namespace
int main() {
    using namespace grin;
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
