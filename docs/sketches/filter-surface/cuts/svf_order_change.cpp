// Copyright 2026 Timothy Place
// A cut whose order changes under signal, svf family, in the type of four sections (orders 1 to 8), mono, at
// 48 kHz, in every format: the largest output from the change on (the ramp and 24,000 frames after it) less the
// largest either design gives the same signal once settled, in full scales. The change is made after 24,000
// frames (48,000 at the 20 Hz corner).
//
//   signals     a constant of 0.5; a 50 Hz tone of amplitude 0.5
//   cuts        high-passes at 20, 100, 1,000 and 5,000 Hz; low-passes at 1,000 and 5,000 Hz
//   resonance   0, 0.5 and 0.9 (the spec's, both designs)
//   changes     one parity: 2 to 4, 4 to 2, 1 to 3, 2 to 8; across parity: 1 to 2, 2 to 1, 3 to 4, 4 to 3, 7 to 8, 8 to 1
//   ramps       the design's ramp_frames: 0 (a jump), 64, 1,024 and 4,800 frames
//
//   ./build.sh TREE OUT/svf_order_change svf_order_change.cpp && OUT/svf_order_change > svf_order_change.txt
//   (a line a format, resonance, parity and signal: the worst over the cuts and changes at each ramp, and where)
#include <array>
#include <string>
#include <utility>
#include "cuts_support.h"
using namespace cuts;

constexpr double rate = 48000.0;
constexpr std::array<std::uint32_t, 4> ramps = {0, 64, 1024, 4800};
struct cut {
    double hz;
    int hp;
};
constexpr std::array<cut, 6> cuts_list = {cut{20, 1}, cut{100, 1}, cut{1000, 1}, cut{5000, 1}, cut{1000, 0}, cut{5000, 0}};
struct change {
    unsigned from, to;
    bool across;
};
constexpr std::array<change, 10> changes = {change{2, 4, false}, change{4, 2, false}, change{1, 3, false},
                                            change{2, 8, false}, change{1, 2, true},  change{2, 1, true},
                                            change{3, 4, true},  change{4, 3, true},  change{7, 8, true},
                                            change{8, 1, true}};

struct worst {
    double excess = 0, out = 0, settled = 0;
    std::string where;
};

template <typename S>
void format(const char* name) {
    using V = storage_t<S>;
    using T = svf<S, 1, 4>;
    using design = svf_design<S, 4>;
    const double one = one_of<S>();
    long refused = 0, made = 0;
    std::string first_refused;
    for (const double resonance : {0.0, 0.5, 0.9}) {
        // [parity][signal][ramp]
        worst w[2][2][4];
        for (const cut& c : cuts_list) {
            const std::size_t at = c.hz < 50 ? 48000 : 24000;
            for (const change& ch : changes) {
                for (std::size_t ri = 0; ri < ramps.size(); ++ri) {
                    const std::uint32_t r = ramps[ri];
                    const auto a = design::from_spec(sv<S>(c.hz / rate, c.hp, ch.from, resonance, r));
                    const auto b = design::from_spec(sv<S>(c.hz / rate, c.hp, ch.to, resonance, r));
                    if (!a || !b) {
                        ++refused;
                        if (first_refused.empty()) {
                            char text[96];
                            std::snprintf(text, sizeof text, "%s %g Hz, order %u, resonance %g (%s)",
                                          c.hp ? "high-pass" : "low-pass", c.hz, a ? ch.to : ch.from, resonance,
                                          status_words(a ? b.error() : a.error()));
                            first_refused = text;
                        }
                        continue;
                    }
                    ++made;
                    const std::size_t n = at + r + 24000;
                    for (int signal = 0; signal < 2; ++signal) {
                        const std::vector<V> x = signal ? tone<S>(n, 0.5, 50.0 / rate) : constant<S>(n, 0.5);
                        const std::vector<V> y = two<T, design, V>(*a, *b, x, at);
                        const std::vector<V> ya = through<T, design, V>(*a, x);
                        const std::vector<V> yb = through<T, design, V>(*b, x);
                        const double out = largest(y, at, n, one);
                        const double settled = std::max(largest(ya, at - 4800, at, one), largest(yb, n - 4800, n, one));
                        worst& cell = w[ch.across ? 1 : 0][signal][ri];
                        if (out - settled > cell.excess) {
                            cell.excess = out - settled;
                            cell.out = out;
                            cell.settled = settled;
                            char where[96];
                            std::snprintf(where, sizeof where, "%s %g Hz, %u to %u", c.hp ? "high-pass" : "low-pass", c.hz,
                                          ch.from, ch.to);
                            cell.where = where;
                        }
                    }
                }
            }
        }
        for (int parity = 0; parity < 2; ++parity) {
            for (int signal = 0; signal < 2; ++signal) {
                std::printf("%-6s resonance %.1f %-13s %-8s", name, resonance, parity ? "across parity" : "one parity",
                            signal ? "tone" : "constant");
                const worst* top = &w[parity][signal][0];
                for (std::size_t ri = 0; ri < ramps.size(); ++ri) {
                    std::printf(" %10.3g", w[parity][signal][ri].excess);
                    if (w[parity][signal][ri].excess > top->excess) {
                        top = &w[parity][signal][ri];
                    }
                }
                if (top->excess > 0) {
                    std::printf("   worst: %s, output %.4g where either settles at %.4g", top->where.c_str(), top->out,
                                top->settled);
                }
                std::puts("");
            }
        }
    }
    std::printf("%-6s pairs of designs made %ld, refused %ld%s%s\n\n", name, made, refused,
                refused ? "; the first: " : "", first_refused.c_str());
}

int main() {
    flush_to_zero();
    std::puts("the largest amount, in full scales, by which the output passes the settled level of either design; "
              "columns: a ramp of 0 (a jump), 64, 1,024 and 4,800 frames");
    format<float>("float");
    format<double>("double");
    format<q31>("q31");
    format<q4_27>("q4_27");
    format<q15>("q15");
}
