/// @file measure.cpp
/// Throwaway (docs/sketches/taps): what docs/design/taps.md quotes from the host. `measure 1`
/// prints the sizes, `measure 2` compares a tap at rest with `delay_line`, `measure 3` a gliding
/// tap with `feedback_delay`, `measure 4` the two orders of the loop, and `measure` runs all four.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "catenae/dc_blocker.h"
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

    template <typename S, std::size_t Taps>
    bool fits() {
        return sizeof(sketch::multitap_design<S, Taps>) <= 512u;
    }

    template <typename S, delay_read Read>
    void design_row(const char* format, const char* read) {
        std::printf("  %-7s %-10s read %2zu  line design %3zu  line state(2) %3zu  feedback design %3zu\n", format, read,
                    sizeof(delay_line_read<S, Read>), sizeof(delay_line_design<S, Read>),
                    sizeof(typename delay_line<S, 2, Read>::state), sizeof(feedback_delay_design<S, Read, 32>));
    }

    void sizes() {
        std::printf("1. Sizes, in bytes (a configuration is at most %zu)\n", static_cast<std::size_t>(512));
        std::printf("  line<float, 1> %zu  line<double, 2> %zu  line<q31, 2> %zu\n", sizeof(line<float, 1>),
                    sizeof(line<double, 2>), sizeof(line<q31, 2>));
        design_row<float, delay_read::truncated>("float", "truncated");
        design_row<float, delay_read::linear>("float", "linear");
        design_row<float, delay_read::hermite>("float", "hermite");
        design_row<double, delay_read::hermite>("double", "hermite");
        design_row<q15, delay_read::hermite>("q15", "hermite");
        design_row<q31, delay_read::hermite>("q31", "hermite");
        std::printf("  multitap_design<float, Taps>: 8 taps %zu, 16 %zu, 32 %zu, 62 %zu (fits %d), 63 %zu (fits %d)\n",
                    sizeof(sketch::multitap_design<float, 8>), sizeof(sketch::multitap_design<float, 16>),
                    sizeof(sketch::multitap_design<float, 32>), sizeof(sketch::multitap_design<float, 62>),
                    fits<float, 62>(), sizeof(sketch::multitap_design<float, 63>), fits<float, 63>());
        std::printf("  multitap_design<double, Taps>: 8 taps %zu, 16 %zu, 30 %zu (fits %d), 31 %zu (fits %d)\n",
                    sizeof(sketch::multitap_design<double, 8>), sizeof(sketch::multitap_design<double, 16>),
                    sizeof(sketch::multitap_design<double, 30>), fits<double, 30>(),
                    sizeof(sketch::multitap_design<double, 31>), fits<double, 31>());
        std::printf("  the same holding each tap's weights (a delay_line_read a tap), Hermite: float 16 taps %zu, 20 %zu, "
                    "21 %zu; double 10 %zu, 11 %zu\n",
                    (16 * sizeof(delay_line_read<float, delay_read::hermite>)) + 16u,
                    (20 * sizeof(delay_line_read<float, delay_read::hermite>)) + 16u,
                    (21 * sizeof(delay_line_read<float, delay_read::hermite>)) + 16u,
                    (10 * sizeof(delay_line_read<double, delay_read::hermite>)) + 24u,
                    (11 * sizeof(delay_line_read<double, delay_read::hermite>)) + 24u);
        std::printf("  a tap's state, Hermite: float %zu, double %zu; the state of 8 mono taps: float %zu, double %zu\n",
                    sizeof(sketch::multitap<float, 1, 8>::tap_state), sizeof(sketch::multitap<double, 1, 8>::tap_state),
                    sizeof(sketch::multitap<float, 1, 8>::state), sizeof(sketch::multitap<double, 1, 8>::state));
        std::printf("  mix_design<float, 8, 2> %zu, <float, 16, 2> %zu, <float, 32, 2> %zu, <float, 62, 2> %zu (by value %d), "
                    "<double, 30, 2> %zu (by value %d)\n",
                    sizeof(mix_design<float, 8, 2>), sizeof(mix_design<float, 16, 2>), sizeof(mix_design<float, 32, 2>),
                    sizeof(mix_design<float, 62, 2>), mix_design<float, 62, 2>::holds_by_value,
                    sizeof(mix_design<double, 30, 2>), mix_design<double, 30, 2>::holds_by_value);
    }

    /// Eight taps at rest against eight delay lines of the same times: the worst difference, in bits.
    template <typename S, delay_read Read>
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
        times[7].frames = longest;                // the longest: its fraction is dropped
        using stage_type = sketch::multitap<S, 1, taps, Read>;
        const stage_type            stage(sketch::multitap_design<S, taps>::make(times, longest, 0));
        static typename stage_type::state st;
        std::vector<S>              backing(stage.backing_size());
        stage.reset(st, span<S>(backing.data(), backing.size()));
        const std::vector<S> in = noise<S>(frames);
        std::vector<S>       out(frames * taps);
        stage.run(st, span<const S>(in.data(), in.size()), span<S>(out.data(), out.size()));
        int moved = 0;
        for (std::size_t t = 0; t < taps; ++t) {
            using line_stage = delay_line<S, 1, Read>;
            const S          tf = times[t].frames == longest ? S{0} : f;
            const line_stage one(delay_line_design<S, Read>::from_spec({times[t].frames, tf, longest, 0}).value());
            typename line_stage::state ls{};
            std::vector<S>             lb(one.backing_size());
            no_workspace               ws{};
            one.reset(ls, span<S>(lb.data(), lb.size()));
            std::vector<S> lo(frames);
            one.run(ls, ws, span<const S>(in.data(), in.size()), span<S>(lo.data(), lo.size()));
            for (std::size_t n = 0; n < frames; ++n) {
                moved += std::memcmp(&lo[n], &out[(n * taps) + t], sizeof(S)) != 0 ? 1 : 0;
            }
        }
        std::printf("  %-18s 8 taps x %zu frames against 8 delay lines: %d values differ\n", name, frames, moved);
        return moved;
    }

    /// One tap gliding against a feedback delay of no feedback, all repeats: the values that differ.
    template <typename S, delay_read Read>
    int glide_against_feedback_delay(const char* name) {
        constexpr std::uint32_t longest = 9600;
        constexpr std::size_t   frames  = 60000;
        constexpr std::size_t   call    = 64;
        const S                 f       = Read == delay_read::truncated ? S{0} : S(0.37);
        using stage_type = sketch::multitap<S, 1, 1, Read>;
        stage_type stage(sketch::multitap_design<S, 1>::make({{{9000, f}}}, longest, 20000));
        static typename stage_type::state st;
        std::vector<S>              backing(stage.backing_size());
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
        int                  moved = 0;
        for (std::size_t at = 0; at + call <= frames; at += call) {
            if (at == 64u * 100u) {
                stage.set_design(sketch::multitap_design<S, 1>::make({{{1000, f}}}, longest, 20000));
                echo.set_design(feedback_delay_design<S, Read, 32>::from_spec({1000, f, longest, 20000, S{0}, S{1}, 0}).value());
            }
            if (at == 64u * 300u) { // a second time while the first glide runs
                stage.set_design(sketch::multitap_design<S, 1>::make({{{5000, f}}}, longest, 20000));
                echo.set_design(feedback_delay_design<S, Read, 32>::from_spec({5000, f, longest, 20000, S{0}, S{1}, 0}).value());
            }
            stage.run(st, span<const S>(&in[at], call), span<S>(&a[at], call));
            echo.run(es, ews, span<const S>(&in[at], call), span<S>(&b[at], call));
            for (std::size_t n = at; n < at + call; ++n) {
                moved += a[n] == b[n] ? 0 : 1;
            }
        }
        std::printf("  %-18s 1 tap gliding 9000 -> 1000 -> 5000 frames against feedback_delay (feedback 0, mix 1): "
                    "%d of %zu values differ\n",
                    name, moved, frames);
        return moved;
    }

    /// Eight taps, some gliding, written and read frame by frame against tap by tap in chunks.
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
        times[7].frames = longest;
        using a_type = sketch::multitap<S, 2, taps, Read, false, 0>;
        using b_type = sketch::multitap<S, 2, taps, Read, false, Chunk>;
        a_type a(sketch::multitap_design<S, taps>::make(times, longest, 5000));
        b_type b(sketch::multitap_design<S, taps>::make(times, longest, 5000));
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
                a.set_design(sketch::multitap_design<S, taps>::make(times, longest, 5000));
                b.set_design(sketch::multitap_design<S, taps>::make(times, longest, 5000));
            }
            a.run(as, span<const S>(&in[at * 2], call * 2), span<S>(ao.data(), ao.size()));
            b.run(bs, span<const S>(&in[at * 2], call * 2), span<S>(bo.data(), bo.size()));
            for (std::size_t i = 0; i < ao.size(); ++i) {
                moved += std::memcmp(&ao[i], &bo[i], sizeof(S)) != 0 ? 1 : 0;
            }
        }
        std::printf("  %-18s 8 stereo taps, 3 gliding twice, chunk %zu against frame by frame: %d values differ "
                    "(the lines %zu and %zu values)\n",
                    name, Chunk, moved, ab.size(), bb.size());
        return moved;
    }

} // namespace

int main(int argc, char** argv) {
    const int which = argc > 1 ? std::atoi(argv[1]) : 0;
    int       bad   = 0;
    if (which == 0 || which == 1) {
        sizes();
    }
    if (which == 0 || which == 2) {
        std::printf("2. A tap at rest is delay_line's read\n");
        bad += rest_against_delay_line<float, delay_read::truncated>("float truncated");
        bad += rest_against_delay_line<float, delay_read::linear>("float linear");
        bad += rest_against_delay_line<float, delay_read::hermite>("float hermite");
        bad += rest_against_delay_line<double, delay_read::hermite>("double hermite");
    }
    if (which == 0 || which == 3) {
        std::printf("3. A gliding tap is feedback_delay's read point\n");
        bad += glide_against_feedback_delay<float, delay_read::linear>("float linear");
        bad += glide_against_feedback_delay<float, delay_read::hermite>("float hermite");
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
    return bad == 0 ? 0 : 1;
}
