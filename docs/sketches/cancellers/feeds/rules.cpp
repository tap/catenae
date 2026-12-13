// The design's 12.6: the rules for the novelty discount and the narrowband guard over two
// references, on a far end of one talker through two far-room paths (the talker moving at 15 s) and
// of two independent talkers, open loop, the echo preset in float at 16 kHz and a hop of 128 frames,
// within the priors' band. Built by run.sh against the library as it is and against rules.patch's
// two other rules. Throwaway evidence: nothing in the library builds on it.
//
// Copyright 2026 Timothy Place
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/closed_loop.h"
#include "cancellers/echo_scenario.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"

namespace cn = catenae_test::cancellers;

namespace {

    constexpr std::size_t hop   = 128;
    constexpr std::size_t parts = 8;
    constexpr std::size_t taps  = hop * parts;
    constexpr double      rate  = 16000.0;
    using stage_t               = catenae::canceller<float, 2, 1, hop, parts, catenae::kalman>;

    struct dut2 {
        stage_t                                      c;
        std::unique_ptr<stage_t::state>              st = std::make_unique<stage_t::state>();
        std::unique_ptr<stage_t::workspace>          ws = std::make_unique<stage_t::workspace>();
        std::vector<float>                           in = std::vector<float>(3 * hop);
        std::vector<float>                           out = std::vector<float>(4 * hop);
        explicit dut2(const stage_t& s) : c(s) { c.reset(*st); }
        void run(const double* x0, const double* x1, const double* y, double* e) {
            for (std::size_t i = 0; i < hop; ++i) {
                in[3 * i] = static_cast<float>(x0[i]);
                in[3 * i + 1] = static_cast<float>(x1[i]);
                in[3 * i + 2] = static_cast<float>(y[i]);
            }
            c.run(*st, *ws, in, out);
            for (std::size_t i = 0; i < hop; ++i) e[i] = static_cast<double>(out[4 * i + 2]);
        }
        std::vector<float> path(std::size_t r) {
            std::vector<float> t(taps);
            stage_t::path(*st, *ws, 0, r, t);
            return t;
        }
    };

    // A FIR's next output over a history ring.
    struct fir {
        std::vector<double> h;
        std::vector<double> x;
        std::size_t         at = 0;
        explicit fir(std::vector<double> taps_) : h(std::move(taps_)), x(h.size(), 0.0) {}
        double step(double v) {
            at = (at + x.size() - 1) % x.size();
            x[at] = v;
            double acc = 0.0;
            for (std::size_t k = 0; k < h.size(); ++k) acc += h[k] * x[(at + k) % x.size()];
            return acc;
        }
    };

    enum class source { speech, voiced, white };

    struct src {
        source                 kind;
        std::mt19937           gen;
        cn::normal<double>     dist{0.0, 1.0};
        double                 s1[2] = {0, 0}, s2[2] = {0, 0};
        std::size_t            n = 0;
        src(source k, unsigned seed) : kind(k), gen(seed) {}
        double next() {
            const double a1[] = {-2.0 * 0.97 * std::cos(0.03 * 2.0 * M_PI * 3.0), 0.97 * 0.97};
            const double a2[] = {-2.0 * 0.95 * std::cos(0.11 * 2.0 * M_PI * 3.0), 0.95 * 0.95};
            double w = 0.0;
            if (kind == source::white) return dist(gen);
            if (kind == source::voiced) {
                // a held note at 300 Hz at 16 kHz: a sawtooth-like train of period 53, over a faint noise
                w = (n % 53 == 0) ? 7.0 : 0.0;
                w += 0.01 * dist(gen);
                ++n;
                const double b1[] = {-2.0 * 0.9 * std::cos(2.0 * M_PI * 300.0 / rate), 0.81};
                w = w - b1[0] * s1[0] - b1[1] * s1[1];
                s1[1] = s1[0]; s1[0] = w;
                return 0.3 * w;
            }
            w = dist(gen);
            w = w - a1[0] * s1[0] - a1[1] * s1[1]; s1[1] = s1[0]; s1[0] = w;
            w = w - a2[0] * s2[0] - a2[1] * s2[1]; s2[1] = s2[0]; s2[0] = w;
            return 0.1 * w;
        }
    };

    struct scene {
        const char* name;
        source      a;
        source      b;       // the second reference's source where independent
        bool        stereo;  // one talker through two far-room paths; else two sources
    };

    std::vector<double> unit(std::vector<double> f) {
        double e = 0; for (double v : f) e += v * v;
        for (double& v : f) v /= std::sqrt(e);
        return f;
    }

    void run(const char* rule, int stats) {
        const scene scenes[] = {{"stereo speech", source::speech, source::speech, true},
                                {"stereo voiced", source::voiced, source::voiced, true},
                                {"stereo white", source::white, source::white, true},
                                {"voiced + speech", source::voiced, source::speech, false},
                                {"speech + voiced", source::speech, source::voiced, false}};
        for (const scene& s : scenes) {
            auto spec = stage_t::spec_type::echo(static_cast<float>(rate));
            if (stats == 0) spec = spec.with_novelty_smoothing(0.0f).with_narrowband_guard(0.0f);
            if (stats == 1) spec = spec.with_narrowband_guard(0.0f);
            if (stats == 2) spec = spec.with_novelty_smoothing(0.0f);
            const auto made = stage_t::from_spec(spec);
            ASSERT_TRUE(made.has_value()) << static_cast<int>(made.error());
            dut2 d(made.value());
            const auto F0 = cn::random_decaying_rir<double>(taps - 64, 31);
            const auto F1 = cn::random_decaying_rir<double>(taps - 64, 32);
            std::vector<double> G0 = unit(cn::random_decaying_rir<double>(96, 41));
            std::vector<double> G1 = unit(cn::random_decaying_rir<double>(96, 42));
            fir f0(F0), f1(F1), g0(G0), g1(G1);
            src a(s.a, 7), b(s.b, 8);
            std::mt19937 ng(9); cn::normal<double> nd(0.0, 1.0);
            std::array<double, hop> x0{}, x1{}, y{}, e{}, dd{};
            const std::size_t hops = static_cast<std::size_t>(30.0 * rate / hop);
            const std::size_t change = static_cast<std::size_t>(15.0 * rate / hop);
            std::vector<double> sup; double echo = 0, res = 0;
            for (std::size_t blk = 0; blk < hops; ++blk) {
                if (blk == change && s.stereo) {
                    g1 = fir(unit(cn::random_decaying_rir<double>(96, 43))); // the far talker moves
                }
                for (std::size_t i = 0; i < hop; ++i) {
                    const double va = a.next();
                    if (s.stereo) {
                        x0[i] = g0.step(va) + 1e-3 * nd(ng);
                        x1[i] = g1.step(va) + 1e-3 * nd(ng);
                    } else {
                        x0[i] = va;
                        x1[i] = b.next();
                    }
                    dd[i] = f0.step(x0[i]) + f1.step(x1[i]);
                    y[i] = dd[i] + 1e-4 * nd(ng);
                }
                d.run(x0.data(), x1.data(), y.data(), e.data());
                for (std::size_t i = 0; i < hop; ++i) { echo += dd[i] * dd[i]; const double r = e[i] - (y[i] - dd[i]); res += r * r; }
                if ((blk + 1) % static_cast<std::size_t>(0.5 * rate / hop) == 0) {
                    sup.push_back(10.0 * std::log10(echo / (res + 1e-300)));
                    echo = 0; res = 0;
                }
            }
            const auto p0 = d.path(0), p1 = d.path(1);
            std::vector<double> t0(F0), t1(F1);
            std::printf("[ rules ] %s stats %d %s: mis %.1f %.1f; suppression per 0.5 s:", rule, stats, s.name,
                        cn::misalignment_db(t0, p0), cn::misalignment_db(t1, p1));
            for (double v : sup) std::printf(" %.0f", v);
            std::printf("\n");
            std::fflush(stdout);
        }
    }

#if defined(CATENAE_EXPLORE_REF0)
    constexpr const char* k_rule = "ref0";
#elif defined(CATENAE_EXPLORE_PERREF)
    constexpr const char* k_rule = "perref";
#else
    constexpr const char* k_rule = "library";
#endif
    TEST(rules, Off) { run(k_rule, 0); }
    TEST(rules, Novelty) { run(k_rule, 1); }
    TEST(rules, Guard) { run(k_rule, 2); }
    TEST(rules, Both) { run(k_rule, 3); }

} // namespace
