// Copyright 2026 Timothy Place
#include "grin/osc.h"

#define CHECK(test)                                                                                                    \
    do {                                                                                                               \
        if (!(test)) {                                                                                                 \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (false)

namespace {
    bool same(grin::bytes a, grin::bytes b) noexcept {
        if (a.size != b.size) {
            return false;
        }
        for (std::size_t i = 0; i < a.size; ++i) {
            if (a.data[i] != b.data[i]) {
                return false;
            }
        }
        return true;
    }
} // namespace
int main() {
    using namespace grin;
    constexpr byte     path[]   = "/oscillator/4/frequency";
    constexpr byte     golden[] = "/oscillator/4/frequency\0,f\0\0\x43\xdc\0\0";
    constexpr argument f{'f', 0x43dc0000U, {}};
    byte               raw[260]{};
    bytes              out{};
    level              levels[3]{};
    const workspace    w{levels, 3};
    for (std::size_t i = 0; i < 32U; ++i) {
        raw[i + 1U]  = 0xab;
        const auto r = encode({raw + 1, i}, {path, 23}, &f, 1, out);
        CHECK(r.code == fault::no_space && r.offset == 32U && !out.data);
        CHECK(!validate({golden, i}, w));
    }
    for (std::size_t i = 0; i < 32U; ++i) {
        CHECK(raw[i + 1U] == 0xab);
    }
    CHECK(encode({raw + 1, 32}, {path, 23}, &f, 1, out));
    CHECK(same(out, {golden, 32}) && validate(out, w));
    constexpr byte name[] = "/a";
    constexpr byte blob[] = {0, 1, 0xff};
    const argument args[] = {{'[', 0, {}},
                             {'i', 0xffffffffU, {}},
                             {'f', 0x7fc12345U, {}},
                             {'s', 0, {name, 2}},
                             {'b', 0, {blob, 3}},
                             {'b', 0, {}},
                             {'s', 0, {}},
                             {'[', 0, {}},
                             {'h', 0x123456789abcdef0ULL, {}},
                             {'t', immediate, {}},
                             {'d', 0x8000000000000000ULL, {}},
                             {'S', 0, {name, 2}},
                             {'c', 65, {}},
                             {'r', 0xff00ff00U, {}},
                             {'m', 0x00904040U, {}},
                             {']', 0, {}},
                             {'T', 0, {}},
                             {'F', 0, {}},
                             {'N', 0, {}},
                             {'I', 0, {}},
                             {']', 0, {}}};
    constexpr auto count  = sizeof(args) / sizeof(argument);
    CHECK(encode({raw + 1, 256}, {name, 2}, args, count, out));
    message m{};
    CHECK(decode(out, m) && m.tags.size == count);
    arguments it{m};
    for (const auto& expected : args) {
        argument actual{};
        CHECK(it.next(actual) && actual.tag == expected.tag && actual.bits == expected.bits);
        CHECK(same(actual.data, expected.data));
    }
    CHECK(it.remaining.payload.size == 0U && it.remaining.tags.size == 0U);
    limits l{};
    l.arrays = false;
    CHECK(decode(out, m, l).code == fault::unsupported);
    l.arrays     = true;
    l.extensions = false;
    CHECK(decode(out, m, l).code == fault::unsupported);
    l.extensions  = true;
    l.array_depth = 1;
    CHECK(decode(out, m, l).code == fault::limit);
    l.array_depth = 2;
    CHECK(decode(out, m, l));
    const byte malformed[] = "/a\0\0,b\0\0\xff\xff\xff\xff";
    CHECK(decode({malformed, 12}, m).code == fault::malformed && m.tags.size == count);
    byte  inner[300]{};
    byte  outer[400]{};
    bytes child{};
    CHECK(bundle({inner, 300}, 50, &out, 1, w, child));
    const bytes children[] = {child, {golden, 32}};
    CHECK(bundle({outer, 400}, 51, children, 2, w, out).code == fault::earlier_child);
    CHECK(bundle({outer, 400}, 50, children, 2, w, out));
    CHECK(validate(out, w));
    CHECK(validate(out, {levels, 1}).code == fault::limit);
    l.elements = 2;
    CHECK(validate(out, w, l).code == fault::limit);
    l.elements = 3;
    CHECK(validate(out, w, l));
    const auto n  = out.size;
    outer[n - 5U] = 1;
    CHECK(!validate(out, w));
    const bytes bad[] = {child, {malformed, 12}};
    outer[0]          = 99;
    CHECK(!bundle({outer, 400}, 50, bad, 2, w, out));
    CHECK(outer[0] == 99 && out.size == n);
    CHECK(bundle({outer, 16}, immediate, nullptr, 0, w, out) && out.size == 16U);
    CHECK(validate(out, w));
    CHECK(encode({raw, 8}, {name, 2}, nullptr, 0, out));
    CHECK(out.size == 8U && validate(out, w));
    return 0;
}
