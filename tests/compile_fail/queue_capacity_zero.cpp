// Copyright 2026 Timothy Place
//
// A queue of no items against a queue of one: with no slot every push would drop, and the rule of
// a power of two does not speak of zero, so a capacity of zero is refused by a message of its own.
// @relation(CAT-QUEUE-005, scope=line)
// Expect: catenae: a queue holds at least one item

#include <cstddef>
#include <cstdint>

#include "catenae/queue.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_capacity = 1;
#else
    constexpr std::size_t k_capacity = 0;
#endif
    static_assert(catenae::queue<std::uint32_t, k_capacity>::capacity == k_capacity, "the type is formed");

} // namespace cf
