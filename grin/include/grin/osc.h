// Copyright 2026 Timothy Place
#ifndef GRIN_OSC_H
#define GRIN_OSC_H
#include "grin/foundation.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif

        using time_tag                      = std::uint64_t;
        inline constexpr time_tag immediate = 1;
        struct limits {
            std::size_t packet      = 1024;
            std::size_t address     = 64;
            std::size_t tags        = 32;
            std::size_t array_depth = 4;
            std::size_t elements    = 32;
            bool        extensions  = true;
            bool        arrays      = true;
        };

        struct argument {
            char     tag;
            time_tag bits; // Numeric wire bits. Zero for payload-free tags.
            bytes    data; // Unpadded text or blob, excluding NUL and length.
        };
        struct message {
            bytes path;
            bytes tags; // Excludes comma.
            bytes payload;
        };

        enum class fault : byte {
            none,
            invalid_storage,
            no_space,
            truncated,
            malformed,
            unsupported,
            limit,
            earlier_child
        };
        struct result {
            fault              code;
            std::size_t        offset;
            constexpr explicit operator bool() const noexcept {
                return code == fault::none;
            }
        };

        [[nodiscard]] result encode(storage destination, bytes path, const argument* args, std::size_t count,
                                    bytes& out, limits bounds = {}) noexcept;
        [[nodiscard]] result decode(bytes packet, message& out, limits bounds = {}) noexcept;
        // Iterate a validated message. The caller keeps the packet immutable.
        struct arguments {
            message              remaining;
            [[nodiscard]] result next(argument& out) noexcept;
        };

        struct level {
            bytes       remaining;
            time_tag    date;
            std::size_t offset;
        };
        struct workspace {
            level*      stack;
            std::size_t depth;
        };
        // Caller-provided workspace bounds the entire active bundle path.
        // Flatten to borrowed messages only after full validation. Retain the
        // enclosing bundle offset because siblings may share the same date.
        struct dated_message {
            message     value;
            time_tag    date;
            std::size_t group;
            std::size_t depth;
        };
        struct traversal {
            dated_message* data;
            std::size_t    capacity;
            std::size_t    used;
        };
        [[nodiscard]] result inspect(bytes packet, workspace scratch, traversal& out, limits bounds = {}) noexcept;
        [[nodiscard]] result validate(bytes packet, workspace scratch, limits bounds = {}) noexcept;
        [[nodiscard]] result bundle(storage destination, time_tag date, const bytes* packets, std::size_t count,
                                    workspace scratch, bytes& out, limits bounds = {}) noexcept;

    } // inline namespace
} // namespace grin
#endif // GRIN_OSC_H
