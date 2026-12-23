// Copyright 2026 Timothy Place
#include <string.h>

#include "grin.h"
int main(void) {
    const unsigned char    path[]   = "/gain";
    const grin_bytes_v1    name     = {path, 5};
    const grin_argument_v1 gain     = {0x3f400000u, {NULL, 0}, 'f'};
    unsigned char          data[17] = {0};
    size_t                 n        = 91;
    if (grin_encode_v1(name, &gain, 1, data, 15, &n) != GRIN_SPACE || n != 91 || data[0])
        return 1;
    if (grin_encode_v1(name, &gain, 1, data, 17, &n) != GRIN_OK || n != 16)
        return 2;
    const grin_bytes_v1 packet = {data, n};
    grin_message_v1     m;
    if (grin_validate_v1(packet) || grin_decode_v1(packet, &m) || m.path.size != 5 || memcmp(path, m.path.data, 5))
        return 3;
    grin_argument_v1 a;
    if (grin_next_v1(&m, &a) || a.tag != 'f' || a.bits != gain.bits || m.tags.size || m.payload.size)
        return 4;
    if (grin_next_v1(&m, &a) != GRIN_INVALID || a.bits != gain.bits)
        return 5;
    return 0;
}
