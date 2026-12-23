// Copyright 2026 Timothy Place
#ifndef GRIN_EMBEDDED_MAILBOX_H
#define GRIN_EMBEDDED_MAILBOX_H
#include <atomic>

#include "links.h"
namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        namespace embedded {
            // One producer, one consumer. Host-coherent storage. The consumer owns
            // the packet until pop. Use two independent mailboxes for duplex traffic.
            template <std::size_t Capacity>
            class mailbox {
                static_assert(Capacity > 0 && Capacity <= 0x7ffffffcU && Capacity % 4 == 0);
                static_assert(std::atomic<word>::is_always_lock_free);
                std::atomic<word> m_length{0};
                byte              m_data[Capacity]{};
                binding           m_sender{};
                time_tag          m_stamp{};

              public:
                [[nodiscard]] bool publish(binding source, time_tag arrival, bytes packet) noexcept {
                    if (!source.matches(source) || !packet.data || !packet.size || packet.size % 4
                        || packet.size > Capacity || m_length.load(std::memory_order_acquire)) {
                        return false;
                    }
                    for (std::size_t i = 0; i < packet.size; ++i) {
                        m_data[i] = packet.data[i];
                    }
                    m_sender = source;
                    m_stamp  = arrival;
                    m_length.store(static_cast<word>(packet.size), std::memory_order_release);
                    return true;
                }
                [[nodiscard]] bool front(received& out) const noexcept {
                    const auto n = m_length.load(std::memory_order_acquire);
                    if (!n) {
                        return false;
                    }
                    out = {m_sender, m_stamp, {progress::packet, n, {m_data, n}}, Capacity - n};
                    return true;
                }
                // Consumer only, after successful front and the last read of its packet.
                void pop() noexcept {
                    m_length.store(0, std::memory_order_release);
                }
            };
        } // namespace embedded
    }
} // namespace grin
#endif
