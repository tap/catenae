// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange): what the exchange could be if it were
// written for the purpose and not over two public mailboxes. Two differences from
// exchange_sketch.h, each a finding of the sketch's and neither reachable through the public
// surface:
//
//   - the first mailbox's post says whether the value it replaced was never taken. The triple
//     buffer knows: its exchange of the middle word returns the "fresh" bit of what it replaced.
//     catenae::mailbox::post returns nothing, so sketch::reporting_mailbox below is that class's
//     text (include/catenae/mailbox.h at bec33a0) with that one bit returned and the view
//     assertion gone. A design replaced before it was taken is never read, so its storage is free
//     at once, without waiting for the audio thread.
//   - the acknowledgement is one atomic word, stored with release by the audio thread and loaded
//     with acquire by the control thread: a generation is one word, so the second mailbox's three
//     slots and its word carry nothing more.
//
//   sketch::reporting_exchange<T>     post() gives the generation and whether it replaced a design
//                                     never taken
//   sketch::reporting_slots<N>        the bookkeeping that uses it, with the guard the model found
//                                     it needs: no post 2^31 - 1 generations ahead of the release

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE_EXCHANGE_REPORTING_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE_EXCHANGE_REPORTING_H

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>

#include "exchange_sketch.h"

namespace sketch {
    inline namespace CATENAE_CHECKS_NAMESPACE {


        /// catenae::mailbox<T>, its post saying whether the value it replaced was never taken.
        template <typename T>
        class reporting_mailbox {
            static_assert(std::is_trivially_copyable<T>::value && std::is_trivially_destructible<T>::value,
                          "sketch: a mailbox carries a trivially copyable, trivially destructible value");
            static_assert(std::atomic<std::uint32_t>::is_always_lock_free, "sketch: lock-free 32-bit atomics");

          public:
            constexpr reporting_mailbox() noexcept = default;

            /// The posting thread, and only it. True where a value no take has seen was replaced:
            /// that value is the poster's again, and no take will ever see it. The value is made
            /// in its slot from `parts`, so a design and its generation are each copied once.
            template <typename... Parts>
            bool post(const Parts&... parts) noexcept {
                ::new (static_cast<void*>(m_slots[m_poster].bytes)) T{parts...};
                const std::uint32_t was = m_middle.exchange(to_middle(m_poster) | k_fresh, std::memory_order_acq_rel);
                m_poster                = middle_of(was);
                return (was & k_fresh) != 0u;
            }

            /// The taking thread, and only it.
            template <typename Apply>
            bool take(Apply&& apply) noexcept {
                if ((m_middle.load(std::memory_order_acquire) & k_fresh) == 0u) {
                    return false;
                }
                const std::uint32_t was    = m_middle.exchange(to_middle(taker_of(m_taker)), std::memory_order_acq_rel);
                const std::uint32_t newest = middle_of(was);
                m_taker                    = to_taker(newest);
                apply(*std::launder(static_cast<const T*>(static_cast<const void*>(m_slots[newest].bytes))));
                return true;
            }

            void reset() noexcept {
                m_middle.store(0u, std::memory_order_release);
                m_poster = 0u;
                m_taker  = 0u;
            }

          private:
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

            struct slot {
                alignas(T) unsigned char bytes[sizeof(T)];
            };

            std::array<slot, 3>        m_slots{};
            std::atomic<std::uint32_t> m_middle{0u};
            std::uint32_t              m_poster = 0u;
            std::uint32_t              m_taker  = 0u;
        };


        /// What a post gives: the generation, and whether the design it replaced was never taken.
        struct posted_as {
            std::uint32_t generation;
            bool          replaced;
        };


        /// sketch::exchange<T> written for the purpose: one triple buffer and one atomic word.
        template <typename T>
        class reporting_exchange {
            static_assert(catenae::holds_view<T>::value, "sketch: an exchange carries a design that holds a view");

          public:
            constexpr reporting_exchange() noexcept = default;

            posted_as post(const T& design) noexcept {
                const std::uint32_t generation = m_posted + 1u;
                const bool          replaced   = m_forward.post(design, generation);
                m_posted                       = generation;
                return posted_as{generation, replaced};
            }

            std::uint32_t posted() const noexcept {
                return m_posted;
            }

            std::uint32_t released() const noexcept {
                return m_released.load(std::memory_order_acquire);
            }

            template <typename Apply>
            bool take(Apply&& apply) noexcept {
                return m_forward.take([&](const carried& arrived) noexcept {
                    m_taken = arrived.generation;
                    apply(arrived.design);
                });
            }

            std::uint32_t taken() const noexcept {
                return m_taken;
            }

            void release() noexcept {
                if (m_taken != m_acknowledged) {
                    m_released.store(m_taken, std::memory_order_release);
                    m_acknowledged = m_taken;
                }
            }

            void reset_at(std::uint32_t first) noexcept {
                m_forward.reset();
                m_released.store(first, std::memory_order_release);
                m_posted       = first;
                m_taken        = first;
                m_acknowledged = first;
            }

          private:
            struct carried {
                T             design;
                std::uint32_t generation;
            };

            reporting_mailbox<carried> m_forward{};
            std::atomic<std::uint32_t> m_released{
                0u};                           // the acknowledgement: the audio thread stores, the control thread loads
            std::uint32_t m_posted       = 0u; // the control thread's
            std::uint32_t m_taken        = 0u; // the audio thread's
            std::uint32_t m_acknowledged = 0u; // the audio thread's
        };


        /// exchange_slots<N> for a post that reports: a slot whose design was replaced before it
        /// was taken is free at once. The control thread can then run any number of generations
        /// ahead of the audio thread, which the comparison of generations cannot follow past
        /// 2^31, so no slot is free while the last post is 2^31 - 1 generations past the release.
        template <std::size_t N>
        class reporting_slots {
            static_assert(N >= 2 && N <= 32, "sketch: 2 to 32 slots");

          public:
            static constexpr std::size_t none = N;

            constexpr reporting_slots() noexcept = default;

            void first_is(std::size_t slot, std::uint32_t generation = 0u) noexcept {
                m_generation.fill(0u);
                m_generation[slot] = generation;
                m_last             = generation;
                m_busy             = (std::uint32_t{1} << slot) ^ 1u;
            }

            std::size_t free_slot(std::uint32_t released) noexcept {
                for (std::size_t slot = 0; slot < N; ++slot) {
                    if (busy(slot) && generation_after(released, m_generation[slot])) {
                        m_busy ^= std::uint32_t{1} << slot;
                    }
                }
                if (m_last - released >= 0x7FFFFFFFu) {
                    return none; // the guard
                }
                for (std::size_t slot = 0; slot < N; ++slot) {
                    if (!busy(slot)) {
                        return slot;
                    }
                }
                return none;
            }

            template <typename T>
            std::size_t acquire(reporting_exchange<T>& through) noexcept {
                return free_slot(through.released());
            }

            template <typename T>
            std::uint32_t post(reporting_exchange<T>& through, std::size_t slot, const T& design) noexcept {
                const posted_as was = through.post(design);
                if (was.replaced) { // the design posted before this one was never taken: its slot is free
                    for (std::size_t other = 0; other < N; ++other) {
                        if (busy(other) && m_generation[other] == was.generation - 1u) {
                            m_busy ^= std::uint32_t{1} << other;
                        }
                    }
                }
                m_generation[slot] = was.generation;
                m_last             = was.generation;
                if (!busy(slot)) {
                    m_busy ^= std::uint32_t{1} << slot;
                }
                return was.generation;
            }

          private:
            bool busy(std::size_t slot) const noexcept {
                return (((m_busy ^ 1u) >> slot) & 1u) != 0u;
            }

            std::array<std::uint32_t, N> m_generation{};
            std::uint32_t                m_last = 0u; // the generation last posted
            std::uint32_t                m_busy = 0u;
        };


    } // namespace CATENAE_CHECKS_NAMESPACE
} // namespace sketch

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE_EXCHANGE_REPORTING_H
