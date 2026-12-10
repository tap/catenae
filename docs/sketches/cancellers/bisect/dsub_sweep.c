/* Copyright 2026 Timothy Place */

/* Throwaway evidence for docs/design/cancellers.md, sections 9.3 and 11.5. Prints a - b for pairs
   drawn from fixed integer state, a in [1, 2) and b = a's binade scaled down by d = 0..60, half of
   them with a at the bottom of its binade (so that a - b normalises left by one bit). A host that
   rounds correctly and a soft-float target print the same lines where the target's subtraction
   rounds correctly; run.sh compares them and counts the lines that differ, by d. */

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

static double from(uint64_t u) {
    double x;
    memcpy(&x, &u, sizeof x);
    return x;
}

static unsigned long long bits(double x) {
    unsigned long long u;
    memcpy(&u, &x, sizeof u);
    return u;
}

int main(void) {
    for (int d = 0; d <= 60; ++d) {
        for (int n = 0; n < 400; ++n) {
            const uint64_t r = next();
            const uint64_t ma = (n & 1) ? (r & 0xFFFFFull) : (r >> 12); /* bottom of the binade, or any */
            const uint64_t mb = next() >> 12;
            volatile double a = from(0x3FF0000000000000ull | ma);
            volatile double b = from(((uint64_t)(1023 - d) << 52) | mb);
            const double c = a - b;
            printf("%d %016llx\n", d, bits(c));
        }
    }
    printf("DONE\n");
    return 0;
}
