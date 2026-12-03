/// @file as_sample.h
/// @brief A 32-bit integer as a workload's sample type, for the fixed-point workloads' inputs.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_BENCH_ICOUNT_AS_SAMPLE_H
#define CATENAE_BENCH_ICOUNT_AS_SAMPLE_H

#include <cstdint>
#include <type_traits>

namespace catenae_bench {

    /// `v` as a `To`: a cast to a narrower sample, and `v` itself where the sample is 32 bits wide, so
    /// that no cast is useless on a target whose `std::int32_t` is `long`. The caller's `v` is one
    /// `To` holds.
    template <typename To>
    constexpr To as_sample(std::int32_t v) noexcept {
        if constexpr (std::is_same<To, std::int32_t>::value) {
            return v;
        }
        else {
            return static_cast<To>(v);
        }
    }

} // namespace catenae_bench

#endif // CATENAE_BENCH_ICOUNT_AS_SAMPLE_H
