// Copyright 2026 Timothy Place
// Exactly one method, trusted writable storage, runtime length and binary32 input.
#if defined(WITH_ENDPOINT)
#include "../surface.h"
#elif defined(WITH_SCHEMA)
#include "../wire.h"
#endif

extern "C" bool encode(unsigned char* out, __SIZE_TYPE__ size, float value) noexcept {
#if defined(CONSTANT)
    value = 0.75f;
#endif
#if defined(WITH_SCHEMA)
    #if defined(NAMED)
    static constexpr auto gain = sketch::define<float>("/gain");
    return gain.write(out, size, value);
#else
    return sketch::define<float>("/gain").write(out, size, value);
#endif
#else
    if (size < 16) return false;
    constexpr unsigned char header[] = "/gain\0\0\0,f\0";
    static_assert(sizeof(header) == 12);
    for (unsigned i = 0; i < 12; ++i) out[i] = header[i];
    unsigned int u;
    static_assert(sizeof(u) == 4 && sizeof(value) == 4);
    __builtin_memcpy(&u, &value, 4);
    for (unsigned i = 0; i < 4; ++i)
        out[i + 12] = static_cast<unsigned char>(u >> (24 - 8 * i));
    return true;
#endif
}
