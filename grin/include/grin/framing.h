// Copyright 2026 Timothy Place
#ifndef GRIN_FRAMING_H
#define GRIN_FRAMING_H
#include "grin/osc.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif

        enum class framing : byte { datagram, length, slip };
        enum class progress : byte { more, packet, discard, closed, invalid };
        struct step {
            progress    state;
            std::size_t consumed;
            bytes       packet;
        };
        struct framer {
            framing            mode;
            storage            buffer;
            std::size_t        used;
            word               expected;
            byte               header;
            bool               escape;
            bool               dropping;
            bool               closed;
            [[nodiscard]] step advance(bytes input) noexcept;

          private:
            step length_input(bytes input) noexcept;
            step slip_input(bytes input) noexcept;
            void slip_byte(byte c) noexcept;
        };
        [[nodiscard]] result frame(framing mode, bytes packet, storage output, bytes& out) noexcept;

        // Immutable borrowed bytes remain with this one writer until completion or abort.
        struct transmission {
            bytes              pending;
            [[nodiscard]] bool start(bytes input) noexcept {
                if (pending.size || !input.size || !input.data) {
                    return false;
                }
                pending = input;
                return true;
            }
            [[nodiscard]] bool consume(std::size_t n) noexcept {
                if (!pending.size || n > pending.size) {
                    return false;
                }
                if (n == pending.size) {
                    pending = {};
                }
                else {
                    pending = {pending.data + n, pending.size - n};
                }
                return true;
            }
            void abort() noexcept {
                pending = {};
            }
        };
    } // inline namespace
} // namespace grin
#endif // GRIN_FRAMING_H
