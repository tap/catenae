// Copyright 2026 Timothy Place

// The model's float32 figures again, on the library's own kernels and under the compiler's
// floating point: catenae/detail/svf_kernel.h's svf_frame and svf_derived, and
// catenae/detail/biquad_kernel.h's biquad_cascade_frame, in float. kernel_check.sh builds this
// file with multiply and add never fused and with them fused, and saves what each build prints.
//
// It asks what numpy cannot: whether a figure of the model, whose float32 fuses nothing, moves
// when a compiler contracts a product and a sum. The crossovers, the layouts, the tones and the
// fits are the model's (q2_tree.py, q4_low_corners.py, q7_limits.py), written again here.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/svf_kernel.h"

CATENAE_BEGIN_NAMESPACE


void check_failed(check) noexcept {
    std::abort();
}


CATENAE_END_NAMESPACE

namespace sketch {

    using catenae::detail::biquad_cascade_frame;
    using catenae::detail::biquad_row;
    using catenae::detail::svf_derived;
    using catenae::detail::svf_frame;
    using catenae::detail::svf_pair;
    using catenae::detail::svf_row;

    constexpr double      k_pi    = 3.14159265358979323846264338327950288;
    constexpr std::size_t k_bands = 10;
    constexpr std::size_t k_pool  = 128;

    float g_of(double cycles) {
        const float f = static_cast<float>(cycles);
        if (f <= 0.25f) {
            return std::tan(static_cast<float>(k_pi) * f);
        }
        return 1.0f / std::tan(static_cast<float>(k_pi) * (0.5f - f));
    }

    enum class out { low, high, allpass };

    struct section {
        svf_row<float>  row{};
        svf_pair<float> derived{};
        svf_pair<float> ic{};

        void set(float g, float k, out what) {
            row[0]  = g;
            row[1]  = k;
            row[2]  = what == out::low ? 0.0f : 1.0f;
            row[3]  = what == out::low ? 0.0f : (what == out::high ? -k : -(2.0f * k));
            row[4]  = what == out::low ? 1.0f : (what == out::high ? -1.0f : 0.0f);
            derived = svf_derived(g, k);
            ic      = {};
        }

        float run(float v0) {
            return svf_frame(row, derived, ic, v0);
        }
    };

    /// The Q of each section of a Butterworth filter of `order` (2 or 4), least first.
    std::size_t butterworth_q(int order, std::array<float, 2>& q) {
        if (order == 2) {
            q[0] = static_cast<float>(std::sqrt(0.5));
            return 1;
        }
        q[0] = static_cast<float>(1.0 / (2.0 * std::sin(3.0 * k_pi / 8.0)));
        q[1] = static_cast<float>(1.0 / (2.0 * std::sin(k_pi / 8.0)));
        return 2;
    }

    /// A Linkwitz-Riley split of order 4 or 8 and the all-pass its sum is, as lists of sections.
    struct family {
        int                  order = 4;
        std::size_t          count = 0; ///< sections a side
        std::array<float, 4> k{};       ///< a side's sections, the Butterworth's twice
        std::size_t          passes = 0;
        std::array<float, 2> pass_k{};

        explicit family(int order_)
        : order{order_} {
            std::array<float, 2> q{};
            passes = butterworth_q(order / 2, q);
            for (std::size_t i = 0; i < passes; ++i) {
                pass_k[i] = 1.0f / q[i];
            }
            // LR8's order is the model's: Q 0.5412, 1.3066, 0.5412, 1.3066.
            for (std::size_t r = 0; r < 2; ++r) {
                for (std::size_t i = 0; i < passes; ++i) {
                    k[count++] = 1.0f / q[i];
                }
            }
        }
    };

    /// The compensated tree, balanced, after D'Appolito: the model's common.tree_shape.
    struct tree {
        struct node {
            std::size_t band = 0;
            bool        leaf = true;
            std::size_t low = 0, high = 0;            ///< children
            std::size_t low_first = 0, low_count = 0; ///< the low side's sections, then its all-passes
            std::size_t high_first = 0, high_count = 0;
        };

        std::array<section, k_pool>   pool{};
        std::array<node, 2 * k_bands> nodes{};
        std::size_t                   used = 0, made = 0;
        std::array<float, k_bands>    bands{};

        std::size_t add(const family& fam, float g, out what) {
            if (what == out::allpass) {
                for (std::size_t i = 0; i < fam.passes; ++i) {
                    pool[used++].set(g, fam.pass_k[i], what);
                }
                return fam.passes;
            }
            for (std::size_t i = 0; i < fam.count; ++i) {
                pool[used++].set(g, fam.k[i], what);
            }
            return fam.count;
        }

        std::size_t build(const family& fam, const std::array<float, k_bands>& g, std::size_t lo, std::size_t hi) {
            const std::size_t me = made++;
            if (hi - lo == 1) {
                nodes[me].band = lo;
                nodes[me].leaf = true;
                return me;
            }
            const std::size_t p = lo + (hi - lo) / 2;
            nodes[me].leaf      = false;
            nodes[me].low_first = used;
            nodes[me].low_count = add(fam, g[p - 1], out::low);
            for (std::size_t cp = p + 1; cp < hi; ++cp) {
                nodes[me].low_count += add(fam, g[cp - 1], out::allpass);
            }
            nodes[me].high_first = used;
            nodes[me].high_count = add(fam, g[p - 1], out::high);
            for (std::size_t cp = lo + 1; cp < p; ++cp) {
                nodes[me].high_count += add(fam, g[cp - 1], out::allpass);
            }
            const std::size_t low  = build(fam, g, lo, p);
            const std::size_t high = build(fam, g, p, hi);
            nodes[me].low          = low;
            nodes[me].high         = high;
            return me;
        }

        void run(std::size_t at, float x) {
            const node& n = nodes[at];
            if (n.leaf) {
                bands[n.band] = x;
                return;
            }
            float low = x;
            for (std::size_t i = 0; i < n.low_count; ++i) {
                low = pool[n.low_first + i].run(low);
            }
            float high = x;
            for (std::size_t i = 0; i < n.high_count; ++i) {
                high = pool[n.high_first + i].run(high);
            }
            run(n.low, low);
            run(n.high, high);
        }

        float sum(std::size_t count, float x) {
            run(0, x);
            float total = 0.0f;
            for (std::size_t b = 0; b < count; ++b) {
                total += bands[b];
            }
            return total;
        }
    };

    /// A least-squares fit of a sine and a cosine, in double.
    struct fit {
        double ss = 0.0, cc = 0.0, sc = 0.0, ys = 0.0, yc = 0.0;

        void add(double s, double c, double y) {
            ss += s * s;
            cc += c * c;
            sc += s * c;
            ys += y * s;
            yc += y * c;
        }

        double peak() const {
            const double det = ss * cc - sc * sc;
            const double a   = (ys * cc - yc * sc) / det;
            const double b   = (yc * ss - ys * sc) / det;
            return std::sqrt(a * a + b * b);
        }
    };

    double db(double x) {
        return 20.0 * std::log10(x);
    }

    /// The gain, dB, of step(x) at a tone of `cycles` per sample and peak `amp`.
    template <typename Step>
    double gain_db(Step&& step, double cycles, double amp, long settle, long measure) {
        fit in{};
        fit got{};
        for (long n = 0; n < settle + measure; ++n) {
            const double phase = 2.0 * k_pi * std::fmod(cycles * static_cast<double>(n), 1.0);
            const double s     = std::sin(phase);
            const double c     = std::cos(phase);
            const float  x     = static_cast<float>(amp * s);
            const float  y     = step(x);
            if (n >= settle) {
                in.add(s, c, static_cast<double>(x));
                got.add(s, c, static_cast<double>(y));
            }
        }
        return db(got.peak() / in.peak());
    }

    double log_step(double low, double high, std::size_t i, std::size_t count) {
        return low * std::exp(std::log(high / low) * static_cast<double>(i) / static_cast<double>(count - 1));
    }

    /// The n - 1 crossovers of a layout, Hz: q2_tree.py's layout().
    void layout(int which, std::size_t n, std::array<double, k_bands>& hz) {
        for (std::size_t i = 0; i + 1 < n; ++i) {
            const double x = static_cast<double>(i);
            if (which == 0) { // octave: between the lowest IEC octave centres from 31.6 Hz
                hz[i] = 1000.0 * std::pow(10.0, 3.0 * (2.0 * (x - 5.0) + 1.0) / 20.0);
            }
            else if (which == 1) { // third: a third of an octave apart about 1 kHz
                hz[i] = 1000.0 * std::pow(10.0, (x - (static_cast<double>(n) - 2.0) / 2.0) / 10.0);
            }
            else if (which == 2) { // low third: the lowest third-octave bands' upper edges, from 22.4 Hz
                hz[i] = 1000.0 * std::pow(10.0, (2.0 * (x - 17.0) + 1.0) / 20.0);
            }
            else if (n == 2) { // wide: evenly in the logarithm from 40 Hz to 12 kHz
                hz[i] = std::sqrt(40.0 * 12000.0);
            }
            else {
                hz[i] = log_step(40.0, 12000.0, i, n - 1);
            }
        }
    }

    constexpr std::array<const char*, 4> k_layouts = {"octave", "third", "low third", "wide"};

    void tree_sums(double rate) {
        std::printf(
            "A. The compensated tree's sum, float: the worst |sum| from 0 dB over 36 tones of peak 0.5 from 20 Hz\n");
        std::printf("   to 20 kHz, 20000 frames to settle and 12000 measured, by layout, dB.\n");
        for (int order : {4, 8}) {
            const family fam{order};
            double       over[4] = {0.0, 0.0, 0.0, 0.0};
            for (std::size_t n = 2; n <= k_bands; ++n) {
                std::printf("   LR%d %2zu bands:", order, n);
                for (int which = 0; which < 4; ++which) {
                    std::array<double, k_bands> hz{};
                    layout(which, n, hz);
                    std::array<float, k_bands> g{};
                    for (std::size_t i = 0; i + 1 < n; ++i) {
                        g[i] = g_of(hz[i] / rate);
                    }
                    double worst = 0.0;
                    for (std::size_t t = 0; t < 36; ++t) {
                        tree it{};
                        it.build(fam, g, 0, n);
                        const double level = gain_db([&](float x) { return it.sum(n, x); },
                                                     log_step(20.0, 20000.0, t, 36) / rate, 0.5, 20000, 12000);
                        worst              = std::fmax(worst, std::fabs(level));
                    }
                    over[which] = std::fmax(over[which], worst);
                    std::printf("  %s %.5f", k_layouts[static_cast<std::size_t>(which)], worst);
                }
                std::printf("\n");
            }
            std::printf("   LR%d, the worst over 2 to 10 bands:", order);
            for (int which = 0; which < 4; ++which) {
                std::printf("  %s %.5f", k_layouts[static_cast<std::size_t>(which)], over[which]);
            }
            std::printf("\n");
        }
        std::printf("\n");
    }

    /// A two-way split's two sides, each its own sections (the first's states are the same bits a side).
    struct two_way {
        std::array<section, 4> lows{};
        std::array<section, 4> highs{};
        std::size_t            count = 0;

        two_way(const family& fam, float g)
        : count{fam.count} {
            for (std::size_t i = 0; i < count; ++i) {
                lows[i].set(g, fam.k[i], out::low);
                highs[i].set(g, fam.k[i], out::high);
            }
        }

        void run(float x, float& low, float& high) {
            low  = x;
            high = x;
            for (std::size_t i = 0; i < count; ++i) {
                low  = lows[i].run(low);
                high = highs[i].run(high);
            }
        }
    };

    /// The cookbook's low-pass or high-pass row at Q 1/sqrt(2), made in double and rounded once.
    biquad_row<float> cookbook(bool high, double cycles) {
        const double w0    = 2.0 * k_pi * cycles;
        const double alpha = std::sin(w0) / (2.0 * std::sqrt(0.5));
        const double omc   = 2.0 * std::sin(k_pi * cycles) * std::sin(k_pi * cycles);
        const double opc   = 2.0 * std::cos(k_pi * cycles) * std::cos(k_pi * cycles);
        const double a0    = 1.0 + alpha;
        const double b0    = (high ? opc : omc) / 2.0;
        const double b1    = high ? -opc : omc;
        return {static_cast<float>(b0 / a0), static_cast<float>(b1 / a0), static_cast<float>(b0 / a0),
                static_cast<float>(-2.0 * std::cos(w0) / a0), static_cast<float>((1.0 - alpha) / a0)};
    }

    void low_corners() {
        std::printf(
            "B. A two-way LR4 at a low corner, float: the worst |low + high| from 0 dB over the corner and ten\n");
        std::printf(
            "   within 2 %% of it, 17 tones from a quarter of the corner to four times it at peaks 0.9 and 0.0009,\n");
        std::printf("   half a second to settle and half a second measured; on the state-variable kernel and on the\n");
        std::printf("   biquad kernel with the cookbook's rows made in double and rounded once. dB.\n");
        const family fam{4};
        for (double rate : {48000.0, 96000.0}) {
            for (double corner : {20.0, 100.0}) {
                double     svf    = 0.0;
                double     biquad = 0.0;
                const long half   = static_cast<long>(0.5 * rate);
                for (std::size_t scan = 0; scan < 11; ++scan) {
                    const double fc = corner * log_step(0.98, 1.02, scan, 11) / rate;
                    for (std::size_t t = 0; t < 17; ++t) {
                        const double tone = fc * log_step(0.25, 4.0, t, 17);
                        for (double amp : {0.9, 0.9e-3}) {
                            two_way split{fam, g_of(fc)};
                            svf                                          = std::fmax(svf, std::fabs(gain_db(
                                                     [&](float x) {
                                                         float low  = 0.0f;
                                                         float high = 0.0f;
                                                         split.run(x, low, high);
                                                         return low + high;
                                                     },
                                                     tone, amp, half, half)));
                            const std::array<biquad_row<float>, 2> lows  = {cookbook(false, fc), cookbook(false, fc)};
                            const std::array<biquad_row<float>, 2> highs = {cookbook(true, fc), cookbook(true, fc)};
                            std::array<float, 4>                   zl{};
                            std::array<float, 4>                   zh{};
                            biquad =
                                std::fmax(biquad, std::fabs(gain_db(
                                                      [&](float x) {
                                                          return biquad_cascade_frame<float, 2>(lows, zl.data(), x)
                                                                 + biquad_cascade_frame<float, 2>(highs, zh.data(), x);
                                                      },
                                                      tone, amp, half, half)));
                        }
                    }
                }
                std::printf("   %3.0f Hz at %5.0f Hz: state-variable %.5f, biquad %.4f\n", corner, rate, svf, biquad);
            }
        }
        std::printf("\n");
    }

    void constant(double rate) {
        std::printf(
            "C. A constant c into a two-way crossover from rest, float, four seconds: the largest over the last\n");
        std::printf("   1000 frames of |low - c| / c and of |low + high - c| / c, dB.\n");
        for (int order : {4, 8}) {
            const family fam{order};
            for (double corner : {20.0, 100.0, 1000.0}) {
                for (float c : {1.0f, 0.5f, 0.001f}) {
                    two_way    split{fam, g_of(corner / rate)};
                    const long frames = static_cast<long>(4.0 * rate);
                    double     shy    = 0.0;
                    double     off    = 0.0;
                    for (long n = 0; n < frames; ++n) {
                        float low  = 0.0f;
                        float high = 0.0f;
                        split.run(c, low, high);
                        if (n >= frames - 1000) {
                            shy = std::fmax(shy, std::fabs(static_cast<double>(low) - static_cast<double>(c)));
                            off = std::fmax(off, std::fabs(static_cast<double>(low + high) - static_cast<double>(c)));
                        }
                    }
                    std::printf("   LR%d %4.0f Hz c = %g: low short of c", order, corner, static_cast<double>(c));
                    if (shy > 0.0) {
                        std::printf(" %.1f,", db(shy / static_cast<double>(c)));
                    }
                    else {
                        std::printf(" exact,");
                    }
                    if (off > 0.0) {
                        std::printf(" sum off c %.1f\n", db(off / static_cast<double>(c)));
                    }
                    else {
                        std::printf(" sum off c exact\n");
                    }
                }
            }
        }
        std::printf("\n");
    }

    void dry_null(double rate) {
        std::printf(
            "D. A dry path beside the bands, float: out = 0.5 in + 0.5 (low + high), a two-way LR4 at 1 kHz, a\n");
        std::printf(
            "   tone of peak 0.5 at its null, 1 kHz, 12000 frames to settle and 24000 measured: the level, dB.\n");
        const family fam{4};
        two_way      split{fam, g_of(1000.0 / rate)};
        const double level = gain_db(
            [&](float x) {
                float low  = 0.0f;
                float high = 0.0f;
                split.run(x, low, high);
                return 0.5f * x + 0.5f * (low + high);
            },
            1000.0 / rate, 0.5, 12000, 24000);
        std::printf("   LR4: %.1f\n", level);
        std::printf("\n");
    }

} // namespace sketch

int main() {
    sketch::tree_sums(48000.0);
    sketch::low_corners();
    sketch::constant(48000.0);
    sketch::dry_null(48000.0);
    return 0;
}
