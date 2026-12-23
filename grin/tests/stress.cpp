// Copyright 2026 Timothy Place
#include <cstdlib>

#include "grin/framing.h"
#include "grin/interface.h"
namespace {
    using namespace grin;
    void require(bool ok) {
        if (!ok) {
            std::abort();
        }
    }
    // Intentionally exponential oracle, restricted to five tokens and five characters.
    bool oracle(bytes pattern, bytes text) {
        if (!pattern.size) {
            return !text.size;
        }
        const bytes tail{pattern.data + 1, pattern.size - 1};
        if (pattern.data[0] == '*' && oracle(tail, text)) {
            return true;
        }
        if (!text.size) {
            return false;
        }
        const bytes rest{text.data + 1, text.size - 1};
        if (pattern.data[0] == '*') {
            return oracle(pattern, rest);
        }
        return (pattern.data[0] == '?' || pattern.data[0] == text.data[0]) && oracle(tail, rest);
    }
    bytes spell(byte* buf, word code, word base) {
        constexpr byte alphabet[] = "ab?*";
        buf[0]                    = '/';
        std::size_t used          = 1;
        while (code) {
            --code;
            buf[used++] = alphabet[code % base];
            code /= base;
        }
        return {buf, used};
    }
    void patterns() {
        byte a[6]{}, b[6]{};
        for (word i = 1; i <= 1364; ++i) {
            const auto p = spell(a, i, 4);
            for (word j = 1; j <= 62; ++j) {
                const auto  path = spell(b, j, 2);
                descriptor  entry{path, {}, operation::invoke};
                std::size_t idx = 99;
                matches     result{&idx, 1, 0};
                const auto  found = resolve(&entry, 1, {p, {}, {}}, result);
                if (oracle(p, path)) {
                    require(found == resolution::ok && result.used == 1 && idx == 0);
                }
                else {
                    require(found == resolution::unknown && !result.used && idx == 99);
                }
            }
        }
    }
    void mutate() {
        word       seed = 0x5041434b;
        const auto next = [&seed]() {
            seed = 1664525U * seed + 1013904223U;
            return seed;
        };
        byte           data[128]{}, scratch[64]{};
        level          levels[4]{};
        constexpr byte valid[] = {'#', 'b', 'u', 'n', 'd', 'l', 'e', 0, 0,   0,   0, 0, 0, 0, 0, 1,
                                  0,   0,   0,   12,  '/', 'a', 0,   0, ',', 'i', 0, 0, 0, 0, 0, 1};
        for (word i = 0; i < 20000; ++i) {
            for (auto& v : data) {
                v = static_cast<byte>(next() >> 24U);
            }
            std::size_t size = next() % 129;
            if (i % 2 == 0) {
                size = sizeof valid;
                for (std::size_t j = 0; j < size; ++j) {
                    data[j] = valid[j];
                }
                data[(next() >> 8U) % size] ^= static_cast<byte>(1U << ((next() >> 16U) % 8));
            }
            const bytes input{data, size};
            const auto  accepted = validate(input, {levels, 4});
            message     m{};
            if (decode(input, m)) {
                require(static_cast<bool>(accepted));
                arguments it{m};
                argument  arg{};
                for (std::size_t j = 0; j < m.tags.size; ++j) {
                    require(static_cast<bool>(it.next(arg)));
                }
                require(!it.remaining.payload.size);
            }
            for (auto mode : {framing::slip, framing::length}) {
                framer f{};
                f.mode   = mode;
                f.buffer = {scratch, sizeof scratch};
                for (std::size_t j = 0; j < size;) {
                    const auto s = f.advance({data + j, size - j});
                    require(s.consumed && s.consumed <= size - j && s.packet.size <= sizeof scratch);
                    if (s.state == progress::closed) {
                        break;
                    }
                    j += s.consumed;
                }
            }
        }
    }
} // namespace
int main() {
    patterns();
    mutate();
}
