// Copyright 2026 Timothy Place
#include "harness.h"

extern "C" int grin_fuzz_input(const std::uint8_t* data, std::size_t n) {
    using namespace trial;
    if (n > maximum) {
        return 0;
    }
    const bytes input{data, n};
    message     m{};
    if (!decode(input, m)) {
        check(!m.path.data && !m.tags.data && !m.payload.data);
        return 0;
    }
    arguments it{m};
    argument  fields[32]{};
    check(m.tags.size <= 32);
    for (std::size_t i = 0; i < m.tags.size; ++i) {
        check(it.next(fields[i]) && fields[i].tag == static_cast<char>(m.tags.data[i]));
    }
    check(!it.remaining.payload.size && !it.remaining.tags.size && !it.next(fields[0]));
    byte       output[maximum + 2]{};
    bytes      encoded{};
    const auto short_write = encode({output + 1, n - 1}, m.path, fields, m.tags.size, encoded);
    check(short_write.code == fault::no_space && short_write.offset == n && !encoded.data);
    for (std::size_t i = 0; i <= n; ++i) {
        check(!output[i]);
    }
    check(encode({output + 1, n}, m.path, fields, m.tags.size, encoded) && same(encoded, input));
    check(!output[0] && !output[n + 1]);
    return 0;
}
