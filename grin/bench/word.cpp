// Copyright 2026 Timothy Place
// Same public probe ABI, dynamic inputs and observable failure in both images.
#include "grin/foundation.h"

extern "C" bool probe(grin::byte* data, std::size_t size, grin::word value) noexcept;
extern "C" bool probe(grin::byte* data, std::size_t size, grin::word value) noexcept {
#ifdef GRIN_MANUAL
    if (size < 4U || data == nullptr) {
        return false;
    }
    data[0] = static_cast<grin::byte>(value >> 24U);
    data[1] = static_cast<grin::byte>(value >> 16U);
    data[2] = static_cast<grin::byte>(value >> 8U);
    data[3] = static_cast<grin::byte>(value);
    return true;
#else
    grin::writer output{{data, size}, 0};
    return static_cast<bool>(output.write(value));
#endif
}
