// Copyright 2026 Timothy Place
// A design set while a ramp runs, ramped_biquad<S, 1, 4> in float and double, mono, at 48 kHz: the order goes
// from A to B at frame 48,000 and to C a fraction of the ramp later (a quarter, a half, the last three frames).
// The largest output from the first change on, less the largest any of the three designs gives the same signal
// once settled. Built over the patched copy it measures today's ramp; over the copy with ramped_ahead.patch,
// the rows read ahead, whose restart takes the rows the second state last read.
//
//   signals   a constant of 0.5; a 50 Hz tone of amplitude 0.5
//   cuts      high-passes at 20 and 100 Hz
//   orders    1, 2, 1; 1, 2, 4; 2, 1, 3; 3, 4, 1; 4, 3, 8
//   ramps     64, 1,024 and 4,800 frames
//
//   ./build.sh TREE OUT/restart restart.cpp && OUT/restart > restart.txt
#include "cuts_support.h"
using namespace cuts;

constexpr double rate = 48000.0;

template <typename S>
void format(const char* name) {
    using V = storage_t<S>;
    using T = ramped_biquad<S, 1, 4>;
    using design = ramped_biquad_design<S, 4>;
    const unsigned orders[5][3] = {{1, 2, 1}, {1, 2, 4}, {2, 1, 3}, {3, 4, 1}, {4, 3, 8}};
    for (int signal = 0; signal < 2; ++signal) {
        double worst = 0;
        char where[256] = "never past the settled level";
        for (const double hz : {20.0, 100.0}) {
            for (const auto& o : orders) {
                for (const std::uint32_t r : {64u, 1024u, 4800u}) {
                    for (const std::uint32_t second : {r / 4, r / 2, r - 3}) {
                        const std::size_t at = 48000, n = at + 2 * r + 24000;
                        const std::vector<V> x = signal ? tone<S>(n, 0.5, 50.0 / rate) : constant<S>(n, 0.5);
                        std::vector<design> d;
                        for (int i = 0; i < 3; ++i) {
                            d.push_back(design{*butterworth_design<S, 8>::from_spec(bq(hz / rate, 1, o[i])), r});
                        }
                        T stage{d[0]};
                        auto st = std::make_unique<typename T::state>();
                        typename T::workspace w{};
                        stage_traits<T>::reset(stage, *st);
                        std::vector<V> y(n);
                        for (std::size_t i = 0; i < n;) {
                            if (i == at) {
                                stage.set_design(d[1]);
                            }
                            if (i == at + second) {
                                stage.set_design(d[2]);
                            }
                            const std::size_t end = i < at ? at : (i < at + second ? at + second : n);
                            const std::size_t count = std::min<std::size_t>(64, end - i);
                            stage.run(*st, w, span<const V>(x.data() + i, count), span<V>(y.data() + i, count));
                            i += count;
                        }
                        double settled = 0;
                        for (int i = 0; i < 3; ++i) {
                            const std::vector<V> alone = through<T, design, V>(d[i], x);
                            settled = std::max(settled, largest(alone, n - 4800, n, 1.0));
                        }
                        const double out = largest(y, at, n, 1.0);
                        if (out - settled > worst) {
                            worst = out - settled;
                            std::snprintf(where, sizeof where,
                                          "high-pass %g Hz, orders %u, %u, %u, a ramp of %u frames, the second change %u frames in: "
                                          "output %.4g where the three settle at %.4g",
                                          hz, o[0], o[1], o[2], r, second, out, settled);
                        }
                    }
                }
            }
        }
        std::printf("%-6s %-8s largest excess %.3g: %s\n", name, signal ? "tone" : "constant", worst, where);
    }
}

int main() {
    flush_to_zero();
    format<float>("float");
    format<double>("double");
}
