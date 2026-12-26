// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir): a backing of scalars read as bins through a cast,
// which the sketch does not do. What the compiler says of the cast (it is built with
// -Wstrict-aliasing=1), whether the transform through it gives the bits of a transform over bins,
// and whether a store through the scalar's type is seen by a read through the bin's.

#include <cstdio>
#include <cstring>
#include <type_traits>
#include <vector>

#include "catenae/fft.h"

static_assert(sizeof(catenae::complex<float>) == 2 * sizeof(float), "two parts, no padding");
static_assert(alignof(catenae::complex<float>) == alignof(float), "a part's alignment");
static_assert(std::is_standard_layout<catenae::complex<float>>::value, "standard layout");
static_assert(sizeof(catenae::complex<double>) == 2 * sizeof(double), "two parts, no padding");
static_assert(alignof(catenae::complex<double>) == alignof(double), "a part's alignment");

constexpr std::size_t hop = 64;

__attribute__((noinline)) void forward_cast(float* slot) {
    constexpr auto plan = catenae::fft_plan<float>::of<2 * hop>();
    auto* const    bins = reinterpret_cast<catenae::complex<float>*>(slot);
    plan.forward(catenae::span<catenae::complex<float>, hop + 1>(bins, hop + 1));
}

__attribute__((noinline)) void forward_bins(catenae::complex<float>* slot) {
    constexpr auto plan = catenae::fft_plan<float>::of<2 * hop>();
    plan.forward(catenae::span<catenae::complex<float>, hop + 1>(slot, hop + 1));
}

// The store through the scalar's type, the read through the bin's: what type-based aliasing could reorder.
__attribute__((noinline)) float store_then_read(float* a, catenae::complex<float>* c) {
    c->re = 1.0f;
    *a    = 2.0f;
    return c->re;
}

int main() {
    std::vector<float>                   scalars(2 * (hop + 1));
    std::vector<catenae::complex<float>> bins(hop + 1);
    std::uint32_t                        s = 7;
    for (std::size_t n = 0; n < 2 * hop; ++n) {
        s ^= s << 13u;
        s ^= s >> 17u;
        s ^= s << 5u;
        scalars[n] = static_cast<float>(s >> 8u) / 8388608.0f - 1.0f;
    }
    std::memcpy(bins.data(), scalars.data(), scalars.size() * sizeof(float));
    forward_cast(scalars.data());
    forward_bins(bins.data());
    const bool same = std::memcmp(bins.data(), scalars.data(), scalars.size() * sizeof(float)) == 0;
    float      one[2] = {0.0f, 0.0f};
    const float read  = store_then_read(one, reinterpret_cast<catenae::complex<float>*>(one));
    std::printf("the transform through the cast: %s; a store through float* then a read through the bin: %g\n",
                same ? "the same bits" : "OTHER BITS", static_cast<double>(read));
    return same && read == 2.0f ? 0 : 1;
}
