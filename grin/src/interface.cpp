// Copyright 2026 Timothy Place
#include "grin/interface.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        namespace {
            using positions = std::array<byte, 65>;
            enum class verdict : byte { yes, no, invalid };

            bool plain(byte c) noexcept {
                return c >= 33U && c <= 126U && c != '#' && c != ',' && c != '{' && c != '}' && c != '[' && c != ']'
                       && c != '*' && c != '?' && c != '/';
            }

            bool alternatives(bytes p, std::size_t& i, bytes name, const positions& active, positions& next) noexcept {
                for (;;) {
                    const auto start = i;
                    while (i < p.size && plain(p.data[i])) {
                        ++i;
                    }
                    if (i == p.size || start == i || (p.data[i] != ',' && p.data[i] != '}')) {
                        return false;
                    }
                    const auto n = i - start;
                    for (std::size_t j = 0; j + n <= name.size; ++j) {
                        if (active[j] && equal({p.data + start, n}, {name.data + j, n})) {
                            next[j + n] = 1;
                        }
                    }
                    if (p.data[i++] == '}') {
                        return true;
                    }
                }
            }

            bool character_set(bytes p, std::size_t& i, bytes name, const positions& active, positions& next) noexcept {
                const bool negate = i < p.size && p.data[i] == '!';
                if (negate) {
                    ++i;
                }
                const auto start = i;
                while (i < p.size && p.data[i] != ']') {
                    const auto low = p.data[i++];
                    if (low == '/' || low < 33U || low > 126U) {
                        return false;
                    }
                    auto high = low;
                    if (i + 1U < p.size && p.data[i] == '-' && p.data[i + 1U] != ']') {
                        high = p.data[i + 1U];
                        i += 2;
                        if (high < low || high > 126U || high == '/') {
                            return false;
                        }
                    }
                    for (std::size_t j = 0; j < name.size; ++j) {
                        if (name.data[j] >= low && name.data[j] <= high) {
                            next[j + 1U] = 1;
                        }
                    }
                }
                if (i == p.size || start == i) {
                    return false;
                }
                ++i;
                for (std::size_t j = 0; j < name.size; ++j) {
                    next[j + 1U] =
                        static_cast<byte>(active[j] && name.data[j] != '/' && ((next[j + 1U] != 0) != negate));
                }
                return true;
            }

            bool matches_byte(byte c, byte actual) noexcept {
                return c == '?' ? actual != '/' : actual == c;
            }
            bool transition(bytes p, std::size_t& i, bytes name, const positions& active, positions& next) noexcept {
                const auto c = p.data[i++];

                if (c == '*') {
                    next = active;
                    for (std::size_t j = 0; j < name.size; ++j) {
                        if (next[j] && name.data[j] != '/') {
                            next[j + 1U] = 1;
                        }
                    }
                }
                else if (c == '{') {
                    return alternatives(p, i, name, active, next);
                }
                else if (c == '[') {
                    return character_set(p, i, name, active, next);
                }
                else {
                    if (c == '/' && (i == p.size || p.data[i] == '/')) {
                        return false;
                    }
                    if (c != '?' && c != '/' && !plain(c)) {
                        return false;
                    }
                    for (std::size_t j = 0; j < name.size; ++j) {
                        if (active[j] && matches_byte(c, name.data[j])) {
                            next[j + 1U] = 1;
                        }
                    }
                }
                return true;
            }
            verdict match(bytes p, bytes name) noexcept {
                if (!p.data || p.size < 2 || p.size > 64 || p.data[0] != '/' || name.size > 64) {
                    return verdict::invalid;
                }
                positions active{};
                active[0] = 1;
                for (std::size_t i = 0; i < p.size;) {
                    positions next{};
                    if (!transition(p, i, name, active, next)) {
                        return verdict::invalid;
                    }
                    active = next;
                }
                return active[name.size] ? verdict::yes : verdict::no;
            }

            bool accepts(bytes expected, bytes actual) noexcept {
                if (expected.size != actual.size) {
                    return false;
                }
                for (std::size_t i = 0; i < actual.size; ++i) {
                    const auto a = actual.data[i];
                    const auto b = expected.data[i];
                    if (a != b && !((a == 'T' || a == 'F') && (b == 'T' || b == 'F'))) {
                        return false;
                    }
                }
                return true;
            }

            bool reserved(bytes path) noexcept {
                constexpr byte prefix[] = "/grin";
                return path.size >= 5 && equal({path.data, 5}, {prefix, 5}) && (path.size == 5 || path.data[5] == '/');
            }
            bool selects(bytes path, bytes candidate, bool exact) noexcept {
                if (exact) {
                    return equal(path, candidate);
                }
                return !reserved(candidate) && match(path, candidate) == verdict::yes;
            }
        } // namespace
        resolution resolve(const descriptor* nodes, std::size_t count, const message& m, matches& out) noexcept {
            if ((!nodes && count) || (!out.indices && out.capacity) || !valid_signature(m.tags)) {
                return resolution::invalid;
            }
            const bool exact = literal(m.path);
            if (!exact && match(m.path, {}) == verdict::invalid) {
                return resolution::invalid;
            }
            for (unsigned pass = 0; pass < 2; ++pass) {
                std::size_t used = 0;
                for (std::size_t i = 0; i < count; ++i) {
                    const auto& entry = nodes[i];
                    if (!selects(m.path, entry.path, exact)) {
                        continue;
                    }
                    if (!accepts(entry.signature, m.tags)) {
                        return resolution::incompatible;
                    }
                    if (used == out.capacity) {
                        return resolution::full;
                    }
                    if (pass != 0) {
                        out.indices[used] = i;
                    }
                    ++used;
                }
                if (!used) {
                    return resolution::unknown;
                }
                if (pass != 0) {
                    out.used = used;
                }
            }
            return resolution::ok;
        }

    } // inline namespace
} // namespace grin
