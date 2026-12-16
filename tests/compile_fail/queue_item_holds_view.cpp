// Copyright 2026 Timothy Place
//
// A queue of an item that says it holds a view, against the same item that does not say so: the
// item would refer to storage the other thread may change, as a mailbox's value would.
// @relation(CAT-QUEUE-005, scope=line)
// Expect: catenae: a queue carries an item that owns what it refers to, not one that holds a view

#include <type_traits>

#include "catenae/queue.h"

namespace cf {

    /// An event that reads a table it does not own.
    struct event {
        const float* table;
        float        value;
    };

} // namespace cf

#ifndef CATENAE_CF_CONTROL
namespace catenae {

    template <>
    struct holds_view<cf::event> : std::true_type {};

} // namespace catenae
#endif

namespace cf {

    static_assert(catenae::queue<event, 4>::capacity == 4, "the type is formed");

} // namespace cf
