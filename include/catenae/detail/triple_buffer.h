/// @file triple_buffer.h
/// @brief The triple buffer a `mailbox` is, and an `exchange` two of: one value, the newest wins.
///
/// Each side owns a slot and swaps it with the one in the middle through one atomic word, so a
/// value is never read while it is written and neither side waits. The buffer refuses nothing of
/// its `T`: what holds it says what it carries, a mailbox a value that owns all it refers to.
///
/// The two swaps of the middle word order more than the slots. What the posting thread wrote
/// before a post, anywhere, is seen by the take that collects it, and what the taking thread read
/// or wrote before a take is done before the post that is given the slot that take left.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_TRIPLE_BUFFER_H
#define CATENAE_DETAIL_TRIPLE_BUFFER_H

#include <array>
#include <atomic>
#include <cstdint>
#include <new>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// One value from one thread to one other: the newest wins, nobody waits.
    template <typename T>
    class triple_buffer {
      public:
        /// Empty: a constant constructor, so a static one is in .bss with no start-up code.
        constexpr triple_buffer() noexcept = default;

        /// The posting thread, and only it. Never waits; a value not yet taken is replaced. The
        /// value, `T(from)`, begins its lifetime in a slot by placement new, and a take reads it
        /// through `std::launder` (DEV-013, CAT-MAILBOX-003). `from` is a `T`, or what a `T` is
        /// made of where making it in its slot saves a copy.
        template <typename From>
        void post(const From& from) noexcept {
            // The value begins its lifetime in the poster's slot (assignment could not, for a
            // T with no trivial default constructor), then that slot becomes the middle one.
            ::new (static_cast<void*>(m_slots[m_poster].bytes)) T(from);
            const std::uint32_t was = m_middle.exchange(to_middle(m_poster) | k_fresh, std::memory_order_acq_rel);
            m_poster                = middle_of(was); // the old middle slot is the poster's now
        }

        /// The taking thread, and only it. If a value has arrived since the last take, calls
        /// `apply(value)` and returns true; otherwise returns false. Never waits.
        template <typename Apply>
        bool take(Apply&& apply) noexcept {
            if ((m_middle.load(std::memory_order_acquire) & k_fresh) == 0u) {
                return false;
            }
            const std::uint32_t was    = m_middle.exchange(to_middle(taker_of(m_taker)), std::memory_order_acq_rel);
            const std::uint32_t newest = middle_of(was); // the newest slot is the taker's now
            m_taker                    = to_taker(newest);
            apply(*std::launder(static_cast<const T*>(static_cast<const void*>(m_slots[newest].bytes))));
            return true;
        }

        /// Empty again. Only while neither side runs.
        void reset() noexcept {
            m_middle.store(0u, std::memory_order_release);
            m_poster = 0u;
            m_taker  = 0u;
        }

      private:
        // The three slots are a permutation of 0, 1 and 2, counted round a ring of three with a
        // compare rather than a division. Each is stored so that all zero is the arrangement at
        // rest (the poster's slot 0, the middle 1, the taker's 2), and a static buffer is in
        // .bss: the poster's index as itself, the middle's as the slot before it, the taker's
        // as the slot after it. Above the middle's index, a bit says it holds a value no take
        // has seen.
        static constexpr std::uint32_t k_slot_bits = 3u;
        static constexpr std::uint32_t k_fresh     = 4u;

        static constexpr std::uint32_t after(std::uint32_t slot) noexcept {
            return slot == 2u ? 0u : slot + 1u;
        }

        static constexpr std::uint32_t before(std::uint32_t slot) noexcept {
            return slot == 0u ? 2u : slot - 1u;
        }

        static constexpr std::uint32_t to_middle(std::uint32_t slot) noexcept {
            return before(slot);
        }

        static constexpr std::uint32_t middle_of(std::uint32_t word) noexcept {
            return after(word & k_slot_bits);
        }

        static constexpr std::uint32_t to_taker(std::uint32_t slot) noexcept {
            return after(slot);
        }

        static constexpr std::uint32_t taker_of(std::uint32_t stored) noexcept {
            return before(stored);
        }

        /// Room for one T, its lifetime begun by a post.
        struct slot {
            alignas(T) unsigned char bytes[sizeof(T)];
        };

        std::array<slot, 3>        m_slots{};     // whose each is, the indices say
        std::atomic<std::uint32_t> m_middle{0u};  // a word of its own, shared by both sides
        std::uint32_t              m_poster = 0u; // touched by the posting thread only
        std::uint32_t              m_taker  = 0u; // touched by the taking thread only
    };

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_TRIPLE_BUFFER_H
