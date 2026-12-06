/*
 * Copyright 2026 Timothy Place
 *
 * E5 of the third-band exploration (README.md beside this file): the exact mean of three joints,
 * round half up and saturating, for the decimator by 3 with three guard bits. Throwaway evidence:
 * it is C, to be read as assembly; the library's version would be C++ over `shift_right` and
 * `twos_complement` (a right shift of a negative value is implementation-defined in C, arithmetic
 * on every compiler used here).
 *
 *   out = saturate(floor((j0 + j1 + j2) / (3 2^k) + 1/2)),   k = 13 (Q15, Q3.28 joints in int32)
 *                                                            k = 28 (Q31, Q3.59 joints in int64)
 *
 * How it is computed, exactly (fixed_model.py checks the same steps against rational rounding):
 *
 *   1. floor(S / D + 1/2) = floor((S + D / 2) / D), and D / 2 = 3 2^(k-1) is an integer.
 *   2. floor(n / (3 2^k)) = floor(floor(n / 2^k) / 3): so t = (S + 3 2^(k-1)) >> k, then t / 3.
 *      In Q15 S + 3 2^12 is 34 bits and t 21. In Q31 the three joints do not fit one int64 sum, so
 *      each is split, j = h 2^k + l with l in [0, 2^k): t = h0 + h1 + h2 + ((l0 + l1 + l2 +
 *      3 2^(k-1)) >> k), the low sum below 4.5 2^28 < 2^31 and t below 2^38 in magnitude.
 *   3. floor(t / 3) is at least 2^31 exactly when t >= 3 2^31, and below -2^31 exactly when
 *      t < -3 2^31: clamping t to [-3 2^31, 3 2^31 - 1] first is the output's saturation.
 *   4. A clamped t is 34 bits. t = 4 a + b (b = t & 3) gives floor(t / 3) = a + floor((a + b) / 3),
 *      and t = 16 a + b gives 5 a + floor((a + b) / 3): a and a + b fit 32 bits.
 *   5. floor of a signed v over 3: add a multiple of 3 that makes it unsigned, u = v + 3 2^m, then
 *      u / 3 - 2^m.
 *   6. u / 3 without a division: (u * 0xAAAAAAAB) >> 33 for every u < 2^32 (3 * 0xAAAAAAAB =
 *      2^33 + 1, so the product over 2^33 is u / 3 + u / (3 2^33), and the second term, below
 *      1/6, cannot carry a remainder of at most 2/3 to the next integer); (u * 0x55555556) >> 32
 *      for every u < 2^31 (3 * 0x55555556 = 2^32 + 2: u / 3 + 2 u / (3 2^32), the second term
 *      below 1/3). The second is the Cortex-M4's SMMUL, one instruction.
 *
 * Compile for the Cortex-M4 and the M55 and count each function's instructions (directives and
 * literal pools are not counted; a library call would show as `bl __aeabi_...`):
 *
 *   for cpu in cortex-m4 cortex-m55; do for o in -Os -O2; do
 *     arm-none-eabi-gcc -mcpu=$cpu -mthumb $o -S mean3.c -o /tmp/mean3.s
 *     echo "$cpu $o"; grep -c 'bl.*__aeabi' /tmp/mean3.s
 *     awk '/^[a-z_0-9]+:/{f=$1} /^\t[a-z]/&&f{n[f]++} /^\t\.size/{f=""} END{for(k in n)print n[k],k}' \
 *       /tmp/mean3.s | sort -k2
 *   done; done
 *
 * Check every form on the host against exact 128-bit rounding (20 million triples a form: whole
 * words, joints within their guard bits, sums at and beside every kind of tie, the extremes):
 *
 *   cc -O2 -DMEAN3_TEST mean3.c -o /tmp/mean3_test && /tmp/mean3_test
 */

#include <stdint.h>

/* ---- Q15: three Q3.28 joints to Q0.15 ---------------------------------------------------- */

static inline int16_t saturate16(int32_t r) {
    return (int16_t)(r > 32767 ? 32767 : (r < -32768 ? -32768 : r));
}

/* t = floor((j0 + j1 + j2 + 3 2^12) / 2^13), the sum in 64 bits: |t| <= 3 2^18 + 1. */
static inline int32_t third_q15_sum(int32_t j0, int32_t j1, int32_t j2) {
    const int64_t s = (int64_t)j0 + j1 + j2 + (3 << 12);
    return (int32_t)(s >> 13);
}

/* The division operator, on the value made unsigned. */
int16_t mean3_q15_div(int32_t j0, int32_t j1, int32_t j2) {
    const uint32_t u = (uint32_t)(third_q15_sum(j0, j1, j2) + (3 << 19)); /* < 2^22 */
    return saturate16((int32_t)(u / 3u) - (1 << 19));
}

/* The reciprocal 0xAAAAAAAB, exact below 2^32. */
int16_t mean3_q15_mul33(int32_t j0, int32_t j1, int32_t j2) {
    const uint32_t u = (uint32_t)(third_q15_sum(j0, j1, j2) + (3 << 19));
    return saturate16((int32_t)(((uint64_t)u * 0xAAAAAAABu) >> 33) - (1 << 19));
}

/* The reciprocal 0x55555556, exact below 2^31: the high word of a signed product. */
int16_t mean3_q15_mul32(int32_t j0, int32_t j1, int32_t j2) {
    const int32_t u = third_q15_sum(j0, j1, j2) + (3 << 19);
    return saturate16((int32_t)(((int64_t)u * 0x55555556) >> 32) - (1 << 19));
}

/* The same, the sum never leaving 32 bits: each joint split at bit 13. */
int16_t mean3_q15_split(int32_t j0, int32_t j1, int32_t j2) {
    const uint32_t low = ((uint32_t)j0 & 8191u) + ((uint32_t)j1 & 8191u) + ((uint32_t)j2 & 8191u) + (3u << 12);
    const int32_t  u   = (j0 >> 13) + (j1 >> 13) + (j2 >> 13) + (int32_t)(low >> 13) + (3 << 19);
    return saturate16((int32_t)(((int64_t)u * 0x55555556) >> 32) - (1 << 19));
}

/* For scale: the two-path output_mean2 of detail/iir_allpass.h, Q2.29 joints. */
int16_t mean2_q15(int32_t a, int32_t b) {
    const int64_t s = (int64_t)a + b;
    return saturate16((int32_t)((s + (1 << 14)) >> 15));
}

/* ---- Q31: three Q3.59 joints to Q0.31 ---------------------------------------------------- */

/* t = floor((j0 + j1 + j2 + 3 2^27) / 2^28), each joint split at bit 28: |t| < 2^38. */
static inline int64_t third_q31_sum(int64_t j0, int64_t j1, int64_t j2) {
    const uint32_t m   = (1u << 28) - 1u;
    const uint32_t low = ((uint32_t)j0 & m) + ((uint32_t)j1 & m) + ((uint32_t)j2 & m) + (3u << 27);
    return (j0 >> 28) + (j1 >> 28) + (j2 >> 28) + (int64_t)(low >> 28);
}

#define THIRD_TOP (3 * ((int64_t)1 << 31)) /* t at or past it saturates high; below its negative, low */

/* The division operator on the 64-bit value: what a compiler makes of it. */
int32_t mean3_q31_div64(int64_t j0, int64_t j1, int64_t j2) {
    const int64_t t = third_q31_sum(j0, j1, j2);
    if (t >= THIRD_TOP) {
        return INT32_MAX;
    }
    if (t < -THIRD_TOP) {
        return INT32_MIN;
    }
    return (int32_t)((int64_t)((uint64_t)(t + THIRD_TOP) / 3u) - ((int64_t)1 << 31));
}

/* The division operator on 32 bits: t = 4 a + b, floor(t / 3) = a + floor((a + b) / 3). */
int32_t mean3_q31_div(int64_t j0, int64_t j1, int64_t j2) {
    const int64_t t = third_q31_sum(j0, j1, j2);
    if (t >= THIRD_TOP) {
        return INT32_MAX;
    }
    if (t < -THIRD_TOP) {
        return INT32_MIN;
    }
    const int32_t  a = (int32_t)(t >> 2);                                         /* [-3 2^29, 3 2^29) */
    const uint32_t u = (uint32_t)a + ((uint32_t)t & 3u) + (3u << 29);             /* < 2^32 */
    return (a - (1 << 29)) + (int32_t)(u / 3u);
}

/* The same split, the reciprocal 0xAAAAAAAB. */
int32_t mean3_q31_mul33(int64_t j0, int64_t j1, int64_t j2) {
    const int64_t t = third_q31_sum(j0, j1, j2);
    if (t >= THIRD_TOP) {
        return INT32_MAX;
    }
    if (t < -THIRD_TOP) {
        return INT32_MIN;
    }
    const int32_t  a = (int32_t)(t >> 2);
    const uint32_t u = (uint32_t)a + ((uint32_t)t & 3u) + (3u << 29);
    return (a - (1 << 29)) + (int32_t)(((uint64_t)u * 0xAAAAAAABu) >> 33);
}

/* t = 16 a + b, floor(t / 3) = 5 a + floor((a + b) / 3): a + b + 3 2^27 is below 2^31, so the
   reciprocal is 0x55555556 and the quotient the high word of a signed product. */
int32_t mean3_q31_mul32(int64_t j0, int64_t j1, int64_t j2) {
    const int64_t t = third_q31_sum(j0, j1, j2);
    if (t >= THIRD_TOP) {
        return INT32_MAX;
    }
    if (t < -THIRD_TOP) {
        return INT32_MIN;
    }
    const int32_t a = (int32_t)(t >> 4);                                  /* [-3 2^27, 3 2^27) */
    const int32_t u = a + (int32_t)((uint32_t)t & 15u) + (3 << 27);       /* [0, 3 2^28 + 15) */
    return (5 * a - (1 << 27)) + (int32_t)(((int64_t)u * 0x55555556) >> 32);
}

/* For scale: the two-path output_mean2 of detail/iir_allpass.h, Q2.60 joints. */
int32_t mean2_q31(int64_t a, int64_t b) {
    const int64_t high = (a >> 1) + (b >> 1);
    const int64_t low  = (int64_t)(((uint64_t)a & 1u) + ((uint64_t)b & 1u));
    const int64_t r    = (high + ((int64_t)1 << 28) + (low >> 1)) >> 29;
    return r > INT32_MAX ? INT32_MAX : (r < INT32_MIN ? INT32_MIN : (int32_t)r);
}

/* ---- The host's check ------------------------------------------------------------------- */

#ifdef MEAN3_TEST

#include <stdio.h>

typedef __int128 wide;

static uint64_t rng_state = 0x9E3779B97F4A7C15u;

static uint64_t rng(void) { /* xorshift64* */
    rng_state ^= rng_state >> 12;
    rng_state ^= rng_state << 25;
    rng_state ^= rng_state >> 27;
    return rng_state * 0x2545F4914F6CDD1Du;
}

/* saturate(floor((2 S + D) / (2 D))), D = 3 2^k, in 128 bits. */
static int64_t exact(wide s, int k, int64_t lo, int64_t hi) {
    const wide d = (wide)3 << k;
    const wide n = 2 * s + d;
    wide       q = n / (2 * d);
    if (n % (2 * d) < 0) {
        q -= 1;
    }
    return q > hi ? hi : (q < lo ? lo : (int64_t)q);
}

/* A triple of `bits`-bit words: by `kind`, whole words, words a few bits inside, two that
   cancel beside a small one, or a sum within 2 of a tie (the mean an integer and a half). */
static void triple(int kind, int bits, int k, int64_t* j) {
    const int64_t top    = (int64_t)(((uint64_t)1 << (bits - 1)) - 1u);
    const int64_t bottom = -top - 1;
    if (kind < 3) {
        const int down = 64 - bits + kind * 2; /* whole, 2 bits inside, 4 bits inside */
        for (int i = 0; i < 3; ++i) {
            j[i] = (int64_t)rng() >> down;
        }
    }
    else if (kind == 3) {
        j[0] = (int64_t)rng() >> (64 - bits);
        j[1] = j[0] == bottom ? top : -j[0] - (int64_t)(rng() & 1u);
        j[2] = (int64_t)rng() >> (64 - bits + 3 + (int)(rng() % 20u));
    }
    else {
        const wide    d   = (wide)3 << k;
        const int64_t n   = (int64_t)rng() >> (64 - (bits == 32 ? 17 : 33)); /* past the rails too */
        const wide    tie = (d / 2) * (2 * (wide)n + 1) + (int)(rng() % 5u) - 2;
        j[0]              = (int64_t)rng() >> (64 - bits + 2);
        j[1]              = (int64_t)rng() >> (64 - bits + 2);
        const wide c      = tie - j[0] - j[1];
        j[2]              = c > top ? top : (c < bottom ? bottom : (int64_t)c);
    }
}

int main(void) {
    static const int64_t e15[] = {INT32_MIN, INT32_MIN + 1, -(1 << 28), -8192, -1, 0, 1, 4095, 4096, 8191, 12288,
                                  (1 << 28) - 1, 1 << 28, INT32_MAX - 1, INT32_MAX};
    static const int64_t e31[] = {INT64_MIN, INT64_MIN + 1, -((int64_t)1 << 59), -((int64_t)1 << 28), -1, 0, 1,
                                  ((int64_t)1 << 27) - 1, (int64_t)1 << 27, ((int64_t)1 << 28) - 1,
                                  (int64_t)3 << 27, ((int64_t)1 << 59) - 1, (int64_t)1 << 59, INT64_MAX - 1, INT64_MAX};
    typedef int16_t (*f15)(int32_t, int32_t, int32_t);
    typedef int32_t (*f31)(int64_t, int64_t, int64_t);
    static const f15   g15[]   = {mean3_q15_div, mean3_q15_mul33, mean3_q15_mul32, mean3_q15_split};
    static const f31   g31[]   = {mean3_q31_div64, mean3_q31_div, mean3_q31_mul33, mean3_q31_mul32};
    static const char* names[] = {"mean3_q15_div",   "mean3_q15_mul33", "mean3_q15_mul32", "mean3_q15_split",
                                  "mean3_q31_div64", "mean3_q31_div",   "mean3_q31_mul33", "mean3_q31_mul32"};
    const long         random  = 20000000;
    int                failed  = 0;
    for (int f = 0; f < 8; ++f) {
        const int      q15 = f < 4;
        const int      k   = q15 ? 13 : 28;
        const int64_t  lo  = q15 ? -32768 : INT32_MIN;
        const int64_t  hi  = q15 ? 32767 : INT32_MAX;
        const int64_t* e   = q15 ? e15 : e31;
        long           n = 0, wrong = 0, saturated = 0, ties = 0;
        int64_t        j[3];
        for (long i = 0; i < random + 15 * 15 * 15; ++i) {
            if (i < random) {
                triple((int)(i % 5), q15 ? 32 : 64, k, j);
            }
            else {
                const long c = i - random;
                j[0]         = e[c % 15];
                j[1]         = e[(c / 15) % 15];
                j[2]         = e[c / 225];
            }
            const wide    s    = (wide)j[0] + j[1] + j[2];
            const int64_t want = exact(s, k, lo, hi);
            const int64_t got  = q15 ? g15[f]((int32_t)j[0], (int32_t)j[1], (int32_t)j[2]) : g31[f - 4](j[0], j[1], j[2]);
            const wide    d    = (wide)3 << k;
            const wide    r    = (2 * s + d) % (2 * d);
            ties += r == 0;
            saturated += want == lo || want == hi;
            wrong += got != want;
            ++n;
        }
        printf("%-16s %ld triples (%ld exactly at a tie, %ld at a rail): %ld differ from exact\n", names[f], n, ties,
               saturated, wrong);
        failed |= wrong != 0;
    }
    /* Both reciprocals over their whole ranges. */
    long bad33 = 0, bad32 = 0;
    for (uint64_t u = 0; u < ((uint64_t)1 << 32); ++u) {
        bad33 += (uint32_t)((u * 0xAAAAAAABu) >> 33) != (uint32_t)u / 3u;
        if (u < ((uint64_t)1 << 31)) {
            bad32 += (uint32_t)((u * 0x55555556u) >> 32) != (uint32_t)u / 3u;
        }
    }
    printf("(u * 0xAAAAAAAB) >> 33 for every u below 2^32: %ld differ from u / 3\n", bad33);
    printf("(u * 0x55555556) >> 32 for every u below 2^31: %ld differ from u / 3\n", bad32);
    return failed || bad33 != 0 || bad32 != 0;
}

#endif /* MEAN3_TEST */
