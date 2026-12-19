/// @file lead.cpp
/// Throwaway (docs/sketches/taps/audit): the lead's checks behind the audit of docs/design/taps.md,
/// docs/audits/2026-12-18-taps-design.md. `lead SECTION` runs one section and `lead` all of them
/// but `outside`, which reads outside a backing, and `overflow`, whose arithmetic is undefined; those two
/// are run alone under the sanitizers (checks.sh). Built against a checkout with line.patch applied, as `measure` is.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "catenae/delay_line.h"
#include "catenae/feedback_delay.h"
#include "catenae/mix.h"
#include "multitap_sketch.h"

namespace {

    using catenae::delay_read;
    using catenae::span;

    template <typename S>
    std::vector<S> noise(std::size_t n, std::uint32_t seed = 1u) {
        std::vector<S> v(n);
        std::uint32_t  x = seed;
        for (auto& y : v) {
            x = (x * 1664525u) + 1013904223u;
            y = static_cast<S>((static_cast<double>(x >> 8u) / 8388608.0) - 1.0);
        }
        return v;
    }

    double db(double power) {
        return 10.0 * std::log10(power);
    }

    // ---- pan: a pan ramped by mix's linear coefficients against an angle ramped ----

    /// One input to two outputs by cos and sin of the pan's angle; the pan moved over `ramp` frames.
    void pan_case(double from, double to) {
        constexpr std::uint32_t ramp = 960;
        const double            q    = 0.78539816339744830962; // pi / 4
        const auto              law  = [&](double p) {
            return std::array<double, 2>{std::cos((p + 1.0) * q), std::sin((p + 1.0) * q)};
        };
        using stage = catenae::mix<double, 1, 2>;
        stage                   m(law(from), ramp);
        static stage::state     st;
        static stage::workspace ws;
        m.reset(st);
        m.set_design(m.design().with_matrix(law(to)));
        const std::vector<double> in(ramp, 1.0);
        std::vector<double>       out(ramp * 2u);
        m.run(st, ws, span<const double>(in.data(), in.size()), span<double>(out.data(), out.size()));
        double lowest = 1e9, highest = 0.0, apart = 0.0;
        for (std::uint32_t n = 0; n < ramp; ++n) {
            const double power = (out[2u * n] * out[2u * n]) + (out[(2u * n) + 1u] * out[(2u * n) + 1u]);
            lowest             = power < lowest ? power : lowest;
            highest            = power > highest ? power : highest;
            const auto angled  = law(from + ((to - from) * (n + 1.0) / ramp));
            apart              = std::fmax(apart, std::fabs(out[2u * n] - angled[0]));
            apart              = std::fmax(apart, std::fabs(out[(2u * n) + 1u] - angled[1]));
        }
        std::printf("  pan %+.2f to %+.2f over %u frames through mix<double, 1, 2>: the power from %.4f to %.4f, its "
                    "lowest %.2f dB; an angle ramped holds 1.0000; the two apart by up to %.4f\n",
                    from, to, ramp, lowest, highest, db(lowest), apart);
    }

    /// Two inputs to two outputs. Input 0's gain ramps from 1 to 0 over 960 frames; at frame 480
    /// a design changes input 1's gain alone. Where does input 0's gain arrive?
    void retime() {
        constexpr std::uint32_t ramp = 960;
        using stage                  = catenae::mix<double, 2, 2>;
        stage                   m({1.0, 0.0, 0.0, 1.0}, ramp);
        static stage::state     st;
        static stage::workspace ws;
        m.reset(st);
        const std::vector<double> in = [] {
            std::vector<double> v(2u * 2000u);
            for (std::size_t n = 0; n < 2000u; ++n) {
                v[2u * n]        = 1.0; // input 0 alone carries a signal
                v[(2u * n) + 1u] = 0.0;
            }
            return v;
        }();
        std::vector<double> out(in.size());
        m.set_design(m.design().with_matrix({0.0, 0.0, 0.0, 1.0}));
        m.run(st, ws, span<const double>(in.data(), 2u * 480u), span<double>(out.data(), 2u * 480u));
        m.set_design(m.design().with_matrix({0.0, 0.0, 0.0, 0.5}));
        m.run(st, ws, span<const double>(in.data() + (2u * 480u), 2u * 1520u),
              span<double>(out.data() + (2u * 480u), 2u * 1520u));
        std::size_t arrived = 0;
        for (std::size_t n = 0; n < 2000u; ++n) {
            if (out[2u * n] != 0.0) {
                arrived = n + 1u;
            }
        }
        std::printf("  input 0's gain 1 to 0 over %u frames, input 1's gain changed at frame 480: input 0's gain is "
                    "%.4f at frame 480 and arrives at frame %zu\n",
                    ramp, out[2u * 479u], arrived);
    }

    // ---- bound: what a tap is held to where taps are read a chunk at a time ----

    /// A line bound for a longest of 100 frames and a chunk of 64; then a design whose longest is
    /// the line's own `length - 1 - before`, a tap there, against the input that many frames back.
    template <delay_read Read>
    void bound(const char* name) {
        constexpr std::size_t chunk = 64;
        using stage                 = sketch::multitap<double, 1, 1, Read, false, chunk>;
        using design                = sketch::multitap_design<double, 1>;
        const auto run_at           = [&](std::uint32_t frames, std::uint32_t* length) {
            stage                        s(design::make({{{50u, 0.0}}}, 100u, 0u));
            static typename stage::state st;
            std::vector<double>          backing(s.backing_size());
            s.reset(st, span<double>(backing.data(), backing.size()));
            *length = st.line.length;
            s.set_design(design::make({{{frames, 0.0}}}, frames, 0u)); // the longest not the one bound
            const auto          in = noise<double>(4000u);
            std::vector<double> out(4000u);
            for (std::size_t at = 0; at < 4000u; at += 100u) {
                s.run(st, span<const double>(&in[at], 100u), span<double>(&out[at], 100u));
            }
            int wrong = 0;
            for (std::size_t n = frames; n < 4000u; ++n) {
                wrong += out[n] == in[n - frames] ? 0 : 1;
            }
            return wrong;
        };
        std::uint32_t       length    = 0;
        const std::uint32_t before    = catenae::delay_read_before<Read>;
        const int           at_line   = run_at(100u + (chunk - 1u), &length);
        const int           at_design = run_at(100u, &length);
        std::printf("  %-9s the line holds %u frames, length - 1 - before = %u; a tap at %u frames, chunk %zu: %d of "
                    "%u frames are not the input that far back; a tap at 100: %d\n",
                    name, length, length - 1u - before, length - 1u - before, chunk, at_line,
                    4000u - (length - 1u - before), at_design);
    }

    // ---- outside: a design whose longest is longer than the one bound (run under ASan) ----

    void outside() {
        using stage  = sketch::multitap<float, 1, 1, delay_read::hermite, false, 64>;
        using design = sketch::multitap_design<float, 1>;
        stage               s(design::make({{{50u, 0.0f}}}, 100u, 0u));
        static stage::state st;
        std::vector<float>  backing(s.backing_size());
        s.reset(st, span<float>(backing.data(), backing.size()));
        std::printf("  bound for a longest of 100 frames: a backing of %zu values; then a design with a longest of "
                    "5000 and a tap at 4000\n",
                    backing.size());
        std::fflush(stdout);
        s.set_design(design::make({{{4000u, 0.0f}}}, 5000u, 0u));
        const auto         in = noise<float>(256u);
        std::vector<float> out(256u);
        s.run(st, span<const float>(in.data(), in.size()), span<float>(out.data(), out.size()));
        std::printf("  no report: %g\n", static_cast<double>(out[255]));
    }

    // ---- fraction: a fraction at the longest time ----

    void fraction() {
        constexpr std::uint32_t longest = 1000;
        using stage                     = sketch::multitap<double, 1, 2, delay_read::hermite>;
        using design                    = sketch::multitap_design<double, 2>;
        stage               s(design::make({{{longest, 0.37}, {longest, 0.0}}}, longest, 0u));
        static stage::state st;
        std::vector<double> backing(s.backing_size());
        s.reset(st, span<double>(backing.data(), backing.size()));
        const auto          in = noise<double>(30000u);
        std::vector<double> out(60000u);
        s.run(st, span<const double>(in.data(), in.size()), span<double>(out.data(), out.size()));
        int same = 0;
        for (std::size_t n = 0; n < 30000u; ++n) {
            same += std::memcmp(&out[2u * n], &out[(2u * n) + 1u], sizeof(double)) == 0 ? 1 : 0;
        }
        using line_stage = catenae::delay_line<double, 1, delay_read::hermite>;
        const auto line  = line_stage::from_spec({longest, 0.37, longest, 0});
        using echo       = catenae::feedback_delay<double, 1, delay_read::hermite>;
        const auto fb    = echo::design_type::from_spec({longest, 0.37, longest, 0, 0.0, 1.0, 0});
        std::printf("  the sketch's tap at %u + 0.37 frames, the longest: %d of 30000 values are the tap's at %u + 0; "
                    "delay_line's designer %s that time, feedback_delay's %s it\n",
                    longest, same, longest, line.has_value() ? "accepts" : "refuses",
                    fb.has_value() ? "accepts" : "refuses");
    }

    // ---- forward: section 3.3's recipe for a position that counts forward, at g = 0 ----

    template <typename S, typename Fraction>
    void forward(const char* name, Fraction one_less_zero, Fraction half) {
        using line_type = catenae::line<S, 1>;
        using value     = typename line_type::value_type;
        std::array<value, 16> backing{};
        line_type             l{};
        l.bind(span<value>(backing.data(), backing.size()), 16u);
        for (int k = 0; k < 12; ++k) {
            const value v = static_cast<value>(1000 * (k + 1));
            l.push(&v);
        }
        const std::uint32_t p  = 7u; // the frame that holds 8000
        const auto          r0 = catenae::delay_weights<S, delay_read::hermite>(0u, one_less_zero);
        const auto          rh = catenae::delay_weights<S, delay_read::hermite>(0u, half);
        std::printf("  %-6s frame 7 holds 8000 and frame 8 9000. By the recipe, from = after(7), 0 frames, fraction "
                    "1 - g: g = 1/2 reads %.1f, g = 0 reads %.1f\n",
                    name, static_cast<double>(l.template read<delay_read::hermite>(rh, l.after(p), 0)),
                    static_cast<double>(l.template read<delay_read::hermite>(r0, l.after(p), 0)));
    }

    // ---- pin: glide_frames changed in the middle of a glide ----

    void pin(std::uint32_t first, std::uint32_t second) {
        using stage                     = sketch::multitap<float, 1, 1, delay_read::hermite>;
        using design                    = sketch::multitap_design<float, 1>;
        constexpr std::uint32_t longest = 9600;
        stage                   s(design::make({{{9000u, 0.0f}}}, longest, first));
        static stage::state     st;
        std::vector<float>      backing(s.backing_size());
        s.reset(st, span<float>(backing.data(), backing.size()));
        const std::vector<float> in(64u, 0.0f);
        std::vector<float>       out(64u);
        const auto               call = [&](std::size_t frames) {
            s.run(st, span<const float>(in.data(), frames), span<float>(out.data(), frames));
        };
        call(64u);
        s.set_design(design::make({{{3000u, 0.0f}}}, longest, first));
        const std::size_t fastest = first / 7u; // near the frame of the largest speed, glide / 6.64
        for (std::size_t n = 0; n < fastest; ++n) {
            call(1u);
        }
        s.set_design(design::make({{{3000u, 0.0f}}}, longest, second)); // the same time, another length
        std::size_t  at_least = 0, frames = 0;
        const double two32  = 4294967296.0;
        double       lowest = 1e18;
        while (st.taps[0].gliding != 0u && frames < 4000000u) {
            call(1u);
            ++frames;
            const double p = static_cast<double>(st.taps[0].position) / two32;
            lowest         = p < lowest ? p : lowest;
            at_least += p <= 1.0 ? 1u : 0u;
        }
        std::printf("  9000 to 3000 frames, glide_frames %u, changed to %u after %zu frames: the read point reaches "
                    "%.1f frames, the tap reads at its least time for %zu frames, and the glide ends %zu frames "
                    "after the change\n",
                    first, second, fastest, lowest, at_least, frames);
    }

    // ---- park: one glide_frames for every tap ----

    /// Tap 0 glides 9000 to 1000 frames at `first`; `after` frames in, a design changes tap 1's
    /// time alone and the glide's length to `second`. What tap 0's read point then does.
    void park(std::uint32_t first, std::uint32_t second, std::size_t after) {
        using stage                        = sketch::multitap<float, 1, 2, delay_read::hermite>;
        using design                       = sketch::multitap_design<float, 2>;
        constexpr std::uint32_t longest    = 9600;
        const auto              ends_alone = [&] {
            stage               s(design::make({{{9000u, 0.0f}, {5000u, 0.0f}}}, longest, first));
            static stage::state st;
            std::vector<float>  backing(s.backing_size());
            s.reset(st, span<float>(backing.data(), backing.size()));
            const float          in = 0.0f;
            std::array<float, 2> out{};
            s.set_design(design::make({{{1000u, 0.0f}, {5000u, 0.0f}}}, longest, first));
            std::size_t frames = 0;
            do {
                s.run(st, span<const float>(&in, 1u), span<float>(out.data(), 2u));
                ++frames;
            } while (st.taps[0].gliding != 0u && frames < 4000000u);
            return frames;
        }();
        stage               s(design::make({{{9000u, 0.0f}, {5000u, 0.0f}}}, longest, first));
        static stage::state st;
        std::vector<float>  backing(s.backing_size());
        s.reset(st, span<float>(backing.data(), backing.size()));
        const float          in = 0.0f;
        std::array<float, 2> out{};
        const auto           frame = [&] { s.run(st, span<const float>(&in, 1u), span<float>(out.data(), 2u)); };
        s.set_design(design::make({{{1000u, 0.0f}, {5000u, 0.0f}}}, longest, first));
        for (std::size_t n = 0; n < after; ++n) {
            frame();
        }
        s.set_design(design::make({{{1000u, 0.0f}, {5100u, 0.0f}}}, longest, second)); // tap 1 alone, and the length
        std::size_t  held = 0, frames = 0;
        double       lowest = 1e18;
        const double two32  = 4294967296.0;
        while (st.taps[0].gliding != 0u && frames < 4000000u) {
            frame();
            ++frames;
            const double p = static_cast<double>(st.taps[0].position) / two32;
            lowest         = p < lowest ? p : lowest;
            held += p <= 1.0 ? 1u : 0u;
        }
        std::printf("  tap 0 from 9000 to 1000 frames at glide_frames %u (alone it ends after %zu frames); %zu frames "
                    "in, tap 1's time changes with glide_frames %u: tap 0's point reaches %.1f frames, it reads at "
                    "its least time for %zu frames, and its glide ends %zu frames after\n",
                    first, ends_alone, after, second, lowest, held, frames);
    }

    // ---- sigma: the library's fixed-point feedback delay, glide_frames changed in a glide ----

    /// feedback_delay<q31> gliding 9000 to 3000 frames at `first`; after `after` frames a design
    /// with the same time and `second`. The read point's step on the frames either side.
    void sigma(std::uint32_t first, std::uint32_t second, std::size_t after) {
        using echo                      = catenae::feedback_delay<catenae::q31, 1, delay_read::hermite>;
        using spec                      = catenae::feedback_delay_spec<catenae::q31>;
        constexpr std::uint32_t longest = 9600;
        const auto              of      = [&](std::uint32_t frames, std::uint32_t glide) {
            return echo::design_type::from_spec(spec{frames, 0u, longest, glide, 0, 1 << 30, 0u}).value();
        };
        echo                      e(of(9000u, first));
        static echo::state        st;
        static echo::workspace    ws;
        std::vector<std::int32_t> backing(e.backing_size());
        e.reset(st, span<std::int32_t>(backing.data(), backing.size()));
        const std::int32_t in    = 0;
        std::int32_t       out   = 0;
        const double       two32 = 4294967296.0;
        const auto         frame = [&] {
            const std::int64_t p = st.position;
            e.run(st, ws, span<const std::int32_t>(&in, 1u), span<std::int32_t>(&out, 1u));
            return static_cast<double>(st.position - p) / two32;
        };
        e.set_design(of(3000u, first));
        double before = 0.0;
        for (std::size_t n = 0; n < after; ++n) {
            before = frame();
        }
        e.set_design(of(3000u, second));
        const double next = frame();
        std::printf("  feedback_delay<q31>, 9000 to 3000 frames at glide_frames %u; after %zu frames glide_frames %u: "
                    "the point's step %.4f frames, then %.4f, a factor of %.4g\n",
                    first, after, second, before, next, next / before);
    }

    // ---- overflow: the read point's word (run under UBSan) ----

    template <typename S>
    void overflow(const char* name) {
        using echo                      = catenae::feedback_delay<S, 1, delay_read::hermite>;
        using spec                      = catenae::feedback_delay_spec<S>;
        constexpr std::uint32_t longest = 96000;
        const auto              of      = [&](std::uint32_t frames, std::uint32_t glide) {
            return echo::design_type::from_spec(spec{frames, S{0}, longest, glide, S{0}, S{1}, 0u}).value();
        };
        echo                            e(of(48000u, 1u));
        static typename echo::state     st;
        static typename echo::workspace ws;
        std::vector<S>                  backing(e.backing_size());
        e.reset(st, span<S>(backing.data(), backing.size()));
        const std::vector<S> in(4096u, S{0});
        std::vector<S>       out(4096u);
        e.set_design(of(96000u, 1u)); // a jump of 48000 frames in one
        e.run(st, ws, span<const S>(in.data(), 1u), span<S>(out.data(), 1u));
        e.set_design(of(96000u, 1u << 20u)); // one frame later, a glide of 2^20
        const double two32  = 4294967296.0;
        std::size_t  frames = 1;
        double       last   = static_cast<double>(st.position) / two32;
        for (int call = 0; call < 64; ++call) {
            e.run(st, ws, span<const S>(in.data(), in.size()), span<S>(out.data(), out.size()));
            frames += in.size();
            const double p = static_cast<double>(st.position) / two32;
            if (p < last) {
                std::printf("  feedback_delay<%s>: a jump of 48000 frames at glide_frames 1, then glide_frames 2^20 a "
                            "frame later: the point went from %.6g frames to %.6g by frame %zu\n",
                            name, last, p, frames);
                return;
            }
            last = p;
        }
        std::printf("  feedback_delay<%s>: the point reached %.6g frames and did not wrap in %zu frames\n", name, last,
                    frames);
    }

    // ---- wrap: frames_for at the top of its range ----

    void wrap() {
        using line_type         = catenae::line<float, 1>;
        const std::uint32_t top = 0xFFFFFFFFu;
        std::printf(
            "  frames_for<truncated>(2^32 - 1) = %u, frames_for<linear>(2^32 - 2) = %u, "
            "frames_for<hermite>(2^32 - 3) = %u, frames_for<hermite>(2^32 - 2) = %u; values_for of the first "
            "%zu\n",
            line_type::frames_for<delay_read::truncated>(top), line_type::frames_for<delay_read::linear>(top - 1u),
            line_type::frames_for<delay_read::hermite>(top - 2u), line_type::frames_for<delay_read::hermite>(top - 1u),
            line_type::values_for(line_type::frames_for<delay_read::truncated>(top)));
    }

    // ---- sizes: the most taps in 512 bytes when the design holds a word more ----

    template <typename S, std::size_t Taps, std::size_t Words>
    struct design_and_words {
        sketch::multitap_design<S, Taps> design;
        std::array<std::uint32_t, Words> more;
    };

    template <typename S, std::size_t Words, std::size_t Taps = 64>
    constexpr std::size_t most_taps() {
        if constexpr (Words == 0) {
            if constexpr (sizeof(sketch::multitap_design<S, Taps>) <= 512u) {
                return Taps;
            }
            else {
                return most_taps<S, Words, Taps - 1u>();
            }
        }
        else {
            if constexpr (sizeof(design_and_words<S, Taps, Words>) <= 512u) {
                return Taps;
            }
            else {
                return most_taps<S, Words, Taps - 1u>();
            }
        }
    }

    void sizes() {
        std::printf("  the most taps a design of 512 bytes holds: float %zu as the sketch's, %zu with one more word, "
                    "%zu with two; double %zu, %zu, %zu; a line is %zu bytes here\n",
                    most_taps<float, 0>(), most_taps<float, 1>(), most_taps<float, 2>(), most_taps<double, 0>(),
                    most_taps<double, 1>(), most_taps<double, 2>(), sizeof(catenae::line<float, 1>));
    }

} // namespace

int main(int argc, char** argv) {
    const std::string which = argc > 1 ? argv[1] : "";
    const auto        is    = [&](const char* name) { return which.empty() || which == name; };
    if (is("pan")) {
        std::printf("pan\n");
        pan_case(-1.0, 1.0);
        pan_case(0.0, 1.0);
        retime();
    }
    if (is("bound")) {
        std::printf("bound\n");
        bound<delay_read::truncated>("truncated");
        bound<delay_read::linear>("linear");
        bound<delay_read::hermite>("hermite");
    }
    if (which == "outside") {
        std::printf("outside\n");
        outside();
    }
    if (is("fraction")) {
        std::printf("fraction\n");
        fraction();
    }
    if (is("forward")) {
        std::printf("forward\n");
        forward<double, double>("double", 1.0, 0.5);
        forward<catenae::q31, std::uint32_t>("q31", static_cast<std::uint32_t>(0u - 0u), 0x80000000u);
    }
    if (is("pin")) {
        std::printf("pin\n");
        pin(1000u, 48000u);
        pin(480u, 4800u);
        pin(4800u, 480000u);
    }
    if (is("park")) {
        std::printf("park\n");
        park(480u, 48000u, 72u);
        park(480u, 4800u, 72u);
        park(4800u, 48000u, 723u);
    }
    if (is("sigma")) {
        std::printf("sigma\n");
        sigma(4800u, 48000u, 723u);
        sigma(48000u, 4800u, 7231u);
        sigma(48000u, 480u, 7231u);
        sigma(4800u, 5000u, 723u);
    }
    if (which == "overflow") {
        std::printf("overflow\n");
        overflow<float>("float");
        overflow<double>("double");
    }
    if (is("wrap")) {
        std::printf("wrap\n");
        wrap();
    }
    if (is("sizes")) {
        std::printf("sizes\n");
        sizes();
    }
    return 0;
}
