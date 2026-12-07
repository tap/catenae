// Sketch: the integer method of agc in q15, q31 and Q4.27, beside the method in double. Throwaway
// evidence for docs/designs/agc.md section 9; not library code. Needs the library built
// (README.md): it calls the log domain's log2_q8_24, exp2_q4_27 and apply_q4_27 and runs the
// library's K-weighting in Q4.27 and in double.
//
// Copyright 2026 Timothy Place
//
// The integer method, per frame, of a detector's copy x_c in Q4.27 (a q15 sample shifted left 12,
// a q31 one shifted right 4 and rounded half up, a Q4.27 one as it is):
//
//   p     = sum_c (w_c x_c x_c) >> s                w_c in Q2.14, s = 16 + c, c = ceil(log2 Ch), each
//                                                   product exact (78 bits) and floored: full scale's
//                                                   power is 2^P, P = 52 - c, and p is below 2^62
//   q, m  = one-poles of p, each with its remainder  y += floor((a (p - y) + r) / 2^32), r the rest
//   while q >= gate and m >= gate:
//     level = (log2(m) - P) / 2                     bits of amplitude, Q8.24, floored
//     asked = target - level, held within the limits
//     g     += floor((a (asked - g) + e) / 2^32)    e the rest; a the attack's falling, the release's rising
//     applied = exp2_q4_27(g)
//   out_c = apply_q4_27(in_c, applied)              one rounding, saturated; at g = 0 the input
//
// Every step a is Q0.32 in (0, 2^32], 2^32 for a time of 0, and is held as its complement 2^32 - a,
// a uint32. One argument runs one section: split, widths, limits, silence, settle, stall, rise,
// static, steps, kweight, programme. fixed_measure.sh builds it and runs it.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/detail/log_domain.h"
#include "catenae/loudness_design.h"
#include "catenae/sample_format.h"

namespace {

    using u32 = std::uint32_t;
    using u64 = std::uint64_t;
    using i32 = std::int32_t;
    using i64 = std::int64_t;
    using i128 = __int128;

    constexpr double fs     = 48000.0;
    constexpr double pi     = 3.14159265358979323846;
    constexpr double bit_db = 6.0205999132796239042747778944899; // 20 log10 2
    constexpr i32    one    = i32{1} << 24;                     // a bit in Q8.24
    constexpr u64    mask32 = 0xFFFFFFFFull;

    double amp(double db) {
        return std::pow(10.0, db / 20.0);
    }

    // ---- Deterministic noise: xorshift32, uniform in (-1, 1), so every library prints these digits.

    struct noise {
        u32    s;
        double next() {
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            return static_cast<double>(s) / 2147483648.0 - 1.0;
        }
        double white() {
            return 1.7320508075688772 * next(); // unit power
        }
    };

    // ---- The formats: a raw sample from a value in full scales, and the detector's copy.

    enum class fmt { q15, q31, q4_27 };

    const char* name(fmt f) {
        return f == fmt::q15 ? "q15" : f == fmt::q31 ? "q31" : "Q4.27";
    }

    int fraction(fmt f) {
        return f == fmt::q15 ? 15 : f == fmt::q31 ? 31 : 27;
    }

    i32 raw_of(fmt f, double v) {
        const double scaled = std::nearbyint(v * std::ldexp(1.0, fraction(f)));
        const double hi     = f == fmt::q15 ? 32767.0 : 2147483647.0;
        const double lo     = f == fmt::q15 ? -32768.0 : -2147483648.0;
        return static_cast<i32>(std::min(std::max(scaled, lo), hi));
    }

    double value_of(fmt f, i32 raw) {
        return std::ldexp(static_cast<double>(raw), -fraction(f));
    }

    // The output: a sample times the gain, rounded once and saturated to the format's word.
    i32 apply(fmt f, i32 raw, i32 applied) {
        if (f == fmt::q15) {
            return catenae::detail::apply_q4_27(static_cast<std::int16_t>(raw), applied);
        }
        return catenae::detail::apply_q4_27(raw, applied);
    }

    i32 copy_of(fmt f, i32 raw) {
        if (f == fmt::q15) {
            return raw * 4096; // << 12
        }
        if (f == fmt::q31) {
            return static_cast<i32>((static_cast<i64>(raw) + 8) >> 4); // half up
        }
        return raw;
    }

    // ---- The spec, and the numbers each arithmetic runs.

    struct spec {
        double target_db, max_gain_db, min_gain_db, gate_db, reference_db;
        double integration, gate_time, attack, release; // frames
    };

    const spec microphone{-20, 24, -12, -50, 0, 9600, 480, 12000, 150000};
    const spec programme{-23, 12, -12, -50, -0.691, 19200, 480, 48000, 144000};

    double pole(double tau) {
        return tau > 0 ? -std::expm1(-1.0 / tau) : 1.0;
    }

    u64 step_q0_32(double tau) {
        return tau > 0 ? static_cast<u64>(std::nearbyint(std::ldexp(pole(tau), 32))) : (u64{1} << 32);
    }

    int ceil_log2(int ch) {
        int c = 0;
        while ((1 << c) < ch) {
            ++c;
        }
        return c;
    }

    template <int Ch>
    struct fixed_numbers {
        i32                 target, max_gain, min_gain; // Q8.24 bits of amplitude
        u64                 gate;                       // the power's units, 2^-P of full scale squared
        u64                 mean_step, gate_step, attack_step, release_step; // a, Q0.32, in (0, 2^32]
        u32                 mean_c, gate_c, attack_c, release_c;             // 2^32 - a, what the stage holds
        std::array<u32, Ch> weights; // Q2.14
        int                 s, P;
        bool                ok;
    };

    i32 bits_q8_24(double db) {
        return static_cast<i32>(std::nearbyint(db / bit_db * one));
    }

    template <int Ch>
    fixed_numbers<Ch> make_fixed(const spec& sp, const std::array<double, Ch>& w) {
        fixed_numbers<Ch> n{};
        const int         c = ceil_log2(Ch);
        n.s                 = 16 + c;
        n.P                 = 52 - c;
        n.target            = bits_q8_24(sp.target_db - sp.reference_db);
        n.max_gain          = bits_q8_24(sp.max_gain_db);
        n.min_gain          = bits_q8_24(sp.min_gain_db);
        const double gate   = std::nearbyint(std::pow(10.0, (sp.gate_db - sp.reference_db) / 10.0) * std::ldexp(1.0, n.P));
        n.gate              = static_cast<u64>(gate);
        n.mean_step         = step_q0_32(sp.integration);
        n.gate_step         = step_q0_32(sp.gate_time);
        n.attack_step       = step_q0_32(sp.attack);
        n.release_step      = step_q0_32(sp.release);
        n.ok                = n.max_gain < 4 * one && gate >= 1.0 && gate < std::ldexp(1.0, 62);
        for (int k = 0; k < Ch; ++k) {
            n.weights[k] = static_cast<u32>(std::nearbyint(w[k] * 16384.0));
            n.ok         = n.ok && w[k] < 4.0 && (w[k] == 0.0 || n.weights[k] > 0);
        }
        n.ok = n.ok && n.mean_step > 0 && n.gate_step > 0 && n.attack_step > 0 && n.release_step > 0;
        n.mean_c    = static_cast<u32>((u64{1} << 32) - n.mean_step);
        n.gate_c    = static_cast<u32>((u64{1} << 32) - n.gate_step);
        n.attack_c  = static_cast<u32>((u64{1} << 32) - n.attack_step);
        n.release_c = static_cast<u32>((u64{1} << 32) - n.release_step);
        return n;
    }

    // ---- The integer steps.

    // y += floor((a (x - y) + r) / 2^32), r the rest: x, y below 2^62, a in (0, 2^32]. The 95-bit
    // product is taken in two halves, so the arithmetic is 32 x 32 to 64-bit products and adds.
    void one_pole(u64& y, u32& r, u64 x, u64 a) {
        const i64 d     = static_cast<i64>(x) - static_cast<i64>(y);
        const i64 hi    = d >> 32; // floor
        const u64 lo    = static_cast<u64>(d) & mask32;
        const i64 whole = hi * static_cast<i64>(a);
        const u64 part  = lo * a;
        const u64 low   = (part & mask32) + r;
        y               = static_cast<u64>(static_cast<i64>(y) + whole + static_cast<i64>(part >> 32)
                                           + static_cast<i64>(low >> 32));
        r               = static_cast<u32>(low & mask32);
    }

    // The same step held as its complement c = 2^32 - a, a uint32 in [0, 2^32), so a time of 0 is
    // c = 0 and every product is 32 by 32 bits: y + floor((a d + r) / 2^32) is
    // x + floor((r - c d) / 2^32), and c d is c hi 2^32 + c lo, c lo split again into H 2^32 + L.
    void one_pole_c(u64& y, u32& r, u64 x, u32 c) {
        const i64 d    = static_cast<i64>(x) - static_cast<i64>(y);
        const i64 hi   = d >> 32; // floor, in [-2^30, 2^30)
        const u32 lo   = static_cast<u32>(static_cast<u64>(d) & mask32);
        const i64 chi  = hi * static_cast<i64>(c);              // below 2^62 in magnitude
        const u64 clo  = static_cast<u64>(lo) * c;              // below 2^64
        const i64 low  = static_cast<i64>(r) - static_cast<i64>(clo & mask32); // in (-2^32, 2^32)
        const i64 down = low >> 32;                              // -1 or 0
        y              = static_cast<u64>(static_cast<i64>(x) - chi - static_cast<i64>(clo >> 32) + down);
        r              = static_cast<u32>(static_cast<u64>(low) & mask32);
    }

    // The same, floored, with no rest: the dead band of the first audit's finding 12.
    void one_pole_floored(u64& y, u64 x, u64 a) {
        const i128 d = static_cast<i128>(x) - static_cast<i128>(y);
        const i128 t = d * static_cast<i128>(a);
        const i128 f = t >= 0 ? t >> 32 : -((-t + (i128{1} << 32) - 1) >> 32);
        y            = static_cast<u64>(static_cast<i128>(y) + f);
    }

    // log2 of m >= 1, Q8.24: the 32 bits from the leading one, and their place.
    i32 log2_u64(u64 m) {
        int n = 63;
        while (((m >> n) & 1u) == 0) {
            --n;
        }
        const u32 v = n >= 31 ? static_cast<u32>(m >> (n - 31)) : static_cast<u32>(m << (31 - n));
        return catenae::detail::log2_q8_24(v) + (n - 31) * one;
    }

    template <int Ch>
    struct fixed_agc {
        fixed_numbers<Ch> n;
        u64               q = 0, m = 0;
        u32               rq = 0, rm = 0, re = 0;
        i32               g = 0, applied = catenae::detail::k_gain_one;
        bool              rest = true;       // the gain's rest is carried
        bool              floored_means = false;
        bool              truncated_power = false;
        long              moved = 0;

        // The power, each weight times its square exactly (a 62-bit square and a 16-bit weight are
        // 78 bits) and shifted right s, floored: the square's two halves times the weight, so the
        // arithmetic is two 32 x 32 to 64-bit products, a shift and adds.
        u64 power(const i32* x) const {
            u64 p = 0;
            for (int c = 0; c < Ch; ++c) {
                const u64 sq = static_cast<u64>(static_cast<i64>(x[c]) * x[c]); // at most 2^62
                const u64 hi = (sq >> 32) * n.weights[c];                         // below 2^46
                const u64 lo = (sq & mask32) * n.weights[c];                      // below 2^48
                p += (hi << (32 - n.s)) + (lo >> n.s);
            }
            return p;
        }

        // The power of the first draft, the square shifted before it is weighted.
        u64 power_truncated(const i32* x) const {
            u64 p = 0;
            for (int c = 0; c < Ch; ++c) {
                const u64 sq = static_cast<u64>(static_cast<i64>(x[c]) * x[c]);
                p += n.weights[c] * (sq >> n.s);
            }
            return p;
        }

        void step(const i32* x) {
            const u64 p = truncated_power ? power_truncated(x) : power(x);
            if (floored_means) {
                one_pole_floored(q, p, n.gate_step);
                one_pole_floored(m, p, n.mean_step);
            }
            else {
                one_pole_c(q, rq, p, n.gate_c);
                one_pole_c(m, rm, p, n.mean_c);
            }
            if (q < n.gate || m < n.gate) {
                return;
            }
            ++moved;
            const i32 level = (log2_u64(m) - n.P * one) >> 1;
            const i32 asked = std::min(std::max(n.target - level, n.min_gain), n.max_gain);
            if (rest) {
                // g + floor((a (asked - g) + e) / 2^32) as asked + floor((e - c (asked - g)) / 2^32).
                const u32 c = asked < g ? n.attack_c : n.release_c;
                const i64 t = static_cast<i64>(re) - static_cast<i64>(c) * (static_cast<i64>(asked) - g);
                g           = asked + static_cast<i32>(t >> 32);
                re          = static_cast<u32>(static_cast<u64>(t) & mask32);
            }
            else {
                const u64 a = asked < g ? n.attack_step : n.release_step;
                const i64 t = static_cast<i64>(asked - g) * static_cast<i64>(a);
                g += static_cast<i32>(t >> 32);
            }
            applied = catenae::detail::exp2_q4_27(g);
        }
    };

    // ---- The method in double, the golden model's: the library's float equations in double.

    template <int Ch>
    struct double_agc {
        spec                   sp;
        std::array<double, Ch> w;
        double                 q = 0, m = 0, g = 0, e = 0;
        double                 gate = 0, gate_step = 0, mean_step = 0, attack = 0, release = 0;
        double                 target = 0, lo = 0, hi = 0;
        long                   moved = 0;

        double_agc(const spec& s, const std::array<double, Ch>& weights) : sp(s), w(weights) {
            const double nep = std::log(10.0) / 20.0;
            gate             = std::pow(10.0, (sp.gate_db - sp.reference_db) / 10.0);
            gate_step        = pole(sp.gate_time);
            mean_step        = pole(sp.integration);
            attack           = pole(sp.attack);
            release          = pole(sp.release);
            target           = (sp.target_db - sp.reference_db) * nep;
            lo               = sp.min_gain_db * nep;
            hi               = sp.max_gain_db * nep;
        }

        // The integer's own steps, rounded to Q0.32, in place of the exact ones.
        template <typename N>
        void take_steps(const N& n) {
            gate_step = std::ldexp(static_cast<double>(n.gate_step), -32);
            mean_step = std::ldexp(static_cast<double>(n.mean_step), -32);
            attack    = std::ldexp(static_cast<double>(n.attack_step), -32);
            release   = std::ldexp(static_cast<double>(n.release_step), -32);
        }

        void step(const double* x) {
            double p = 0;
            for (int c = 0; c < Ch; ++c) {
                p += w[c] * (x[c] * x[c]);
            }
            q += gate_step * (p - q);
            m += mean_step * (p - m);
            if (!(q >= gate && m >= gate)) {
                return;
            }
            ++moved;
            const double level = 0.5 * std::log(m);
            const double asked = std::min(std::max(target - level, lo), hi);
            const bool   falls = asked < g;
            const double s     = (falls ? attack : release) * (asked - g) - e;
            const double t     = g + s;
            if (falls ? (t >= asked && t <= g) : (t >= g && t <= asked)) {
                e = (t - g) - s;
                g = t;
            }
            else {
                e = 0;
                if (falls ? t < asked : t > asked) {
                    g = asked;
                }
            }
        }

        double gain_db() const {
            return g * 20.0 / std::log(10.0);
        }
    };

    double gain_db_of(i32 g) {
        return static_cast<double>(g) / one * bit_db;
    }

    // ---- Sections.

    // The split one-pole against 128-bit arithmetic, at random and at the edges.
    void split() {
        noise r{0x1234567u};
        long  checked = 0, wrong = 0;
        auto  draw64  = [&] { return (static_cast<u64>(static_cast<u32>(r.next() * 2147483648.0)) << 31) ^ static_cast<u32>(r.next() * 2147483648.0); };
        for (int k = 0; k < 2000000; ++k) {
            const u64 x  = draw64() & ((u64{1} << 62) - 1);
            const u64 y0 = draw64() & ((u64{1} << 62) - 1);
            const u64 a  = k % 7 == 0 ? (u64{1} << 32) : (static_cast<u64>(static_cast<u32>(r.next() * 2147483648.0)) * 2 + 1) & mask32;
            const u32 r0 = static_cast<u32>(draw64());
            u64       y  = y0;
            u32       rr = r0;
            one_pole(y, rr, x, a);
            u64 yc = y0;
            u32 rc = r0;
            one_pole_c(yc, rc, x, static_cast<u32>((u64{1} << 32) - a));
            if (yc != y || rc != rr) {
                ++wrong;
            }
            const i128 t     = (static_cast<i128>(x) - static_cast<i128>(y0)) * static_cast<i128>(a) + r0;
            const i128 floor = t >= 0 ? t >> 32 : -((-t + (i128{1} << 32) - 1) >> 32);
            const i128 rest  = t - floor * (i128{1} << 32);
            ++checked;
            if (static_cast<i128>(y) != static_cast<i128>(y0) + floor || static_cast<i128>(rr) != rest) {
                ++wrong;
            }
            // and it never passes x
            if ((x >= y0 && y > x) || (x <= y0 && y < x)) {
                ++wrong;
            }
        }
        std::printf("split: %ld one-pole steps against 128-bit arithmetic, in both forms, %ld differ or pass their input\n",
                    checked, wrong);
        long gains = 0, gwrong = 0;
        for (int k = 0; k < 2000000; ++k) {
            const i32 lo    = -(i32{34} << 24), hi = (i32{4} << 24) - 1;
            const i32 g     = static_cast<i32>(lo + (r.next() + 1.0) * 0.5 * (hi - lo));
            const i32 asked = static_cast<i32>(lo + (r.next() + 1.0) * 0.5 * (hi - lo));
            const u64 a     = k % 7 == 0 ? (u64{1} << 32) : (static_cast<u64>(static_cast<u32>(r.next() * 2147483648.0)) * 2 + 1) & mask32;
            const u32 e     = static_cast<u32>(draw64());
            const i128 t    = static_cast<i128>(asked - g) * static_cast<i128>(a) + e;
            const i128 fl   = t >= 0 ? t >> 32 : -((-t + (i128{1} << 32) - 1) >> 32);
            const i64 tc    = static_cast<i64>(e) - static_cast<i64>((u64{1} << 32) - a) * (static_cast<i64>(asked) - g);
            const i32 gc    = asked + static_cast<i32>(tc >> 32);
            ++gains;
            if (static_cast<i128>(gc) != g + fl || static_cast<u32>(static_cast<u64>(tc) & mask32) != static_cast<u32>(t - fl * (i128{1} << 32))
                || (asked >= g ? (gc < g || gc > asked) : (gc > g || gc < asked))) {
                ++gwrong;
            }
        }
        std::printf("split: %ld gain steps, the complement's form against 128-bit arithmetic, %ld differ or pass the gain asked\n",
                    gains, gwrong);
    }

    // The widths: the largest power, every sample at Q4.27's largest and every weight at Q2.14's,
    // and random samples and weights, each against 128-bit arithmetic.
    template <int Ch>
    void widths_for() {
        const spec             sp = microphone;
        std::array<double, Ch> w{};
        w.fill(65535.0 / 16384.0);
        auto n = make_fixed<Ch>(sp, w);
        n.weights.fill(65535u);
        auto exact_of = [&](const std::array<i32, Ch>& x) {
            i128 e = 0;
            for (int c = 0; c < Ch; ++c) {
                e += (static_cast<i128>(n.weights[c]) * (static_cast<i128>(x[c]) * x[c])) >> n.s;
            }
            return e;
        };
        std::array<i32, Ch> x{};
        x.fill(-2147483647 - 1);
        fixed_agc<Ch> a{n};
        const u64     p     = a.power(x.data());
        const bool    equal = static_cast<i128>(p) == exact_of(x);
        noise         r{0xC0FFEEu};
        long          wrong = 0;
        for (int k = 0; k < 1000000; ++k) {
            for (int c = 0; c < Ch; ++c) {
                x[c]            = static_cast<i32>(r.next() * 2147483648.0);
                a.n.weights[c]  = static_cast<u32>((r.next() + 1.0) * 32767.5);
            }
            n.weights = a.n.weights;
            if (static_cast<i128>(a.power(x.data())) != exact_of(x)) {
                ++wrong;
            }
        }
        std::printf("widths: Ch %2d, c %d, s %2d, P %2d: the largest power 2^%.4f, below 2^62: %s, as 128-bit: %s; "
                    "a million random frames, %ld differ\n",
                    Ch, ceil_log2(Ch), n.s, n.P, std::log2(static_cast<double>(p)), p < (u64{1} << 62) ? "yes" : "NO",
                    equal ? "equal" : "DIFFERS", wrong);
    }

    void widths() {
        widths_for<1>();
        widths_for<2>();
        widths_for<3>();
        widths_for<5>();
        widths_for<8>();
        widths_for<16>();
    }

    // The mean's level against double's, on steady noise: finding 12, with the two first drafts
    // beside it, means floored with no rest and the square truncated before it is weighted.
    void static_line() {
        std::printf("static: steady white noise, the mean's level less double's, dB, after 8 integrations\n");
        std::printf("%-6s %8s %8s %8s %8s %8s %8s %8s   %s\n", "format", "tau", "-110", "-90", "-70", "-50", "-30", "0",
                    "floored -70, -50; truncated -110, -90");
        double worst = 0;
        for (fmt f : {fmt::q15, fmt::q31, fmt::q4_27}) {
            for (double tau : {2400.0, 9600.0, 48000.0, 131072.0, 2880000.0}) {
                std::printf("%-6s %8.0f", name(f), tau);
                double contrast[4] = {NAN, NAN, NAN, NAN};
                for (double level : {-110.0, -90.0, -70.0, -50.0, -30.0, 0.0}) {
                    spec sp        = microphone;
                    sp.integration = tau;
                    sp.gate_db     = -150;
                    auto         n = make_fixed<1>(sp, {1.0});
                    fixed_agc<1> a{n};
                    fixed_agc<1> b{n};
                    fixed_agc<1> t{n};
                    b.floored_means   = true;
                    t.truncated_power = true;
                    double_agc<1> d(sp, {1.0});
                    noise         r{0x9E3779B9u};
                    const long    frames = static_cast<long>(8 * tau) + 48000;
                    for (long k = 0; k < frames; ++k) {
                        const i32    raw = raw_of(f, amp(level) * 0.999 * r.white());
                        const i32    x   = copy_of(f, raw);
                        const double v   = value_of(f, raw);
                        a.step(&x);
                        b.step(&x);
                        t.step(&x);
                        d.step(&v);
                    }
                    auto db = [&](u64 m) {
                        return m > 0 ? 10 * std::log10(static_cast<double>(m) / std::ldexp(1.0, n.P)) : -999.0;
                    };
                    if (d.m == 0.0 && a.m == 0) {
                        std::printf(" %8s", "both 0");
                        continue;
                    }
                    const double ref = 10 * std::log10(d.m);
                    std::printf(" %+8.4f", db(a.m) - ref);
                    worst = std::max(worst, std::fabs(db(a.m) - ref));
                    if (level == -70.0) {
                        contrast[0] = db(b.m) - ref;
                    }
                    if (level == -50.0) {
                        contrast[1] = db(b.m) - ref;
                    }
                    if (level == -110.0) {
                        contrast[2] = db(t.m) - ref;
                    }
                    if (level == -90.0) {
                        contrast[3] = db(t.m) - ref;
                    }
                }
                std::printf("  ");
                for (int k = 0; k < 4; ++k) {
                    if (std::isnan(contrast[k])) {
                        std::printf(" %7s", "both 0");
                    }
                    else {
                        std::printf(" %+7.3f", contrast[k]);
                    }
                    std::printf("%s", k == 1 ? ";" : "");
                }
                std::printf("\n");
            }
        }
        std::printf("  the method's worst, of every level not silent in both: %.1e dB\n", worst);
    }

    // The gain's step alone, asked a constant: finding 14.
    void stall() {
        std::printf("stall: the gain asked for +12 dB from 0 and -12 dB from +12, how far short it ends, dB, after 30 releases or attacks\n");
        for (double tau : {12000.0, 96000.0, 150000.0, 2880000.0}) {
            for (bool rest : {true, false}) {
                fixed_numbers<1> n{};
                n.release_step = step_q0_32(tau);
                n.attack_step  = step_q0_32(tau);
                for (double from_to : {+12.0, -12.0}) {
                    i32       g     = from_to > 0 ? 0 : bits_q8_24(12.0);
                    const i32 asked = from_to > 0 ? bits_q8_24(12.0) : 0;
                    u32       e     = 0;
                    long      at    = -1;
                    for (long k = 0; k < static_cast<long>(30 * tau); ++k) {
                        const u64 a = asked < g ? n.attack_step : n.release_step;
                        const i64 t = static_cast<i64>(asked - g) * static_cast<i64>(a) + (rest ? e : 0);
                        g += static_cast<i32>(t >> 32);
                        e = rest ? static_cast<u32>(static_cast<u64>(t) & mask32) : 0;
                        if (at < 0 && g == asked) {
                            at = k + 1;
                        }
                    }
                    std::printf("  tau %8.0f, %s, %s: %+.6f dB short%s", tau, rest ? "the rest carried" : "floored        ",
                                from_to > 0 ? "rising " : "falling", gain_db_of(asked - g),
                                at > 0 ? "" : " (never arrives)");
                    if (at > 0) {
                        std::printf(", there after %.2f of its time", at / tau);
                    }
                    std::printf("\n");
                }
            }
        }
    }

    // The gain's rise against double's at its own times: how near the integer gain follows.
    void rise() {
        std::printf("rise: the gain from 0 toward +12 dB, the integer gain less double's at 1, 3 and 10 times the release, dB\n");
        for (double tau : {12000.0, 150000.0, 2880000.0}) {
            const u64 a = step_q0_32(tau);
            i32       g = 0;
            u32       e = 0;
            const i32 asked = bits_q8_24(12.0);
            double    dg    = 0;  // double's gain, nepers
            double    de    = 0;
            const double askn = 12.0 * std::log(10.0) / 20.0;
            std::printf("  tau %8.0f:", tau);
            for (long k = 1; k <= static_cast<long>(10 * tau); ++k) {
                const i64 t = static_cast<i64>(asked - g) * static_cast<i64>(a) + e;
                g += static_cast<i32>(t >> 32);
                e = static_cast<u32>(static_cast<u64>(t) & mask32);
                const double s = pole(tau) * (askn - dg) - de;
                const double u = dg + s;
                de             = (u - dg) - s;
                dg             = u;
                if (k == static_cast<long>(tau) || k == static_cast<long>(3 * tau) || k == static_cast<long>(10 * tau)) {
                    std::printf("  %+.2e", gain_db_of(g) - dg * 20.0 / std::log(10.0));
                }
            }
            std::printf("   (Q0.32 step %llu, its time %.6f of the asked)\n", static_cast<unsigned long long>(a),
                        -1.0 / std::log1p(-std::ldexp(static_cast<double>(a), -32)) / tau);
        }
    }

    // The microphone over level steps, each format beside double: the gain and the output.
    void steps() {
        std::printf("steps: the microphone's numbers, noise at -40, -20, -5, -30 and -60 dB for 12 s each\n");
        const double levels[] = {-40, -20, -5, -30, -60};
        for (fmt f : {fmt::q15, fmt::q31, fmt::q4_27}) {
            auto          n = make_fixed<1>(microphone, {1.0});
            fixed_agc<1>  a{n};
            double_agc<1> d(microphone, {1.0});
            double_agc<1> dq(microphone, {1.0});
            dq.take_steps(n);
            noise         r{7};
            double        worst = 0, worst_q = 0, worst_out = 0;
            long          clipped = 0;
            double        ends[5]{};
            const double  top = f == fmt::q4_27 ? 16.0 : 1.0;
            for (int k = 0; k < 5; ++k) {
                for (long i = 0; i < 12 * 48000; ++i) {
                    const i32    raw = raw_of(f, amp(levels[k]) * r.white());
                    const i32    x   = copy_of(f, raw);
                    const double v   = value_of(f, raw);
                    a.step(&x);
                    d.step(&v);
                    dq.step(&v);
                    const i32    out  = apply(f, raw, a.applied);
                    const double outd = v * std::exp(d.g);
                    worst             = std::max(worst, std::fabs(gain_db_of(a.g) - d.gain_db()));
                    worst_q           = std::max(worst_q, std::fabs(gain_db_of(a.g) - dq.gain_db()));
                    if (std::fabs(outd) < top * (1.0 - 1e-6)) {
                        worst_out = std::max(worst_out, std::fabs(value_of(f, out) - outd));
                    }
                    else {
                        ++clipped;
                    }
                }
                ends[k] = gain_db_of(a.g);
            }
            std::printf("  %-6s the gain at each step's end %+.3f %+.3f %+.3f %+.3f %+.3f dB; beside double at worst %.2e dB;\n"
                        "         the output beside double's at worst %.1f dB of full scale (%.2f of its LSB), %ld frames past the word;\n"
                        "         the gain moved on %ld frames, double's on %ld; beside double at the integer's own steps,\n"
                        "         rounded to Q0.32, the gain at worst %.2e dB\n",
                        name(f), ends[0], ends[1], ends[2], ends[3], ends[4], worst, 20 * std::log10(worst_out),
                        worst_out / std::ldexp(1.0, -fraction(f)), clipped, a.moved, d.moved, worst_q);
        }
    }

    // The programme, K-weighted: the copy in Q4.27 through the library's K-weighting, beside double.
    void kweight() {
        std::printf("kweight: the programme's leveler, stereo, K-weighted, the level its mean reads less double's, dB\n");
        const auto kd = catenae::k_weighting_design<double>::make(fs);
        const auto kq = catenae::k_weighting_design<catenae::q4_27>::make(fs);
        if (!kd || !kq) {
            std::printf("  K-weighting refused\n");
            return;
        }
        struct sig {
            const char* label;
            double      freq; // 0 for noise
            double      level_db;
        };
        const sig sigs[] = {{"997 Hz, 0 dBFS", 997, 0},   {"10 kHz, 0 dBFS", 10000, 0}, {"10 kHz, -20 dBFS", 10000, -20},
                            {"100 Hz, -30 dBFS", 100, -30}, {"noise, -23 dB", 0, -23},   {"noise, -60 dB", 0, -60}};
        for (fmt f : {fmt::q15, fmt::q31, fmt::q4_27}) {
            std::printf("  %-6s", name(f));
            for (const sig& s : sigs) {
                spec sp    = programme;
                sp.gate_db = -150;
                auto n     = make_fixed<2>(sp, {1.0, 1.0});
                using bq   = catenae::biquad<catenae::q4_27, 2, 2>;
                using bd   = catenae::biquad<double, 2, 2>;
                auto cq    = catenae::chain(bq{*kq});
                auto cd    = catenae::chain(bd{*kd});
                auto mq    = std::make_unique<catenae::memory_of<decltype(cq)>>();
                auto md    = std::make_unique<catenae::memory_of<decltype(cd)>>();
                cq.reset(mq->state);
                cd.reset(md->state);
                fixed_agc<2>  a{n};
                double_agc<2> d(sp, {1.0, 1.0});
                noise         r{11};
                for (long k = 0; k < 10 * 48000; k += 64) {
                    std::array<i32, 128>    copy{};
                    std::array<double, 128> dv{};
                    for (int i = 0; i < 64; ++i) {
                        for (int c = 0; c < 2; ++c) {
                            const double v = s.freq > 0 ? amp(s.level_db) * 0.99999 * std::sin(2 * pi * s.freq * (k + i) / fs + c)
                                                        : amp(s.level_db) * r.white() * 0.577;
                            const i32 raw  = raw_of(f, f == fmt::q4_27 ? v : std::max(-1.0, std::min(v, 0.99999)));
                            copy[2 * i + c] = copy_of(f, raw);
                            dv[2 * i + c]   = value_of(f, raw);
                        }
                    }
                    cq.process(*mq, copy, copy);
                    cd.process(*md, dv, dv);
                    for (int i = 0; i < 64; ++i) {
                        a.step(&copy[2 * i]);
                        d.step(&dv[2 * i]);
                    }
                }
                const double fx  = 10 * std::log10(static_cast<double>(a.m) / std::ldexp(1.0, n.P));
                const double ref = 10 * std::log10(d.m);
                std::printf("  %s %+.1e", s.label, fx - ref);
            }
            std::printf("\n");
        }
    }

    // The programme over level steps, stereo, K-weighted, each format beside double: the gain and
    // the output.
    void programme_steps() {
        std::printf("programme: stereo noise, K-weighted, at -40, -23, -10, -30 and -70 dB for 12 s each\n");
        const auto kd = catenae::k_weighting_design<double>::make(fs);
        const auto kq = catenae::k_weighting_design<catenae::q4_27>::make(fs);
        if (!kd || !kq) {
            std::printf("  K-weighting refused\n");
            return;
        }
        const double levels[] = {-40, -23, -10, -30, -70};
        for (fmt f : {fmt::q15, fmt::q31, fmt::q4_27}) {
            auto          n  = make_fixed<2>(programme, {1.0, 1.0});
            using bq         = catenae::biquad<catenae::q4_27, 2, 2>;
            using bd         = catenae::biquad<double, 2, 2>;
            auto          cq = catenae::chain(bq{*kq});
            auto          cd = catenae::chain(bd{*kd});
            auto          mq = std::make_unique<catenae::memory_of<decltype(cq)>>();
            auto          md = std::make_unique<catenae::memory_of<decltype(cd)>>();
            cq.reset(mq->state);
            cd.reset(md->state);
            fixed_agc<2>  a{n};
            double_agc<2> d(programme, {1.0, 1.0});
            double_agc<2> dq(programme, {1.0, 1.0});
            dq.take_steps(n);
            noise         r{23};
            double        worst = 0, worst_q = 0, worst_out = 0, ends[5]{};
            long          clipped = 0;
            const double  top     = f == fmt::q4_27 ? 16.0 : 1.0;
            for (int k = 0; k < 5; ++k) {
                for (long i = 0; i < 12 * 48000; i += 64) {
                    std::array<i32, 128>    raw{}, copy{};
                    std::array<double, 128> dv{}, dc{};
                    for (int j = 0; j < 128; ++j) {
                        raw[j]  = raw_of(f, amp(levels[k]) * 0.577 * r.white());
                        copy[j] = copy_of(f, raw[j]);
                        dv[j]   = value_of(f, raw[j]);
                        dc[j]   = dv[j];
                    }
                    cq.process(*mq, copy, copy);
                    cd.process(*md, dc, dc);
                    for (int j = 0; j < 64; ++j) {
                        a.step(&copy[2 * j]);
                        d.step(&dc[2 * j]);
                        dq.step(&dc[2 * j]);
                        worst   = std::max(worst, std::fabs(gain_db_of(a.g) - d.gain_db()));
                        worst_q = std::max(worst_q, std::fabs(gain_db_of(a.g) - dq.gain_db()));
                        for (int c = 0; c < 2; ++c) {
                            const i32    out  = apply(f, raw[2 * j + c], a.applied);
                            const double outd = dv[2 * j + c] * std::exp(d.g);
                            if (std::fabs(outd) < top * (1.0 - 1e-6)) {
                                worst_out = std::max(worst_out, std::fabs(value_of(f, out) - outd));
                            }
                            else {
                                ++clipped;
                            }
                        }
                    }
                }
                ends[k] = gain_db_of(a.g);
            }
            std::printf("  %-6s the gain at each step's end %+.3f %+.3f %+.3f %+.3f %+.3f dB; beside double at worst %.2e dB;\n"
                        "         the output beside double's at worst %.1f dB of full scale (%.2f of its LSB), %ld samples past the word;\n"
                        "         the gain moved on %ld frames, double's on %ld; beside double at the integer's own steps,\n"
                        "         rounded to Q0.32, the gain at worst %.2e dB\n",
                        name(f), ends[0], ends[1], ends[2], ends[3], ends[4], worst, 20 * std::log10(worst_out),
                        worst_out / std::ldexp(1.0, -fraction(f)), clipped, a.moved, d.moved, worst_q);
        }
    }

    // Silence: the mean is 0 and the log never runs, because the gate is at least the power's LSB.
    // Then silence after a passage: the frames on which the gain still moves, against the float
    // card's bound, gate_frames x ln(q / gate), and the frames until each mean is exactly 0.
    void silence() {
        auto         n = make_fixed<1>(microphone, {1.0});
        fixed_agc<1> a{n};
        const i32    zero = 0;
        for (long k = 0; k < 480000; ++k) {
            a.step(&zero);
        }
        std::printf("silence: 10 s of zeros from reset, the mean %llu, the gate %llu, the gain moved on %ld frames, applied %s unity\n",
                    static_cast<unsigned long long>(a.m), static_cast<unsigned long long>(a.n.gate), a.moved,
                    a.applied == catenae::detail::k_gain_one ? "is" : "is NOT");
        for (double tau : {9600.0, 150000.0, 2880000.0}) {
            spec sp        = microphone;
            sp.integration = tau;
            auto         m = make_fixed<1>(sp, {1.0});
            fixed_agc<1> b{m};
            noise        r{5};
            for (long k = 0; k < static_cast<long>(8 * tau); ++k) {
                const i32 x = copy_of(fmt::q31, raw_of(fmt::q31, 0.999 * r.next()));
                b.step(&x);
            }
            const double q0 = static_cast<double>(b.q), m0 = static_cast<double>(b.m);
            const long   before = b.moved;
            long         q_zero = -1, m_zero = -1;
            for (long k = 1; k <= static_cast<long>(80 * tau) + 4000000; ++k) {
                b.step(&zero);
                if (q_zero < 0 && b.q == 0) {
                    q_zero = k;
                }
                if (m_zero < 0 && b.m == 0) {
                    m_zero = k;
                    break;
                }
            }
            const double bound = std::ceil(sp.gate_time * std::log(q0 / static_cast<double>(m.gate)));
            std::printf("  after a passage at -4.8 dB, integration %.0f: the gain moved on %ld frames of silence (the float's bound %.0f);\n"
                        "    the envelope exactly 0 after %ld frames, %.2f of its time x ln of its value; the mean after %ld, %.2f\n",
                        tau, b.moved - before, bound, q_zero, q_zero / (sp.gate_time * std::log(q0)), m_zero,
                        m_zero / (tau * std::log(m0)));
        }
    }

    // Settled: a constant power for 60 times the longest time, in each format: the envelope and the
    // mean are exactly the power, the gain exactly the gain its mean asks for, and a further
    // 100000 frames change none of their bits.
    void settle() {
        std::printf("settle: a constant at -26 dB of full scale for 60 times the release, the microphone's numbers\n");
        for (fmt f : {fmt::q15, fmt::q31, fmt::q4_27}) {
            auto         n = make_fixed<1>(microphone, {1.0});
            fixed_agc<1> a{n};
            const i32    raw = raw_of(f, amp(-26.0));
            const i32    x   = copy_of(f, raw);
            for (long k = 0; k < static_cast<long>(60 * microphone.release); ++k) {
                a.step(&x);
            }
            const u64 p     = a.power(&x);
            const i32 level = (log2_u64(a.m) - n.P * one) >> 1;
            const i32 asked = std::min(std::max(n.target - level, n.min_gain), n.max_gain);
            const auto before = a;
            for (long k = 0; k < 100000; ++k) {
                a.step(&x);
            }
            const bool still = a.q == before.q && a.m == before.m && a.g == before.g && a.rq == before.rq
                               && a.rm == before.rm && a.re == before.re && a.applied == before.applied;
            std::printf("  %-6s the envelope %s the power, the mean %s it, the gain %s the gain asked for (%+.6f dB); "
                        "100000 frames more change %s\n",
                        name(f), a.q == p ? "is" : "is NOT", a.m == p ? "is" : "is NOT", a.g == asked ? "is" : "is NOT",
                        gain_db_of(a.g), still ? "no bit" : "BITS");
        }
    }

    // What fixed point refuses, and where the edges fall, by the channel count.
    void limits() {
        std::printf("limits: by the channel count, the power's place and the least gate fixed point holds\n");
        for (int ch : {1, 2, 3, 4, 5, 8, 16}) {
            const int c = ceil_log2(ch);
            const int P = 52 - c;
            std::printf("  Ch %2d: P %2d, the power's LSB %.2f dB of full scale squared; the least gate (one LSB) %.2f dB\n", ch,
                        P, -10 * std::log10(std::ldexp(1.0, P)), 10 * std::log10(std::ldexp(1.0, -P)));
        }
        std::printf("  the gate rounded to the power's units, at Ch 1 (P 52) and Ch 2 (P 51), the worst error:\n");
        for (double g : {-156.0, -150.0, -140.0, -130.0, -120.0, -100.0, -70.0}) {
            std::printf("    %+7.1f dB:", g);
            for (int P : {52, 51}) {
                const double units = std::pow(10.0, g / 10.0) * std::ldexp(1.0, P);
                const double kept  = std::nearbyint(units);
                std::printf("  %12.1f units, rounded %+.4f dB", units, kept >= 1 ? 10 * std::log10(kept / units) : -999.0);
            }
            std::printf("\n");
        }
        {
            // log2_q8_24 against log2 in double, over every leading bit and random mantissas.
            noise  r{0xBADC0DEu};
            double worst = 0;
            u32    at    = 0;
            for (int k = 0; k < 4000000; ++k) {
                const int sh = k % 32;
                u32       v  = (static_cast<u32>(r.next() * 2147483648.0) | 0x80000000u) >> sh;
                v            = std::max<u32>(v, 1u);
                const double err = std::fabs(catenae::detail::log2_q8_24(v) / static_cast<double>(one) - std::log2(static_cast<double>(v)));
                if (err > worst) {
                    worst = err;
                    at    = v;
                }
            }
            // The level is half the log of a power, so its error in dB is the log's in dB of power.
            std::printf("  log2_q8_24 against log2, 4 million arguments: at worst %.3e bits, %.3e dB of the level, at %u\n",
                        worst, worst * 10 * std::log10(2.0), at);
        }
        std::printf("  the gain applied, exp2_q4_27 of the gain in Q8.24, against the exact gain:\n");
        for (double db : {24.0, 12.0, 0.0, -12.0, -40.0, -80.0, -120.0, -150.0, -168.0, -170.0}) {
            const i32    g   = bits_q8_24(db);
            const i32    ap  = catenae::detail::exp2_q4_27(g);
            const double got = 20 * std::log10(std::max(1, ap) / std::ldexp(1.0, 27));
            std::printf("    %+7.1f dB: %11d in Q4.27, %+.2e dB off%s\n", db, ap, ap > 0 ? got - db : 0.0,
                        ap > 0 ? "" : " (0: the input muted)");
        }
        std::printf("  the most gain: below 4 bits, %.4f dB (exp2_q4_27's domain, Q4.27's 16)\n", 4 * bit_db);
        std::printf("  a weight: below 4 in Q2.14, and a positive one at least 2^-15 (%.3e), which rounds to 1\n", std::ldexp(1.0, -15));
        for (double tau : {1.0, 1e3, 1e5, 1e6, 1e7, 1e8, 1e9, 6.2e9, 8.5e9, 8.6e9}) {
            const u64    a  = step_q0_32(tau);
            const double ta = a > 0 ? -1.0 / std::log1p(-std::ldexp(static_cast<double>(a), -32)) : 0;
            std::printf("  a time of %.1e frames: step %llu in Q0.32, the time it runs %+.4f %% of its own; a time near it, "
                        "up to %.4f %%\n",
                        tau, static_cast<unsigned long long>(a), a > 0 ? 100 * (ta / tau - 1) : -100.0,
                        100 * tau / std::ldexp(1.0, 33));
        }
    }

} // namespace

int main(int argc, char** argv) {
    const std::string only = argc > 1 ? argv[1] : "";
    auto              run  = [&](const char* name, void (*f)()) {
        if (only.empty() || only == name) {
            f();
        }
    };
    run("split", split);
    run("widths", widths);
    run("limits", limits);
    run("silence", silence);
    run("settle", settle);
    run("stall", stall);
    run("rise", rise);
    run("static", static_line);
    run("steps", steps);
    run("kweight", kweight);
    run("programme", programme_steps);
}
