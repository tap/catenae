// Sketch: the method of agc, as a model. Throwaway evidence for docs/designs/agc.md; not library code.
//
// Copyright 2026 Timothy Place
//
// Three ways to gate, in double, one channel, no weighting, at 48 kHz:
//   A  the design as first written: one slow mean sets the level and is tested against the gate
//   B  the first audit's remedy: both means run on every frame, and the gain moves only while the
//      smaller of the slow mean and a fast one, the envelope, is at or above the gate
//   C  the gated measurement: while the envelope is under the gate neither the slow mean nor the
//      gain moves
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
    constexpr double pi  = 3.14159265358979323846;
    const double     kdb = 20.0 / std::log(10.0); // nepers to dB

    double amp(double db) {
        return std::pow(10.0, db / 20.0);
    }

    struct spec {
        double target_db, max_gain_db, min_gain_db, gate_db;
        double integration, gate_time, attack, release; // frames
    };

    // A microphone at 48 kHz: the numbers the first design was audited with (the gate time is
    // the audit's remedy's, 5 ms), and the numbers proposed.
    const spec audited{-20, 24, -12, -50, 2400, 240, 4800, 96000};
    const spec proposed{-20, 24, -12, -50, 9600, 480, 12000, 150000};

    double pole(double tau) {
        return tau > 0 ? -std::expm1(-1.0 / tau) : 1.0;
    }

    struct agc {
        char   variant;
        spec   s;
        double m = 0, q = 0, g = 0, e = 0;
        long   moved = 0; // frames on which the gain's step was taken

        double run(double x) {
            const double p = x * x;
            if (!(p <= std::numeric_limits<double>::max())) {
                return x * std::exp(g); // not finite: nothing moves
            }
            const double gate = std::pow(10.0, s.gate_db / 10.0);
            q += pole(s.gate_time) * (p - q);
            bool open = false;
            if (variant == 'A') {
                m += pole(s.integration) * (p - m);
                open = m >= gate;
            }
            else if (variant == 'B') {
                m += pole(s.integration) * (p - m);
                open = std::min(m, q) >= gate;
            }
            else {
                open = q >= gate;
                if (open) {
                    m += pole(s.integration) * (p - m);
                }
            }
            if (open && m > 0) {
                ++moved;
                const double level = 10.0 * std::log10(m);
                const double d     = std::clamp(s.target_db - level, s.min_gain_db, s.max_gain_db) / kdb;
                const double c     = pole(d < g ? s.attack : s.release);
                const double y     = c * (d - g) - e; // the compensated sum,
                const double t     = g + y;
                const double lo = std::min(g, d), hi = std::max(g, d);
                if (lo <= t && t <= hi) {
                    e = (t - g) - y;
                    g = t;
                }
                else { // never past the gain asked for, and never the wrong way
                    g = (t > hi) == (d > g) ? d : g;
                    e = 0;
                }
            }
            return x * std::exp(g);
        }

        double gain_db() const {
            return g * kdb;
        }
    };

    // ---- Signals ----

    std::mt19937                     rng(20261205);
    std::normal_distribution<double> normal(0.0, 1.0);

    void reseed(unsigned seed) {
        rng.seed(seed);
        normal.reset();
    }

    double white() { // unit power
        return normal(rng);
    }

    void scale_to(std::vector<double>& x, double db) {
        double sum = 0;
        for (double v : x) {
            sum += v * v;
        }
        const double k = amp(db) / std::sqrt(sum / static_cast<double>(x.size()));
        for (double& v : x) {
            v *= k;
        }
    }

    // Speech-like: syllables of noise under a raised cosine, 4 a second, in words of 2 to 5 with
    // gaps of 100 to 400 ms, in sentences of 3 to 7 words with pauses of 0.5 to 3 s. Each
    // syllable's level is drawn about `level_db` with a standard deviation of `spread_db`, the
    // mean power of the syllables kept at `level_db`. `kind` marks each frame: 0 syllable, 1 word
    // gap, 2 pause.
    double spread_db = 5.0;

    void bursts(double seconds, double level_db, std::vector<double>& x, std::vector<int>& kind) {
        std::uniform_real_distribution<double> u(0.0, 1.0);
        const auto                             frames = static_cast<std::size_t>(seconds * fs);
        x.assign(frames, 0.0);
        kind.assign(frames, 2);
        std::size_t  at = static_cast<std::size_t>(0.5 * fs);
        const double s  = spread_db * std::log(10.0) / 10.0; // of the power, nepers
        const double a =
            amp(level_db) * std::sqrt(8.0 / 3.0) * std::exp(-s * s / 4.0); // a raised cosine squared has mean 3/8
        while (at < frames) {
            const int words = 3 + static_cast<int>(u(rng) * 5);
            for (int w = 0; w < words && at < frames; ++w) {
                const int syllables = 2 + static_cast<int>(u(rng) * 4);
                for (int k = 0; k < syllables && at < frames; ++k) {
                    const auto   n   = static_cast<std::size_t>((0.18 + 0.14 * u(rng)) * fs);
                    const double off = amp(spread_db * normal(rng));
                    for (std::size_t i = 0; i < n && at < frames; ++i, ++at) {
                        const double env =
                            0.5 - 0.5 * std::cos(2.0 * pi * static_cast<double>(i) / static_cast<double>(n));
                        x[at]    = a * off * env * white();
                        kind[at] = 0;
                    }
                }
                const auto gap = static_cast<std::size_t>((0.1 + 0.3 * u(rng)) * fs);
                for (std::size_t i = 0; i < gap && at < frames; ++i, ++at) {
                    kind[at] = 1;
                }
            }
            at += static_cast<std::size_t>((0.5 + 2.5 * u(rng)) * fs);
        }
    }

    // A room's noise at `db`: 0 white; 1 pink (Kellet's three poles); 2 babble, six talkers at once.
    std::vector<double> room(int which, std::size_t frames, double db) {
        std::vector<double> n(frames, 0.0);
        if (which == 0) {
            for (double& v : n) {
                v = white();
            }
        }
        else if (which == 1) {
            double b0 = 0, b1 = 0, b2 = 0;
            for (double& v : n) {
                const double w = white();
                b0             = 0.99765 * b0 + w * 0.0990460;
                b1             = 0.96300 * b1 + w * 0.2965164;
                b2             = 0.57000 * b2 + w * 1.0526913;
                v              = b0 + b1 + b2 + w * 0.1848;
            }
        }
        else {
            for (int k = 0; k < 6; ++k) {
                std::vector<double> x;
                std::vector<int>    kind;
                bursts(static_cast<double>(frames) / fs, 0.0, x, kind);
                for (std::size_t i = 0; i < frames; ++i) {
                    n[i] += x[i];
                }
            }
        }
        scale_to(n, db);
        return n;
    }

    void speech(double seconds, double level_db, double noise_db, std::vector<double>& x, std::vector<int>& kind,
                int room_kind = 0) {
        bursts(seconds, level_db, x, kind);
        const std::vector<double> n = room(room_kind, x.size(), noise_db);
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] += n[i];
        }
    }

    // ---- Measures ----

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

    // ITU-T P.56 (03/93) method B, the active speech level: an envelope of two 30 ms one-poles of
    // the rectified signal, a hangover of 200 ms, and the threshold 15.9 dB under the level it
    // gives. Thresholds every 0.5 dB, tried on every 64th frame (750 a second; the method asks
    // for 600 or more).
    double p56_db(const std::vector<double>& y, std::size_t from) {
        const int           thresholds = 240; // 0 to -119.5 dB
        const int           hang       = 150; // 200 ms at 750 a second
        std::vector<long>   active(thresholds, 0);
        std::vector<int>    h(thresholds, hang);
        std::vector<double> c(thresholds);
        for (int j = 0; j < thresholds; ++j) {
            c[j] = amp(-0.5 * j);
        }
        const double g = std::exp(-1.0 / (0.03 * fs));
        double       p = 0, q = 0, sq = 0;
        for (std::size_t i = from; i < y.size(); ++i) {
            sq += y[i] * y[i];
            p = g * p + (1.0 - g) * std::fabs(y[i]);
            q = g * q + (1.0 - g) * p;
            if ((i - from) % 64 == 0) {
                for (int j = 0; j < thresholds; ++j) {
                    if (q >= c[j]) {
                        ++active[j];
                        h[j] = 0;
                    }
                    else if (h[j] < hang) {
                        ++active[j];
                        ++h[j];
                    }
                }
            }
        }
        // From the lowest threshold up, the level less the threshold falls: the answer is the level
        // at the last threshold that still leaves the margin.
        double last = 0;
        for (int j = thresholds - 1; j >= 0; --j) {
            if (active[j] == 0) {
                break;
            }
            const double level = 10.0 * std::log10(sq / (64.0 * static_cast<double>(active[j])));
            if (level + 0.5 * j < 15.9) { // the level less the threshold
                break;
            }
            last = level;
        }
        return last;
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

    // ---- Sections ----

    void square(agc& a, double db, double seconds) {
        const auto n = static_cast<long>(seconds * fs);
        for (long i = 0; i < n; ++i) {
            a.run((i & 1) != 0 ? amp(db) : -amp(db));
        }
    }

    void pauses() {
        std::printf(
            "\n[pause] a square wave at the level for 60 s, then 10 s of white noise at -60 dB: the gain's rise, dB\n");
        std::printf("%8s %10s %12s %12s %12s\n", "numbers", "passage", "A", "B", "C");
        for (const spec* s : {&audited, &proposed}) {
            for (double level : {-10.0, -20.0, -30.0, -40.0}) {
                std::printf("%8s %7.0f dB", s == &audited ? "audited" : "proposed", level);
                for (char v : {'A', 'B', 'C'}) {
                    agc a{v, *s};
                    square(a, level, 60.0);
                    const double before = a.gain_db();
                    reseed(3);
                    for (long i = 0; i < 10 * 48000L; ++i) {
                        a.run(amp(-60.0) * white());
                    }
                    std::printf(" %+12.4f", a.gain_db() - before);
                }
                std::printf("\n");
            }
        }
        std::printf(
            "the same passages, then silence, proposed numbers: what moves while the envelope falls to the gate\n");
        for (char v : {'B', 'C'}) {
            for (double level : {-10.0, -20.0}) {
                agc a{v, proposed};
                square(a, level, 60.0);
                const double g0 = a.gain_db(), m0 = a.m;
                const long   k0 = a.moved;
                for (long i = 0; i < 10 * 48000L; ++i) {
                    a.run(0.0);
                }
                std::printf(
                    "       %c %+4.0f dB: the gain's step taken on %5ld frames of silence, the gain %+.4f dB, the mean %+8.3f dB\n",
                    v, level, a.moved - k0, a.gain_db() - g0, 10.0 * std::log10(std::max(a.m, 1e-30) / m0));
            }
        }
    }

    void gate_times() {
        std::printf(
            "\n[gate] B, proposed numbers, the passage at -20 dB: the gain's rise in the pause by the envelope's time, dB\n");
        for (double ms : {2.0, 5.0, 10.0, 20.0, 50.0}) {
            spec t      = proposed;
            t.gate_time = ms * 48.0;
            agc a{'B', t};
            square(a, -20.0, 60.0);
            const double before = a.gain_db();
            reseed(3);
            for (long i = 0; i < 10 * 48000L; ++i) {
                a.run(amp(-60.0) * white());
            }
            std::printf("  gate time %4.0f ms: %+8.4f\n", ms, a.gain_db() - before);
        }
    }

    struct heard {
        double syllables, p56, rise_mean, rise_max, swing;
    };

    heard listen(char variant, const spec& s, double talker_db, double noise_db, int room_kind = 0) {
        std::vector<double> x;
        std::vector<int>    kind;
        reseed(7);
        speech(120.0, talker_db, noise_db, x, kind, room_kind);
        agc                 a{variant, s};
        std::vector<double> y(x.size());
        std::vector<double> g(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            y[i] = a.run(x[i]);
            g[i] = a.gain_db();
        }
        // The gain's rise across each pause, and its movement within each run of syllables and gaps.
        const auto  from     = static_cast<std::size_t>(30 * fs);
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
                const double r =
                    *std::max_element(g.begin() + static_cast<long>(start), g.begin() + static_cast<long>(i))
                    - g[start];
                rise_sum += r;
                rise_max = std::max(rise_max, r);
                ++pauses_seen;
            }
            else {
                const auto mm =
                    std::minmax_element(g.begin() + static_cast<long>(start), g.begin() + static_cast<long>(i));
                swing_sum += *mm.second - *mm.first;
                ++sentences;
            }
        }
        return {level_db(y, kind, 0, from), p56_db(y, from), rise_sum / pauses_seen, rise_max, swing_sum / sentences};
    }

    void talk(const char* name, char variant, const spec& s, double talker_db, double noise_db, int room_kind = 0) {
        const heard h = listen(variant, s, talker_db, noise_db, room_kind);
        std::printf(
            "%-8s %c  talker %+4.0f noise %+4.0f: syllables out %+7.2f dB, P.56 level out %+7.2f dB, rise a pause %5.2f mean %5.2f max, "
            "movement within a sentence %5.2f dB\n",
            name, variant, talker_db, noise_db, h.syllables, h.p56, h.rise_mean, h.rise_max, h.swing);
    }

    void talkers() {
        std::printf(
            "\n[speech] 120 s of speech-like bursts over white room noise at -56 dB, the last 90 s measured; target -20 dB, gate -50 dB\n");
        for (double spread : {0.0, 5.0}) {
            spread_db = spread;
            std::printf("the syllables' levels spread by %.0f dB\n", spread);
            for (double talker : {-12.0, -26.0, -40.0}) {
                if (spread < 1.0) {
                    talk("audited", 'A', audited, talker, -56.0);
                }
                talk("proposed", 'B', proposed, talker, -56.0);
                talk("proposed", 'C', proposed, talker, -56.0);
            }
        }
        spread_db = 5.0;
    }

    void window() {
        spread_db        = 5.0;
        spec wide        = proposed;
        wide.max_gain_db = 60.0;
        std::printf(
            "\n[window] the gate at -50 dB, proposed numbers but a most gain of 60 dB so the limit is out of reach; spread 5 dB\n");
        std::printf("the talker falls toward the gate, white noise at -76 dB\n");
        for (double talker : {-20.0, -30.0, -36.0, -40.0, -44.0, -48.0}) {
            talk("wide", 'B', wide, talker, -76.0);
            talk("wide", 'C', wide, talker, -76.0);
        }
        std::printf(
            "the room rises toward the gate, the talker at -26 dB, proposed numbers: the gain's rise across a pause, mean and max, dB\n");
        std::printf("%8s %8s | %15s | %15s\n", "room", "level", "B", "C");
        const char* rooms[] = {"white", "pink", "babble"};
        for (int kind = 0; kind < 3; ++kind) {
            for (double noise : {-62.0, -58.0, -56.0, -54.0, -52.0, -50.0}) {
                const heard b = listen('B', proposed, -26.0, noise, kind);
                const heard c = listen('C', proposed, -26.0, noise, kind);
                std::printf("%8s %+5.0f dB | %6.2f %6.2f   | %6.2f %6.2f\n", rooms[kind], noise, b.rise_mean,
                            b.rise_max, c.rise_mean, c.rise_max);
            }
        }
    }

    void modulated() {
        std::printf(
            "\n[bias] B, proposed numbers: noise at -30 dB, steady and fully modulated; the output's level over the last 60 of 120 s, target -20 dB\n");
        for (double fm : {0.0, 1.0, 2.0, 4.0, 8.0}) {
            agc    a{'B', proposed};
            double out = 0;
            long   n   = 0;
            reseed(11);
            for (long i = 0; i < 120 * 48000L; ++i) {
                const double env =
                    fm > 0 ? std::sqrt(2.0 / 3.0) * (1.0 + std::sin(2.0 * pi * fm * static_cast<double>(i) / fs)) : 1.0;
                const double y = a.run(amp(-30.0) * env * white());
                if (i >= 60 * 48000L) {
                    out += y * y;
                    ++n;
                }
            }
            std::printf("  %s %4.0f Hz: %+7.2f dB\n", fm > 0 ? "AM at" : "steady ", fm,
                        10.0 * std::log10(out / static_cast<double>(n)));
        }
    }

    void onsets() {
        std::printf(
            "\n[onset] B, proposed numbers: noise settled at -46 dB, then a step up: the output over the target, and the time to within 3 and 1 dB\n");
        for (double to : {-26.0, -6.0}) {
            agc a{'B', proposed};
            reseed(13);
            for (long i = 0; i < 60 * 48000L; ++i) {
                a.run(amp(-46.0) * white());
            }
            const double held = a.gain_db();
            long         t3 = -1, t1 = -1;
            for (long i = 0; i < 20 * 48000L; ++i) {
                a.run(amp(to) * white());
                const double over = to + a.gain_db() - proposed.target_db;
                if (t3 < 0 && over < 3.0) {
                    t3 = i;
                }
                if (t1 < 0 && over < 1.0) {
                    t1 = i;
                }
            }
            std::printf("  -46 to %+4.0f dB: held %+6.2f dB, %5.1f dB over at the onset, within 3 dB after %5.0f ms",
                        to, held, to + held - proposed.target_db, 1000.0 * static_cast<double>(t3) / fs);
            if (t1 < 0) {
                std::printf(", never within 1 dB (the least gain leaves it %.1f dB over)\n",
                            to + proposed.min_gain_db - proposed.target_db);
            }
            else {
                std::printf(", 1 dB after %5.0f ms\n", 1000.0 * static_cast<double>(t1) / fs);
            }
        }
    }

    void start() {
        spread_db = 5.0;
        std::printf(
            "\n[start] from reset, proposed numbers: the time until the gain is within 3 and 1 dB of the gain the level asks for\n");
        for (char v : {'B', 'C'}) {
            for (double level : {-36.0, -44.0}) {
                for (int kind_of = 0; kind_of < 2; ++kind_of) {
                    std::vector<double> x;
                    std::vector<int>    kind;
                    reseed(17);
                    if (kind_of == 0) {
                        x.resize(static_cast<std::size_t>(120 * fs));
                        for (double& s : x) {
                            s = amp(level) * white();
                        }
                    }
                    else {
                        speech(120.0, level, -76.0, x, kind);
                    }
                    agc  a{v, proposed};
                    long t3 = -1, t1 = -1;
                    for (std::size_t i = 0; i < x.size(); ++i) {
                        a.run(x[i]);
                        const double under = proposed.target_db - (level + a.gain_db());
                        if (t3 < 0 && under < 3.0) {
                            t3 = static_cast<long>(i);
                        }
                        if (t1 < 0 && under < 1.0) {
                            t1 = static_cast<long>(i);
                        }
                    }
                    std::printf("  %c  %-12s at %+4.0f dB: within 3 dB after %5.1f s, ", v,
                                kind_of == 0 ? "steady noise" : "speech", level, static_cast<double>(t3) / fs);
                    if (t1 < 0) {
                        std::printf("not within 1 dB in 120 s");
                    }
                    else {
                        std::printf("1 dB after %5.1f s", static_cast<double>(t1) / fs);
                    }
                    std::printf("; the gain's step taken on %.2f of the frames\n",
                                static_cast<double>(a.moved) / static_cast<double>(x.size()));
                }
            }
        }
    }

    // A short loud sound in a pause: what the next sentence pays.
    void cough() {
        spread_db = 0.0;
        std::printf(
            "\n[cough] a talker at -36 dB over noise at -76 dB, and 150 ms of noise at -6 dB half a second into a long pause; proposed numbers\n");
        for (char v : {'B', 'C'}) {
            std::vector<double> x;
            std::vector<int>    kind;
            reseed(7);
            speech(120.0, -36.0, -76.0, x, kind);
            std::size_t at = static_cast<std::size_t>(78 * fs);
            for (;;) {
                while (kind[at] != 2) {
                    ++at;
                }
                std::size_t end = at;
                while (end < x.size() && kind[end] == 2) {
                    ++end;
                }
                if (end - at > static_cast<std::size_t>(2.0 * fs)) {
                    break;
                }
                at = end;
            }
            const std::size_t burst  = at + static_cast<std::size_t>(0.5 * fs);
            std::size_t       resume = burst;
            while (kind[resume] == 2) {
                ++resume;
            }
            reseed(29);
            for (std::size_t i = 0; i < 7200; ++i) {
                x[burst + i] += amp(-6.0) * white();
            }
            agc         a{v, proposed};
            double      before = 0, at_end = 0, lowest = 1e9, after2 = 0, after6 = 0;
            std::size_t low_at = 0;
            for (std::size_t i = 0; i < x.size(); ++i) {
                a.run(x[i]);
                if (i + 1 == burst) {
                    before = a.gain_db();
                }
                if (i == burst + 7199) {
                    at_end = a.gain_db();
                }
                if (i > burst + 7199 && i < resume + static_cast<std::size_t>(10 * fs) && a.gain_db() < lowest) {
                    lowest = a.gain_db();
                    low_at = i;
                }
                if (i == resume + static_cast<std::size_t>(2 * fs)) {
                    after2 = a.gain_db();
                }
                if (i == resume + static_cast<std::size_t>(6 * fs)) {
                    after6 = a.gain_db();
                }
            }
            std::printf(
                "  %c: the talker resumes %.2f s after the burst; the gain before it %+6.2f dB, at its end %+6.2f, lowest %+6.2f (%.2f s after the burst), "
                "%+6.2f and %+6.2f at 2 and 6 s after the talker resumes\n",
                v, static_cast<double>(resume - burst) / fs, before, at_end, lowest,
                static_cast<double>(low_at - burst) / fs, after2, after6);
        }
        spread_db = 5.0;
    }

    // The trade the times make: where speech settles and how much the gain moves within a
    // sentence, against how long an onset stays over the target.
    void grid() {
        spread_db = 5.0;
        std::printf(
            "\n[times] B, release 150000: a talker at -26 dB over noise at -56 dB, spread 5 dB; and noise stepping from -46 to -26 dB\n");
        std::printf("%12s %8s | %14s %14s %22s | %18s\n", "integration", "attack", "syllables out", "P.56 level out",
                    "movement in a sentence", "within 3 dB after");
        for (double integration : {2400.0, 9600.0, 19200.0}) {
            for (double attack : {4800.0, 12000.0, 24000.0, 150000.0}) {
                spec s        = proposed;
                s.integration = integration;
                s.attack      = attack;
                const heard h = listen('B', s, -26.0, -56.0);
                agc         b{'B', s};
                reseed(13);
                for (long k = 0; k < 60 * 48000L; ++k) {
                    b.run(amp(-46.0) * white());
                }
                long t3 = -1;
                for (long k = 0; k < 40 * 48000L && t3 < 0; ++k) {
                    b.run(amp(-26.0) * white());
                    if (-26.0 + b.gain_db() - s.target_db < 3.0) {
                        t3 = k;
                    }
                }
                std::printf("%9.0f ms %5.0f ms | %11.2f dB %11.2f dB %19.2f dB | %15.0f ms\n", integration / 48.0,
                            attack / 48.0, h.syllables, h.p56, h.swing, 1000.0 * static_cast<double>(t3) / fs);
            }
        }
    }

    // The gain's largest total rise over one second, as ITU-T G.169 clause 7.1.2 counts a rate.
    void rise() {
        std::printf(
            "\n[rise] B: a square wave at -8 dB (the least gain asked for), then at -44 dB (the most): the largest rise in any one second\n");
        for (const spec* s : {&audited, &proposed}) {
            agc a{'B', *s};
            square(a, -8.0, 30.0);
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
            const double range = s->max_gain_db - s->min_gain_db;
            std::printf(
                "%8s  release %6.0f frames: from %+6.2f dB, %5.2f dB in a second; the release alone gives %5.2f\n",
                s == &audited ? "audited" : "proposed", s->release, from, most,
                range * -std::expm1(-48000.0 / s->release));
        }
    }

    // Four materials, 180 s each, of unit scale: the caller sets their loudness.
    std::vector<double> material(int which) {
        std::vector<double> x;
        std::vector<int>    kind;
        const auto          frames = static_cast<std::size_t>(180 * fs);
        reseed(23);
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
                const double pad = amp(3.0 * std::sin(2.0 * pi * t / 30.0));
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
        spread_db = 5.0;
        std::printf(
            "\n[materials] B: four materials fed at one gated loudness: the output's gated loudness less the target of -23 dB\n");
        std::printf("   limits +-12 dB, gate -50 dB, integration 400 ms, gate time 10 ms; the last 120 of 180 s\n");
        std::printf("%6s %8s %9s | %10s %10s %10s %10s | %8s\n", "fed at", "attack", "release", "steady", "dialogue",
                    "music", "effects", "spread");
        std::vector<std::vector<double>> in;
        const auto                       from = static_cast<std::size_t>(60 * fs);
        for (int which = 0; which < 4; ++which) {
            in.push_back(material(which));
            const double scale = amp(-30.0 - gated_db(in.back(), from));
            for (double& v : in.back()) {
                v *= scale;
            }
        }
        const double rows[][3] = {{-30, 4800, 96000},    {-30, 24000, 144000},  {-30, 48000, 144000},
                                  {-30, 144000, 144000}, {-30, 480000, 480000}, {-23, 48000, 144000},
                                  {-16, 48000, 144000}};
        for (const auto& row : rows) {
            const spec s{-23, 12, -12, -50, 19200, 480, row[1], row[2]};
            std::printf("%+4.0f dB %6.1f s %7.1f s |", row[0], row[1] / fs, row[2] / fs);
            double low = 1e9, high = -1e9;
            for (const auto& x : in) {
                agc                 a{'B', s};
                std::vector<double> y(x.size());
                const double        k = amp(row[0] + 30.0);
                for (std::size_t i = 0; i < x.size(); ++i) {
                    y[i] = a.run(k * x[i]);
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
        std::printf("\n[not finite] 0.1 s at -40 dB, then 40 s of NaN frames\n");
        agc a{'B', proposed};
        square(a, -40.0, 0.1);
        const double g = a.g, m = a.m, q = a.q;
        for (long i = 0; i < 40 * 48000L; ++i) {
            a.run(std::numeric_limits<double>::quiet_NaN());
        }
        std::printf("the envelope %s, the mean %s, the gain %s\n", a.q == q ? "unchanged" : "CHANGED",
                    a.m == m ? "unchanged" : "CHANGED", a.g == g ? "unchanged" : "CHANGED");
    }

    // The gain's step in float, four ways: how far it stops from the gain asked for.
    double settle(int form, double tau, double from_db, double to_db) {
        const auto a = static_cast<float>(std::exp(-1.0 / tau));
        const auto c = static_cast<float>(-std::expm1(-1.0 / tau));
        auto       g = static_cast<float>(from_db / kdb);
        float      e = 0.0f;
        const auto d = static_cast<float>(to_db / kdb);
        const auto n = static_cast<long>(60.0 * tau);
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
                const float y  = c * (d - g) - e;
                const float t  = g + y;
                const float lo = std::min(g, d), hi = std::max(g, d);
                if (lo <= t && t <= hi) {
                    e = (t - g) - y;
                    g = t;
                }
                else {
                    g = (t > hi) == (d > g) ? d : g;
                    e = 0;
                }
            }
        }
        return std::fabs(static_cast<double>(g) - static_cast<double>(d)) * kdb;
    }

    // The design's steps in T with its rests, on a constant power: where the gain stops, whether
    // it is exactly the gain its own mean asks for, and whether it then stays.
    template <typename T>
    void settled(const char* name, double integration, double level_db_in) {
        const auto pole_t    = [](double tau) { return static_cast<T>(pole(tau)); };
        const T    rest      = static_cast<T>(5.42101086242752217003726400434970855712890625e-20); // 2^-64
        const T    mean_step = pole_t(integration), gate_step = pole_t(480), attack = pole_t(12000),
                release = pole_t(150000);
        const T gate = static_cast<T>(1e-5), target = static_cast<T>(-20.0 / kdb), lo = static_cast<T>(-12.0 / kdb),
                hi   = static_cast<T>(24.0 / kdb);
        const T    p = static_cast<T>(std::pow(10.0, level_db_in / 10.0));
        T          q = 0, m = 0, g = 0, e = 0, d = 0;
        const auto frame = [&]() {
            q = q + gate_step * (p - q);
            if (q < rest) {
                q = 0;
            }
            m = m + mean_step * (p - m);
            if (m < rest) {
                m = 0;
            }
            if (std::min(q, m) >= gate) {
                const T level = static_cast<T>(0.5) * std::log(m);
                d             = std::clamp(target - level, lo, hi);
                const T c     = d < g ? attack : release;
                const T y     = c * (d - g) - e;
                const T t     = g + y;
                const T lo = std::min(g, d), hi = std::max(g, d);
                if (lo <= t && t <= hi) {
                    e = (t - g) - y;
                    g = t;
                }
                else {
                    g = (t > hi) == (d > g) ? d : g;
                    e = 0;
                }
                if (std::fabs(g) < rest) {
                    g = 0;
                    e = 0;
                }
            }
        };
        for (long i = 0; i < 60 * 150000L + 60 * static_cast<long>(integration); ++i) {
            frame();
        }
        const T      g0 = g, m0 = m;
        const double asked = std::clamp(-20.0 - level_db_in, -12.0, 24.0);
        bool         still = true;
        for (int i = 0; i < 1000; ++i) {
            frame();
            still = still && g == g0 && m == m0;
        }
        std::printf(
            "%6s  integration %7.0f, power %+4.0f dB: the gain %+.9f dB from the gain the power asks for, %s the gain its own mean asks for, then %s for "
            "1000 frames\n",
            name, integration, level_db_in, static_cast<double>(g0) * kdb - asked, g0 == d ? "exactly" : "NOT",
            still ? "the same bits" : "MOVING");
    }

    void settle_all() {
        std::printf(
            "\n[settle] the design's steps on a constant power for 60 release times and 60 integration times, release 150000 frames\n");
        for (double level : {-30.0, -40.0, -10.0}) {
            for (double integration : {9600.0, 19200.0, 131072.0}) {
                settled<float>("float", integration, level);
                settled<double>("double", integration, level);
            }
        }
    }

    void stall() {
        std::printf(
            "\n[stall] float: the worst distance from the gain asked for after 60 time constants, over gains to +-24 dB\n");
        std::printf("%10s %8s | %12s %12s %14s %24s\n", "release", "s at 48k", "a*g + c*d", "g + c*(d-g)",
                    "compensated", "compensated and bounded");
        for (double tau :
             {4800.0, 24000.0, 48000.0, 96000.0, 144000.0, 240000.0, 480000.0, 960000.0, 1440000.0, 2880000.0}) {
            double w[4] = {0, 0, 0, 0};
            for (int f = 0; f < 4; ++f) {
                for (double to : {-12.0, -6.0, 3.0, 6.0, 12.0, 24.0}) {
                    for (double from : {0.0, -12.0, 24.0}) {
                        w[f] = std::max(w[f], settle(f, tau, from, to));
                    }
                }
            }
            std::printf("%10.0f %8.1f | %9.4f dB %9.4f dB %11.6f dB %21.6f dB\n", tau, tau / 48000.0, w[0], w[1], w[2],
                        w[3]);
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
    run("window", window);
    run("bias", modulated);
    run("onset", onsets);
    run("start", start);
    run("cough", cough);
    run("rise", rise);
    run("times", grid);
    run("materials", materials);
    run("unread", unread);
    run("settle", settle_all);
    run("stall", stall);
}
