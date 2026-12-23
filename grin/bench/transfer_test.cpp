// Copyright 2026 Timothy Place
#include "grin/foundation.h"
extern "C" bool probe(grin::byte*, std::size_t, grin::word*) noexcept;
int             main() {
    for (std::size_t n = 0; n <= 17U; ++n) {
        grin::byte           raw[19]{};
        grin::word           words[4]{};
        constexpr grin::word values[] = {0x80818283U, 0x84858687U, 0x88898a8bU, 0x8c8d8e8fU};
#if defined(GRIN_READ)
        for (unsigned i = 0; i < 16U; ++i) {
            raw[i + 1U] = static_cast<grin::byte>(128U + i);
        }
#else
        for (unsigned i = 0; i < 4U; ++i) {
            words[i] = values[i];
        }
#endif
        if (probe(raw + 1, n, words) != (n >= 16U) || raw[0] || raw[17] || raw[18]) {
            return 1;
        }
#if defined(GRIN_READ)
        for (unsigned i = 0; i < 4U; ++i) {
            if (words[i] != (n >= 16U ? values[i] : 0U)) {
                return 2;
            }
        }
#else
        for (unsigned i = 0; i < 16U; ++i) {
            if (raw[i + 1U] != (n >= 16U ? 128U + i : 0U)) {
                return 3;
            }
        }
#endif
    }
    return 0;
}
