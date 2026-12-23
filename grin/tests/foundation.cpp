// Copyright 2026 Timothy Place
#include "grin/foundation.h"

// Tests are active even under NDEBUG.
#define REQUIRE(condition)                                                                                             \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (false)

int main() {
    using namespace grin;
    static_assert(field_extent<0>::padded == 0 && field_extent<1>::padded == 4);
    static_assert(field_extent<4>::padded == 4 && field_extent<5>::padded == 8);
    static_assert(field_extent<0x7ffffffcU>::padded == 0x7ffffffcU);
    static_assert(cursor_requirements::workspace_bytes == 0);
    static_assert(noexcept(writer{}.write(0U)));
    writer empty{};
    reader input{};
    bytes  prefix{};
    word   value = 91U;
    REQUIRE(empty.written(prefix) && prefix.size == 0 && prefix.data == nullptr);
    REQUIRE(empty.write(1U).code == status::no_space);
    REQUIRE(input.read(value).code == status::truncated && value == 91U);

    for (std::size_t n = 0; n <= 9U; ++n) {
        byte buffer[11]{};
        for (auto& item : buffer) {
            item = 0xa5U;
        }
        writer         output{{buffer + 1, n}, 0};
        reader         in{{buffer + 1, n}, 0};
        constexpr word words[]    = {0x01020304U, 0xff807f00U, 0xdeadbeefU};
        constexpr byte expected[] = {1, 2, 3, 4, 255, 128, 127, 0};
        for (const auto bits : words) {
            const auto start   = output.position;
            const auto written = output.write(bits);
            REQUIRE(written.offset == start);
            value           = 91U;
            const auto read = in.read(value);
            REQUIRE(read.offset == start);
            if (n - start < 4U) {
                REQUIRE(written.code == status::no_space && read.code == status::truncated);
                REQUIRE(in.position == start && output.position == start && value == 91U);
                break;
            }
            REQUIRE(written && read && value == bits);
            REQUIRE(in.position == start + 4U && output.position == in.position);
        }
        REQUIRE(output.written(prefix));
        REQUIRE(prefix.data == buffer + 1 && prefix.size == n - n % 4U);
        REQUIRE(buffer[0] == 0xa5U);
        for (std::size_t i = 0; i < 10U; ++i) {
            REQUIRE(buffer[i + 1U] == (i < prefix.size ? expected[i] : 0xa5U));
        }
    }
    // Exercise every octet in each lane against independently extracted bytes.
    for (unsigned int lane = 0; lane < 4U; ++lane) {
        for (word octet = 0; octet < 256U; ++octet) {
            byte       raw[4]{};
            const word bits = octet << ((3U - lane) * 8U);
            writer     single{{raw, 4}, 0};
            REQUIRE(single.write(bits));
            for (unsigned int i = 0; i < 4U; ++i) {
                REQUIRE(raw[i] == (i == lane ? octet : 0U));
            }
            reader back{{raw, 4}, 0};
            REQUIRE(back.read(value) && value == bits);
        }
    }
    byte   sentinel = 17U;
    writer invalid{{nullptr, 4}, 0};
    prefix = {&sentinel, 1};
    REQUIRE(invalid.write(0U).code == status::invalid_storage);
    REQUIRE(invalid.written(prefix).code == status::invalid_storage);
    REQUIRE(prefix.data == &sentinel && prefix.size == 1);
    invalid = {{&sentinel, 1}, static_cast<std::size_t>(-1)};
    REQUIRE(invalid.write(0U).code == status::invalid_storage && sentinel == 17U);
    input = {{nullptr, 4}, 0};
    REQUIRE(input.read(value).code == status::invalid_storage);
    input = {{&sentinel, 1}, 2};
    REQUIRE(input.read(value).code == status::invalid_storage && input.position == 2);
    return 0;
}
