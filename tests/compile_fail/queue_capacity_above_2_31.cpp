// Copyright 2026 Timothy Place
//
// A queue of 2^32 items against one of 2^31: two counts modulo 2^32 tell a full queue from an empty
// one only up to 2^31, and a std::size_t holds the first only where it is wider than 32 bits.
// Requires: CMAKE_SIZEOF_VOID_P=8
// @relation(CAT-QUEUE-005, scope=line)
// Expect: catenae: a queue holds at most 2\^31 items

#include <cstddef>
#include <cstdint>

#include "catenae/queue.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_capacity = std::size_t{0x80000000u};
#else
    constexpr std::size_t k_capacity = std::size_t{0x80000000u} * 2u;
#endif
    static_assert(catenae::queue<std::uint8_t, k_capacity>::capacity == k_capacity, "the type is formed");

} // namespace cf
