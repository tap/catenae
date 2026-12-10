// Copyright 2026 Timothy Place
//
// Throwaway evidence for catenae's docs/design/cancellers.md, sections 9.3 and 14 (choice P): the
// smallest case of libgcc's ARM soft-float double subtraction rounding down where IEEE 754's
// round-to-nearest rounds up. 1 - 0x1.f3c18515724a1p-33: the exponents differ by 33 and the
// result loses its leading bit. Built for a core with no double-precision unit (arm-none-eabi-gcc
// -mcpu=cortex-m4 -mfloat-abi=soft, or -mcpu=cortex-m33), the subtraction is __aeabi_dsub. The
// halves are printed with %lx, which every newlib formats.

#include <stdint.h>
#include <stdio.h>
#include <string.h>


static uint64_t bits_of(double x) {
    uint64_t u;
    memcpy(&u, &x, sizeof u);
    return u;
}


static double from_bits(uint64_t u) {
    double x;
    memcpy(&x, &u, sizeof x);
    return x;
}


int main(void) {
    volatile double one   = 1.0;
    volatile double small = from_bits(0x3def3c18515724a1ULL); // 0x1.f3c18515724a1p-33
    uint64_t const  got   = bits_of(one - small);
    uint64_t const  want  = 0x3fefffffffe0c3e8ULL; // the exact difference, rounded to nearest
    printf("1 - 0x1.f3c18515724a1p-33 = 0x%08lx%08lx, rounded to nearest 0x%08lx%08lx: %s\n",
           (unsigned long)(got >> 32), (unsigned long)(got & 0xffffffffu), (unsigned long)(want >> 32),
           (unsigned long)(want & 0xffffffffu), got == want ? "ok" : "misrounded");
    return got == want ? 0 : 1;
}
