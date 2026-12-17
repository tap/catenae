/// @file measure.cpp
/// Throwaway (docs/sketches/echo): prints every number docs/design/feedback_delay.md quotes from the
/// sketch's stage, section by section. Built on the host with contraction off (CMakeLists.txt).
//
// Copyright 2026 Timothy Place

#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#if defined(__SSE__)
#include <pmmintrin.h>
#include <xmmintrin.h>
#endif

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
    // 1. Against the trial's TapTools delay (E14, E18): its arithmetic in double is the model,
    // whatever the format compared with it. Full-scale stereo noise for 1.5 s, then its repeats
    // for 2.5 s; the largest difference relative to the model's peak.

    template <typename S, delay_read Read>
    void parity(double time_ms, double fb, double mix) {
        constexpr std::size_t ch = 2, longest = 9600, calls = 3000, n = 64;
        using model = catenae_trial::delay_line<double, ch, longest>;
        const catenae_trial::delay_interp interp =
            Read == delay_read::hermite ? catenae_trial::delay_interp::hermite : catenae_trial::delay_interp::truncated;
        const model tt(catenae_trial::delay_design<double>::from_spec({time_ms, fb, mix * 100.0, interp, 20.0}, 48000.0).value());
        typename model::state tst{};
        tt.reset(tst);
        // The model's frames are time_ms * 0.001 * rate in double; the echo's time is that number
        // in S, split into whole frames and a fraction.
        const double d     = time_ms * 0.001 * 48000.0;
        const auto   whole = static_cast<std::uint32_t>(d);
        using E            = echo<S, ch, Read>;
        runner<E> e(E(E::design_type::from_spec({whole, static_cast<S>(d - static_cast<double>(whole)), longest, 0,
                                                 static_cast<S>(fb), static_cast<S>(mix), 0})
                          .value()));
        g_seed = 7u;
        std::vector<double> ind(n * ch), a(n * ch);
        std::vector<S>      in(n * ch), b(n * ch);
        double              most = 0.0, peak = 0.0;
        for (std::size_t call = 0; call < calls; ++call) {
            for (std::size_t i = 0; i < in.size(); ++i) {
                in[i]  = call < calls / 2 ? static_cast<S>(noise()) : S(0);
                ind[i] = static_cast<double>(in[i]);
            }
            catenae::no_workspace none{};
            tt.run(tst, none, catenae::span<const double>(ind.data(), ind.size()), catenae::span<double>(a.data(), a.size()));
            e.run(in.data(), b.data(), n, ch);
            for (std::size_t i = 0; i < a.size(); ++i) {
                most = std::fmax(most, std::fabs(a[i] - static_cast<double>(b[i])));
                peak = std::fmax(peak, std::fabs(a[i]));
            }
        }
        std::printf("  %-6s %-9s %8.3f ms (%10.5f frames)  fb %+.2f  mix %.2f   largest / peak %.3e  (peak %.2f)\n",
                    sizeof(S) == 4 ? "float" : "double", Read == delay_read::hermite ? "hermite" : "truncated", time_ms, d, fb,
                    mix, most / peak, peak);
    }

    /// The controlled form against the trial's modulated delay (TapTools' process(in, time_ms)),
    /// the time an LFO of 0.5 Hz between 200 and 600 frames.
    template <typename S>
    void parity_controlled(double fb) {
        constexpr std::size_t ch = 2, longest = 9600, calls = 3000, n = 64;
        using model = catenae_trial::delay_line<double, ch, longest, true>;
        const model tt(catenae_trial::delay_design<double>::from_spec({10.0, fb, 100.0, catenae_trial::delay_interp::hermite, 20.0},
                                                                     48000.0)
                           .value());
        typename model::state tst{};
        tt.reset(tst);
        using E = echo<S, ch, delay_read::hermite, sketch::dc_blocker<S, ch>, 32, true>;
        runner<E> e(E(E::design_type::from_spec({480, S(0), longest, 0, static_cast<S>(fb), S(1), 0}).value()));
        g_seed = 11u;
        std::vector<double> ind(n * (ch + 1)), a(n * ch);
        std::vector<S>      in(n * ch), b(n * ch), time(n);
        double              most = 0.0, peak = 0.0;
        std::size_t         m    = 0;
        for (std::size_t call = 0; call < calls; ++call) {
            for (std::size_t f = 0; f < n; ++f, ++m) {
                const double frames = 400.0 + 200.0 * std::sin(2.0 * k_pi * 0.5 / 48000.0 * static_cast<double>(m));
                time[f]             = static_cast<S>(frames);
                for (std::size_t c = 0; c < ch; ++c) {
                    in[f * ch + c]           = call < calls / 2 ? static_cast<S>(noise()) : S(0);
                    ind[f * (ch + 1) + c]    = static_cast<double>(in[f * ch + c]);
                }
                ind[f * (ch + 1) + ch] = static_cast<double>(time[f]) / 48.0; // the same time, in ms
            }
            catenae::no_workspace none{};
            tt.run(tst, none, catenae::span<const double>(ind.data(), ind.size()), catenae::span<double>(a.data(), a.size()));
            e.run(in.data(), b.data(), time.data(), n, ch);
            for (std::size_t i = 0; i < a.size(); ++i) {
                most = std::fmax(most, std::fabs(a[i] - static_cast<double>(b[i])));
                peak = std::fmax(peak, std::fabs(a[i]));
            }
        }
        std::printf("  %-6s controlled, an LFO 200 to 600 frames  fb %+.2f  mix 1.00   largest / peak %.3e  (peak %.2f)\n",
                    sizeof(S) == 4 ? "float" : "double", fb, most / peak, peak);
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
            const long double p = static_cast<long double>(e.st.pos) / 4294967296.0L;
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

    /// A long glide's settling and end alone, a frame a call (finding 1: from some 19,000 frames a
    /// lengthening glide whose step was truncated never ended).
    template <typename S>
    void glide_end(std::uint32_t from, std::uint32_t to, std::uint32_t frames) {
        using E = echo<S, 1, delay_read::hermite, sketch::no_loop<S, 1>>;
        auto design = [&](std::uint32_t t) {
            return E::design_type::from_spec({t, S(0), 96000, frames, S(0), S(1), 0}).value();
        };
        runner<E> e(E(design(from)));
        e.stage.set_design(design(to));
        S                   in = S(0), out = S(0);
        const double        jump  = std::fabs(static_cast<double>(to) - static_cast<double>(from));
        const std::uint64_t limit = 8ull * frames + 100000ull;
        std::uint64_t       settle = 0, n = 0;
        for (; n < limit && (n == 0 || e.st.gliding != 0); ++n) {
            e.run(&in, &out, 1, 1);
            const double p = static_cast<double>(e.st.pos) / 4294967296.0;
            if (settle == 0 && std::fabs(p - static_cast<double>(to)) <= 0.01 * jump) {
                settle = n + 1;
            }
        }
        std::printf("  %-6s %5u -> %5u over %8u: 1 %% on frame %9llu (%.4f of the glide), %s %llu\n",
                    sizeof(S) == 4 ? "float" : "double", from, to, frames, static_cast<unsigned long long>(settle),
                    static_cast<double>(settle) / frames, e.st.gliding == 0 ? "ended on frame" : "STILL GLIDING after",
                    static_cast<unsigned long long>(n));
    }

    /// The discrete constant K(G): a glide of G frames over a lengthening jump J reaches a largest
    /// speed of K J / G (finding 4), so it never reverses where G >= K J and stays within an octave
    /// down where G >= 2 K J. Measured over a jump of 1000 frames.
    template <typename S>
    double speed_constant(std::uint32_t frames) {
        using E = echo<S, 1, delay_read::hermite, sketch::no_loop<S, 1>>;
        auto design = [&](std::uint32_t t) {
            return E::design_type::from_spec({t, S(0), 96000, frames, S(0), S(1), 0}).value();
        };
        runner<E> e(E(design(2000)));
        e.stage.set_design(design(3000));
        S      in = S(0), out = S(0);
        double prev = 2000.0, most = 0.0;
        for (std::uint64_t n = 0; n < 8ull * frames + 1000ull && (n == 0 || e.st.gliding != 0); ++n) {
            e.run(&in, &out, 1, 1);
            const double p = static_cast<double>(e.st.pos) / 4294967296.0;
            most           = std::fmax(most, p - prev);
            prev           = p;
        }
        return most * static_cast<double>(frames) / 1000.0;
    }

    // ---------------------------------------------------------------------------------------
    // 3. A moving read (E9): a tone read at a constant speed by the time control, against the
    // tone the line held, read at the same point exactly.

    template <typename S, delay_read Read>
    double moving_snr(double f0, double rate_of_time, double start) {
        constexpr std::size_t n = 64;
        using E = echo<S, 1, Read, sketch::no_loop<S, 1>, 32, true>;
        runner<E> e(E(E::design_type::from_spec({33, S(0), 20000, 0, S(0), S(1), 0}).value()));
        std::vector<S> in(n), out(n), time(n);
        double              err = 0.0, pow = 0.0;
        std::size_t         m   = 0;
        const std::size_t   warm = 20000 / n + 1, counted = 8192 / n;
        for (std::size_t k = 0; k < warm + counted; ++k) {
            for (std::size_t i = 0; i < n; ++i) {
                const std::size_t j = m + i;
                in[i]   = static_cast<S>(std::sin(2.0 * k_pi * f0 * static_cast<double>(j)));
                time[i] = static_cast<S>(k < warm ? start : start - rate_of_time * static_cast<double>(j - warm * n));
            }
            e.run(in.data(), out.data(), time.data(), n, 1);
            if (k >= warm) {
                for (std::size_t i = 0; i < n; ++i) {
                    const long double p     = static_cast<long double>(m + i) - static_cast<long double>(time[i]);
                    const double      ideal = static_cast<double>(std::sin(2.0L * 3.14159265358979323846264L * f0 * p));
                    err += (static_cast<double>(out[i]) - ideal) * (static_cast<double>(out[i]) - ideal);
                    pow += ideal * ideal;
                }
            }
            m += n;
        }
        return 10.0 * std::log10(pow / err);
    }

    /// A fold (finding 7): a tone f0 read at a constant playing speed s whose output, f0 s, passes
    /// Nyquist. A band-limited read would output nothing there; the line's tone folds instead. The
    /// output's power over the input's, and the share of it at the folded frequency (Hann window).
    void fold(double f0, double speed) {
        using E = echo<double, 1, delay_read::hermite, sketch::no_loop<double, 1>, 32, true>;
        runner<E>           e(E(E::design_type::from_spec({33, 0.0, 120000, 0, 0.0, 1.0, 0}).value()));
        const std::size_t   warm = 120000, n = 8192; // the start, 33 + 12.2 n + 10.25 at 13.2, inside the longest
        std::vector<double> out(n);
        const double        rate = speed - 1.0, start = 33.0 + rate * static_cast<double>(n) + 10.25;
        for (std::size_t m = 0; m < warm + n; ++m) {
            double in = std::sin(2.0 * k_pi * f0 * static_cast<double>(m)), y = 0.0;
            double t  = m < warm ? start : start - rate * static_cast<double>(m - warm);
            e.stage.run(e.st, e.ws, catenae::span<const double>(&in, 1), catenae::span<double>(&y, 1), catenae::span<const double>(&t, 1));
            if (m >= warm) {
                out[m - warm] = y;
            }
        }
        double want = f0 * speed - std::floor(f0 * speed);
        const double alias = want > 0.5 ? 1.0 - want : want;
        double total = 0.0, re = 0.0, im = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double w = 0.5 - 0.5 * std::cos(2.0 * k_pi * static_cast<double>(i) / static_cast<double>(n));
            total += out[i] * out[i];
            re += w * out[i] * std::cos(2.0 * k_pi * alias * static_cast<double>(i));
            im += w * out[i] * std::sin(2.0 * k_pi * alias * static_cast<double>(i));
        }
        const double amp = 2.0 * std::sqrt(re * re + im * im) / (static_cast<double>(n) / 2.0);
        std::printf("  tone %.2f at %5.2f: f0 s %.3f, the output's power %.1f dB of the input's, %.1f %% of it at the fold %.3f\n",
                    f0, speed, f0 * speed, 10.0 * std::log10((total / static_cast<double>(n)) / 0.5),
                    100.0 * 0.5 * amp * amp / (total / static_cast<double>(n)), alias);
    }

    /// Loop stages for the tail (finding 5): a one-pole low-pass, y = (1 - b) x + b y1, b = 0.999,
    /// and a pure delay of 1000 frames. Each declares its tail.
    template <typename S, std::size_t Ch>
    class low_pass : public catenae::one_to_one {
      public:
        using input_port  = catenae::port<S, Ch>;
        using output_port = catenae::port<S, Ch>;
        using workspace   = catenae::no_workspace;
        static constexpr bool           is_in_place = true, rests_at_zero = true, has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{0, 1};
        struct state {
            S y1[Ch];
        };
        static constexpr catenae::stage_latency latency() noexcept { return {0.0f, 0.0f}; }
        static constexpr std::size_t tail_frames() noexcept { return 13809; }
        static constexpr std::size_t practical_tail_frames() noexcept { return 13809; }
        static constexpr float flush_residue() noexcept { return 1.0e-6f; }
        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            for (std::size_t i = 0; i < in.size(); ++i) {
                const std::size_t c = i % Ch;
                st.y1[c]            = S(0.001) * in[i] + S(0.999) * st.y1[c];
                out[i]              = st.y1[c];
            }
            return in.size() / Ch;
        }
    };

    template <typename S, std::size_t Ch>
    class loop_delay : public catenae::one_to_one {
      public:
        using input_port  = catenae::port<S, Ch>;
        using output_port = catenae::port<S, Ch>;
        using workspace   = catenae::no_workspace;
        static constexpr bool           is_in_place = false, rests_at_zero = true, has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{1000, 1};
        struct state {
            S             line[1000 * Ch];
            std::uint32_t at;
        };
        static constexpr catenae::stage_latency latency() noexcept { return {1000.0f, 0.0f}; }
        static constexpr std::size_t tail_frames() noexcept { return 1000; }
        static constexpr std::size_t practical_tail_frames() noexcept { return 1000; }
        static constexpr float flush_residue() noexcept { return 0.0f; }
        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[f * Ch + c]         = st.line[st.at * Ch + c];
                    st.line[st.at * Ch + c] = in[f * Ch + c];
                }
                st.at = st.at + 1 == 1000 ? 0 : st.at + 1;
            }
            return frames;
        }
    };

    /// An impulse's last output above 1e-6, against the two tails (E17), in double, mix 1.
    template <typename Loop>
    void tail(const char* name, std::uint32_t time, double fb) {
        using E = echo<double, 1, delay_read::hermite, Loop>;
        runner<E>         e(E(E::design_type::from_spec({time, 0.0, time, 0, fb, 1.0, 0}).value()));
        const std::size_t tl = e.stage.tail_frames(), pr = e.stage.practical_tail_frames();
        long              last = -1;
        for (std::size_t n = 0; n < 4 * pr + 400000; ++n) {
            double in = n == 0 ? 1.0 : 0.0, out = 0.0;
            e.run(&in, &out, 1, 1);
            if (std::fabs(out) > 1e-6) {
                last = static_cast<long>(n);
            }
        }
        std::printf("  %-12s time %5u fb %+.2f: last above 1e-6 at %8ld; tail_frames() %9zu (%.2f); practical %8zu (%.2f)\n",
                    name, time, fb, last, tl, static_cast<double>(last) / static_cast<double>(tl), pr,
                    static_cast<double>(last) / static_cast<double>(pr));
    }

    /// A full-scale sine in phase with each repeat, mix 1, then the largest output after each tail
    /// of zeros (finding 6: the line builds to 1/(1 - |feedback|)).
    template <typename S>
    void residue(std::uint32_t time, double fb) {
        using E = echo<S, 1>;
        runner<E> e(E(E::design_type::from_spec({time, S(0), time, 0, static_cast<S>(fb), S(1), 0}).value()));
        S         peak = S(0);
        const double cycle = 1.0 / static_cast<double>(time / 48);
        for (std::size_t n = 0; n < static_cast<std::size_t>(time) * 300; ++n) {
            S in = static_cast<S>(std::sin(2.0 * k_pi * cycle * static_cast<double>(n))), out = S(0);
            e.run(&in, &out, 1, 1);
            peak = std::fabs(out) > peak ? std::fabs(out) : peak;
        }
        const std::size_t tl = e.stage.tail_frames(), pr = e.stage.practical_tail_frames();
        S                 after_pr = S(0), after_tl = S(0);
        for (std::size_t n = 0; n < tl + 1000; ++n) {
            S in = S(0), out = S(0);
            e.run(&in, &out, 1, 1);
            if (n >= pr) {
                after_pr = std::fabs(out) > after_pr ? std::fabs(out) : after_pr;
            }
            if (n >= tl) {
                after_tl = std::fabs(out) > after_tl ? std::fabs(out) : after_tl;
            }
        }
        std::printf("  %-6s time %5u fb %.2f: peak %7.3f; after the practical tail (%9zu) %.3g; after tail_frames() (%10zu) %.3g\n",
                    sizeof(S) == 4 ? "float" : "double", time, fb, static_cast<double>(peak), pr, static_cast<double>(after_pr),
                    tl, static_cast<double>(after_tl));
    }

    /// The default loop with the host's flush-to-zero off, then on (E19): stereo float, time 480,
    /// feedback 0.5, a burst then silence; the subnormals and the cost a call.
    void subnormal(bool ftz) {
#if defined(__SSE__)
        _MM_SET_FLUSH_ZERO_MODE(ftz ? _MM_FLUSH_ZERO_ON : _MM_FLUSH_ZERO_OFF);
        _MM_SET_DENORMALS_ZERO_MODE(ftz ? _MM_DENORMALS_ZERO_ON : _MM_DENORMALS_ZERO_OFF);
#endif
        using E = echo<float, 2>;
        runner<E>          e(E(E::design_type::from_spec({480, 0.0f, 480, 0, 0.5f, 0.5f, 0}).value()));
        long               first = -1;
        std::vector<float> in(128), out(128);
        double             late = 0.0;
        for (long call = 0; call < 20000; ++call) {
            const auto t0 = std::chrono::steady_clock::now();
            for (std::size_t i = 0; i < in.size(); ++i) {
                in[i] = call < 4 ? 0.5f * std::sin(0.3f * static_cast<float>(i)) : 0.0f;
            }
            e.run(in.data(), out.data(), 64, 2);
            if (call >= 19000) {
                late += std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
            }
            for (const float v : out) {
                if (first < 0 && v != 0.0f && std::fabs(v) < std::numeric_limits<float>::min()) {
                    first = call * 64;
                }
            }
        }
        std::printf("  flush-to-zero %-3s: the first subnormal output on frame %ld; after 20000 calls the DC blocker's y1 %.4g;"
                    " the last 1000 calls %.0f ns a call on this host\n",
                    ftz ? "on" : "off", first, static_cast<double>(e.st.loop.y1[0]), late / 1000.0);
#if defined(__SSE__)
        _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_OFF);
        _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_OFF);
#endif
    }

    // ---------------------------------------------------------------------------------------
    // 4. The mix's power, as the stage evaluates it.

    /// Over every float in [0, 1] (finding 25), and over 2^26 random doubles.
    template <typename S>
    void mix_power() {
        double most = 0.0, cos_most = 0.0, at = 0.0;
        const std::uint64_t count = sizeof(S) == 4 ? 0x3F800001ull : (1ull << 26);
        std::uint64_t       seed  = 5u;
        for (std::uint64_t k = 0; k < count; ++k) {
            S x;
            if constexpr (sizeof(S) == 4) {
                const auto bits = static_cast<std::uint32_t>(k);
                std::memcpy(&x, &bits, 4);
            }
            else {
                seed = seed * 6364136223846793005ull + 1442695040888963407ull;
                x    = static_cast<S>(seed >> 11) * S(1.0 / 9007199254740992.0);
            }
            const S      c  = sketch::mix_gain(x);
            const S      s  = sketch::mix_gain(S(1) - x);
            const double pw = static_cast<double>(c) * static_cast<double>(c) + static_cast<double>(s) * static_cast<double>(s);
            if (std::fabs(pw - 1.0) > most) {
                most = std::fabs(pw - 1.0);
                at   = static_cast<double>(x);
            }
            const double d  = std::fabs(static_cast<double>(c) - std::cos(k_pi * 0.5 * static_cast<double>(x)));
            cos_most        = d > cos_most ? d : cos_most;
        }
        std::printf("  %-6s largest |c(x)^2 + c(1 - x)^2 - 1| %.3e (%.2e dB) at x = %.4f  largest |c(x) - cos(pi x / 2)| %.3e  "
                    "c(0) = %g, c(1) = %g\n",
                    sizeof(S) == 4 ? "float" : "double", most, 10.0 * std::log10(1.0 + most), at, cos_most,
                    static_cast<double>(sketch::mix_gain(S(0))), static_cast<double>(sketch::mix_gain(S(1))));
    }

    // ---------------------------------------------------------------------------------------
    // 5. A NaN, and 6. the tail.

    void nan_and_tail() {
        constexpr std::size_t n = 64;
        using E                 = echo<float, 1>;
        for (const float fb : {0.5f, 0.0f}) {
        for (const float mix : {0.0f, 0.5f}) {
            runner<E>          e(E(E::design_type::from_spec({4800, 0.0f, 9600, 0, fb, mix, 0}).value()));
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
            std::printf("  feedback %.1f mix %.1f: a NaN in at frame 640; the first NaN out at frame %ld, %zu of the %zu frames "
                        "after NaN, the last finite after it at %ld\n",
                        static_cast<double>(fb), static_cast<double>(mix), first, nans, frames - static_cast<std::size_t>(first),
                        last_finite);
        }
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

    // ---------------------------------------------------------------------------------------
    // 9. Edges the audit found: the refusals, the controlled float form past 2^24, a glide set
    // to 0 mid-glide, and the held form.

    void edges() {
        using D = sketch::echo_design<double, delay_read::hermite, 32>;
        const auto past = D::from_spec({1000, 0.75, 1000, 200, 0.0, 1.0, 0});
        const auto at   = D::from_spec({1000, 0.0, 1000, 200, 0.0, 1.0, 0});
        using T         = sketch::echo_design<float, delay_read::truncated, 32>;
        const auto nan  = T::from_spec({1000, std::numeric_limits<float>::quiet_NaN(), 2000, 0, 0.0f, 1.0f, 0});
        const auto one  = T::from_spec({1000, 1.0f, 2000, 0, 0.0f, 1.0f, 0});
        std::printf("  a time of 1000.75 at a longest of 1000: %s; 1000 exactly: %s; a truncated read's fraction NaN: %s, 1: %s\n",
                    past.has_value() ? "accepted" : "refused", at.has_value() ? "accepted" : "refused",
                    nan.has_value() ? "accepted" : "refused", one.has_value() ? "accepted" : "refused");

        // The controlled float form at a longest of 16777219, a control of +inf: its line followed
        // by guard values that are NaN, so a read past it is seen.
        {
            using E = echo<float, 1, delay_read::truncated, sketch::no_loop<float, 1>, 32, true>;
            const E            stage(E::design_type::from_spec({33, 0.0f, 16777219u, 0, 0.0f, 1.0f, 0}).value());
            std::vector<float> line(stage.backing_size() + 64, std::numeric_limits<float>::quiet_NaN());
            E::state           st{};
            E::workspace       ws{};
            stage.reset(st, catenae::span<float>(line.data(), stage.backing_size()));
            std::vector<float> in(64, 0.0f), out(64), time(64, std::numeric_limits<float>::infinity());
            bool               bad = false;
            for (int k = 0; k < 16; ++k) {
                stage.run(st, ws, catenae::span<const float>(in.data(), 64), catenae::span<float>(out.data(), 64),
                          catenae::span<const float>(time.data(), 64));
                for (const float v : out) {
                    bad = bad || std::isnan(v);
                }
            }
            std::printf("  the controlled float form, longest 16777219, a control of +inf: %s\n",
                        bad ? "READ PAST THE LINE" : "every read inside the line");
        }

        // A glide of 0 set mid-glide, the time unchanged: the frames the read still moves.
        {
            using E = echo<double, 1, delay_read::hermite, sketch::no_loop<double, 1>>;
            auto d  = [](std::uint32_t t, std::uint32_t g) { return E::design_type::from_spec({t, 0.0, 2000, g, 0.0, 1.0, 0}).value(); };
            runner<E> e(E(d(900, 400)));
            double    index = 0.0, before = 0.0;
            long      moved = -1;
            for (int n = 0; n < 2000; ++n) {
                double in = index, out = 0.0;
                if (n == 1200) {
                    e.stage.set_design(d(1000, 400));
                }
                if (n == 1300) {
                    e.stage.set_design(d(1000, 0));
                }
                e.run(&in, &out, 1, 1);
                const double t = index - out;
                if (n >= 1300 && moved < 0 && std::fabs(t - 1000.0) < 1e-9) {
                    moved = n - 1300;
                }
                before = t;
                index += 1.0;
            }
            static_cast<void>(before);
            std::printf("  a glide of 0 set on frame 100 of a glide of 400, 900 -> 1000: the read at 1000 from frame %ld after\n", moved);
        }

        // The held form: the design's time before any control, then the last control.
        {
            using E = echo<double, 1, delay_read::hermite, sketch::no_loop<double, 1>, 32, true>;
            runner<E> e(E(E::design_type::from_spec({500, 0.25, 2000, 0, 0.0, 1.0, 0}).value()));
            double    index = 0.0;
            double    t_first = 0.0, t_after = 0.0;
            for (int n = 0; n < 3000; ++n) {
                double in = index, out = 0.0, time = 700.5;
                if (n < 2500) {
                    e.stage.run_held(e.st, e.ws, catenae::span<const double>(&in, 1), catenae::span<double>(&out, 1));
                }
                else if (n < 2600) {
                    e.stage.run(e.st, e.ws, catenae::span<const double>(&in, 1), catenae::span<double>(&out, 1),
                                catenae::span<const double>(&time, 1));
                }
                else {
                    e.stage.run_held(e.st, e.ws, catenae::span<const double>(&in, 1), catenae::span<double>(&out, 1));
                }
                if (n == 2400) {
                    t_first = index - out;
                }
                if (n == 2900) {
                    t_after = index - out;
                }
                index += 1.0;
            }
            std::printf("  held: before any control the read time %.4f (the design's 500.25); after a control of 700.5, %.4f\n",
                        t_first, t_after);
        }
    }

} // namespace

int main(int argc, char** argv) {
    const auto want = [&](const char* name) { return argc < 2 || std::strcmp(argv[1], name) == 0; };
    if (want("1")) {
        std::printf("1. Against the trial's TapTools delay in double (E14, E18), full-scale stereo noise for 1.5 s, then its "
                    "repeats for 2.5 s:\n");
        for (const double ms : {100.0078125, 37.31, 2.095833, 150.123}) {
            for (const double fb : {0.0, 0.5, 0.9, 0.99}) {
                parity<float, delay_read::hermite>(ms, fb, 1.0);
                parity<double, delay_read::hermite>(ms, fb, 1.0);
            }
        }
        for (const double ms : {100.0078125, 37.31}) {
            parity<float, delay_read::hermite>(ms, 0.9, 0.5);
            parity<double, delay_read::hermite>(ms, 0.9, 0.5);
            parity<float, delay_read::truncated>(ms, 0.9, 1.0);
            parity<double, delay_read::truncated>(ms, 0.9, 1.0);
        }
        for (const double fb : {0.5, 0.9}) {
            parity_controlled<float>(fb);
            parity_controlled<double>(fb);
        }
    }

    if (want("2")) {
        std::printf("\n2. The glide, a frame a call, the read point from the state:\n");
        std::printf("  format  jump            glide   settle(1%%)  largest speed (2.4421 |jump|/glide)  at frame  overshoot  ended at   "
                    "path from double's  tone 0.01 SNR\n");
        const struct { std::uint32_t from, to, frames; } jumps[] = {
            {4800, 2400, 4800}, {4800, 9600, 4800}, {4800, 2400, 480}, {4800, 4700, 4800}, {4800, 4801, 4800},
            {96000, 33, 48000}, {9600, 4800, 48000}, {4800, 9600, 48000}};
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
                            2.4421 * jump / j.frames, r->at, r->overshoot, r->end,
                            r == &rd ? "" : (std::to_string(apart) + " frames").c_str(), r->snr);
            }
        }
        std::printf("  the largest speed's constant K(G) = speed G / jump, a lengthening jump of 1000 (finding 4):\n");
        for (const std::uint32_t g : {5u, 10u, 20u, 50u, 100u, 480u, 4800u, 48000u, 1u << 20}) {
            std::printf("    G %8u: double %.5f, float %.5f\n", g, speed_constant<double>(g), speed_constant<float>(g));
        }
        std::printf("  the long glides' ends (finding 1):\n");
        for (const std::uint32_t g : {20000u, 48000u, 1u << 20, 1u << 24}) {
            glide_end<double>(4800, 9600, g);
            glide_end<float>(4800, 9600, g);
        }
        glide_end<double>(9600, 4800, 1u << 20);
        glide_end<float>(9600, 4800, 1u << 20);
        glide_end<double>(34, 33, 1u << 24);
        glide_end<float>(34, 33, 1u << 24);
        glide_end<double>(33, 34, 1u << 24);
        glide_end<float>(33, 34, 1u << 24);
    }

    if (want("3")) {
        std::printf("\n3. A moving read: SNR in dB of a tone read at a constant speed, against the exact read\n");
        std::printf("  format  read       tone     speed 0.531  0.909  1 (f = 0.5)  1.127  1.472  1.963\n");
        const double rates[] = {-0.4689, -0.0913, 0.0, 0.1271, 0.4717, 0.9631};
        for (int fmt = 0; fmt < 2; ++fmt) {
            for (const double f0 : {0.01, 0.05, 0.1, 0.2}) {
                for (int r = 0; r < 3; ++r) {
                    std::printf("  %-6s  %-9s  %5.2f  ", fmt == 0 ? "double" : "float", r == 0 ? "truncated" : r == 1 ? "linear" : "hermite", f0);
                    for (const double rate : rates) {
                        if (f0 * (1.0 + rate) >= 0.5) {
                            std::printf("  %7s", "-");
                            continue;
                        }
                        const double start = rate < 0 ? 4000.5 : 12000.5;
                        double       snr   = 0.0;
                        if (fmt == 0) {
                            snr = r == 0 ? moving_snr<double, delay_read::truncated>(f0, rate, start)
                                : r == 1 ? moving_snr<double, delay_read::linear>(f0, rate, start)
                                         : moving_snr<double, delay_read::hermite>(f0, rate, start);
                        }
                        else {
                            snr = r == 0 ? moving_snr<float, delay_read::truncated>(f0, rate, start)
                                : r == 1 ? moving_snr<float, delay_read::linear>(f0, rate, start)
                                         : moving_snr<float, delay_read::hermite>(f0, rate, start);
                        }
                        std::printf("  %7.1f", snr);
                    }
                    std::printf("\n");
                }
            }
        }
        std::printf("  a fold (finding 7), Hermite, double:\n");
        for (const double speed : {1.963, 2.6, 4.0, 13.2}) {
            fold(0.2, speed);
        }
        fold(0.05, 13.2);
        fold(0.03, 13.2);
    }

    if (want("4")) {
        std::printf("\n4. The mix (E4, E7), over every float in [0, 1] and 2^26 random doubles:\n");
        mix_power<float>();
        mix_power<double>();
    }

    if (want("5")) {
        std::printf("\n5. A NaN (float, mono, time 4800, the DC blocker):\n");
        nan_and_tail();
    }

    if (want("6")) {
        std::printf("\n6. The tail (E17): an impulse in double, mix 1, the longest the time:\n");
        for (const std::uint32_t t : {33u, 100u, 400u, 1000u, 4800u}) {
            for (const double fb : {0.5, -0.5, 0.9, -0.9}) {
                tail<sketch::dc_blocker<double, 1>>("DC blocker", t, fb);
            }
        }
        for (const std::uint32_t t : {33u, 400u, 4800u}) {
            for (const double fb : {0.9, 0.99}) {
                tail<low_pass<double, 1>>("low-pass", t, fb);
            }
        }
        tail<loop_delay<double, 1>>("delay 1000", 4800, 0.5);
        tail<sketch::no_loop<double, 1>>("no loop", 4800, 0.9);
        std::printf("  the residue (finding 6): a full-scale sine in phase with the repeats, then zeros:\n");
        for (const double fb : {0.5, 0.9, 0.99}) {
            residue<float>(4800, fb);
        }
        residue<double>(4800, 0.9);
        residue<float>(480, 0.9);
        std::printf("  subnormals (E19):\n");
        subnormal(false);
        subnormal(true);
    }

    if (want("7")) {
    std::printf("\n7. The chunk: 1200 calls of 64 stereo frames, a glide and a ramp from call 300:\n");
    const auto c32 = chunked<32>();
    const auto c1  = chunked<1>();
    const auto c8  = chunked<8>();
    const auto c64 = chunked<64>();
    std::printf("  chunk 1, 8 and 64 against 32: %s, %s, %s\n", std::memcmp(c1.data(), c32.data(), c32.size() * 4) == 0 ? "same bits" : "DIFFER",
                std::memcmp(c8.data(), c32.data(), c32.size() * 4) == 0 ? "same bits" : "DIFFER",
                std::memcmp(c64.data(), c32.data(), c32.size() * 4) == 0 ? "same bits" : "DIFFER");

    }

    if (want("8")) {
    std::printf("\n8. Sizes in bytes on this host, stereo float, Hermite, the DC blocker, chunk 32:\n");
    using E = echo<float, 2>;
    using D = sketch::delay_line<float, 2, delay_read::hermite>;
    std::printf("  the echo's state %zu, its workspace %zu, its configuration %zu; delay_line's state %zu\n",
                sizeof(E::state), sizeof(E::workspace), sizeof(E), sizeof(D::state));
    }

    if (want("9")) {
        std::printf("\n9. Edges:\n");
        edges();
    }
    return 0;
}
