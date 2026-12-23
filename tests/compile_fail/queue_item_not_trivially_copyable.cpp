// Copyright 2026 Timothy Place
//
// A queue of an item whose copy assignment is the user's, against one whose is trivial: a push
// and a take copy an item as plain storage, which only a trivial copy is. The item is trivially
// default constructible, so this refusal's message prints and the default constructor's does not.
// @relation(CAT-QUEUE-005, scope=line)
// Expect: catenae: a queue carries a trivially copyable item

#include <cstdint>
#include <type_traits>

#include "catenae/queue.h"

namespace cf {

    struct event {
        std::uint32_t frame;
        float         value;
#ifndef CATENAE_CF_CONTROL
        event& operator=(const event& other) noexcept {
            frame = other.frame;
            value = -other.value; // a copy that is not the bytes
            return *this;
        }
#endif
    };

    static_assert(std::is_trivially_default_constructible<event>::value, "only its copy is the defect");
    static_assert(catenae::queue<event, 16>::capacity == 16, "the type is formed");

} // namespace cf
