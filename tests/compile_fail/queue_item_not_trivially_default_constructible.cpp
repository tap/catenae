// Copyright 2026 Timothy Place
//
// A queue of an item whose default constructor is the user's, against one whose is trivial: its
// state would not be plain storage, empty when all zero. The item is trivially copyable, asserted
// below, so its default constructor is the one condition it breaks.
// @relation(CAT-QUEUE-005, scope=line)
// Expect: catenae: a queue carries a trivially default constructible item

#include <cstdint>
#include <type_traits>

#include "catenae/queue.h"

namespace cf {

    struct event {
#ifdef CATENAE_CF_CONTROL
        std::uint32_t frame;
#else
        std::uint32_t frame = 0;
#endif
        float value;
    };

    static_assert(std::is_trivially_copyable<event>::value, "only its default constructor is the defect");
    static_assert(catenae::queue<event, 16>::capacity == 16, "the type is formed");

} // namespace cf
