/// @file queue.h
/// @brief `queue<T, Capacity>`: every item, in order, from one thread to one other, nobody waiting.
///
/// A `queue<T, Capacity>` carries items from a producer thread to a consumer thread: MIDI's
/// packets from a receive interrupt to the audio thread, a control thread's events. It keeps
/// every item in order until it is full, and then drops the item that arrives and counts it;
/// neither side waits. It is a ring and two counts that wrap, Lamport's queue of one producer
/// and one consumer, and as a junction is, it is a configuration, here empty, and a state, a
/// plain aggregate that is empty when all zero, so a static one is in `.bss` with no start-up
/// code. It joins no chain. It assumes one thread on each side, an interrupt handler counting as
/// one, and an item that owns everything it refers to: a `T` that says it holds a view
/// (`holds_view<T>`) does not compile, as a mailbox's does not.
///
/// | Contract |                                                                                     |
/// |----------|-------------------------------------------------------------------------------------|
/// | Item     | `T`, trivially copyable and trivially default constructible, owning all it refers to |
/// | Sides    | one producer thread, one consumer thread; an interrupt handler counts as a thread   |
/// | Capacity | `Capacity` items, a power of two, at most 2^31                                      |
/// | State    | the ring and three 32-bit words; at rest all zero, which is empty                   |
/// | Waits    | never: a push into a full queue drops its item and counts it                        |
/// | Order    | items are taken in the order they were pushed, none lost until it is full           |
/// | Refuses  | a capacity or an item outside these, at compile time, each by a message of its own  |
/// | Limits   | an item that points at storage and does not say so; a `pop` no `front` gave an item |
/// |          | for; a message of several items, of which a full queue drops some                   |
///
/// A `pop` follows a `front` that gave an item, once for that item. Nothing checks it at either
/// check level: a `pop` with no such `front` before it discards an item the consumer never read
/// or, where none is held, takes the count of items taken past the count of items kept, and the
/// next item pushed is kept and never seen.
///
/// Its requirements, @reqref{CAT-QUEUE-001} to @reqref{CAT-QUEUE-008}, are in
/// `requirements/queue.sdoc`, its limits @reqref{CAT-QUEUE-006} to @reqref{CAT-QUEUE-008}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_QUEUE_H
#define CATENAE_QUEUE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/namespace.h"
#include "catenae/table_view.h"

CATENAE_BEGIN_NAMESPACE


/// Every item, in order, from one producer thread to one consumer thread; a push into a full
/// queue drops its item and counts it, and nobody waits.
template <typename T, std::size_t Capacity>
class queue {
    // Six refusals, each with a message of its own. Each assertion asks its own condition and no
    // other, so one condition broken is one assertion failed. A capacity of zero passes the test of
    // a power of two by itself, 0 & (0 - 1) being 0: the guard there only says so, and changes no
    // message.
    static_assert(std::is_trivially_copyable<T>::value,
                  "catenae: a queue carries a trivially copyable item, so a push and a take copy plain storage");
    static_assert(std::is_trivially_default_constructible<T>::value,
                  "catenae: a queue carries a trivially default constructible item, so its state is plain "
                  "storage, empty when all zero");
    static_assert(!holds_view<T>::value,
                  "catenae: a queue carries an item that owns what it refers to, not one that holds a view");
    static_assert(Capacity != 0, "catenae: a queue holds at least one item");
    static_assert(Capacity == 0 || (Capacity & (Capacity - 1)) == 0, "catenae: a queue's capacity is a power of two");
    static_assert(Capacity <= 0x80000000u, "catenae: a queue holds at most 2^31 items");

    static constexpr std::uint32_t k_capacity = static_cast<std::uint32_t>(Capacity);
    static constexpr std::uint32_t k_mask     = k_capacity - 1u;

  public:
    using value_type                      = T;        ///< what it carries
    static constexpr std::size_t capacity = Capacity; ///< the items it holds, a power of two

    /// The ring and the words its two sides share: plain storage, at rest all zero, which is empty.
    struct state {
        std::array<T, Capacity> ring;    ///< item n at n % Capacity
        std::uint32_t           head;    ///< items pushed and kept, wrapping; the producer's
        std::uint32_t           tail;    ///< items taken, wrapping; the consumer's
        std::uint32_t           dropped; ///< items dropped, the queue full, wrapping; the producer's
    };

    /// The producer's thread, and only it. Keeps `item` and returns true, or, when the queue is
    /// full, drops it, counts it and returns false. Never waits. An item is dropped alone: where a
    /// message is several items, the consumer can take the start of one and then the end of it or
    /// of the next with nothing where the dropped items were, and only this return and `dropped`
    /// say so.
    bool push(state& st, const T& item) const noexcept {
        const std::uint32_t head = detail::atomic_load_relaxed(st.head);
        const std::uint32_t tail = detail::atomic_load_acquire(st.tail); // the slot it freed is free
        if (head - tail == k_capacity) {
            detail::atomic_store_relaxed(st.dropped, detail::atomic_load_relaxed(st.dropped) + 1u);
            return false;
        }
        st.ring[head & k_mask] = item;
        detail::atomic_store_release(st.head, head + 1u); // the item before its count
        return true;
    }

    /// The consumer's thread, and only it: the oldest item, or null when the queue is empty. It
    /// stays the front, and its slot the consumer's, until `pop`. Never waits.
    const T* front(state& st) const noexcept {
        const std::uint32_t tail = detail::atomic_load_relaxed(st.tail);
        const std::uint32_t head = detail::atomic_load_acquire(st.head); // the item behind its count
        return head == tail ? nullptr : &st.ring[tail & k_mask];
    }

    /// The consumer's thread, and only it, after `front` gave an item, once for that item: the item
    /// is gone, and its slot the producer's again. That order is the caller's to keep, and nothing
    /// checks it at either check level. A `pop` that no `front` gave an item for discards the next
    /// item unread where one is held; where none is, it takes the count of items taken past the
    /// count of items kept, and the next item pushed is kept and never seen.
    void pop(state& st) const noexcept {
        detail::atomic_store_release(st.tail, detail::atomic_load_relaxed(st.tail) + 1u);
    }

    /// Either thread: the items dropped so far, modulo 2^32. Nothing clears it, so a rate is the
    /// difference of two readings. A consumer that gathers messages of several items reads it at
    /// each item while that item is the front, before its `pop`, its first reading compared with
    /// 0: where the count differs, the message being gathered is in doubt, and each that starts
    /// at that item or among the `Capacity` - 1 taken after it.
    std::uint32_t dropped(state& st) const noexcept {
        return detail::atomic_load_relaxed(st.dropped);
    }
};


CATENAE_END_NAMESPACE

#endif // CATENAE_QUEUE_H
