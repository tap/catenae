// Copyright 2026 Timothy Place
#ifndef GRIN_LITERAL_H
#define GRIN_LITERAL_H
#include "grin/foundation.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif

        namespace detail {
            constexpr bool literal_text(bytes path) noexcept {
                if (path.size < 2 || path.size > 64 || path.data[0] != '/') {
                    return false;
                }
                for (std::size_t i = 1; i < path.size; ++i) {
                    const auto c = path.data[i];
                    if (c == '/' && (i + 1U == path.size || path.data[i - 1U] == '/')) {
                        return false;
                    }
                    if (c < 33U || c > 126U || c == '#' || c == '*' || c == '?' || c == ',' || c == '[' || c == ']'
                        || c == '{' || c == '}') {
                        return false;
                    }
                }
                return true;
            }
        } // namespace detail
        constexpr bool literal(bytes path) noexcept {
            return path.data && detail::literal_text(path);
        }
    }
} // namespace grin
#endif
