// Copyright 2026 Timothy Place
#include "grin/foundation.h"

// The probes consume or emit exactly four contiguous words. Failure is atomic.
extern "C" bool probe(grin::byte* data, std::size_t size, grin::word* words) noexcept;
extern "C" bool probe(grin::byte* data, std::size_t size, grin::word* words) noexcept {
#if defined(GRIN_BATCH)
#if defined(GRIN_READ)
    grin::reader bulk{{data, size}, 0};
    return static_cast<bool>(bulk.read_words<4>(words));
#else
    grin::writer bulk{{data, size}, 0};
    return static_cast<bool>(bulk.write_words<4>(words));
#endif
#else
    if (size < 16U || data == nullptr || words == nullptr) {
        return false;
    }
#if !defined(GRIN_MANUAL)
#if defined(GRIN_READ)
    grin::reader cursor{{data, size}, 0};
#else
    grin::writer cursor{{data, size}, 0};
#endif
#endif
    for (std::size_t i = 0; i < 4U; ++i) {
#if defined(GRIN_MANUAL)
        auto* const p = data + i * 4U;
#if defined(GRIN_READ)
        words[i] = (grin::word{p[0]} << 24U) | (grin::word{p[1]} << 16U) | (grin::word{p[2]} << 8U) | grin::word{p[3]};
#else
        for (unsigned j = 0; j < 4U; ++j) {
            p[j] = static_cast<grin::byte>(words[i] >> (24U - 8U * j));
        }
#endif
#elif defined(GRIN_READ)
        if (!cursor.read(words[i])) {
            return false;
        }
#else
        if (!cursor.write(words[i])) {
            return false;
        }
#endif
    }
    return true;
#endif
}
