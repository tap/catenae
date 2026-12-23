// Copyright 2026 Timothy Place
#include "grin/foundation.h"
#if GRIN_AUDIT && defined(_MSC_VER)
#include <intrin.h>
#endif

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        namespace {
            bool valid(const byte* data, std::size_t size, std::size_t position) noexcept {
                return position <= size && (size == 0U || data != nullptr);
            }

            word load(const byte* p) noexcept {
                return (word{p[0]} << 24U) | (word{p[1]} << 16U) | (word{p[2]} << 8U) | word{p[3]};
            }
        } // namespace

        diagnostic reader::read(word& out) noexcept {
            const auto start = position;
            if (!valid(source.data, source.size, start)) {
                return {status::invalid_storage, start};
            }
            if (source.size - start < sizeof(word)) {
                return {status::truncated, start};
            }
            out = load(source.data + start);
            position += sizeof(word);
            return {status::ok, start};
        }

        diagnostic writer::write(word value) noexcept {
            const auto start = position;
            if (!valid(destination.data, destination.size, start)) {
                return {status::invalid_storage, start};
            }
            if (destination.size - start < sizeof(word)) {
                return {status::no_space, start};
            }
            auto* const p = destination.data + start;
            p[0]          = static_cast<byte>(value >> 24U);
            p[1]          = static_cast<byte>(value >> 16U);
            p[2]          = static_cast<byte>(value >> 8U);
            p[3]          = static_cast<byte>(value);
#if GRIN_AUDIT
            // Only an internal invariant can trap. Bad external extents return above.
            if (load(p) != value) {
#if defined(_MSC_VER)
                __debugbreak();
#else
                __builtin_trap();
#endif
            }
#endif
            position += sizeof(word);
            return {status::ok, start};
        }

        diagnostic writer::written(bytes& out) const noexcept {
            if (!valid(destination.data, destination.size, position)) {
                return {status::invalid_storage, position};
            }
            out = {destination.data, position};
            return {status::ok, position};
        }

    } // inline namespace
} // namespace grin
