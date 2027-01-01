// Copyright 2026 Timothy Place
// every_buffer.cpp: a host that sets a design at every buffer of 64 frames, which ../cuts/restart.cpp does not
// run. ramped_biquad<S, 1, 4>, mono, a 20 Hz high-pass of 48 kHz, 96,000 frames: the order toggled between 1
// and 2 every 16 buffers; the order walked 1 to 8 and back, a step a buffer; the corner swept 20 to 200 Hz and
// back at order 4, a new corner a buffer. The largest output, and the largest any design in the walk gives the
// same signal once settled. Over the copy with cuts.patch it is today's ramp; with ramped_ahead.patch, `ahead`.
//
//   ../cuts/build.sh TREE OUT every_buffer.cpp && OUT
#include "cuts_support.h"
using namespace cuts;

constexpr double rate = 48000.0;

template <typename S>
void format(const char* name) {
    using V      = storage_t<S>;
    using T      = ramped_biquad<S, 1, 4>;
    using design = ramped_biquad_design<S, 4>;
    for (int signal = 0; signal < 2; ++signal) {
        for (int walk = 0; walk < 3; ++walk) {
            for (const std::uint32_t r : {64u, 1024u}) {
                const std::size_t    n = 96000;
                const std::vector<V> x = signal ? tone<S>(n, 0.5, 50.0 / rate) : constant<S>(n, 0.5);
                const auto           at = [&](std::size_t buffer) {
                    unsigned order = 4;
                    double   hz    = 20.0;
                    if (walk == 0) order = 1 + (buffer / 16) % 2;
                    if (walk == 1) order = 1 + (buffer % 14 < 8 ? buffer % 14 : 14 - buffer % 14);
                    if (walk == 2) hz = 20.0 * std::pow(10.0, (buffer % 200 < 100 ? buffer % 200 : 200 - buffer % 200) / 100.0);
                    return design{*butterworth_design<S, 8>::from_spec(bq(hz / rate, 1, order)), r};
                };
                T    stage{at(0)};
                auto st = std::make_unique<typename T::state>();
                typename T::workspace w{};
                stage_traits<T>::reset(stage, *st);
                std::vector<V> y(n);
                for (std::size_t i = 0; i < n; i += 64) {
                    stage.set_design(at(i / 64));
                    stage.run(*st, w, span<const V>(x.data() + i, 64), span<V>(y.data() + i, 64));
                }
                double settled = 0;
                for (std::size_t b = 0; b < 200; ++b) {
                    const std::vector<V> alone = through<T, design, V>(at(b), x);
                    settled = std::max(settled, largest(alone, n - 4800, n, one_of<S>()));
                }
                std::printf("%-6s %-8s %-44s ramp %4u: largest %-10.4g any design settled %.4g\n", name, signal ? "tone" : "constant",
                            walk == 0 ? "order 1, 2 every 16 buffers" : walk == 1 ? "order 1 to 8 and back, a step a buffer" : "corner 20 to 200 Hz and back, order 4",
                            r, largest(y, 9600, n, one_of<S>()), settled);
            }
        }
    }
}

int main() {
    flush_to_zero();
    format<float>("float");
    format<q31>("q31");
}
