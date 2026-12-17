// Copyright 2026 Timothy Place
//
// A queue of 48 items against one of 64: a count's low bits name its slot only where the capacity
// is a power of two.
// @relation(CAT-QUEUE-005, scope=line)
// Expect: catenae: a queue's capacity is a power of two

#include <cstddef>
#include <cstdint>

#include "catenae/queue.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_capacity = 64;
#else
    constexpr std::size_t k_capacity = 48;
#endif
    static_assert(catenae::queue<std::uint32_t, k_capacity>::capacity == k_capacity, "the type is formed");

} // namespace cf
