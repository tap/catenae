// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/fixed-ramp, R12): what a saturating section costs beside the library's,
// which wraps, as portable C++17 the library could hold. Built for the host it checks each against
// the exact section in 128 bits (-DHOST_CHECK); built for a Cortex-M it is a file of seven
// functions whose instructions `arm-none-eabi-objdump` counts. Not library code.
#include <cstdint>
#include <limits>

#include "catenae/detail/iir_fixed.h"

namespace cd = catenae::detail;

using j15 = std::int32_t;
using j31 = std::int64_t;

/// The library's q15 section, which wraps.
extern "C" __attribute__((noinline)) j15 wrap15(const j15* v, const std::int32_t* c) {
    return cd::iir_ladder<std::int16_t>::section(v[0], v[1], v[2], v[3], v[4], c[0], c[1], c[2], c[3], c[4]);
}

/// q15, saturating: the five products summed in 64 bits, each sum's signed overflow counted by
/// its sign bits; a net count other than zero is a value past 2^63, past the word either way.
extern "C" __attribute__((noinline)) j15 sat15(const j15* v, const std::int32_t* c) {
    std::uint64_t acc   = 0;
    int           carry = 0;
    for (int i = 0; i < 5; ++i) {
        const auto p = static_cast<std::uint64_t>(static_cast<std::int64_t>(c[i]) * v[i]);
        const std::uint64_t r = acc + p;
        if (((acc ^ r) & (p ^ r)) >> 63u) {
            carry += (p >> 63u) ? -1 : 1;
        }
        acc = r;
    }
    if (carry != 0) {
        return carry > 0 ? std::numeric_limits<j15>::max() : std::numeric_limits<j15>::min();
    }
    const std::int64_t y = cd::shift_toward_zero(cd::twos_complement<std::int64_t>(acc), 30);
    return y > std::numeric_limits<j15>::max() ? std::numeric_limits<j15>::max()
                                               : (y < std::numeric_limits<j15>::min() ? std::numeric_limits<j15>::min()
                                                                                      : static_cast<j15>(y));
}

/// The library's q31 section, which wraps.
extern "C" __attribute__((noinline)) j31 wrap31(const j31* v, const std::int32_t* c) {
    return cd::iir_ladder<std::int32_t>::section(v[0], v[1], v[2], v[3], v[4], c[0], c[1], c[2], c[3], c[4]);
}

/// q31, saturating: the library's exact products, their top 64 bits summed with each signed
/// overflow counted (five products of a joint anywhere in int64 can pass 2^95), the value / 2^30
/// inside int64 exactly when the count is zero and the top is inside [-2^61, 2^61).
extern "C" __attribute__((noinline)) j31 sat31(const j31* v, const std::int32_t* c) {
    std::uint64_t hi    = 0;
    std::uint64_t lo    = 0;
    int           carry = 0;
    const auto    add   = [&](std::uint64_t p) {
        const std::uint64_t r = hi + p;
        if (((hi ^ r) & (p ^ r)) >> 63u) {
            carry += (p >> 63u) ? -1 : 1;
        }
        hi = r;
    };
    for (int i = 0; i < 5; ++i) {
        const std::int64_t dh = cd::shift_right(v[i], 32);
        const auto         dl = static_cast<std::int64_t>(static_cast<std::uint64_t>(v[i]) & 0xffffffffu);
        const std::int64_t ph = static_cast<std::int64_t>(c[i]) * dh;
        const std::int64_t pl = static_cast<std::int64_t>(c[i]) * dl;
        add(static_cast<std::uint64_t>(ph));
        add(static_cast<std::uint64_t>(cd::shift_right(pl, 32)));
        lo += static_cast<std::uint64_t>(pl) & 0xffffffffu;
    }
    add(lo >> 32u);
    lo &= 0xffffffffu;
    const auto top = cd::twos_complement<std::int64_t>(hi);
    if (carry > 0 || (carry == 0 && top >= (std::int64_t{1} << 61))) {
        return std::numeric_limits<j31>::max();
    }
    if (carry < 0 || top < -(std::int64_t{1} << 61)) {
        return std::numeric_limits<j31>::min();
    }
    // The library's toward_zero(30) over (hi, lo).
    const auto fl = cd::twos_complement<std::int64_t>((hi << 2u) + (lo >> 30u));
    return top < 0 && (lo & 0x3fffffffu) != 0u ? fl + 1 : fl;
}

/// q15, saturating, with a coarse sum beside the library's: sum (c >> 18)(v >> 18) is within 2^53
/// of the exact sum / 2^36, so at or past 2^26 in size the value is past 2^61 (the word / 2^30) and
/// saturates by its sign, and below it the exact sum is under 2^63 and the 64-bit one is exact.
extern "C" __attribute__((noinline)) j15 sat15e(const j15* v, const std::int32_t* c) {
    std::uint64_t full = 0;
    std::int32_t  est  = 0;
    // Written out five times, as the library's section is.
#pragma GCC unroll 5
    for (int i = 0; i < 5; ++i) {
        full += static_cast<std::uint64_t>(static_cast<std::int64_t>(c[i]) * v[i]);
        est += cd::shift_right(c[i], 18) * cd::shift_right(v[i], 18);
    }
    if (est >= (1 << 26)) {
        return std::numeric_limits<j15>::max();
    }
    if (est <= -(1 << 26)) {
        return std::numeric_limits<j15>::min();
    }
    const std::int64_t y = cd::shift_toward_zero(cd::twos_complement<std::int64_t>(full), 30);
    return y > std::numeric_limits<j15>::max() ? std::numeric_limits<j15>::max()
                                               : (y < std::numeric_limits<j15>::min() ? std::numeric_limits<j15>::min()
                                                                                      : static_cast<j15>(y));
}

/// q31, saturating, the same way: sum (c >> 18)(v >> 50) is within 2^85 of the exact sum / 2^68,
/// so at or past 2^26 in size the value is past 2^93 and saturates, and below it the exact sum is
/// under 2^95 and the library's 96-bit one is exact; then the top 64 bits say whether the value /
/// 2^30 is inside int64.
extern "C" __attribute__((noinline)) j31 sat31e(const j31* v, const std::int32_t* c) {
    cd::wide_accumulator acc{0u, 0u};
    std::int32_t         est = 0;
#pragma GCC unroll 5
    for (int i = 0; i < 5; ++i) {
        acc.mac(c[i], v[i]);
        est += cd::shift_right(c[i], 18) * static_cast<std::int32_t>(cd::shift_right(v[i], 50));
    }
    if (est >= (1 << 26)) {
        return std::numeric_limits<j31>::max();
    }
    if (est <= -(1 << 26)) {
        return std::numeric_limits<j31>::min();
    }
    const auto top = cd::twos_complement<std::int64_t>(acc.hi + (acc.lo >> 32u));
    if (top >= (std::int64_t{1} << 61)) {
        return std::numeric_limits<j31>::max();
    }
    if (top < -(std::int64_t{1} << 61)) {
        return std::numeric_limits<j31>::min();
    }
    return acc.toward_zero(30);
}

#ifdef HOST_CHECK
#include <cstdio>
#include <random>

template <typename J>
J exact(const J* v, const std::int32_t* c) {
    __int128 a = 0;
    for (int i = 0; i < 5; ++i) a += static_cast<__int128>(c[i]) * v[i];
    __int128 y = a >= 0 ? a >> 30 : -((-a) >> 30);
    const __int128 hi = std::numeric_limits<J>::max(), lo = std::numeric_limits<J>::min();
    return static_cast<J>(y > hi ? hi : (y < lo ? lo : y));
}

int main() {
    std::mt19937_64 g(1);
    long            bad15 = 0, bad31 = 0, bad15e = 0, bad31e = 0, clipped15 = 0, clipped31 = 0;
    const long      n     = 20000000;
    for (long t = 0; t < n; ++t) {
        std::int32_t c[5];
        j15          v15[5];
        j31          v31[5];
        const int    mode = static_cast<int>(t % 4); // full range, the extremes, small, mixed
        for (int i = 0; i < 5; ++i) {
            const std::uint64_t r = g();
            c[i] = mode == 1 ? (r & 1 ? std::numeric_limits<std::int32_t>::max() : std::numeric_limits<std::int32_t>::min() + 1)
                             : static_cast<std::int32_t>(r);
            v15[i] = mode == 1 ? (r & 2 ? std::numeric_limits<j15>::max() : std::numeric_limits<j15>::min())
                               : (mode == 2 ? static_cast<j15>(static_cast<std::int32_t>(g()) >> 4) : static_cast<j15>(g()));
            v31[i] = mode == 1 ? (r & 2 ? std::numeric_limits<j31>::max() : std::numeric_limits<j31>::min())
                               : (mode == 2 ? static_cast<j31>(g()) >> 4 : static_cast<j31>(g()));
        }
        const j15 e15 = exact(v15, c);
        const j31 e31 = exact(v31, c);
        bad15 += sat15(v15, c) != e15;
        bad31 += sat31(v31, c) != e31;
        bad15e += sat15e(v15, c) != e15;
        bad31e += sat31e(v31, c) != e31;
        clipped15 += e15 == std::numeric_limits<j15>::max() || e15 == std::numeric_limits<j15>::min();
        clipped31 += e31 == std::numeric_limits<j31>::max() || e31 == std::numeric_limits<j31>::min();
    }
    std::printf("%ld cases: q15 %ld differ from the exact section (%ld saturate), q31 %ld (%ld saturate); "
                "with the coarse sum, q15 %ld and q31 %ld differ\n",
                n, bad15, clipped15, bad31, clipped31, bad15e, bad31e);
    return bad15 + bad31 + bad15e + bad31e != 0;
}
#endif
