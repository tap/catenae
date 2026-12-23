// Copyright 2026 Timothy Place
#include "harness.h"
namespace {
    using namespace trial;
    struct trace {
        dated_message leaves[32]{};
        std::size_t   used{};
        std::size_t   remaining = 32;
    };
    bool visit(bytes b, std::size_t at, std::size_t depth, time_tag parent, std::size_t group, trace& expected) {
        if (!b.size || b.size % 4) {
            return false;
        }
        if (b.data[0] != '#') {
            message m{};
            if (!decode(b, m)) {
                return false;
            }
            check(expected.used < 32);
            expected.leaves[expected.used++] = {m, parent, group, depth};
            return true;
        }
        if (depth >= 4 || b.size < 16 || std::memcmp(b.data, "#bundle", 8)) {
            return false;
        }
        time_tag date = 0;
        for (std::size_t j = 8; j < 16; ++j) {
            date = date * 256 + b.data[j];
        }
        if (parent != immediate && (date == immediate || date < parent)) {
            return false;
        }
        reader cursor{b, 16};
        while (cursor.position < b.size) {
            word n{};
            if (!expected.remaining || !cursor.read(n) || !n || n > b.size - cursor.position) {
                return false;
            }
            --expected.remaining;
            const auto offset = cursor.position;
            if (!visit({b.data + offset, n}, at + offset, depth + 1, date, at, expected)) {
                return false;
            }
            cursor.position += n;
        }
        return true;
    }
    void check_view(const dated_message& a, const dated_message& b) {
        check(a.date == b.date && a.depth == b.depth && a.group == b.group);
        check(same(a.value.path, b.value.path) && same(a.value.tags, b.value.tags)
              && same(a.value.payload, b.value.payload));
    }
} // namespace
extern "C" int grin_fuzz_input(const std::uint8_t* data, std::size_t n) {
    using namespace trial;
    if (n > maximum) {
        return 0;
    }
    const bytes     input{data, n};
    trace           expected{};
    const bool      valid = visit(input, 0, 0, immediate, 0, expected);
    level           stack[4]{};
    const workspace scratch{stack, 4};
    check(static_cast<bool>(validate(input, scratch)) == valid);
    dated_message entries[32]{};
    traversal     out{entries, 32, 99};
    if (valid && expected.used) {
        out.capacity = expected.used - 1;
        const auto r = inspect(input, scratch, out);
        check(r.code == fault::no_space && r.offset == expected.used && out.used == 99 && !entries[0].value.path.data);
        out.capacity = 32;
    }
    check(static_cast<bool>(inspect(input, scratch, out)) == valid);
    if (valid) {
        check(out.used == expected.used);
        for (std::size_t i = 0; i < out.used; ++i) {
            check_view(expected.leaves[i], entries[i]);
        }
    }
    else {
        check(out.used == 99);
        for (const auto& entry : entries) {
            check(!entry.value.path.data);
        }
    }
    return 0;
}
