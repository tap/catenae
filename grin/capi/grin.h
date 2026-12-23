// Copyright 2026 Timothy Place
#ifndef GRIN_CAPI_H
#define GRIN_CAPI_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define GRIN_ABI_VERSION 1
#define GRIN_OK 0
#define GRIN_INVALID 1
#define GRIN_SPACE 2
#define GRIN_LIMIT 3
#define GRIN_UNSUPPORTED 4

typedef struct grin_bytes_v1 {
    const unsigned char* data;
    size_t               size;
} grin_bytes_v1;

typedef struct grin_argument_v1 {
    uint64_t      bits;
    grin_bytes_v1 data;
    char          tag;
} grin_argument_v1;

typedef struct grin_message_v1 {
    grin_bytes_v1 path;
    grin_bytes_v1 tags;
    grin_bytes_v1 payload;
} grin_message_v1;

// Regions written by the callee must be disjoint from all input spans.
// Keep the packet immutable until every view has expired.
uint32_t grin_encode_v1(grin_bytes_v1 path, const grin_argument_v1* args, size_t count, unsigned char* destination,
                        size_t capacity, size_t* written);
uint32_t grin_decode_v1(grin_bytes_v1 packet, grin_message_v1* out);
uint32_t grin_next_v1(grin_message_v1* remaining, grin_argument_v1* out);
uint32_t grin_validate_v1(grin_bytes_v1 packet);

#ifdef __cplusplus
}
#endif
#endif
