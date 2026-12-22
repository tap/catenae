// Copyright 2026 Timothy Place
#include <cassert>
#include <cstddef>
#include <cstring>

extern "C" bool encode(unsigned char*, std::size_t, float) noexcept;
int main() {
    unsigned char data[18];
    for (int n = -32; n <= 32; ++n) {
        const float input = static_cast<float>(n) / 16.f;
        unsigned char golden[18];
        std::memset(golden, 0x55, sizeof(golden));
        std::memset(data, 0x55, sizeof(data));
        for (std::size_t k = 0; k < 16; ++k) {
            assert(!encode(data+1, k, input));
            assert(!std::memcmp(data, golden, sizeof(data)));
        }
        assert(encode(data+1, 16, input));
        std::memcpy(golden+1, "/gain\0\0\0,f\0", 12);
#ifdef CONSTANT
        const float expected = 0.75f;
#else
        const float expected = input;
#endif
        const auto* bytes = reinterpret_cast<const unsigned char*>(&expected);
        for (unsigned i = 0; i < 4; ++i)
            golden[13+i] = bytes[__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__ ? i : 3-i];
        assert(!std::memcmp(data, golden, sizeof(data)));
    }
}
