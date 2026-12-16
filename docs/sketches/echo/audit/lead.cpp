/// @file lead.cpp
/// Throwaway (docs/sketches/echo/audit): the audit's lead re-runs what stands behind each major
/// finding of docs/audits/2026-12-16-echo-design.md over the sketch as audited (084bdb5).
/// Built by the sketch's CMakeLists.txt as `lead`; `lead SECTION` runs one section, `lead` all.
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>
#if defined(__SSE__)
#include <pmmintrin.h>
#include <xmmintrin.h>
#endif

#include "echo_sketch_as_audited.h"
#include "trial/taptools/delay_line.h"

namespace {

    using sketch::delay_read;
    using sketch::echo;

    constexpr double k_pi = 3.14159265358979323846;

    template <typename Stage>
    struct runner {
        Stage                                      stage;
        typename Stage::state                      st{};
        typename Stage::workspace                  ws{};
        std::vector<typename Stage::backing_value> line;

        explicit runner(const Stage& s)
        : stage(s), line(s.backing_size()) {
            stage.reset(st, catenae::span<typename Stage::backing_value>(line.data(), line.size()));
        }

        template <typename S>
        void run(const S* in, S* out, std::size_t frames, std::size_t ch) {
            stage.run(st, ws, catenae::span<const S>(in, frames * ch), catenae::span<S>(out, frames * ch));
        }
    };

    /// A loop stage that is a pure delay of 1000 frames, its gain 1 everywhere.
    template <typename S, std::size_t Ch>
    class loop_delay : public catenae::one_to_one {
      public:
        using input_port  = catenae::port<S, Ch>;
        using output_port = catenae::port<S, Ch>;
        using workspace   = catenae::no_workspace;

        static constexpr bool is_in_place   = false;
        static constexpr bool rests_at_zero = true;
        static constexpr bool has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{1000, 1};

        struct state {
            S             line[1000 * Ch];
            std::uint32_t at;
        };

        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[f * Ch + c]              = st.line[st.at * Ch + c];
                    st.line[st.at * Ch + c] = in[f * Ch + c];
                }
                st.at = st.at + 1 == 1000 ? 0 : st.at + 1;
            }
            return frames;
        }

        catenae::stage_latency latency() const noexcept { return {1000.0f, 0.0f}; }
        std::size_t tail_frames() const noexcept { return 1000; }
        std::size_t practical_tail_frames() const noexcept { return 1000; }
        static constexpr float flush_residue() noexcept { return 0.0f; }
    };

    // stall: a lengthening glide whose glide_frames is long (the stage's finding 1, numerics' 1).
    template <typename S>
    void stall(std::uint32_t from, std::uint32_t to, std::uint32_t glide) {
        using E = echo<S, 1, delay_read::hermite, sketch::no_loop<S, 1>>;
        auto d  = [&](std::uint32_t t) { return E::design_type::from_spec({t, S(0), 96000, glide, S(0), S(1), 0}).value(); };
        runner<E> e(E(d(from)));
        e.stage.set_design(d(to));
        S in = S(0), out = S(0);
        const std::uint64_t limit = 40ull * glide + 2000000ull;
        std::uint64_t       n     = 0;
        for (; n < limit; ++n) {
            e.run(&in, &out, 1, 1);
            if (e.st.gliding == 0) {
                break;
            }
        }
        const double p = static_cast<double>(e.st.whole) + static_cast<double>(e.st.q) / 4294967296.0;
        if (e.st.gliding == 0) {
            std::printf("  %-6s %5u -> %5u glide %6u: ended after %llu frames\n", sizeof(S) == 4 ? "float" : "double", from, to,
                        glide, static_cast<unsigned long long>(n + 1));
        }
        else {
            std::printf("  %-6s %5u -> %5u glide %6u: still gliding after %llu frames, P - T = %.4g, speed %.4g\n",
                        sizeof(S) == 4 ? "float" : "double", from, to, glide, static_cast<unsigned long long>(n), p - to,
                        static_cast<double>(e.st.speed));
        }
    }

    // tail: an impulse's last output above 1e-6 against tail_frames(), mix 1, longest the time.
    template <typename Loop>
    void tail(const char* name, std::uint32_t time, double fb) {
        using E = echo<double, 1, delay_read::hermite, Loop>;
        runner<E> e(E(E::design_type::from_spec({time, 0.0, time, 0, fb, 1.0, 0}).value()));
        const std::size_t tl = e.stage.tail_frames();
        long              last = -1;
        for (std::size_t n = 0; n < 20 * tl + 200000; ++n) {
            double in = n == 0 ? 1.0 : 0.0, out = 0.0;
            e.run(&in, &out, 1, 1);
            if (std::fabs(out) > 1e-6) {
                last = static_cast<long>(n);
            }
        }
        std::printf("  %-12s time %5u fb %+.1f: last above 1e-6 at %7ld, tail_frames() %7zu (%.2f times)\n", name, time, fb, last, tl,
                    static_cast<double>(last) / static_cast<double>(tl));
    }

    // residue: a full-scale sine in phase with each repeat, then the tail's zeros, then the largest.
    void residue(double fb) {
        using E = echo<float, 1>;
        runner<E> e(E(E::design_type::from_spec({4800, 0.0f, 4800, 0, static_cast<float>(fb), 1.0f, 0}).value()));
        float peak = 0.0f;
        for (std::size_t n = 0; n < 4800 * 200; ++n) {
            float in = static_cast<float>(std::sin(2.0 * k_pi * 0.01 * static_cast<double>(n))), out = 0.0f;
            e.run(&in, &out, 1, 1);
            peak = std::fabs(out) > peak ? std::fabs(out) : peak;
        }
        const std::size_t tl = e.stage.tail_frames();
        float most = 0.0f;
        for (std::size_t n = 0; n < tl + 96000; ++n) {
            float in = 0.0f, out = 0.0f;
            e.run(&in, &out, 1, 1);
            if (n >= tl) {
                most = std::fabs(out) > most ? std::fabs(out) : most;
            }
        }
        std::printf("  fb %.2f: the output's peak %.3f; after tail_frames() %zu zeros the largest output %.3g (residue 1e-6)\n", fb,
                    static_cast<double>(peak), tl, static_cast<double>(most));
    }

    // fold: a tone read faster than Nyquist allows, and where its power lands.
    void fold(double f0, double speed) {
        using E = echo<double, 1, delay_read::hermite, sketch::no_loop<double, 1>, 32, true>;
        runner<E> e(E(E::design_type::from_spec({33, 0.0, 60000, 0, 0.0, 1.0, 0}).value()));
        const std::size_t warm = 60000, n = 8192;
        std::vector<double> out(n);
        const double rate = speed - 1.0, start = 33.0 + rate * static_cast<double>(n) + 10.25;
        for (std::size_t m = 0; m < warm + n; ++m) {
            double in = std::sin(2.0 * k_pi * f0 * static_cast<double>(m)), y = 0.0;
            double t  = m < warm ? start : start - rate * static_cast<double>(m - warm);
            e.stage.run(e.st, e.ws, catenae::span<const double>(&in, 1), catenae::span<double>(&y, 1), catenae::span<const double>(&t, 1));
            if (m >= warm) {
                out[m - warm] = y;
            }
        }
        double want = f0 * speed;
        while (want > 1.0) {
            want -= 1.0;
        }
        const double alias = want > 0.5 ? 1.0 - want : want;
        double total = 0.0, re = 0.0, im = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double w = 0.5 - 0.5 * std::cos(2.0 * k_pi * static_cast<double>(i) / static_cast<double>(n));
            total += out[i] * out[i];
            re += w * out[i] * std::cos(2.0 * k_pi * alias * static_cast<double>(i));
            im += w * out[i] * std::sin(2.0 * k_pi * alias * static_cast<double>(i));
        }
        // a Hann-windowed tone's amplitude is 2|X| / (n / 2); its power half the amplitude squared
        const double amp = 2.0 * std::sqrt(re * re + im * im) / (static_cast<double>(n) / 2.0);
        std::printf("  tone %.2f played at %.2f: would be %.3f cycles a sample, lands at %.3f with %.1f %% of the output's power\n", f0,
                    speed, f0 * speed, alias, 100.0 * 0.5 * amp * amp / (total / static_cast<double>(n)));
    }

    // clamp: the controlled float form's hold to the longest, computed as the sketch computes it.
    void clamp() {
        const std::uint32_t longest = 16777219u, most = longest; // truncated: line_reach 0
        const float         t       = std::numeric_limits<float>::infinity();
        const float         fmost   = static_cast<float>(most);
        const float         held    = t < fmost ? t : fmost;
        std::printf("  longest %u: float(longest) %.1f, a control of +inf held to %.1f, whole frames %u, past the longest by %u\n",
                    longest, static_cast<double>(fmost), static_cast<double>(held), static_cast<std::uint32_t>(held),
                    static_cast<std::uint32_t>(held) - longest);
    }

    // longest: a glide to the longest with a fraction. The read time is the ramp's index less the
    // output, exact for a Hermite read of a ramp; a click is a change of its step, which a glide
    // keeps small and a jump does not.
    void longest() {
        using E = echo<double, 1, delay_read::hermite, sketch::no_loop<double, 1>>;
        auto d  = [&](std::uint32_t t, double f) { return E::design_type::from_spec({t, f, 1000, 200, 0.0, 1.0, 0}).value(); };
        runner<E> e(E(d(900, 0.0)));
        double    index = 0.0, prev = 900.0, step = 0.0, most = 0.0, last = 0.0;
        long      at    = -1;
        for (int n = 0; n < 2400; ++n) {
            double in = index, out = 0.0;
            if (n == 1200) {
                e.stage.set_design(d(1000, 0.75));
            }
            e.run(&in, &out, 1, 1);
            const double t = index - out;
            if (n > 1201 && std::fabs((t - prev) - step) > most) {
                most = std::fabs((t - prev) - step);
                at   = n - 1200;
            }
            step = t - prev;
            prev = t;
            last = t;
            index += 1.0;
        }
        std::printf("  900 -> 1000.75 frames over 200, longest 1000: the largest change of the read time's step %.4f, on frame %ld;"
                    " the time at rest %.4f\n",
                    most, at, last);
    }

    // parity: the trial's delay against the echo at a time its float read point does not hold exactly.
    template <typename S>
    void parity(double time_ms) {
        constexpr std::size_t ch = 2, n = 64;
        using trial              = catenae_trial::delay_line<S, ch, 9600>;
        const trial tt(catenae_trial::delay_design<S>::from_spec({time_ms, 0.9, 50.0, catenae_trial::delay_interp::hermite, 20.0}, 48000.0)
                           .value());
        typename trial::state tst{};
        tt.reset(tst);
        const S d     = static_cast<S>(time_ms) * S(0.001) * S(48000.0);
        const auto w  = static_cast<std::uint32_t>(d);
        using E       = echo<S, ch>;
        runner<E> e(E(E::design_type::from_spec({w, d - static_cast<S>(w), 9600, 0, S(0.9), S(0.5), 0}).value()));
        std::uint32_t seed = 7u;
        std::vector<S> in(n * ch), a(n * ch), b(n * ch);
        double         most = 0.0, peak = 0.0;
        for (int call = 0; call < 3000; ++call) {
            for (auto& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = call < 1500 ? static_cast<S>(0.5 * (static_cast<double>(seed >> 8) / 8388608.0 - 1.0)) : S(0);
            }
            catenae::no_workspace none{};
            tt.run(tst, none, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(a.data(), a.size()));
            e.run(in.data(), b.data(), n, ch);
            for (std::size_t i = 0; i < a.size(); ++i) {
                most = std::fmax(most, std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i])));
                peak = std::fmax(peak, std::fabs(static_cast<double>(a[i])));
            }
        }
        std::printf("  %-6s %.7f frames, fb 0.9, mix 0.5: largest difference %.3e, the output's peak %.3f\n", sizeof(S) == 4 ? "float" : "double",
                    static_cast<double>(d), most, peak);
    }

    // subnormal: the default loop with the host's flush-to-zero off, then on.
    void subnormal(bool ftz) {
#if defined(__SSE__)
        _MM_SET_FLUSH_ZERO_MODE(ftz ? _MM_FLUSH_ZERO_ON : _MM_FLUSH_ZERO_OFF);
        _MM_SET_DENORMALS_ZERO_MODE(ftz ? _MM_DENORMALS_ZERO_ON : _MM_DENORMALS_ZERO_OFF);
#endif
        using E = echo<float, 2>;
        runner<E> e(E(E::design_type::from_spec({480, 0.0f, 480, 0, 0.5f, 0.5f, 0}).value()));
        float          y1 = 0.0f;
        long           first = -1;
        std::vector<float> in(128), out(128);
        for (long call = 0; call < 20000; ++call) {
            for (std::size_t i = 0; i < in.size(); ++i) {
                in[i] = call < 4 ? 0.5f * std::sin(0.3f * static_cast<float>(i)) : 0.0f;
            }
            e.run(in.data(), out.data(), 64, 2);
            for (const float v : out) {
                if (first < 0 && v != 0.0f && std::fabs(v) < std::numeric_limits<float>::min()) {
                    first = call;
                }
            }
            y1 = e.st.loop.y1[0];
        }
        std::printf("  flush-to-zero %-3s: the first subnormal output in call %ld; after 20000 calls the DC blocker's y1 %.4g\n",
                    ftz ? "on" : "off", first, static_cast<double>(y1));
#if defined(__SSE__)
        _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_OFF);
        _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_OFF);
#endif
    }

    bool want(int argc, char** argv, const char* name) {
        return argc < 2 || std::strcmp(argv[1], name) == 0;
    }

} // namespace

int main(int argc, char** argv) {
    if (want(argc, argv, "stall")) {
        std::printf("stall:\n");
        stall<double>(4800, 9600, 14400);
        stall<double>(4800, 9600, 20000);
        stall<float>(4800, 9600, 48000);
        stall<double>(9600, 4800, 96000);
    }
    if (want(argc, argv, "tail")) {
        std::printf("tail:\n");
        for (const std::uint32_t t : {33u, 100u, 400u, 4800u}) {
            tail<sketch::dc_blocker<double, 1>>("DC blocker", t, 0.5);
            tail<sketch::dc_blocker<double, 1>>("DC blocker", t, -0.5);
        }
        tail<loop_delay<double, 1>>("loop of 1000", 4800, 0.5);
    }
    if (want(argc, argv, "residue")) {
        std::printf("residue:\n");
        residue(0.5);
        residue(0.9);
        residue(0.99);
    }
    if (want(argc, argv, "fold")) {
        std::printf("fold:\n");
        fold(0.2, 1.963);
        fold(0.2, 2.6);
        fold(0.2, 13.2);
    }
    if (want(argc, argv, "clamp")) {
        std::printf("clamp:\n");
        clamp();
    }
    if (want(argc, argv, "longest")) {
        std::printf("longest:\n");
        longest();
    }
    if (want(argc, argv, "parity")) {
        std::printf("parity:\n");
        parity<float>(100.0078125);
        parity<float>(2.095833);
        parity<double>(2.095833);
    }
    if (want(argc, argv, "subnormal")) {
        std::printf("subnormal:\n");
        subnormal(false);
        subnormal(true);
    }
    return 0;
}
