// Sketch: the method of agc, as a model. Throwaway evidence for docs/designs/agc.md; not library code.
//
// Copyright 2026 Timothy Place
//
// Three ways to gate, in double, one channel, no weighting, at 48 kHz:
//   A  the design as first written: one slow mean sets the level and is tested against the gate
//   B  the audit's remedy: the gate tested on the smaller of the slow mean and a fast one
//   C  the gated measurement: a fast mean decides whether a frame is read; one that is not read
//      moves neither the slow mean nor the gain
// and four ways to write the gain's step in float (section "stall"). The sections are named in
// main(); one argument runs one section. measure.sh builds and runs it; README.md says what each
// section is evidence for.
//
//   g++ -std=c++17 -O2 -ffp-contract=off model.cpp -o model && ./model

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace {

    constexpr double fs  = 48000.0;
    const double     kdb = 20.0 / std::log(10.0); // nepers to dB

    double amp(double db) {
        return std::pow(10.0, db / 20.0);
    }

    struct spec {
        double target_db, max_gain_db, min_gain_db, gate_db;
        double integration, gate_time, attack, release; // frames
    };

    // A microphone at 48 kHz three ways: the numbers the design was audited with (the gate time is
    // the audit's remedy's, 5 ms), the slowest corner of the trade, and the numbers proposed.
    const spec audited{-20, 24, -12, -50, 2400, 240, 4800, 96000};
    const spec slow{-20, 24, -12, -50, 19200, 480, 24000, 144000};
    const spec proposed{-20, 24, -12, -50, 9600, 480, 12000, 150000};

    struct named_spec {
        const char* name;
        const spec* s;
    };

    const named_spec microphones[] = {{"audited", &audited}, {"slow", &slow}, {"proposed", &proposed}};

    struct agc {
        char   variant;
        spec   s;
        double m = 0, q = 0, g = 0, e = 0;
        bool   active = false;

        static double pole(double tau) {
            return tau > 0 ? -std::expm1(-1.0 / tau) : 1.0;
        }

        double run(double x) {
            const double p = x * x;
            if (!(p <= std::numeric_limits<double>::max())) {
                return x * std::exp(g); // not read: nothing moves
            }
            const double gate = std::pow(10.0, s.gate_db / 10.0);
            q += pole(s.gate_time) * (p - q);
            if (variant == 'A') {
                m += pole(s.integration) * (p - m);
                active = m >= gate;
            }
            else if (variant == 'B') {
                m += pole(s.integration) * (p - m);
                active = std::min(m, q) >= gate;
            }
            else {
                active = q >= gate;
                if (active) {
                    m += pole(s.integration) * (p - m);
                }
            }
            if (active && m > 0) {
                const double level = 10.0 * std::log10(m);
                const double d     = std::clamp(s.target_db - level, s.min_gain_db, s.max_gain_db) / kdb;
                const double c     = pole(d < g ? s.attack : s.release);
                const double y     = c * (d - g) - e;                                    // the compensated sum,
                const double t     = std::clamp(g + y, std::min(g, d), std::max(g, d)); // never past the gain asked for
                e                  = (t - g) - y;
                g                  = t;
            }
            return x * std::exp(g);
        }

        double gain_db() const {
            return g * kdb;
        }
    };

    std::mt19937 rng(20261205);

    double white() { // unit power
        static std::normal_distribution<double> n(0.0, 1.0);
        return n(rng);
    }

    // Speech-like: syllables of noise at `level_db` under a raised cosine, 4 a second, in words of
    // 2 to 5 with gaps of 100 to 400 ms, in sentences of 3 to 7 words with pauses of 0.5 to 3 s,
    // over room noise at `noise_db`. `kind` marks each frame: 0 syllable, 1 word gap, 2 pause.
    void speech(double seconds, double level_db, double noise_db, std::vector<double>& x, std::vector<int>& kind) {
        std::uniform_real_distribution<double> u(0.0, 1.0);
        const auto                             frames = static_cast<std::size_t>(seconds * fs);
        x.assign(frames, 0.0);
        kind.assign(frames, 2);
        std::size_t  at = static_cast<std::size_t>(0.5 * fs);
        const double a  = amp(level_db) * std::sqrt(8.0 / 3.0); // a raised cosine squared has mean 3/8
        while (at < frames) {
            const int words = 3 + static_cast<int>(u(rng) * 5);
            for (int w = 0; w < words && at < frames; ++w) {
                const int syllables = 2 + static_cast<int>(u(rng) * 4);
                for (int k = 0; k < syllables && at < frames; ++k) {
                    const auto n = static_cast<std::size_t>((0.18 + 0.14 * u(rng)) * fs);
                    for (std::size_t i = 0; i < n && at < frames; ++i, ++at) {
                        const double env = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * static_cast<double>(i) / static_cast<double>(n));
                        x[at]            = a * env * white();
                        kind[at]         = 0;
                    }
                }
                const auto gap = static_cast<std::size_t>((0.1 + 0.3 * u(rng)) * fs);
                for (std::size_t i = 0; i < gap && at < frames; ++i, ++at) {
                    kind[at] = 1;
                }
            }
            at += static_cast<std::size_t>((0.5 + 2.5 * u(rng)) * fs);
        }
        const double n = amp(noise_db);
        for (double& v : x) {
            v += n * white();
        }
    }

    double level_db(const std::vector<double>& y, const std::vector<int>& kind, int which, std::size_t from) {
        double      sum = 0;
        std::size_t n   = 0;
        for (std::size_t i = from; i < y.size(); ++i) {
            if (kind[i] == which) {
                sum += y[i] * y[i];
                ++n;
            }
        }
        return 10.0 * std::log10(sum / static_cast<double>(n));
    }

    void pauses() {
        std::printf("\n[pause] a square wave at the level for 60 s, then 10 s of white noise at -60 dB: the gain's rise, dB\n");
        std::printf("%8s %10s %12s %12s %12s\n", "numbers", "passage", "A", "B", "C");
        for (const named_spec& ns : microphones) {
            const spec* s = ns.s;
            for (double level : {-10.0, -20.0, -30.0, -40.0}) {
                std::printf("%8s %7.0f dB", ns.name, level);
                for (char v : {'A', 'B', 'C'}) {
                    agc a{v, *s};
                    for (long i = 0; i < 60 * 48000L; ++i) {
                        a.run((i & 1) != 0 ? amp(level) : -amp(level));
                    }
                    const double before = a.gain_db();
                    for (long i = 0; i < 10 * 48000L; ++i) {
                        a.run(amp(-60.0) * white());
                    }
                    std::printf(" %+12.4f", a.gain_db() - before);
                }
                std::printf("\n");
            }
        }
    }

    void gate_times() {
        std::printf("\n[gate time] C, the passage at -20 dB, the gain's rise in the pause by the fast mean's time, dB\n");
        for (const named_spec& ns : microphones) {
            const spec* s = ns.s;
            for (double ms : {2.0, 5.0, 10.0, 20.0, 50.0}) {
                spec t      = *s;
                t.gate_time = ms * 48.0;
                agc a{'C', t};
                for (long i = 0; i < 60 * 48000L; ++i) {
                    a.run((i & 1) != 0 ? amp(-20.0) : -amp(-20.0));
                }
                const double before = a.gain_db();
                for (long i = 0; i < 10 * 48000L; ++i) {
                    a.run(amp(-60.0) * white());
                }
                std::printf("%8s  gate time %4.0f ms: %+8.4f\n", ns.name, ms, a.gain_db() - before);
            }
        }
    }

    void talk(const char* name, char variant, const spec& s, double talker_db, double noise_db) {
        std::vector<double> x;
        std::vector<int>    kind;
        rng.seed(7);
        speech(120.0, talker_db, noise_db, x, kind);
        agc                 a{variant, s};
        std::vector<double> y(x.size());
        std::vector<double> g(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            y[i] = a.run(x[i]);
            g[i] = a.gain_db();
        }
        // The gain's rise across each pause, and its movement within each run of syllables and gaps.
        const auto  from = static_cast<std::size_t>(30 * fs);
        double      rise_sum = 0, rise_max = 0, swing_sum = 0;
        int         pauses_seen = 0, sentences = 0;
        std::size_t i = from;
        while (i < x.size()) {
            const std::size_t start = i;
            const bool        pause = kind[i] == 2;
            while (i < x.size() && (kind[i] == 2) == pause) {
                ++i;
            }
            if (i == x.size()) {
                break;
            }
            if (pause) {
                const double r = *std::max_element(g.begin() + static_cast<long>(start), g.begin() + static_cast<long>(i)) - g[start];
                rise_sum += r;
                rise_max = std::max(rise_max, r);
                ++pauses_seen;
            }
            else {
                const auto mm = std::minmax_element(g.begin() + static_cast<long>(start), g.begin() + static_cast<long>(i));
                swing_sum += *mm.second - *mm.first;
                ++sentences;
            }
        }
        std::printf("%-8s %c  talker %+4.0f noise %+4.0f: syllables out %+7.2f dB, pauses' noise out %+7.2f dB, rise a pause %5.2f mean %5.2f max, "
                    "movement within a sentence %5.2f dB\n",
                    name, variant, talker_db, noise_db, level_db(y, kind, 0, from), level_db(y, kind, 2, from), rise_sum / pauses_seen, rise_max,
                    swing_sum / sentences);
    }

    void talkers() {
        std::printf("\n[speech] 120 s of speech-like bursts over room noise, the last 90 s measured; target -20 dB, gate -50 dB\n");
        for (double talker : {-12.0, -26.0, -40.0}) {
            talk("audited", 'A', audited, talker, -56.0);
            talk("audited", 'B', audited, talker, -56.0);
            talk("audited", 'C', audited, talker, -56.0);
            talk("slow", 'C', slow, talker, -56.0);
            talk("proposed", 'B', proposed, talker, -56.0);
            talk("proposed", 'C', proposed, talker, -56.0);
        }
        std::printf("the gate's window, proposed numbers, C: the talker falls toward a gate at -50 dB, and the noise rises toward it\n");
        for (double talker : {-36.0, -40.0, -44.0, -48.0, -52.0}) {
            talk("proposed", 'C', proposed, talker, -66.0);
        }
        for (double noise : {-60.0, -56.0, -54.0, -52.0, -50.0, -46.0}) {
            talk("proposed", 'C', proposed, -26.0, noise);
        }
    }

    void modulated() {
        std::printf("\n[bias] noise at -30 dB, steady and fully modulated: the output's level over the last 60 of 120 s, target -20 dB\n");
        for (const named_spec& ns : microphones) {
            const spec* s = ns.s;
            for (double fm : {0.0, 1.0, 2.0, 4.0, 8.0}) {
                agc    a{'C', *s};
                double out = 0;
                long   n   = 0;
                rng.seed(11);
                for (long i = 0; i < 120 * 48000L; ++i) {
                    const double env = fm > 0 ? std::sqrt(2.0 / 3.0) * (1.0 + std::sin(2.0 * 3.14159265358979323846 * fm * static_cast<double>(i) / fs)) : 1.0;
                    const double y   = a.run(amp(-30.0) * env * white());
                    if (i >= 60 * 48000L) {
                        out += y * y;
                        ++n;
                    }
                }
                std::printf("%8s  %s %4.0f Hz: %+7.2f dB\n", ns.name, fm > 0 ? "AM at" : "steady ", fm, 10.0 * std::log10(out / static_cast<double>(n)));
            }
        }
    }

    void onsets() {
        std::printf("\n[onset] noise settled at the first level, then at the second: the output over the target, and the time to within 3 and 1 dB\n");
        for (const named_spec& ns : microphones) {
            const spec* s = ns.s;
            for (double to : {-26.0, -6.0}) {
                agc a{'C', *s};
                rng.seed(13);
                for (long i = 0; i < 60 * 48000L; ++i) {
                    a.run(amp(-46.0) * white());
                }
                const double held = a.gain_db();
                long         t3 = -1, t1 = -1;
                for (long i = 0; i < 20 * 48000L; ++i) {
                    a.run(amp(to) * white());
                    const double over = to + a.gain_db() - s->target_db;
                    if (t3 < 0 && over < 3.0) {
                        t3 = i;
                    }
                    if (t1 < 0 && over < 1.0) {
                        t1 = i;
                    }
                }
                std::printf("%8s  -46 to %+4.0f dB: held %+6.2f dB, %5.1f dB over at the onset, within 3 dB after %5.0f ms", ns.name, to,
                            held, to + held - s->target_db, 1000.0 * static_cast<double>(t3) / fs);
                if (t1 < 0) {
                    std::printf(", never within 1 dB (the least gain leaves it %.1f dB over)\n", to + s->min_gain_db - s->target_db);
                }
                else {
                    std::printf(", 1 dB after %5.0f ms\n", 1000.0 * static_cast<double>(t1) / fs);
                }
            }
        }
        std::printf("[start] from reset, a talker at a steady level: the time until the output is within 3 and 1 dB of the target\n");
        for (const named_spec& ns : microphones) {
            const spec* s = ns.s;
            for (double level : {-36.0, -44.0}) {
                agc a{'C', *s};
                rng.seed(17);
                long t3 = -1, t1 = -1;
                for (long i = 0; i < 60 * 48000L; ++i) {
                    a.run(amp(level) * white());
                    const double under = s->target_db - (level + a.gain_db());
                    if (t3 < 0 && under < 3.0) {
                        t3 = i;
                    }
                    if (t1 < 0 && under < 1.0) {
                        t1 = i;
                    }
                }
                std::printf("%8s  %+4.0f dB: within 3 dB after %5.1f s, 1 dB after %5.1f s\n", ns.name, level,
                            static_cast<double>(t3) / fs, static_cast<double>(t1) / fs);
            }
        }
    }

    // The trade the times make: what speech-like material settles at and how much the gain moves
    // within a sentence, against how long an onset stays over the target.
    void grid() {
        std::printf("\n[times] C, release 144000: talker -26 dB over noise at -56 dB; and noise stepping from -46 to -26 dB\n");
        std::printf("%12s %8s | %14s %22s | %18s\n", "integration", "attack", "syllables out", "movement in a sentence", "within 3 dB after");
        for (double integration : {2400.0, 4800.0, 9600.0, 19200.0}) {
            for (double attack : {4800.0, 12000.0, 24000.0}) {
                spec s        = slow;
                s.integration = integration;
                s.attack      = attack;
                std::vector<double> x;
                std::vector<int>    kind;
                rng.seed(7);
                speech(120.0, -26.0, -56.0, x, kind);
                agc                 a{'C', s};
                std::vector<double> y(x.size());
                std::vector<double> g(x.size());
                for (std::size_t i = 0; i < x.size(); ++i) {
                    y[i] = a.run(x[i]);
                    g[i] = a.gain_db();
                }
                const auto  from  = static_cast<std::size_t>(30 * fs);
                double      swing = 0;
                int         n     = 0;
                std::size_t i     = from;
                while (i < x.size()) {
                    const std::size_t start = i;
                    const bool        pause = kind[i] == 2;
                    while (i < x.size() && (kind[i] == 2) == pause) {
                        ++i;
                    }
                    if (i < x.size() && !pause) {
                        const auto mm = std::minmax_element(g.begin() + static_cast<long>(start), g.begin() + static_cast<long>(i));
                        swing += *mm.second - *mm.first;
                        ++n;
                    }
                }
                agc b{'C', s};
                rng.seed(13);
                for (long k = 0; k < 60 * 48000L; ++k) {
                    b.run(amp(-46.0) * white());
                }
                long t3 = -1;
                for (long k = 0; k < 20 * 48000L && t3 < 0; ++k) {
                    b.run(amp(-26.0) * white());
                    if (-26.0 + b.gain_db() - s.target_db < 3.0) {
                        t3 = k;
                    }
                }
                std::printf("%9.0f ms %5.0f ms | %11.2f dB %19.2f dB | %15.0f ms\n", integration / 48.0, attack / 48.0, level_db(y, kind, 0, from),
                            swing / n, 1000.0 * static_cast<double>(t3) / fs);
            }
        }
    }

    // The gain's largest total rise over one second, as ITU-T G.169 clause 7.1.2 counts a rate.
    void rise() {
        std::printf("\n[rise] a square wave at -8 dB (the least gain asked for), then at -44 dB (the most): the largest rise in any one second\n");
        for (const named_spec& ns : microphones) {
            agc a{'C', *ns.s};
            for (long i = 0; i < 30 * 48000L; ++i) {
                a.run((i & 1) != 0 ? amp(-8.0) : -amp(-8.0));
            }
            const double        from = a.gain_db();
            std::vector<double> g(30 * 48000L);
            for (std::size_t i = 0; i < g.size(); ++i) {
                a.run((i & 1) != 0 ? amp(-44.0) : -amp(-44.0));
                g[i] = a.gain_db();
            }
            double most = 0;
            for (std::size_t i = 0; i + 48000 < g.size(); ++i) {
                most = std::max(most, g[i + 48000] - g[i]);
            }
            const double range = ns.s->max_gain_db - ns.s->min_gain_db;
            std::printf("%8s  release %6.0f frames: from %+6.2f dB, %5.2f dB in a second; the release alone gives %5.2f\n", ns.name, ns.s->release, from, most,
                        range * -std::expm1(-48000.0 / ns.s->release));
        }
    }

    // A programme's loudness as ITU-R BS.1770-4 gates it (400 ms blocks every 100 ms, those under
    // -70 dB left out, then those more than 10 dB under the mean of the rest), with no K-weighting.
    double gated_db(const std::vector<double>& y, std::size_t from) {
        std::vector<double> blocks;
        for (std::size_t at = from; at + 19200 <= y.size(); at += 4800) {
            double sum = 0;
            for (std::size_t i = at; i < at + 19200; ++i) {
                sum += y[i] * y[i];
            }
            blocks.push_back(sum / 19200.0);
        }
        const auto mean_over = [&blocks](double floor) {
            double sum = 0;
            long   n   = 0;
            for (double b : blocks) {
                if (b >= floor) {
                    sum += b;
                    ++n;
                }
            }
            return sum / static_cast<double>(n);
        };
        const double absolute = std::pow(10.0, -7.0);
        return 10.0 * std::log10(mean_over(std::max(absolute, 0.1 * mean_over(absolute))));
    }

    // Four materials, 180 s each, of unit scale: the caller sets their loudness.
    std::vector<double> material(int which) {
        std::vector<double> x;
        std::vector<int>    kind;
        const auto          frames = static_cast<std::size_t>(180 * fs);
        rng.seed(23);
        if (which == 0) { // steady noise
            x.resize(frames);
            for (double& v : x) {
                v = white();
            }
        }
        else if (which == 1) { // dialogue: the speech-like bursts, 34 dB over their room
            speech(180.0, 0.0, -34.0, x, kind);
        }
        else if (which == 2) { // music: a pad that swells by 3 dB twice a minute, and two hits a second 12 dB over it
            x.resize(frames);
            for (std::size_t i = 0; i < frames; ++i) {
                const double t   = static_cast<double>(i) / fs;
                const double pad = amp(3.0 * std::sin(2.0 * 3.14159265358979323846 * t / 30.0));
                const double hit = amp(12.0) * std::exp(-std::fmod(t, 0.5) / 0.04);
                x[i]             = (pad + hit) * white();
            }
        }
        else { // effects: a slam every 2.5 s that dies away in 120 ms, 45 dB over the room
            x.resize(frames);
            for (std::size_t i = 0; i < frames; ++i) {
                const double t = static_cast<double>(i) / fs;
                x[i]           = (std::exp(-std::fmod(t, 2.5) / 0.12) + amp(-45.0)) * white();
            }
        }
        return x;
    }

    void materials() {
        std::printf("\n[materials] four materials fed at one gated loudness, -30 dB: the output's gated loudness less the target of -23 dB\n");
        std::printf("   limits +-12 dB, gate -50 dB, integration 400 ms, gate time 10 ms; the last 120 of 180 s\n");
        std::printf("%10s %10s | %10s %10s %10s %10s | %8s\n", "attack", "release", "steady", "dialogue", "music", "effects", "spread");
        const double pairs[][2] = {{4800, 96000}, {24000, 144000}, {48000, 144000}, {144000, 144000}, {96000, 480000}, {480000, 480000}};
        std::vector<std::vector<double>> in;
        const auto                       from = static_cast<std::size_t>(60 * fs);
        for (int which = 0; which < 4; ++which) {
            in.push_back(material(which));
            const double scale = amp(-30.0 - gated_db(in.back(), from));
            for (double& v : in.back()) {
                v *= scale;
            }
        }
        for (const auto& pair : pairs) {
            const spec s{-23, 12, -12, -50, 19200, 480, pair[0], pair[1]};
            std::printf("%7.1f s %8.1f s |", pair[0] / fs, pair[1] / fs);
            double low = 1e9, high = -1e9;
            for (const auto& x : in) {
                agc                 a{'C', s};
                std::vector<double> y(x.size());
                for (std::size_t i = 0; i < x.size(); ++i) {
                    y[i] = a.run(x[i]);
                }
                const double off = gated_db(y, from) - s.target_db;
                low              = std::min(low, off);
                high             = std::max(high, off);
                std::printf(" %+7.2f dB", off);
            }
            std::printf(" | %5.2f dB\n", high - low);
        }
    }

    void unread() {
        std::printf("\n[not read] 0.1 s at -40 dB, then 40 s of NaN frames\n");
        agc a{'C', proposed};
        for (long i = 0; i < 4800; ++i) {
            a.run((i & 1) != 0 ? amp(-40.0) : -amp(-40.0));
        }
        const double g = a.g, m = a.m;
        for (long i = 0; i < 40 * 48000L; ++i) {
            a.run(std::numeric_limits<double>::quiet_NaN());
        }
        std::printf("the mean %s, the gain %s\n", a.m == m ? "unchanged" : "CHANGED", a.g == g ? "unchanged" : "CHANGED");
    }

    // The gain's step in float, three ways: how far it stops from the gain asked for.
    double settle(int form, double tau, double from_db, double to_db) {
        const auto  a = static_cast<float>(std::exp(-1.0 / tau));
        const auto  c = static_cast<float>(-std::expm1(-1.0 / tau));
        auto        g = static_cast<float>(from_db / kdb);
        float       e = 0.0f;
        const auto  d = static_cast<float>(to_db / kdb);
        const auto  n = static_cast<long>(60.0 * tau);
        for (long i = 0; i < n; ++i) {
            if (form == 0) {
                g = a * g + c * d;
            }
            else if (form == 1) {
                g = g + c * (d - g);
            }
            else if (form == 2) {
                const float y = c * (d - g) - e;
                const float t = g + y;
                e             = (t - g) - y;
                g             = t;
            }
            else {
                const float y = c * (d - g) - e;
                const float t = std::clamp(g + y, std::min(g, d), std::max(g, d));
                e             = (t - g) - y;
                if ((d > g && (t < g || t > d)) || (d < g && (t > g || t < d))) {
                    std::printf("NOT BETWEEN\n");
                }
                g = t;
            }
        }
        return std::fabs(static_cast<double>(g) - static_cast<double>(d)) * kdb;
    }

    // Steps 3 and 4 of the design in T, on a constant power: where the gain stops, and whether
    // it then stays.
    template <typename T>
    void settled(const char* name, double integration, double level_db_in) {
        const auto pole_t = [](double tau) { return static_cast<T>(tau > 0 ? -std::expm1(-1.0 / tau) : 1.0); };
        const T    rest   = static_cast<T>(5.42101086242752217003726400434970855712890625e-20); // 2^-64
        const T    mean_step = pole_t(integration), gate_step = pole_t(480), attack = pole_t(12000), release = pole_t(150000);
        const T    gate = static_cast<T>(1e-5), target = static_cast<T>(-20.0 / kdb), lo = static_cast<T>(-12.0 / kdb), hi = static_cast<T>(24.0 / kdb);
        const T    p = static_cast<T>(std::pow(10.0, level_db_in / 10.0));
        T          q = 0, m = 0, g = 0, e = 0;
        const auto frame = [&]() {
            q = q + gate_step * (p - q);
            if (q < rest) {
                q = 0;
            }
            if (q >= gate) {
                m = m + mean_step * (p - m);
                if (m < rest) {
                    m = 0;
                }
                const T level = static_cast<T>(0.5) * std::log(std::max(m, rest));
                const T d     = std::clamp(target - level, lo, hi);
                const T c     = d < g ? attack : release;
                const T y     = c * (d - g) - e;
                const T t     = std::clamp(g + y, std::min(g, d), std::max(g, d));
                e             = (t - g) - y;
                g             = t;
                if (std::fabs(g) < rest) {
                    g = 0;
                }
                if (std::fabs(e) < rest) {
                    e = 0;
                }
            }
        };
        for (long i = 0; i < 60 * 150000L; ++i) {
            frame();
        }
        const T      g0 = g, m0 = m;
        const double asked = std::clamp(-20.0 - level_db_in, -12.0, 24.0);
        bool         still = true;
        for (int i = 0; i < 1000; ++i) {
            frame();
            still = still && g == g0 && m == m0;
        }
        std::printf("%6s  integration %7.0f, power %+4.0f dB: the gain %+.9f dB from the gain asked for, then %s for 1000 frames\n", name, integration,
                    level_db_in, static_cast<double>(g0) * kdb - asked, still ? "the same bits" : "MOVING");
    }

    void settle_all() {
        std::printf("\n[settle] steps 3 and 4 on a constant power for 60 release times, release 150000 frames\n");
        for (double level : {-30.0, -40.0, -10.0}) {
            for (double integration : {9600.0, 19200.0, 262144.0}) {
                settled<float>("float", integration, level);
                settled<double>("double", integration, level);
            }
        }
    }

    void stall() {
        std::printf("\n[stall] float: the worst distance from the gain asked for after 60 time constants, over gains to +-24 dB\n");
        std::printf("%10s %8s | %12s %12s %14s %24s\n", "release", "s at 48k", "a*g + c*d", "g + c*(d-g)", "compensated", "compensated and bounded");
        for (double tau : {4800.0, 24000.0, 48000.0, 96000.0, 144000.0, 240000.0, 480000.0, 960000.0, 1440000.0, 2880000.0}) {
            double w[4] = {0, 0, 0, 0};
            for (int f = 0; f < 4; ++f) {
                for (double to : {-12.0, -6.0, 3.0, 6.0, 12.0, 24.0}) {
                    for (double from : {0.0, -12.0, 24.0}) {
                        w[f] = std::max(w[f], settle(f, tau, from, to));
                    }
                }
            }
            std::printf("%10.0f %8.1f | %9.4f dB %9.4f dB %11.6f dB %21.6f dB\n", tau, tau / 48000.0, w[0], w[1], w[2], w[3]);
        }
    }

} // namespace

int main(int argc, char** argv) {
    const std::string only = argc > 1 ? argv[1] : "";
    const auto        run  = [&only](const char* name, void (*section)()) {
        if (only.empty() || only == name) {
            section();
        }
    };
    run("pause", pauses);
    run("gate", gate_times);
    run("speech", talkers);
    run("bias", modulated);
    run("onset", onsets);
    run("rise", rise);
    run("times", grid);
    run("materials", materials);
    run("unread", unread);
    run("settle", settle_all);
    run("stall", stall);
}
