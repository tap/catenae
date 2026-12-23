// Copyright 2026 Timothy Place
#include <math.h>

#include "mixer.h"

int main(void) {
    const unsigned char expected[] = "/channel/1/gain\0,f\0\0\xc0\xc0\0\0";
    unsigned char       bytes[64]  = {0};
    size_t              n          = 99;
    if (grin_set_channel_1_gain(-6.F, bytes, 23, &n) != GRIN_SPACE || n != 99 || bytes[0] != 0) {
        return 1;
    }
    if (grin_set_channel_1_gain(-6.F, bytes, sizeof(bytes), &n) != GRIN_OK || n != sizeof(expected) - 1U
        || memcmp(bytes, expected, n) != 0) {
        return 2;
    }
    if (grin_set_channel_1_pan(-6.F, bytes, sizeof(bytes), &n) != GRIN_INVALID
        || grin_set_channel_1_pan(NAN, bytes, sizeof(bytes), &n) != GRIN_INVALID
        || grin_set_channel_1_pan(INFINITY, bytes, sizeof(bytes), &n) != GRIN_INVALID || n != sizeof(expected) - 1U
        || memcmp(bytes, expected, n) != 0) {
        return 3;
    }
    if (grin_set_channel_1_pan(-1.F, bytes, sizeof(bytes), &n) != GRIN_OK || n != 24 || bytes[20] != 0xbf
        || bytes[21] != 0x80) {
        return 4;
    }
    return 0;
}
