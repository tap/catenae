// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/third-band, E3): the skeleton run on the host.
//
//   host_check impulse   the double stage's impulse responses at economy, divisor 1, for
//                        check_skeleton.py to hold against the formula
//   host_check float     at each of the sixteen designs, the float stage against the double one:
//                        the error, in dB below full scale, of a decimator and an interpolator
//                        driven by full-scale noise and by a -1 dB tone in the passband
//   host_check q15       the Q15 stage's output for a fixed input, for the fixed-point model
//   host_check latency   the library's FIR by 3 and its guard band filter beside the skeleton, at
//                        each profile: latency and its deviation in frames of the lower rate
//
// The float figures are meaningful only with the host's flush-to-zero as the library states it.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "catenae/guard_band.h"
#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "catenae/resample.h"
#include "catenae/stage_traits.h"
#include "thirdband_skeleton.h"

namespace {

    template <typename Stage, typename V>
    std::vector<V> run(const std::vector<V>& in) {
        const Stage                  stage{};
        catenae::state_of<Stage>     st{};
        catenae::workspace_of<Stage> work{};
        std::vector<V>               out(Stage::max_outputs_for(in.size()));
        const std::size_t made = stage.run(st, work, catenae::span<const V>(in.data(), in.size()),
                                           catenae::span<V>(out.data(), out.size()));
        out.resize(made);
        return out;
    }

    double db(double x) {
        return 20.0 * std::log10(x > 1e-300 ? x : 1e-300);
    }

    template <typename Profile, std::uint32_t Divisor>
    void float_row(const char* name) {
        const std::size_t   frames = 60000;
        const double        f_pass = static_cast<double>(Profile::passband.up) / Profile::passband.down / Divisor / 3.0;
        std::vector<double> noise(frames);
        std::vector<double> tone(frames);
        std::uint32_t       seed = 1;
        for (std::size_t i = 0; i < frames; ++i) {
            seed     = seed * 1664525u + 1013904223u;
            noise[i] = static_cast<double>(seed >> 8) / 8388608.0 - 1.0; // full scale, uniform
            tone[i]  = 0.891 * std::sin(2.0 * 3.141592653589793 * 0.37 * f_pass * static_cast<double>(i));
        }
        std::printf("%-13s d=%u ", name, static_cast<unsigned>(Divisor));
        for (const std::vector<double>* drive : {&noise, &tone}) {
            const std::vector<float> narrow(drive->begin(), drive->end());
            const std::vector<double> wide(narrow.begin(), narrow.end()); // the same values
            for (int up = 0; up < 2; ++up) {
                std::vector<double> ref;
                std::vector<float>  got;
                if (up == 0) {
                    ref = run<sketch::down3<double, 1, Profile, Divisor>, double>(wide);
                    got = run<sketch::down3<float, 1, Profile, Divisor>, float>(narrow);
                }
                else {
                    ref = run<sketch::up3<double, 1, Profile, Divisor>, double>(wide);
                    got = run<sketch::up3<float, 1, Profile, Divisor>, float>(narrow);
                }
                double worst = 0.0;
                double sum   = 0.0;
                for (std::size_t i = 0; i < ref.size(); ++i) {
                    const double e = std::fabs(static_cast<double>(got[i]) - ref[i]);
                    worst          = e > worst ? e : worst;
                    sum += e * e;
                }
                std::printf(" %s %s: peak %7.1f rms %7.1f |", drive == &noise ? "noise" : "tone ", up == 0 ? "down" : "up  ",
                            db(worst), db(std::sqrt(sum / static_cast<double>(ref.size()))));
            }
        }
        std::printf("\n");
    }

    template <typename Profile>
    void float_rows(const char* name) {
        float_row<Profile, 1>(name);
        float_row<Profile, 2>(name);
        float_row<Profile, 4>(name);
        float_row<Profile, 8>(name);
    }

    template <typename Profile>
    void latency_row(const char* name) {
        const auto fir_down = catenae::down3<float, 1, Profile>{}.latency();
        const auto fir_up   = catenae::up3<float, 1, Profile>{}.latency();
        const auto iir_down = sketch::down3<float, 1, Profile, 1>{}.latency();
        const auto iir_up   = sketch::up3<float, 1, Profile, 1>{}.latency();
        const auto guard    = catenae::guard_band<float, 1, catenae::half_band_kind::nonlinear, Profile>{}.latency();
        const auto linear   = catenae::guard_band<float, 1, catenae::half_band_kind::fir, Profile, catenae::guard_phase::linear>{}.latency();
        std::printf("%-13s fir down %7.3f  fir up %7.3f | iir down %6.3f +- %5.3f  iir up %6.3f +- %5.3f | guard band %6.3f +- %5.3f"
                    " | linear guard band %6.3f\n",
                    name, static_cast<double>(fir_down.nominal), static_cast<double>(fir_up.nominal) / 3.0,
                    static_cast<double>(iir_down.nominal), static_cast<double>(iir_down.deviation),
                    static_cast<double>(iir_up.nominal) / 3.0, static_cast<double>(iir_up.deviation) / 3.0,
                    static_cast<double>(guard.nominal), static_cast<double>(guard.deviation),
                    static_cast<double>(linear.nominal));
        // The library's own near-linear half-band beside its FIR by 2, for E7's comparison.
        const auto fir2  = catenae::down2<float, 1, Profile>{}.latency();
        const auto near2 = catenae::iir_down2<float, 1, Profile, 1, catenae::iir_phase::near_linear>{}.latency();
        std::printf("%-13s fir down2 %7.3f | near-linear iir down2 %6.3f +- %7.5f: %.3f of the FIR's\n", "",
                    static_cast<double>(fir2.nominal), static_cast<double>(near2.nominal),
                    static_cast<double>(near2.deviation),
                    static_cast<double>(near2.nominal) / static_cast<double>(fir2.nominal));
    }

} // namespace


int main(int argc, char** argv) {
    const char* mode = argc > 1 ? argv[1] : "";
    if (std::strcmp(mode, "impulse") == 0) {
        // An impulse at each of a decimator's three phases, and an interpolator's.
        for (std::size_t at = 0; at < 3; ++at) {
            std::vector<double> x(180, 0.0);
            x[at] = 1.0;
            std::printf("down %zu", at);
            for (double v : run<sketch::down3<double, 1, catenae::economy, 1>, double>(x)) {
                std::printf(" %.17g", v);
            }
            std::printf("\n");
        }
        std::vector<double> x(60, 0.0);
        x[0] = 1.0;
        std::printf("up 0");
        for (double v : run<sketch::up3<double, 1, catenae::economy, 1>, double>(x)) {
            std::printf(" %.17g", v);
        }
        std::printf("\n");
        return 0;
    }
    if (std::strcmp(mode, "float") == 0) {
        float_rows<catenae::super_economy>("super_economy");
        float_rows<catenae::economy>("economy");
        float_rows<catenae::balanced>("balanced");
        float_rows<catenae::transparent>("transparent");
        return 0;
    }
    if (std::strcmp(mode, "q15") == 0) {
        std::vector<std::int16_t> x(3000);
        std::uint32_t             seed = 1;
        for (std::int16_t& v : x) {
            seed = seed * 1664525u + 1013904223u;
            v    = static_cast<std::int16_t>(static_cast<std::int32_t>(seed >> 16) - 32768); // full scale
        }
        std::printf("down");
        for (std::int16_t v : run<sketch::down3<catenae::q15, 1, catenae::transparent, 1>, std::int16_t>(x)) {
            std::printf(" %d", v);
        }
        std::printf("\nup");
        x.resize(1000);
        for (std::int16_t v : run<sketch::up3<catenae::q15, 1, catenae::transparent, 1>, std::int16_t>(x)) {
            std::printf(" %d", v);
        }
        std::printf("\n");
        return 0;
    }
    if (std::strcmp(mode, "latency") == 0) {
        latency_row<catenae::super_economy>("super_economy");
        latency_row<catenae::economy>("economy");
        latency_row<catenae::balanced>("balanced");
        latency_row<catenae::transparent>("transparent");
        return 0;
    }
    std::fprintf(stderr, "usage: host_check impulse | float | q15 | latency\n");
    return 1;
}
