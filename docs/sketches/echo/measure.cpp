/// @file measure.cpp
/// Throwaway (docs/sketches/echo): prints every number docs/design/echo.md quotes from the
/// sketch's stage, section by section. Built on the host with contraction off (CMakeLists.txt).
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "echo_sketch.h"
#include "trial/taptools/delay_line.h"

namespace {

    using sketch::delay_read;
    using sketch::echo;
    using sketch::echo_spec;

    constexpr double k_pi = 3.14159265358979323846;

    std::uint32_t g_seed = 1u;

    double noise() {
        g_seed = g_seed * 1664525u + 1013904223u;
        return static_cast<double>(g_seed >> 8) / 8388608.0 - 1.0;
    }

    template <typename Stage>
    struct runner {
        Stage                                 stage;
        typename Stage::state                 st{};
        typename Stage::workspace             ws{};
        std::vector<typename Stage::backing_value> line;

        explicit runner(const Stage& s)
        : stage(s), line(s.backing_size()) {
            stage.reset(st, catenae::span<typename Stage::backing_value>(line.data(), line.size()));
        }

        template <typename S>
        void run(const S* in, S* out, std::size_t frames, std::size_t ch) {
            stage.run(st, ws, catenae::span<const S>(in, frames * ch), catenae::span<S>(out, frames * ch));
        }

        template <typename S>
        void run(const S* in, S* out, const S* time, std::size_t frames, std::size_t ch) {
            stage.run(st, ws, catenae::span<const S>(in, frames * ch), catenae::span<S>(out, frames * ch),
                      catenae::span<const S>(time, frames));
        }
    };

    // ---------------------------------------------------------------------------------------
    // 1. At rest against the trial's TapTools delay (E14).

    template <typename S, delay_read Read>
    void parity(double time_ms, double fb, double mix) {
        constexpr std::size_t ch = 2, longest = 9600, calls = 3000, n = 64;
        using trial = catenae_trial::delay_line<S, ch, longest>;
        const catenae_trial::delay_interp interp =
            Read == delay_read::hermite ? catenae_trial::delay_interp::hermite : catenae_trial::delay_interp::truncated;
        const trial tt(catenae_trial::delay_design<S>::from_spec({time_ms, fb, mix * 100.0, interp, 20.0}, 48000.0).value());
        typename trial::state tst{};
        tt.reset(tst);
        // TapTools' own frames: time_ms * 0.001 * rate in S, its read's fraction from the line's
        // older frame; the echo's time is the same number split into whole frames and a fraction.
        const S d = static_cast<S>(time_ms) * S(0.001) * S(48000.0);
        const auto whole = static_cast<std::uint32_t>(d);
        using E = echo<S, ch, Read>;
        runner<E> e(E(E::design_type::from_spec({whole, d - static_cast<S>(whole), longest, 0, static_cast<S>(fb),
                                                 static_cast<S>(mix), 0})
                          .value()));
        g_seed = 7u;
        std::vector<S> in(n * ch), a(n * ch), b(n * ch);
        double         most = 0.0, sum = 0.0, power = 0.0;
        std::size_t    count = 0;
        bool           same  = true;
        for (std::size_t call = 0; call < calls; ++call) {
            for (auto& v : in) {
                v = call < calls / 2 ? static_cast<S>(0.5 * noise()) : S(0); // then its repeats alone
            }
            catenae::no_workspace none{};
            tt.run(tst, none, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(a.data(), a.size()));
            e.run(in.data(), b.data(), n, ch);
            for (std::size_t i = 0; i < a.size(); ++i) {
                const double diff = std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
                most              = diff > most ? diff : most;
                sum += diff * diff;
                power += static_cast<double>(a[i]) * static_cast<double>(a[i]);
                same = same && std::memcmp(&a[i], &b[i], sizeof(S)) == 0;
                ++count;
            }
        }
        std::printf("  %-6s %-9s time %9.4f frames  fb %.2f  mix %.2f   largest %.3e  rms error / rms %.3e%s\n",
                    sizeof(S) == 4 ? "float" : "double", Read == delay_read::hermite ? "hermite" : "truncated",
                    static_cast<double>(d), fb, mix, most, std::sqrt(sum / power), same ? "  (bit for bit)" : "");
        static_cast<void>(count);
    }

    // ---------------------------------------------------------------------------------------
    // 2. The glide (E1, E13), a frame a call, the read point taken from the state before each
    // frame (whole frames and the fraction, summed in long double), and a tone read on that path
    // against the tone the line held, read there exactly.

    struct glide_result {
        double              settle;    ///< frames to within 1 % of the jump
        double              speed;     ///< the largest |dP/dn|
        double              at;        ///< the frame it was reached on
        double              overshoot; ///< past the target, in frames
        double              end;       ///< the frame the glide ended on
        double              snr;       ///< the tone's, in dB, over the glide to its end
        std::vector<double> path;
    };

    template <typename S>
    glide_result glide(std::uint32_t from, std::uint32_t to, std::uint32_t frames, double f0) {
        using E = echo<S, 1, delay_read::hermite, sketch::no_loop<S, 1>>;
        auto design = [&](std::uint32_t t) {
            return E::design_type::from_spec({t, S(0), 96000, frames, S(0), S(1), 0}).value();
        };
        runner<E>    e(E(design(from)));
        S            in = S(0), out = S(0);
        std::size_t  m  = 0;
        auto         tone = [&](std::size_t j) {
            return std::sin(2.0L * 3.14159265358979323846264L * static_cast<long double>(f0) * static_cast<long double>(j));
        };
        for (; m < 96000 + 64; ++m) {
            in = static_cast<S>(tone(m));
            e.run(&in, &out, 1, 1);
        }
        e.stage.set_design(design(to));
        const double jump = static_cast<double>(to) - static_cast<double>(from);
        glide_result r{-1.0, 0.0, 0.0, 0.0, -1.0, 0.0, {}};
        double       prev = static_cast<double>(from), err = 0.0, pow = 0.0;
        for (double frame = 0.0; r.end < 0.0 || frame < r.end + 64.0; frame += 1.0, ++m) {
            in = static_cast<S>(tone(m));
            e.run(&in, &out, 1, 1); // takes the design on the first frame, then reads at the state's point
            const long double p = static_cast<long double>(e.st.whole) + static_cast<long double>(e.st.q) / 4294967296.0L;
            // the point this frame was read at is the one before the glide's step: recover it from
            // the previous frame's state (the path), so read the state first on the next frame.
            r.path.push_back(static_cast<double>(p));
            static_cast<void>(prev);
            if (e.st.gliding == 0 && r.end < 0.0) {
                r.end = frame;
            }
            if (r.end >= 0.0 && frame > r.end + 64.0) {
                break;
            }
        }
        // path[k] is the point after frame k's step, so frame k + 1 was read at path[k].
        prev = static_cast<double>(from);
        for (std::size_t k = 0; k < r.path.size(); ++k) {
            const double p = r.path[k];
            const double v = std::fabs(p - prev);
            if (v > r.speed) {
                r.speed = v;
                r.at    = static_cast<double>(k);
            }
            const double past = (p - static_cast<double>(to)) * (jump < 0 ? -1.0 : 1.0);
            r.overshoot       = past > r.overshoot ? past : r.overshoot;
            if (r.settle < 0.0 && std::fabs(p - static_cast<double>(to)) <= 0.01 * std::fabs(jump)) {
                r.settle = static_cast<double>(k + 1);
            }
            prev = p;
        }
        // The tone: run the same glide again and compare each output with the line's tone read
        // exactly at the point that frame was read at.
        runner<E> e2(E(design(from)));
        std::size_t n2 = 0;
        for (; n2 < 96000 + 64; ++n2) {
            in = static_cast<S>(tone(n2));
            e2.run(&in, &out, 1, 1);
        }
        e2.stage.set_design(design(to));
        for (std::size_t k = 0; k + 1 < r.path.size(); ++k, ++n2) {
            const long double read_at = k == 0 ? static_cast<long double>(from) : static_cast<long double>(r.path[k - 1]);
            in = static_cast<S>(tone(n2));
            e2.run(&in, &out, 1, 1);
            // the line holds the input as S, so the exact read is of the tone rounded to S: compare
            // with the tone itself, whose rounding is the format's floor
            const double ideal = static_cast<double>(tone(0) * 0 + std::sin(2.0L * 3.14159265358979323846264L
                                                                                * static_cast<long double>(f0)
                                                                                * (static_cast<long double>(n2) - read_at)));
            err += (static_cast<double>(out) - ideal) * (static_cast<double>(out) - ideal);
            pow += ideal * ideal;
        }
        r.snr = 10.0 * std::log10(pow / err);
        return r;
    }

    // ---------------------------------------------------------------------------------------
    // 3. A moving read (E9): a tone read at a constant speed by the time control, against the
    // tone the line held, read at the same point exactly.

    template <delay_read Read>
    double moving_snr(double f0, double rate_of_time, double start) {
        constexpr std::size_t n = 64;
        using E = echo<double, 1, Read, sketch::no_loop<double, 1>, 32, true>;
        runner<E> e(E(E::design_type::from_spec({33, 0.0, 20000, 0, 0.0, 1.0, 0}).value()));
        std::vector<double> in(n), out(n), time(n);
        double              err = 0.0, pow = 0.0;
        std::size_t         m   = 0;
        const std::size_t   warm = 20000 / n + 1, counted = 8192 / n;
        for (std::size_t k = 0; k < warm + counted; ++k) {
            for (std::size_t i = 0; i < n; ++i) {
                const std::size_t j = m + i;
                in[i]   = std::sin(2.0 * k_pi * f0 * static_cast<double>(j));
                time[i] = k < warm ? start : start - rate_of_time * static_cast<double>(j - warm * n);
            }
            e.run(in.data(), out.data(), time.data(), n, 1);
            if (k >= warm) {
                for (std::size_t i = 0; i < n; ++i) {
                    const long double p     = static_cast<long double>(m + i) - static_cast<long double>(time[i]);
                    const double      ideal = static_cast<double>(std::sin(2.0L * 3.14159265358979323846264L * f0 * p));
                    err += (out[i] - ideal) * (out[i] - ideal);
                    pow += ideal * ideal;
                }
            }
            m += n;
        }
        return 10.0 * std::log10(pow / err);
    }

    // ---------------------------------------------------------------------------------------
    // 4. The mix's power, as the stage evaluates it.

    template <typename S>
    void mix_power() {
        double most = 0.0, cos_most = 0.0;
        for (int k = 0; k <= 65536; ++k) {
            const S      x  = static_cast<S>(k) / S(65536);
            const S      c  = sketch::mix_gain(x);
            const S      s  = sketch::mix_gain(S(1) - x);
            const double pw = static_cast<double>(c) * static_cast<double>(c) + static_cast<double>(s) * static_cast<double>(s);
            most            = std::fabs(pw - 1.0) > most ? std::fabs(pw - 1.0) : most;
            const double d  = std::fabs(static_cast<double>(c) - std::cos(k_pi * 0.5 * static_cast<double>(x)));
            cos_most        = d > cos_most ? d : cos_most;
        }
        std::printf("  %-6s largest |c(x)^2 + c(1 - x)^2 - 1| %.3e (%.2e dB)  largest |c(x) - cos(pi x / 2)| %.3e  "
                    "c(0) = %g, c(1) = %g\n",
                    sizeof(S) == 4 ? "float" : "double", most, 10.0 * std::log10(1.0 + most), cos_most,
                    static_cast<double>(sketch::mix_gain(S(0))), static_cast<double>(sketch::mix_gain(S(1))));
    }

    // ---------------------------------------------------------------------------------------
    // 5. A NaN, and 6. the tail.

    void nan_and_tail() {
        constexpr std::size_t n = 64;
        using E                 = echo<float, 1>;
        for (const float mix : {0.0f, 0.5f}) {
            runner<E>          e(E(E::design_type::from_spec({4800, 0.0f, 9600, 0, 0.5f, mix, 0}).value()));
            std::vector<float> in(n, 0.0f), out(n);
            long               first = -1, last_finite = -1;
            std::size_t        nans  = 0, frames = 0;
            for (std::size_t k = 0; k < 48000 * 10 / n; ++k) {
                for (auto& v : in) {
                    v = 0.0f;
                }
                if (k == 10) {
                    in[0] = std::numeric_limits<float>::quiet_NaN();
                }
                e.run(in.data(), out.data(), n, 1);
                for (std::size_t i = 0; i < n; ++i, ++frames) {
                    if (std::isnan(out[i])) {
                        ++nans;
                        first = first < 0 ? static_cast<long>(frames) : first;
                    }
                    else if (first >= 0) {
                        last_finite = static_cast<long>(frames);
                    }
                }
            }
            std::printf("  mix %.1f: a NaN in at frame 640; the first NaN out at frame %ld, %zu of the %zu frames "
                        "after NaN, the last finite after it at %ld\n",
                        static_cast<double>(mix), first, nans, frames - static_cast<std::size_t>(first), last_finite);
        }
        for (const float fb : {0.5f, 0.9f, -0.5f}) {
            runner<E>          e(E(E::design_type::from_spec({4800, 0.0f, 9600, 0, fb, 1.0f, 0}).value()));
            std::vector<float> in(n, 0.0f), out(n);
            long               last = -1;
            std::size_t        frames = 0;
            const std::size_t  tail   = e.stage.tail_frames();
            for (std::size_t k = 0; k < (tail + 96000) / n; ++k) {
                for (auto& v : in) {
                    v = 0.0f;
                }
                if (k == 0) {
                    in[0] = 1.0f;
                }
                e.run(in.data(), out.data(), n, 1);
                for (std::size_t i = 0; i < n; ++i, ++frames) {
                    if (std::fabs(out[i]) > 1.0e-6f) {
                        last = static_cast<long>(frames);
                    }
                }
            }
            std::printf("  feedback %+.1f: an impulse's last output above 1e-6 at frame %ld; tail_frames() %zu "
                        "(at the longest, 9600)\n",
                        static_cast<double>(fb), last, tail);
        }
    }

    // ---------------------------------------------------------------------------------------
    // 7. The chunk: the output is the same bits at any chunk, at rest, in a glide and a ramp.

    template <std::size_t Chunk>
    std::vector<float> chunked() {
        constexpr std::size_t n = 64, ch = 2;
        using E = echo<float, ch, delay_read::hermite, sketch::dc_blocker<float, ch>, Chunk>;
        runner<E>          e(E(E::design_type::from_spec({4800, 0.37f, 9600, 0, 0.6f, 0.4f, 960}).value()));
        std::vector<float> in(n * ch), out(n * ch), all;
        g_seed = 3u;
        for (std::size_t k = 0; k < 1200; ++k) {
            if (k == 300) {
                e.stage.set_design(E::design_type::from_spec({2000, 0.81f, 9600, 4800, 0.8f, 0.9f, 960}).value());
            }
            for (auto& v : in) {
                v = static_cast<float>(0.5 * noise());
            }
            e.run(in.data(), out.data(), n, ch);
            all.insert(all.end(), out.begin(), out.end());
        }
        return all;
    }

} // namespace

int main() {
    std::printf("1. At rest against the trial's TapTools delay (E14), stereo noise for 1.5 s, then its repeats "
                "for 2.5 s:\n");
    for (const double fb : {0.0, 0.5, 0.9}) {
        for (const double mix : {0.0, 0.5, 1.0}) {
            parity<float, delay_read::hermite>(100.0078125, fb, mix);
        }
    }
    parity<float, delay_read::hermite>(100.0, 0.9, 0.5);
    parity<float, delay_read::truncated>(100.0078125, 0.9, 0.5);
    parity<double, delay_read::hermite>(100.0078125, 0.9, 0.5);
    parity<double, delay_read::hermite>(100.0, 0.9, 0.5);
    parity<double, delay_read::truncated>(100.0078125, 0.9, 0.5);

    std::printf("\n2. The glide, a frame a call, the read point from the state:\n");
    std::printf("  format  jump            glide   settle(1%%)  largest speed (2.4418 |jump|/glide)  at frame  overshoot  ended at   "
                "path from double's  tone 0.01 SNR\n");
    const struct { std::uint32_t from, to, frames; } jumps[] = {
        {4800, 2400, 4800}, {4800, 9600, 4800}, {4800, 2400, 480}, {4800, 4700, 4800}, {4800, 4801, 4800},
        {96000, 33, 48000}, {9600, 4800, 48000}};
    for (const auto& j : jumps) {
        const glide_result rd = glide<double>(j.from, j.to, j.frames, 0.01);
        const glide_result rf = glide<float>(j.from, j.to, j.frames, 0.01);
        const double       jump = std::fabs(static_cast<double>(j.to) - static_cast<double>(j.from));
        double             apart = 0.0;
        for (std::size_t k = 0; k < rd.path.size() && k < rf.path.size(); ++k) {
            apart = std::fabs(rd.path[k] - rf.path[k]) > apart ? std::fabs(rd.path[k] - rf.path[k]) : apart;
        }
        for (const glide_result* r : {&rd, &rf}) {
            std::printf("  %-6s  %5u -> %5u  %6u   %9.0f    %9.4f (%9.4f)                   %8.0f  %9.2e  %8.0f   %17s  %13.1f\n",
                        r == &rd ? "double" : "float", j.from, j.to, j.frames, r->settle, r->speed,
                        2.4418 * jump / j.frames, r->at, r->overshoot, r->end,
                        r == &rd ? "" : (std::to_string(apart) + " frames").c_str(), r->snr);
        }
    }

    std::printf("\n3. A moving read (double): SNR in dB of a tone read at a constant speed, against the exact read\n");
    std::printf("  read       tone     speed 0.531  0.909  1 (f = 0.5)  1.127  1.472  1.963\n");
    for (const double f0 : {0.01, 0.05, 0.1, 0.2}) {
        const double rates[] = {-0.4689, -0.0913, 0.0, 0.1271, 0.4717, 0.9631};
        for (int r = 0; r < 2; ++r) {
            std::printf("  %-9s  %5.2f  ", r == 0 ? "linear" : "hermite", f0);
            for (const double rate : rates) {
                if (f0 * (1.0 + rate) >= 0.5) {
                    std::printf("  %7s", "-");
                    continue;
                }
                const double start = rate < 0 ? 4000.5 : 12000.5;
                std::printf("  %7.1f", r == 0 ? moving_snr<delay_read::linear>(f0, rate, start)
                                              : moving_snr<delay_read::hermite>(f0, rate, start));
            }
            std::printf("\n");
        }
    }

    std::printf("\n4. The mix (E4, E7), over 65537 points of [0, 1]:\n");
    mix_power<float>();
    mix_power<double>();

    std::printf("\n5 and 6. A NaN, and the tail (float, mono, time 4800, the DC blocker):\n");
    nan_and_tail();

    std::printf("\n7. The chunk: 1200 calls of 64 stereo frames, a glide and a ramp from call 300:\n");
    const auto c32 = chunked<32>();
    const auto c1  = chunked<1>();
    const auto c8  = chunked<8>();
    const auto c64 = chunked<64>();
    std::printf("  chunk 1, 8 and 64 against 32: %s, %s, %s\n", std::memcmp(c1.data(), c32.data(), c32.size() * 4) == 0 ? "same bits" : "DIFFER",
                std::memcmp(c8.data(), c32.data(), c32.size() * 4) == 0 ? "same bits" : "DIFFER",
                std::memcmp(c64.data(), c32.data(), c32.size() * 4) == 0 ? "same bits" : "DIFFER");

    std::printf("\n8. Sizes in bytes on this host, stereo float, Hermite, the DC blocker, chunk 32:\n");
    using E = echo<float, 2>;
    using D = sketch::delay_line<float, 2, delay_read::hermite>;
    std::printf("  the echo's state %zu, its workspace %zu, its configuration %zu; delay_line's state %zu\n",
                sizeof(E::state), sizeof(E::workspace), sizeof(E), sizeof(D::state));
    return 0;
}
