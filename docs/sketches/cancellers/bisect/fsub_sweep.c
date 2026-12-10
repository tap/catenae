/* Copyright 2026 Timothy Place */

/* Throwaway evidence for docs/design/cancellers.md, section 11.5: dsub_sweep.c for float, a in
   [1, 2) and b scaled down by d = 0..30, half of them with a at the bottom of its binade. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint64_t s = 0x9E3779B97F4A7C15ull;

static uint64_t next(void) {
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return s;
}

static float from(uint32_t u) {
    float x;
    memcpy(&x, &u, sizeof x);
    return x;
}

static unsigned long bits(float x) {
    uint32_t u;
    memcpy(&u, &x, sizeof u);
    return (unsigned long)u;
}

int main(void) {
    for (int d = 0; d <= 30; ++d) {
        for (int n = 0; n < 2000; ++n) {
            const uint32_t r = (uint32_t)(next() >> 32);
            const uint32_t ma = (n & 1) ? (r & 0xFFu) : (r >> 9); /* bottom of the binade, or any */
            const uint32_t mb = (uint32_t)(next() >> 41);
            volatile float a = from(0x3F800000u | ma);
            volatile float b = from(((uint32_t)(127 - d) << 23) | mb);
            const float c = a - b;
            printf("%d %08lx\n", d, bits(c));
        }
    }
    printf("DONE\n");
    return 0;
}
