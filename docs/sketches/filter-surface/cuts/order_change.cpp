// Copyright 2026 Timothy Place
// A cut whose order changes under signal, biquad family, in a type of four sections (orders 1 to 8), mono, at 48 kHz:
// the largest output from the change on (the ramp and 96,000 frames after it), beside the largest either design
// gives the same signal once settled. The change is made after 48,000 frames of the signal.
//
//   signals   a constant of 0.5; a 50 Hz tone of amplitude 0.5
//   cuts      high-passes at 20, 40, 80 and 100 Hz; a low-pass at 1 kHz
//   changes   one parity: 2 to 4, 4 to 2, 1 to 3, 3 to 1, 2 to 8; across parity: 1 to 2, 2 to 1, 2 to 3, 3 to 2,
//             3 to 4, 4 to 3, 7 to 8
//   ramps     a step (0 frames), 64, 1,024, 4,800 and 48,000 frames
//   forms     `ramped`  ramped_biquad of the patched copy (float, double, q31)
//             `stepped` biquad, its design set between calls (float, double, q31; the step alone)
//             `plain`, `bridge`, `direct`, `ahead`: candidates.h's forms (float, double); `plain` is
//             ramped_biquad's arithmetic and is printed to show the sketch stage is the library's
//             `cancelled` form::plain over rows whose first-order row is two poles, one cancelled, at rest too
//             `fade`    two biquads fed the same input, their outputs faded linearly over the ramp's frames
//             by the host: the new design's stage reset where the fade starts (float, double, q31)
//             `fade+`   the same, the new design's stage run from 4,800 frames before the fade
//
//   ./build.sh TREE OUT/order_change order_change.cpp && OUT/order_change > order_change.txt
//   (a table of every case, then a summary a form)
#include <array>
#include <string>
#include <utility>
#include "candidates.h"
#include "cuts_support.h"
using namespace cuts;

constexpr double rate = 48000.0;
constexpr std::size_t at = 48000, after_ramp = 96000;
constexpr std::array<std::uint32_t, 5> ramps = {0, 64, 1024, 4800, 48000};
struct cut {
    double hz;
    int hp;
};
constexpr std::array<cut, 5> cuts_list = {cut{20, 1}, cut{40, 1}, cut{80, 1}, cut{100, 1}, cut{1000, 0}};
struct change {
    unsigned from, to;
    bool across;
};
constexpr std::array<change, 12> changes = {change{2, 4, false}, change{4, 2, false}, change{1, 3, false},
                                            change{3, 1, false}, change{2, 8, false}, change{1, 2, true},
                                            change{2, 1, true},  change{2, 3, true},  change{3, 2, true},
                                            change{3, 4, true},  change{4, 3, true},  change{7, 8, true}};

struct worst {
    double excess = 0; // the largest output past the settled level, full scales
    double out = 0, settled = 0;
    std::string where;
};

template <typename S>
struct run {
    using V = storage_t<S>;
    using design = biquad_design<S, 4>;

    static std::vector<V> ramped(const design& a, const design& b, const std::vector<V>& x, std::uint32_t r) {
        using T = ramped_biquad<S, 1, 4>;
        return two<T, typename T::design_type, V>({a, r}, {b, r}, x, at);
    }

    static std::vector<V> stepped(const design& a, const design& b, const std::vector<V>& x, std::uint32_t) {
        return two<biquad<S, 1, 4>, design, V>(a, b, x, at);
    }

    static std::vector<V> rows_cancelled(const design& a, const design& b, const std::vector<V>& x,
                                         std::uint32_t r) {
        return candidate_of<form::plain>(cancelled(a.table()), cancelled(b.table()), x, r);
    }

    template <form F>
    static std::vector<V> candidate(const design& a, const design& b, const std::vector<V>& x, std::uint32_t r) {
        return candidate_of<F>(a.table(), b.table(), x, r);
    }

    template <form F>
    static std::vector<V> candidate_of(const typename design::table_type& a, const typename design::table_type& b,
                                       const std::vector<V>& x, std::uint32_t r) {
        order_ramp<V, 4, 1, F> stage{a, r};
        auto st = std::make_unique<typename order_ramp<V, 4, 1, F>::state>();
        stage.reset(*st);
        std::vector<V> y(x.size());
        for (std::size_t i = 0; i < x.size(); i += 64) {
            if (i == at) {
                stage.set_design(b, r);
            }
            stage.run(*st, x.data() + i, y.data() + i, std::min<std::size_t>(64, x.size() - i));
        }
        return y;
    }

    /// Two stages: the old design's carries on, the new one's starts from reset `lead` frames before the
    /// change, and the host fades from one to the other over `r` frames (r = 0: the new one's output from the
    /// change on).
    static std::vector<V> faded(const design& a, const design& b, const std::vector<V>& x, std::uint32_t r,
                                std::size_t lead) {
        const std::vector<V> ya = through<biquad<S, 1, 4>, design, V>(a, x);
        const std::vector<V> tail(x.begin() + (at - lead), x.end());
        const std::vector<V> yb = through<biquad<S, 1, 4>, design, V>(b, tail);
        std::vector<V> y = ya;
        for (std::size_t i = at; i < x.size(); ++i) {
            const std::size_t k = i - at + 1;
            const double w = k >= r ? 1.0 : double(k) / double(r);
            const double mixed = (1.0 - w) * double(ya[i]) + w * double(yb[i - at + lead]);
            y[i] = std::is_floating_point<V>::value ? V(mixed) : V(std::nearbyint(mixed));
        }
        return y;
    }

    static std::vector<V> fade(const design& a, const design& b, const std::vector<V>& x, std::uint32_t r) {
        return faded(a, b, x, r, 0);
    }

    static std::vector<V> fade_led(const design& a, const design& b, const std::vector<V>& x, std::uint32_t r) {
        return faded(a, b, x, r, 4800);
    }
};

template <typename S, typename Run>
void table(const char* format, const char* name, Run&& runner, bool step_alone, worst& same, worst& across) {
    using V = storage_t<S>;
    const double one = one_of<S>();
    std::printf("\n%s, %s: largest output from the change on / largest settled output of either design (full scales)\n",
                format, name);
    std::printf("%-22s %-9s", "cut, signal", "orders");
    for (const std::uint32_t r : ramps) {
        if (!step_alone || r == 0) {
            std::printf(" %16u", r);
        }
    }
    std::puts("");
    for (const cut& c : cuts_list) {
        for (int signal = 0; signal < 2; ++signal) {
            for (const change& ch : changes) {
                const auto a = butterworth_design<S, 8>::from_spec(bq(c.hz / rate, c.hp, ch.from));
                const auto b = butterworth_design<S, 8>::from_spec(bq(c.hz / rate, c.hp, ch.to));
                char label[64];
                std::snprintf(label, sizeof label, "%s %g Hz, %s", c.hp ? "high-pass" : "low-pass", c.hz,
                              signal ? "tone" : "0.5");
                if (!a || !b) {
                    std::printf("%-22s %u to %u   refused\n", label, ch.from, ch.to);
                    continue;
                }
                std::printf("%-22s %u to %u  ", label, ch.from, ch.to);
                for (const std::uint32_t r : ramps) {
                    if (step_alone && r != 0) {
                        continue;
                    }
                    const std::size_t n = at + r + after_ramp;
                    const std::vector<V> x = signal ? tone<S>(n, 0.5, 50.0 / rate) : constant<S>(n, 0.5);
                    const std::vector<V> y = runner(*a, *b, x, r);
                    const double out = largest(y, at, n, one);
                    // Settled: each design's own output over the last 4,800 frames (five periods of the tone).
                    const std::vector<V> ya = through<biquad<S, 1, 4>, biquad_design<S, 4>, V>(*a, x);
                    const std::vector<V> yb = through<biquad<S, 1, 4>, biquad_design<S, 4>, V>(*b, x);
                    const double settled = std::max(largest(ya, at - 4800, at, one), largest(yb, n - 4800, n, one));
                    std::printf(" %8.3g/%-7.3g", out, settled);
                    worst& w = ch.across ? across : same;
                    if (out - settled > w.excess) {
                        w.excess = out - settled;
                        w.out = out;
                        w.settled = settled;
                        char where[96];
                        std::snprintf(where, sizeof where, "%s, %u to %u, %u frames", label, ch.from, ch.to, r);
                        w.where = where;
                    }
                }
                std::puts("");
            }
        }
    }
}

struct summary {
    std::string line;
};
static std::vector<std::string> lines;

template <typename S, typename Run>
void form_of(const char* format, const char* name, Run&& runner, bool step_alone = false) {
    worst same, across;
    table<S>(format, name, runner, step_alone, same, across);
    char text[512];
    std::snprintf(text, sizeof text,
                  "%-6s %-9s one parity: largest %.4g where either design settles at %.4g (%s); across parity: "
                  "largest %.4g where either settles at %.4g (%s)",
                  format, name, same.out, same.settled, same.where.empty() ? "never past the settled level" : same.where.c_str(),
                  across.out, across.settled, across.where.empty() ? "never past the settled level" : across.where.c_str());
    lines.emplace_back(text);
}

template <typename S>
void floating(const char* format) {
    form_of<S>(format, "ramped", run<S>::ramped);
    form_of<S>(format, "stepped", run<S>::stepped, true);
    form_of<S>(format, "plain", run<S>::template candidate<form::plain>);
    form_of<S>(format, "bridge", run<S>::template candidate<form::bridge>);
    form_of<S>(format, "direct", run<S>::template candidate<form::direct>);
    form_of<S>(format, "ahead", run<S>::template candidate<form::ahead>);
    form_of<S>(format, "cancelled", run<S>::rows_cancelled);
    form_of<S>(format, "fade", run<S>::fade);
    form_of<S>(format, "fade+", run<S>::fade_led);
}

int main() {
    flush_to_zero();
    floating<float>("float");
    floating<double>("double");
    form_of<q31>("q31", "ramped", run<q31>::ramped);
    form_of<q31>("q31", "stepped", run<q31>::stepped, true);
    form_of<q31>("q31", "fade", run<q31>::fade);
    form_of<q31>("q31", "fade+", run<q31>::fade_led);
    std::puts("\nsummary: the case of each form whose output passes the settled level by most");
    for (const std::string& l : lines) {
        std::puts(l.c_str());
    }
}
