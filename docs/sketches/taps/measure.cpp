/// @file measure.cpp
/// Throwaway (docs/sketches/taps): what docs/design/taps.md quotes from the host, revised by the
/// audit of 2026-12-18. `measure N` runs section N and `measure` all nine:
///   1  the sizes                             6  a tap is held to the line its state holds
///   2  a tap at rest against `delay_line`     7  each tap glides on its own two words
///   3  a gliding tap against `feedback_delay` 8  one tap's own corner, and the point's word
///   4  the two orders of the loop             9  what the designer refuses
///   5  the rule of a read's frames
/// Built twice by CMakeLists.txt: `measure`, and `measure_san` under the address and
/// undefined-behaviour sanitizers, which must print the same lines and no report.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

#include "catenae/chain.h"
#include "catenae/dc_blocker.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "multitap_sketch.h"

namespace {

    using namespace catenae;

    template <typename S>
    std::vector<S> noise(std::size_t n) {
        std::vector<S> v(n);
        std::uint32_t  seed = 12345u;
        for (auto& x : v) {
            seed = seed * 1664525u + 1013904223u;
            x    = static_cast<S>((static_cast<double>(seed >> 8) * (1.0 / 8388608.0) - 1.0) * 0.5);
        }
        return v;
    }

    template <typename S>
    bool same(const S& a, const S& b) {
        return std::memcmp(&a, &b, sizeof(S)) == 0;
    }

    template <typename S, std::size_t Taps, delay_read Read>
    sketch::multitap_design<S, Taps, Read> made(const std::array<sketch::tap_time<S>, Taps>& taps, std::uint32_t longest,
                                                std::uint32_t glide) {
        const auto d = sketch::multitap_design<S, Taps, Read>::make({taps, longest, glide});
        if (!d.has_value()) {
            std::printf("  A DESIGN THE SKETCH NEEDS WAS REFUSED\n");
            std::exit(2);
        }
        return d.value();
    }

    // --- 1 -----------------------------------------------------------------------------------

    /// The shape a fixed-point design has: a time of two 32-bit words a tap, the spec's two counts,
    /// and the fixed-point glide's three words.
    template <std::size_t Taps>
    struct fixed_design_shape {
        std::array<std::array<std::uint32_t, 2>, Taps> taps;
        std::uint32_t                                  longest_frames;
        std::uint32_t                                  glide_frames;
        detail::feedback_delay_fixed_glide             glide;
    };

    template <template <std::size_t> class Design>
    std::size_t most_taps() {
        std::size_t most = 0;
        // 80 is past every format's count.
        const std::size_t sizes[] = {sizeof(Design<1>),  sizeof(Design<29>), sizeof(Design<30>), sizeof(Design<31>),
                                     sizeof(Design<60>), sizeof(Design<61>), sizeof(Design<62>), sizeof(Design<63>)};
        const std::size_t taps[]  = {1, 29, 30, 31, 60, 61, 62, 63};
        for (std::size_t i = 0; i < 8; ++i) {
            if (sizes[i] <= 512u) {
                most = taps[i];
            }
        }
        return most;
    }

    template <std::size_t Taps>
    using float_design = sketch::multitap_design<float, Taps, delay_read::hermite>;
    template <std::size_t Taps>
    using double_design = sketch::multitap_design<double, Taps, delay_read::hermite>;

    /// A stage of `In` channels in and `N` out, as the multitap of `N / In` taps is, into a mix to two.
    template <std::size_t In, std::size_t N>
    void joint_row() {
        const auto strip = mix<float, In, N>(mix_design<float, In, N>{}) | mix<float, N, 2>(mix_design<float, N, 2>{});
        std::printf("  %zu in, %2zu taps, %3zu channels into mix<float, %zu, 2>: the chain's workspace %5zu bytes, that mix's "
                    "state %4zu, its design %3zu (by value %d)\n",
                    In, N / In, N, N, sizeof(workspace_of<decltype(strip)>), sizeof(typename mix<float, N, 2>::state),
                    sizeof(mix_design<float, N, 2>), mix_design<float, N, 2>::holds_by_value);
    }

    void sizes() {
        std::printf("1. Sizes, in bytes, on this host (a configuration is at most 512)\n");
        std::printf("  line<float, 1> %zu  line<double, 2> %zu  line<q31, 2> %zu\n", sizeof(line<float, 1>),
                    sizeof(line<double, 2>), sizeof(line<q31, 2>));
        std::printf("  a design, its spec and the glide's words: float 8 taps %zu, 16 %zu, 62 %zu, 63 %zu; double 8 taps %zu, "
                    "16 %zu, 30 %zu, 31 %zu; fixed point 8 taps %zu, 16 %zu, 61 %zu, 62 %zu\n",
                    sizeof(float_design<8>), sizeof(float_design<16>), sizeof(float_design<62>), sizeof(float_design<63>),
                    sizeof(double_design<8>), sizeof(double_design<16>), sizeof(double_design<30>),
                    sizeof(double_design<31>), sizeof(fixed_design_shape<8>), sizeof(fixed_design_shape<16>),
                    sizeof(fixed_design_shape<61>), sizeof(fixed_design_shape<62>));
        std::printf("  the most taps a design of 512 bytes holds: float %zu, double %zu, fixed point %zu\n",
                    most_taps<float_design>(), most_taps<double_design>(), most_taps<fixed_design_shape>());
        std::printf("  the same holding each tap's weights (a delay_line_read a tap), Hermite: float 16 taps %zu, 20 %zu, "
                    "21 %zu; double 10 %zu, 11 %zu\n",
                    (16 * sizeof(delay_line_read<float, delay_read::hermite>)) + 16u,
                    (20 * sizeof(delay_line_read<float, delay_read::hermite>)) + 16u,
                    (21 * sizeof(delay_line_read<float, delay_read::hermite>)) + 16u,
                    (10 * sizeof(delay_line_read<double, delay_read::hermite>)) + 24u,
                    (11 * sizeof(delay_line_read<double, delay_read::hermite>)) + 24u);
        std::printf("  a tap's state: float truncated %zu, linear %zu, Hermite %zu; double Hermite %zu\n",
                    sizeof(sketch::multitap<float, 1, 8, delay_read::truncated>::tap_state),
                    sizeof(sketch::multitap<float, 1, 8, delay_read::linear>::tap_state),
                    sizeof(sketch::multitap<float, 1, 8>::tap_state), sizeof(sketch::multitap<double, 1, 8>::tap_state));
        std::printf("  the state of 8 Hermite taps of one channel: float %zu, double %zu\n",
                    sizeof(sketch::multitap<float, 1, 8>::state), sizeof(sketch::multitap<double, 1, 8>::state));
        std::array<sketch::tap_time<float>, 8> ones{};
        ones.fill({1, 0.0f});
        const sketch::multitap<float, 1, 8> taps(made<float, 8, delay_read::hermite>(ones, 9600, 0));
        const delay_line<float, 1> one(delay_line_design<float, delay_read::hermite>::from_spec({1, 0.0f, 9600, 0}).value());
        std::printf("  a longest time of 9600 frames, Hermite, one channel: the multitap's line %zu values at a chunk of 64, a "
                    "delay_line's %zu\n",
                    taps.backing_size(), one.backing_size());
        joint_row<1, 8>();
        joint_row<1, 16>();
        joint_row<1, 62>();
        joint_row<2, 16>();
        joint_row<2, 32>();
        joint_row<2, 62>();
        std::printf("  mix_design<float, 64, 2> by value: %d\n", mix_design<float, 64, 2>::holds_by_value);
    }

    // --- 2 -----------------------------------------------------------------------------------

    /// Eight taps at rest against eight delay lines of the same times, in either order.
    template <typename S, delay_read Read, bool ByTap>
    int rest_against_delay_line(const char* name) {
        constexpr std::size_t   taps    = 8;
        constexpr std::uint32_t longest = 9600;
        constexpr std::size_t   frames  = 30000;
        const S                 f       = Read == delay_read::truncated ? S{0} : S(0.37);
        std::array<sketch::tap_time<S>, taps> times{};
        for (std::size_t t = 0; t < taps; ++t) {
            times[t] = {static_cast<std::uint32_t>(1100u * (t + 1u)) + (t == 0 ? 0u : 7u), f};
        }
        times[0].frames = delay_read_after<Read>; // the least time
        times[7]        = {longest, S{0}};        // the longest: no fraction is accepted there
        using stage_type = sketch::multitap<S, 1, taps, Read, false, 64, ByTap>;
        const stage_type                  stage(made<S, taps, Read>(times, longest, 0));
        static typename stage_type::state st;
        std::vector<S>                    backing(stage.backing_size());
        stage.reset(st, span<S>(backing.data(), backing.size()));
        const std::vector<S> in = noise<S>(frames);
        std::vector<S>       out(frames * taps);
        stage.run(st, span<const S>(in.data(), in.size()), span<S>(out.data(), out.size()));
        int moved = 0;
        for (std::size_t t = 0; t < taps; ++t) {
            using line_stage = delay_line<S, 1, Read>;
            const line_stage one(
                delay_line_design<S, Read>::from_spec({times[t].frames, times[t].fraction, longest, 0}).value());
            typename line_stage::state ls{};
            std::vector<S>             lb(one.backing_size());
            no_workspace               ws{};
            one.reset(ls, span<S>(lb.data(), lb.size()));
            std::vector<S> lo(frames);
            one.run(ls, ws, span<const S>(in.data(), in.size()), span<S>(lo.data(), lo.size()));
            for (std::size_t n = 0; n < frames; ++n) {
                moved += same(lo[n], out[(n * taps) + t]) ? 0 : 1;
            }
        }
        std::printf("  %-16s %-14s 8 taps x %zu frames against 8 delay lines: %d values differ\n", name,
                    ByTap ? "tap by tap" : "frame by frame", frames, moved);
        return moved;
    }

    // --- 3 -----------------------------------------------------------------------------------

    /// One tap gliding against a feedback delay of no feedback, all repeats, run until both rest:
    /// the values whose bits differ. Every time is above that stage's least, its chunk and the
    /// read's `after`; under it the two hold at different times by construction.
    template <typename S, delay_read Read>
    int glide_against_feedback_delay(const char* name) {
        constexpr std::uint32_t longest = 9600;
        constexpr std::size_t   frames  = 200000;
        constexpr std::size_t   call    = 64;
        const S                 f       = Read == delay_read::truncated ? S{0} : S(0.37);
        using stage_type = sketch::multitap<S, 1, 1, Read>;
        stage_type                        stage(made<S, 1, Read>({{{9000, f}}}, longest, 20000));
        static typename stage_type::state st;
        std::vector<S>                    backing(stage.backing_size());
        stage.reset(st, span<S>(backing.data(), backing.size()));

        using echo_type = feedback_delay<S, 1, Read, dc_blocker<S, 1>, 32>;
        echo_type echo(feedback_delay_design<S, Read, 32>::from_spec({9000, f, longest, 20000, S{0}, S{1}, 0}).value());
        static typename echo_type::state     es;
        static typename echo_type::workspace ews;
        std::vector<S>                       eb(echo.backing_size());
        echo.reset(es, span<S>(eb.data(), eb.size()));

        const std::vector<S> in = noise<S>(frames);
        std::vector<S>       a(frames);
        std::vector<S>       b(frames);
        int                  moved  = 0;
        std::size_t          rested = 0;
        for (std::size_t at = 0; at + call <= frames; at += call) {
            if (at == 64u * 100u) {
                stage.set_design(made<S, 1, Read>({{{1000, f}}}, longest, 20000));
                echo.set_design(feedback_delay_design<S, Read, 32>::from_spec({1000, f, longest, 20000, S{0}, S{1}, 0}).value());
            }
            if (at == 64u * 300u) { // a second time while the first glide runs
                stage.set_design(made<S, 1, Read>({{{5000, f}}}, longest, 20000));
                echo.set_design(feedback_delay_design<S, Read, 32>::from_spec({5000, f, longest, 20000, S{0}, S{1}, 0}).value());
            }
            stage.run(st, span<const S>(&in[at], call), span<S>(&a[at], call));
            echo.run(es, ews, span<const S>(&in[at], call), span<S>(&b[at], call));
            for (std::size_t n = at; n < at + call; ++n) {
                moved += same(a[n], b[n]) ? 0 : 1;
            }
            if (rested == 0 && at > 64u * 300u && st.taps[0].gliding == 0u) {
                rested = at + call;
            }
        }
        std::printf("  %-16s 1 tap gliding 9000 -> 1000 -> 5000 frames against feedback_delay (feedback 0, mix 1): %d of %zu "
                    "values differ by a bit; the tap rests by frame %zu\n",
                    name, moved, frames, rested);
        return moved + (rested == 0 ? 1 : 0);
    }

    // --- 4 -----------------------------------------------------------------------------------

    /// Eight stereo taps, three gliding twice, frame by frame against tap by tap in chunks.
    template <typename S, delay_read Read, std::size_t Chunk>
    int by_tap_against_by_frame(const char* name) {
        constexpr std::size_t   taps    = 8;
        constexpr std::uint32_t longest = 9600;
        constexpr std::size_t   frames  = 40000;
        constexpr std::size_t   call    = 100; // not the chunk
        const S                 f       = Read == delay_read::truncated ? S{0} : S(0.37);
        std::array<sketch::tap_time<S>, taps> times{};
        for (std::size_t t = 0; t < taps; ++t) {
            times[t] = {static_cast<std::uint32_t>(1100u * (t + 1u)), f};
        }
        times[0].frames = delay_read_after<Read>;
        times[7]        = {longest, S{0}};
        using a_type = sketch::multitap<S, 2, taps, Read, false, Chunk, false>;
        using b_type = sketch::multitap<S, 2, taps, Read, false, Chunk, true>;
        a_type                        a(made<S, taps, Read>(times, longest, 5000));
        b_type                        b(made<S, taps, Read>(times, longest, 5000));
        static typename a_type::state as;
        static typename b_type::state bs;
        std::vector<S>                ab(a.backing_size());
        std::vector<S>                bb(b.backing_size());
        a.reset(as, span<S>(ab.data(), ab.size()));
        b.reset(bs, span<S>(bb.data(), bb.size()));
        const std::vector<S> in = noise<S>(frames * 2);
        std::vector<S>       ao(call * taps * 2);
        std::vector<S>       bo(call * taps * 2);
        int                  moved = 0;
        for (std::size_t at = 0; at + call <= frames; at += call) {
            if (at == 3000u || at == 6000u) { // three taps to new times, the second while the first glide runs
                times[2].frames += at == 3000u ? 2500u : 900u;
                times[5].frames -= 1700u;
                times[0].frames += 40u;
                a.set_design(made<S, taps, Read>(times, longest, 5000));
                b.set_design(made<S, taps, Read>(times, longest, 5000));
            }
            a.run(as, span<const S>(&in[at * 2], call * 2), span<S>(ao.data(), ao.size()));
            b.run(bs, span<const S>(&in[at * 2], call * 2), span<S>(bo.data(), bo.size()));
            for (std::size_t i = 0; i < ao.size(); ++i) {
                moved += same(ao[i], bo[i]) ? 0 : 1;
            }
        }
        std::printf("  %-16s 8 stereo taps, 3 gliding twice, tap by tap at a chunk of %zu against frame by frame: %d values "
                    "differ (each line %zu values)\n",
                    name, Chunk, moved, ab.size());
        return moved + (ab.size() == bb.size() ? 0 : 1);
    }

    // --- 5 -----------------------------------------------------------------------------------

    template <typename S>
    storage_t<S> value_at(long seq) {
        if (seq < 0) {
            return storage_t<S>{}; // what a bound line holds before its first frame
        }
        std::uint32_t x = static_cast<std::uint32_t>(seq) * 2654435761u + 40503u;
        x ^= x >> 15u;
        x *= 2246822519u;
        x ^= x >> 13u;
        if constexpr (std::is_floating_point<storage_t<S>>::value) {
            return static_cast<storage_t<S>>((static_cast<double>(x >> 8) * (1.0 / 8388608.0)) - 1.0);
        }
        else {
            return static_cast<storage_t<S>>(static_cast<std::int32_t>(x) >> (32 - (8 * static_cast<int>(sizeof(storage_t<S>)))));
        }
    }

    /// Every read of every line of 1 to 17 frames, its time counted from every frame h frames after
    /// the newest held, h from 1 (`write`) down to the oldest: wherever the wrap's arithmetic stays
    /// in the backing, the frames it takes are held if and only if the rule says so, and then its
    /// sum is the sum over a history with no ring, bit for bit.
    template <typename S, delay_read Read>
    long rule(long& checked) {
        using line_type = line<S, 1>;
        const auto before = static_cast<long>(delay_read_before<Read>);
        const auto after  = static_cast<long>(delay_read_after<Read>);
        long       failed = 0;
        for (std::uint32_t length = 1; length <= 17; ++length) {
            std::vector<storage_t<S>> backing(length);
            line_type                 l{};
            l.bind(span<storage_t<S>>(backing.data(), backing.size()), length);
            for (long s = 0; s < static_cast<long>((3u * length) + 5u); ++s) {
                const storage_t<S>  v = value_at<S>(s);
                const std::uint32_t w = l.push(&v);
                for (long h = 1; h > -static_cast<long>(length); --h) {
                    const auto from = static_cast<std::uint32_t>((static_cast<long>(w) + h + length) % length);
                    if ((h == 1 && from != l.write) || (h == 0 && from != l.before(l.write))) {
                        ++failed;
                    }
                    const long under = 1 + before - h; // what line_most_frames takes from the length
                    for (std::uint32_t frames = 0; frames + delay_read_before<Read> <= length; ++frames) {
                        const long first = s + h - static_cast<long>(frames) - before;
                        const long last  = s + h - static_cast<long>(frames) + after;
                        const bool held  = first >= s - static_cast<long>(length) + 1 && last <= s;
                        const bool ruled = static_cast<long>(frames) >= after + h
                                           && static_cast<long>(frames) + before <= static_cast<long>(length) - 1 + h;
                        const auto ahead = static_cast<std::int32_t>(h);
                        const bool least = frames >= line_least_frames<Read>(ahead);
                        const bool most  = static_cast<long>(length) >= under && frames <= line_most_frames<Read>(length, ahead);
                        ++checked;
                        if (held != ruled || ruled != (least && most)) {
                            ++failed;
                            continue;
                        }
                        if (!held) {
                            continue;
                        }
                        const auto r = delay_weights<S, Read>(frames, detail::delay_fraction_t<S>(
                                                                          std::is_floating_point<storage_t<S>>::value
                                                                              ? 0.37
                                                                              : 0.37 * 4294967296.0));
                        typename line_type::sum_type y{};
                        if constexpr (Read == delay_read::truncated) {
                            if constexpr (std::is_floating_point<storage_t<S>>::value) {
                                y = value_at<S>(first);
                            }
                            else {
                                y = std::int64_t{value_at<S>(first)} * (std::int64_t{1} << 30);
                            }
                        }
                        else {
                            for (long j = 0; j <= last - first; ++j) {
                                y += static_cast<typename line_type::sum_type>(r.weights[static_cast<std::size_t>(j)])
                                     * value_at<S>(first + j);
                            }
                        }
                        const auto got = l.sum(r, from, 0);
                        failed += same(got, y) && same(l.read(r, from, 0), line_type::rounded(y)) ? 0 : 1;
                    }
                }
            }
        }
        return failed;
    }

    /// The recipe for a position that counts forward: the value at frame p and a fraction g past it.
    template <typename S>
    void forward(const char* name) {
        using line_type = line<S, 1>;
        std::vector<storage_t<S>> backing(16);
        line_type                 l{};
        l.bind(span<storage_t<S>>(backing.data(), backing.size()), 16);
        for (int i = 0; i < 12; ++i) {
            const auto v = static_cast<storage_t<S>>(1000 * (i + 1));
            l.push(&v);
        }
        const std::uint32_t p    = 7; // frame 7 holds 8000 and frame 8 holds 9000
        const auto          half = delay_weights<S, delay_read::linear>(
            0, detail::delay_fraction_t<S>(std::is_floating_point<storage_t<S>>::value ? 0.5 : 2147483648.0));
        const auto none = delay_weights<S, delay_read::linear>(0, detail::delay_fraction_t<S>(0));
        std::printf("  %-7s linear, g = 1/2 (from after(p), 0 frames, the fraction 1 - g) reads %.1f; g = 0 (from p, 0 frames, "
                    "the fraction 0) reads %.1f\n",
                    name, static_cast<double>(l.read(half, l.after(p), 0)), static_cast<double>(l.read(none, p, 0)));
    }

    // --- 6 -----------------------------------------------------------------------------------

    /// A tap at the line's most, read tap by tap, against the input that many frames back; and a
    /// state bound for one longest time given a design with a longer one.
    template <delay_read Read>
    int hold(const char* name) {
        constexpr std::size_t frames = 4000;
        using stage_type = sketch::multitap<double, 1, 2, Read, false, 64, true>;
        stage_type                        stage(made<double, 2, Read>({{{100, 0.0}, {delay_read_after<Read>, 0.0}}}, 100, 0));
        static typename stage_type::state st;
        std::vector<double>               backing(stage.backing_size()); // exactly the size: the sanitizer sees past it
        stage.reset(st, span<double>(backing.data(), backing.size()));
        const std::vector<double> in = noise<double>(frames);
        std::vector<double>       out(frames * 2);
        stage.run(st, span<const double>(in.data(), frames / 2), span<double>(out.data(), frames));
        // A design whose longest is not the one bound: its tap at 4000 frames is held to the line.
        stage.set_design(made<double, 2, Read>({{{4000, 0.0}, {delay_read_after<Read>, 0.0}}}, 5000, 0));
        stage.run(st, span<const double>(in.data() + (frames / 2), frames / 2), span<double>(out.data() + frames, frames));
        const std::uint32_t top   = stage_type::most(st);
        int                 moved = 0;
        for (std::size_t n = top; n < frames; ++n) {
            moved += same(out[n * 2], in[n - top]) ? 0 : 1;
        }
        std::printf("  %-10s the line holds %u frames, its most %u; a tap at %u read tap by tap at a chunk of 64, then a design "
                    "with a longest of 5000 and the tap at 4000: %d of %zu values are not the input %u frames back\n",
                    name, st.line.length, top, top, moved, frames - top, top);
        return moved;
    }

    // --- 7 -----------------------------------------------------------------------------------

    /// Tap 0 from 9000 to 1000 frames at one glide length; 72 frames in, a design that gives tap 1
    /// a new time with another length, or with a length of 0.
    template <typename S>
    int own_glide(const char* name, std::uint32_t second) {
        constexpr std::uint32_t longest = 9600;
        constexpr std::size_t   frames  = 300000;
        using stage_type = sketch::multitap<S, 1, 2>;
        const S f = S(0.37);
        const auto run = [&](bool change, std::vector<S>& out, std::size_t& rest0, std::size_t& rest1) {
            stage_type                        stage(made<S, 2, delay_read::hermite>({{{9000, f}, {4000, f}}}, longest, 480));
            static typename stage_type::state st;
            std::vector<S>                    backing(stage.backing_size());
            stage.reset(st, span<S>(backing.data(), backing.size()));
            const std::vector<S> in = noise<S>(frames);
            out.assign(frames * 2, S{0});
            rest0 = rest1 = 0;
            for (std::size_t n = 0; n < frames; ++n) {
                if (n == 10000u) {
                    stage.set_design(made<S, 2, delay_read::hermite>({{{1000, f}, {4000, f}}}, longest, 480));
                }
                if (change && n == 10072u) {
                    stage.set_design(made<S, 2, delay_read::hermite>({{{1000, f}, {6000, f}}}, longest, second));
                }
                stage.run(st, span<const S>(&in[n], 1), span<S>(&out[n * 2], 2));
                if (rest0 == 0 && n >= 10000u && st.taps[0].gliding == 0u) {
                    rest0 = n + 1 - 10000u;
                }
                if (rest1 == 0 && n >= 10072u && st.taps[1].gliding == 0u) {
                    rest1 = n + 1 - 10072u;
                }
            }
        };
        std::vector<S> alone;
        std::vector<S> beside;
        std::size_t    a0 = 0;
        std::size_t    a1 = 0;
        std::size_t    b0 = 0;
        std::size_t    b1 = 0;
        run(false, alone, a0, a1);
        run(true, beside, b0, b1);
        int moved = 0;
        for (std::size_t n = 0; n < frames; ++n) {
            moved += same(alone[n * 2], beside[n * 2]) ? 0 : 1;
        }
        std::printf("  %-7s tap 0 from 9000 to 1000 frames at glide_frames 480 rests %zu frames after; with tap 1 given a new "
                    "time 72 frames in at glide_frames %u, tap 0 rests %zu frames after and %d of its %zu values differ; tap 1 "
                    "rests %zu frames after its own\n",
                    name, a0, second, b0, moved, frames, b1);
        return moved + (a0 == b0 ? 0 : 1);
    }

    // --- 8 -----------------------------------------------------------------------------------

    /// One tap's own corner: a new time with a new length in the middle of its glide.
    void corner(std::uint32_t from, std::uint32_t to, std::uint32_t first, std::uint32_t second, std::size_t after) {
        constexpr std::uint32_t longest = 9600;
        using stage_type = sketch::multitap<double, 1, 1>;
        stage_type                        stage(made<double, 1, delay_read::hermite>({{{from, 0.0}}}, longest, first));
        static typename stage_type::state st;
        std::vector<double>               backing(stage.backing_size());
        stage.reset(st, span<double>(backing.data(), backing.size()));
        double       in      = 0.25;
        double       out     = 0.0;
        double       lowest  = 1e30;
        std::size_t  pinned  = 0;
        std::size_t  rested  = 0;
        stage.set_design(made<double, 1, delay_read::hermite>({{{to, 0.0}}}, longest, first));
        for (std::size_t n = 0; n < 4000000u && rested == 0; ++n) {
            if (n == after) {
                stage.set_design(made<double, 1, delay_read::hermite>({{{to + 1u, 0.0}}}, longest, second));
            }
            stage.run(st, span<const double>(&in, 1), span<double>(&out, 1));
            const double at = static_cast<double>(st.taps[0].position) / 4294967296.0;
            lowest          = at < lowest ? at : lowest;
            pinned += at < 1.0 ? 1u : 0u;
            if (n >= after && st.taps[0].gliding == 0u) {
                rested = n + 1 - after;
            }
        }
        std::printf("  %u to %u frames at glide_frames %u; %zu frames in, %u frames at glide_frames %u: the read point reaches "
                    "%.1f frames, the tap reads at its least time for %zu frames, and rests %zu frames after the change\n",
                    from, to, first, after, to + 1u, second, lowest, pinned, rested);
    }

    /// A fast glide's speed carried into a very long one: the point's word is held, not wrapped.
    template <typename S>
    void word(const char* name) {
        constexpr std::uint32_t longest = 60000;
        using stage_type = sketch::multitap<S, 1, 1>;
        stage_type                        stage(made<S, 1, delay_read::hermite>({{{100, S{0}}}}, longest, 1));
        static typename stage_type::state st;
        std::vector<S>                    backing(stage.backing_size());
        stage.reset(st, span<S>(backing.data(), backing.size()));
        S           in     = S(0.25);
        S           out    = S{0};
        double      lowest = 1e30;
        double      most   = -1e30;
        std::size_t rested = 0;
        stage.set_design(made<S, 1, delay_read::hermite>({{{48100, S{0}}}}, longest, 1));
        for (std::size_t n = 0; n < 40000000u && rested == 0; ++n) {
            if (n == 1u) {
                stage.set_design(made<S, 1, delay_read::hermite>({{{48000, S{0}}}}, longest, 1u << 20u));
            }
            stage.run(st, span<const S>(&in, 1), span<S>(&out, 1));
            const double at = static_cast<double>(st.taps[0].position) / 4294967296.0;
            lowest          = at < lowest ? at : lowest;
            most            = at > most ? at : most;
            if (n >= 1u && st.taps[0].gliding == 0u) {
                rested = n;
            }
        }
        std::printf("  %-7s a jump of 48000 frames at glide_frames 1, then a new time at glide_frames 2^20 a frame later: the "
                    "point runs from %.6g frames to %.6g, held to its word, and the tap rests %zu frames after\n",
                    name, lowest, most, rested);
    }

    // --- 9 -----------------------------------------------------------------------------------

    template <typename S, delay_read Read>
    const char* verdict(const sketch::tap_time<S>& t, std::uint32_t longest, std::uint32_t glide) {
        const auto d = sketch::multitap_design<S, 1, Read>::make({{{t}}, longest, glide});
        if (d.has_value()) {
            return same(d.value().spec.taps[0].fraction, t.fraction) ? "accepted" : "accepted, the fraction dropped";
        }
        return d.error() == status::invalid_argument ? "invalid_argument"
               : d.error() == status::out_of_range   ? "out_of_range"
                                                     : "ANOTHER STATUS";
    }

    void refusals() {
        using hermite   = sketch::multitap_design<float, 1, delay_read::hermite>;
        using truncated = sketch::multitap_design<float, 1, delay_read::truncated>;
        const float nan = std::numeric_limits<float>::quiet_NaN();
        std::printf("  Hermite, a time of 0 frames (under its least, %u): %s\n", hermite::least_frames,
                    verdict<float, delay_read::hermite>({0, 0.0f}, 1000, 0));
        std::printf("  truncated, a time of 0 frames: %s\n", verdict<float, delay_read::truncated>({0, 0.0f}, 1000, 0));
        std::printf("  a time past longest_frames: %s\n", verdict<float, delay_read::hermite>({1001, 0.0f}, 1000, 0));
        std::printf("  a fraction of 1: %s; one not a number: %s; of -0.5: %s\n",
                    verdict<float, delay_read::hermite>({500, 1.0f}, 1000, 0),
                    verdict<float, delay_read::hermite>({500, nan}, 1000, 0),
                    verdict<float, delay_read::hermite>({500, -0.5f}, 1000, 0));
        std::printf("  a fraction at the longest time: %s; none there: %s\n",
                    verdict<float, delay_read::hermite>({1000, 0.37f}, 1000, 0),
                    verdict<float, delay_read::hermite>({1000, 0.0f}, 1000, 0));
        std::printf("  truncated, a fraction of 0.37: %s; at the longest time: %s; of 1: %s\n",
                    verdict<float, delay_read::truncated>({500, 0.37f}, 1000, 0),
                    verdict<float, delay_read::truncated>({1000, 0.37f}, 1000, 0),
                    verdict<float, delay_read::truncated>({500, 1.0f}, 1000, 0));
        std::printf("  glide_frames of 2^24: %s; of 2^24 + 1: %s\n",
                    verdict<float, delay_read::hermite>({500, 0.0f}, 1000, 1u << 24u),
                    verdict<float, delay_read::hermite>({500, 0.0f}, 1000, (1u << 24u) + 1u));
        std::printf("  longest_frames of %u (Hermite's most): %s; one more: %s; truncated's most is %u\n", hermite::most_frames,
                    verdict<float, delay_read::hermite>({500, 0.0f}, hermite::most_frames, 0),
                    verdict<float, delay_read::hermite>({500, 0.0f}, hermite::most_frames + 1u, 0), truncated::most_frames);
    }

} // namespace

int main(int argc, char** argv) {
    const int which = argc > 1 ? std::atoi(argv[1]) : 0;
    int       bad   = 0;
    if (which == 0 || which == 1) {
        sizes();
    }
    if (which == 0 || which == 2) {
        std::printf("2. A tap at rest is delay_line's read, at any time both designers accept\n");
        bad += rest_against_delay_line<float, delay_read::truncated, false>("float truncated");
        bad += rest_against_delay_line<float, delay_read::truncated, true>("float truncated");
        bad += rest_against_delay_line<float, delay_read::linear, false>("float linear");
        bad += rest_against_delay_line<float, delay_read::linear, true>("float linear");
        bad += rest_against_delay_line<float, delay_read::hermite, false>("float hermite");
        bad += rest_against_delay_line<float, delay_read::hermite, true>("float hermite");
        bad += rest_against_delay_line<double, delay_read::hermite, true>("double hermite");
    }
    if (which == 0 || which == 3) {
        std::printf("3. A gliding tap is feedback_delay's read point, where the point is above that stage's least time\n");
        bad += glide_against_feedback_delay<float, delay_read::truncated>("float truncated");
        bad += glide_against_feedback_delay<float, delay_read::linear>("float linear");
        bad += glide_against_feedback_delay<float, delay_read::hermite>("float hermite");
        bad += glide_against_feedback_delay<double, delay_read::linear>("double linear");
        bad += glide_against_feedback_delay<double, delay_read::hermite>("double hermite");
    }
    if (which == 0 || which == 4) {
        std::printf("4. Tap by tap in chunks is frame by frame\n");
        bad += by_tap_against_by_frame<float, delay_read::truncated, 64>("float truncated");
        bad += by_tap_against_by_frame<float, delay_read::linear, 64>("float linear");
        bad += by_tap_against_by_frame<float, delay_read::hermite, 64>("float hermite");
        bad += by_tap_against_by_frame<float, delay_read::hermite, 7>("float hermite");
        bad += by_tap_against_by_frame<double, delay_read::hermite, 64>("double hermite");
    }
    if (which == 0 || which == 5) {
        std::printf("5. The rule of a read's frames, for every frame a time is counted from\n");
        long checked = 0;
        long failed  = 0;
        failed += rule<float, delay_read::truncated>(checked);
        failed += rule<float, delay_read::linear>(checked);
        failed += rule<float, delay_read::hermite>(checked);
        failed += rule<double, delay_read::hermite>(checked);
        failed += rule<q15, delay_read::linear>(checked);
        failed += rule<q15, delay_read::hermite>(checked);
        failed += rule<q31, delay_read::truncated>(checked);
        failed += rule<q31, delay_read::linear>(checked);
        failed += rule<q31, delay_read::hermite>(checked);
        std::printf("  lines of 1 to 17 frames, three reads, float, double, q15 and q31: %ld reads checked, %ld failed\n",
                    checked, failed);
        bad += failed == 0 ? 0 : 1;
        forward<double>("double");
        forward<q31>("q31");
    }
    if (which == 0 || which == 6) {
        std::printf("6. A tap is held to the line its state holds\n");
        bad += hold<delay_read::truncated>("truncated");
        bad += hold<delay_read::linear>("linear");
        bad += hold<delay_read::hermite>("hermite");
    }
    if (which == 0 || which == 7) {
        std::printf("7. Each tap glides on its own two words\n");
        bad += own_glide<float>("float", 48000);
        bad += own_glide<double>("double", 48000);
        bad += own_glide<double>("double", 4800);
        bad += own_glide<double>("double", 0);
    }
    if (which == 0 || which == 8) {
        std::printf("8. One tap's own corner, a new time with a new length in the middle of its glide; and the point's word\n");
        corner(9000, 3000, 1000, 48000, 142);
        corner(9000, 3000, 480, 4800, 72);
        corner(9000, 3000, 4800, 480000, 723);
        corner(9000, 3000, 4800, 5000, 723);
        word<float>("float");
        word<double>("double");
    }
    if (which == 0 || which == 9) {
        std::printf("9. What the designer refuses\n");
        refusals();
    }
    return bad == 0 ? 0 : 1;
}
