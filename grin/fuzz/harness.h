// Copyright 2026 Timothy Place
#ifndef GRIN_FUZZ_HARNESS_H
#define GRIN_FUZZ_HARNESS_H
#include <cstdlib>
#include <cstring>

#include "grin/osc.h"

// Link one target per executable. The campaign build supplies the libFuzzer symbol name.
extern "C" int grin_fuzz_input(const std::uint8_t*, std::size_t);
namespace trial {
    using namespace grin;
    inline void check(bool pass) noexcept {
        if (!pass) {
            std::abort();
        }
    }
    inline bool same(bytes a, bytes b) noexcept {
        return a.size == b.size && (!a.size || !std::memcmp(a.data, b.data, a.size));
    }
    inline constexpr std::size_t maximum = 1024;
} // namespace trial
#endif
