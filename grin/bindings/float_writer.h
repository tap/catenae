// Copyright 2026 Timothy Place
#ifndef GRIN_FLOAT_WRITER_H
#define GRIN_FLOAT_WRITER_H
#include <float.h>
#include <string.h>

#include "grin.h"

#if FLT_RADIX != 2 || FLT_MANT_DIG != 24 || FLT_MAX_EXP != 128
#error "GRIN mixer bindings require binary32"
#endif

// Requires IEEE binary32 with the same byte order as uint32_t.
static inline uint32_t grin_write_f32(grin_bytes_v1 path, float value, float lo, float hi, unsigned char* output,
                                      size_t size, size_t* written) {
    uint32_t bits = 0;
    if (sizeof(bits) != sizeof(value)) {
        return GRIN_UNSUPPORTED;
    }
    memcpy(&bits, &value, sizeof(bits));
    if ((bits & 0x7f800000U) == 0x7f800000U || value < lo || value > hi) {
        return GRIN_INVALID;
    }
    const grin_argument_v1 arg = {bits, {NULL, 0}, 'f'};
    return grin_encode_v1(path, &arg, 1, output, size, written);
}

#define GRIN_SETTER(name, path, min_value, max_value)                                                                  \
    static inline uint32_t name(float value, unsigned char* output, size_t size, size_t* written) {                    \
        static const unsigned char key[]  = path;                                                                      \
        const grin_bytes_v1        target = {key, sizeof(key) - 1};                                                    \
        return grin_write_f32(target, value, min_value, max_value, output, size, written);                             \
    }
#endif
