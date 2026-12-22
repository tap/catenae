// Copyright 2026 Timothy Place
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

namespace sketch {
using byte = unsigned char;
using word = std::uint32_t;
using tick = std::uint64_t;
using size = std::size_t;
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
static_assert(std::numeric_limits<byte>::digits == 8 && std::numeric_limits<size>::digits >= 32);
struct view { const byte* p; size n; };

inline word read(const byte* p) noexcept {
    return word(p[0]) << 24 | word(p[1]) << 16 | word(p[2]) << 8 | p[3];
}
inline void put(byte* p, word v) noexcept {
    for (unsigned i = 0; i < 4; ++i) p[i] = byte(v >> (24 - i * 8));
}
inline word bits(float v) noexcept {
    word u;
    std::memcpy(&u, &v, 4);
    return u;
}
inline word bits(std::int32_t v) noexcept { return word(v); }
constexpr size pad(size n) noexcept { return (n + 3) & ~size(3); }

// A literal method, with its fixed type string, prepacked at translation time.
template<size N, class... T> struct method {
    static_assert(((std::is_same_v<T, float> || std::is_same_v<T, std::int32_t>) && ...));
    static_assert(sizeof...(T) <= 16 && N >= 3 && N <= 65);
    static constexpr size header = pad(N) + pad(2 + sizeof...(T));
    static constexpr size bytes = header + 4 * sizeof...(T);
    byte prefix[header]{};
    constexpr explicit method(const char (&path)[N]) noexcept {
        for (size i = 0; i < N; ++i) prefix[i] = byte(path[i]);
        size j = pad(N);
        prefix[j++] = ',';
        ((prefix[j++] = std::is_same_v<T, float> ? 'f' : 'i'), ...);
    }
    template<class... U>
    bool write(byte* p, size capacity, U... values) const noexcept {
        static_assert(std::is_same_v<method<N, U...>, method>, "wrong OSC signature");
        if (capacity < bytes) return false;
        std::memcpy(p, prefix, header);
        size pos = header;
        ((put(p + pos, bits(values)), pos += 4), ...);
        return true;
    }
    bool matches(view v) const noexcept {
        return v.n == bytes && std::memcmp(v.p, prefix, header) == 0;
    }
};
template<class... T, size N>
constexpr auto define(const char (&path)[N]) noexcept { return method<N, T...>(path); }

struct cursor {
    view v;
    bool skip(size n) noexcept {
        if (n > v.n) return false;
        v.p += n;
        v.n -= n;
        return true;
    }
    bool field(size n) noexcept {
        if (n > v.n || pad(n) > v.n) return false;
        for (size j = n; j < pad(n); ++j) if (v.p[j]) return false;
        return skip(pad(n));
    }
    bool string(view& out) noexcept {
        size i = 0;
        while (i < v.n && v.p[i]) {
            if (v.p[i] > 127) return false;
            ++i;
        }
        out = {v.p, i};
        return i < v.n && field(i + 1);
    }
};
struct message { view path, tags, data; };
// Structural validation only. Address pattern syntax belongs to dispatch.
inline bool decode(view v, message& out) noexcept {
    if (!v.n || v.n > 1024 || v.n % 4) return false;
    cursor c{v};
    message m{};
    if (!c.string(m.path) || !m.path.n || m.path.p[0] != '/' || m.path.n > 64 ||
        !c.string(m.tags) || !m.tags.n || m.tags.p[0] != ',' || m.tags.n > 17) return false;
    m.data = c.v;
    unsigned depth = 0;
    for (size i = 1; i < m.tags.n; ++i) {
        view tmp{};
        switch (m.tags.p[i]) {
        case 'i': case 'f': case 'c': case 'r': case 'm':
            if (!c.skip(4)) return false;
            break;
        case 'h': case 't': case 'd':
            if (!c.skip(8)) return false;
            break;
        case 'T': case 'F': case 'N': case 'I': break;
        case '[': if (++depth > 4) return false; break;
        case ']': if (!depth) return false; --depth; break;
        case 's': case 'S': if (!c.string(tmp)) return false; break;
        case 'b': {
            if (c.v.n < 4) return false;
            const word len = read(c.v.p);
            if (!c.skip(4) || !c.field(len)) return false;
            break;
        }
        default: return false;
        }
    }
    if (depth || c.v.n) return false;
    out = m;
    return true;
}

struct level { cursor rest; tick time; };
struct workspace { level stack[4]; };
inline bool validate(view v, workspace& w) noexcept {
    if (!v.n || v.n > 1024 || v.n % 4) return false;
    size depth = 0, count = 0;
    for (;;) {
        if (v.p[0] == '#') {
            if (depth == 4 || v.n < 16 || std::memcmp(v.p, "#bundle", 8)) return false;
            const tick t = tick(read(v.p + 8)) << 32 | read(v.p + 12);
            if (depth && t < w.stack[depth - 1].time) return false;
            w.stack[depth++] = {{{v.p + 16, v.n - 16}}, t};
        } else {
            message m{};
            if (!decode(v, m)) return false;
        }
        while (depth && !w.stack[depth - 1].rest.v.n) --depth;
        if (!depth) return true;
        auto& c = w.stack[depth - 1].rest;
        if (++count > 32 || c.v.n < 4) return false;
        const word n = read(c.v.p);
        if (!n || n % 4 || !c.skip(4)) return false;
        v = {c.v.p, n};
        if (!c.skip(n)) return false;
    }
}
} // namespace sketch
