// Copyright 2026 Timothy Place
#include "grin/foundation.h"
extern "C" bool probe(grin::byte*, std::size_t, grin::word) noexcept;

int main() {
    if (probe(nullptr, 4, 1U)) {
        return 1;
    }
    for (std::size_t n = 0; n <= 5; ++n) {
        grin::byte data[5]{};
        const bool ok = probe(data, n, 0x01234567U);
        if (ok != (n >= 4U) || data[4] != 0U) {
            return 2;
        }
        constexpr grin::byte expected[] = {1, 35, 69, 103};
        for (std::size_t i = 0; i < 4U; ++i) {
            if (data[i] != (ok ? expected[i] : 0U)) {
                return 3;
            }
        }
    }
    return 0;
}
