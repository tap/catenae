// Copyright 2026 Timothy Place
#ifndef GRIN_EMBEDDED_LINKS_H
#define GRIN_EMBEDDED_LINKS_H
#include "grin/framing.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        namespace embedded {
            struct binding {
                word           peer;
                word           generation;
                constexpr bool matches(binding other) const noexcept {
                    return peer && generation && peer == other.peer && generation == other.generation;
                }
            };

            enum class granularity : byte { stream, atomic_packet };
            enum class completion : byte { progress, blocked, disconnected, error };
            enum class terminal : byte { sent, cancelled, expired, disconnected, error };
            struct release {
                word     token;
                terminal reason;
            };
            struct ticket {
                binding link;
                word    sequence;
            };
            struct offer {
                ticket id;
                bytes  data;
            };

            // Serialize all methods on a single owner. A ticket holds a hardware loan until ack.
            // Cancellation stops new work. It never invalidates a borrowed DMA descriptor.
            class sender {
                enum class phase : byte { idle, ready, loan, draining, finished };
                const binding     m_link;
                const granularity m_mode;
                transmission      m_tx{};
                time_tag          m_until{};
                release           m_result{};
                phase             m_state{};
                word              m_sequence{};
                std::size_t       m_issued{};
                bool              m_closed{};

                void finish(terminal reason) noexcept {
                    m_result.reason = reason;
                    m_tx.abort();
                    m_state = phase::finished;
                    if (reason != terminal::sent
                        && (m_mode == granularity::stream || reason == terminal::disconnected)) {
                        m_closed = true;
                    }
                }
                void halt(terminal reason) noexcept {
                    if (m_state == phase::loan) {
                        m_result.reason = reason;
                        m_state         = phase::draining;
                    }
                    else if (m_state == phase::ready) {
                        finish(reason);
                    }
                }

              public:
                constexpr sender(binding owner, granularity policy) noexcept
                : m_link(owner)
                , m_mode(policy) {}
                sender(const sender&)                       = delete;
                sender&            operator=(const sender&) = delete;
                [[nodiscard]] bool accept(binding caller, word token, bytes data, time_tag now,
                                          time_tag deadline) noexcept {
                    if (!m_link.matches(caller) || !token || deadline <= now || m_closed || m_state != phase::idle
                        || !m_tx.start(data)) {
                        return false;
                    }
                    m_result.token = token;
                    m_until        = deadline;
                    m_state        = phase::ready;
                    return true;
                }
                void cancel() noexcept {
                    halt(terminal::cancelled);
                }
                void disconnect() noexcept {
                    m_closed = true;
                    halt(terminal::disconnected);
                }
                void tick(time_tag now) noexcept {
                    if (now >= m_until) {
                        halt(terminal::expired);
                    }
                }
                [[nodiscard]] bool draining() const noexcept {
                    return m_state == phase::draining;
                }
                [[nodiscard]] bool disconnected() const noexcept {
                    return m_closed;
                }
                [[nodiscard]] std::size_t remaining() const noexcept {
                    return m_tx.pending.size;
                }
                [[nodiscard]] time_tag deadline() const noexcept {
                    return m_state == phase::ready || m_state == phase::loan ? m_until : 0;
                }
                [[nodiscard]] bool issue(time_tag now, std::size_t budget, offer& out) noexcept {
                    tick(now);
                    if (m_state != phase::ready || !budget
                        || (m_mode == granularity::atomic_packet && budget < m_tx.pending.size)) {
                        return false;
                    }
                    if (m_sequence == 0xffffffffU) {
                        m_closed = true;
                        finish(terminal::error);
                        return false;
                    }
                    ++m_sequence;
                    m_issued = budget < m_tx.pending.size ? budget : m_tx.pending.size;
                    out      = {{m_link, m_sequence}, {m_tx.pending.data, m_issued}};
                    m_state  = phase::loan;
                    return true;
                }
                // An acknowledgement asserts that the hardware no longer reads this span.
                [[nodiscard]] bool ack(ticket id, completion code, std::size_t n) noexcept {
                    if ((m_state != phase::loan && m_state != phase::draining) || !m_link.matches(id.link)
                        || m_sequence != id.sequence) {
                        return false;
                    }
                    if (code == completion::disconnected) {
                        m_closed = true;
                    }
                    if (draining()) {
                        finish(m_result.reason);
                    }
                    else if (code == completion::disconnected || code == completion::error) {
                        finish(code == completion::disconnected ? terminal::disconnected : terminal::error);
                    }
                    else if (code == completion::blocked && !n) {
                        m_state = phase::ready;
                    }
                    else if (code != completion::progress || !n || n > m_issued
                             || (m_mode == granularity::atomic_packet && n != m_issued) || !m_tx.consume(n)) {
                        finish(terminal::error);
                    }
                    else if (!remaining()) {
                        finish(terminal::sent);
                    }
                    else {
                        m_state = phase::ready;
                    }
                    return true;
                }
                [[nodiscard]] bool take(release& out) noexcept {
                    if (m_state != phase::finished) {
                        return false;
                    }
                    out     = m_result;
                    m_state = phase::idle;
                    return true;
                }
            };

            struct received {
                binding     link;
                time_tag    arrival;
                step        part;
                std::size_t available;
            };

            // A stream can produce at most one complete packet per call.
            // After a transport gap neither the old framing state nor the session can be reused.
            class stream {
                const binding m_owner;
                framer        m_reader{};

              public:
                constexpr stream(binding link, framing mode, storage scratch) noexcept
                : m_owner(link) {
                    m_reader.mode   = mode;
                    m_reader.buffer = scratch;
                    m_reader.closed = mode != framing::length && mode != framing::slip;
                }
                stream(const stream&)            = delete;
                stream& operator=(const stream&) = delete;
                void    disconnect() noexcept {
                    m_reader        = {};
                    m_reader.closed = true;
                }
                [[nodiscard]] received advance(binding source, time_tag arrival, bytes input, std::size_t budget,
                                               bool lost = false) noexcept {
                    if (!m_owner.matches(source)) {
                        return {source, arrival, {progress::invalid, 0, {}}, 0};
                    }
                    if (lost) {
                        disconnect();
                    }
                    if (input.size > budget) {
                        input.size = budget;
                    }
                    const auto part = m_reader.advance(input);
                    return {m_owner, arrival, part, m_reader.buffer.size - m_reader.used};
                }
            };

            // One length-prefixed packet per chip-select assertion. No trailing clocks or padding.
            [[nodiscard]] inline received spi(binding link, time_tag arrival, bytes transaction,
                                              bool truncated = false) noexcept {
                reader input{transaction, 0};
                word   n{};
                if (!link.matches(link) || truncated || !input.read(n) || !n || (n & 3U) || n > 0x7ffffffcU
                    || n != transaction.size - 4U) {
                    return {link, arrival, {progress::discard, transaction.size, {}}, 0};
                }
                return {link, arrival, {progress::packet, transaction.size, {transaction.data + 4, n}}, 0};
            }

            // lwIP raw UDP receive callback. The caller owns the chain and scratch.
            // Validate all segment lengths before writing. A one-segment borrow ends at pbuf_free.
            template <class Pbuf>
            [[nodiscard]] received udp(binding link, time_tag arrival, const Pbuf* head, storage scratch,
                                       std::size_t max_segments, bool truncated = false) noexcept {
                const auto     size = head ? static_cast<std::size_t>(head->tot_len) : 0;
                const received dropped{link, arrival, {progress::discard, size, {}}, 0};
                if (!link.matches(link) || truncated || !size || (size & 3U) || size > scratch.size || size > 65535U) {
                    return dropped;
                }
                auto left = size;
                for (auto* part = head; part; part = part->next) {
                    if (!max_segments || !part->payload || !part->len || part->tot_len != left || part->len > left) {
                        return dropped;
                    }
                    --max_segments;
                    left -= part->len;
                }
                if (left || (head->next && !scratch.data)) {
                    return dropped;
                }
                const byte* data = static_cast<const byte*>(head->payload);
                if (head->next) {
                    std::size_t used = 0;
                    for (auto* part = head; part; part = part->next) {
                        const auto* payload = static_cast<const byte*>(part->payload);
                        for (std::size_t i = 0; i < part->len; ++i) {
                            scratch.data[used++] = payload[i];
                        }
                    }
                    data = scratch.data;
                }
                return {link, arrival, {progress::packet, size, {data, size}}, scratch.size - size};
            }
        } // namespace embedded
    }
} // namespace grin
#endif
