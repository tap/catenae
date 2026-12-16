/// @file host_check.cpp
/// Throwaway (docs/sketches/caller_storage): the sketch's delay against a model written again
/// from docs/design/caller_storage.md section 4 in long double, over the whole input history
/// and no ring, and its truncated read against the library's `delay` bit for bit; then the same
/// designs at the same frames under two splits of the caller's calls, and a constant through
/// fades (the audit's finding 4 and M24). Prints each case's result and exits 1 if one fails.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "catenae/delay.h"
#include "delay_line_sketch.h"

namespace {

    using sketch::delay_read;

    constexpr std::size_t k_ch = 2;

    std::uint32_t g_seed = 7u;

    float noise() {
        g_seed = g_seed * 1664525u + 1013904223u;
        return static_cast<float>(static_cast<double>(g_seed >> 8) / 8388608.0 - 1.0) * 0.5f;
    }

    /// The model: a read is (frames, fraction); its value is its weights, computed in long
    /// double from the fraction, over the history; the phases are section 4.4's.
    struct model {
        delay_read                 read;
        std::vector<float>         x; // every input frame, interleaved
        struct r_t {
            std::uint32_t frames;
            long double   f;
        };
        r_t           r[3]{};
        r_t           cur{};
        std::uint32_t cur_len = 0;
        int           phase = 0;
        std::uint32_t k = 0, fade = 0;
        long double   held = 0;

        long double value(const r_t& rd, std::size_t n, std::size_t c) const {
            auto at = [&](long long back) -> long double {
                const long long i = static_cast<long long>(n) - back;
                return i < 0 ? 0.0L : static_cast<long double>(x[static_cast<std::size_t>(i) * k_ch + c]);
            };
            const long double f = rd.f;
            const long long   d = rd.frames;
            if (read == delay_read::truncated) {
                return at(d);
            }
            if (read == delay_read::linear) {
                return (1 - f) * at(d) + f * at(d + 1);
            }
            const long double pm1 = at(d - 1), p0 = at(d), p1 = at(d + 1), p2 = at(d + 2);
            const long double c1 = 0.5L * (p1 - pm1);
            const long double c2 = pm1 - 2.5L * p0 + 2 * p1 - 0.5L * p2;
            const long double c3 = 0.5L * (p2 - pm1) + 1.5L * (p0 - p1);
            return ((c3 * f + c2) * f + c1) * f + p0;
        }

        static bool same(const r_t& a, const r_t& b) {
            return a.frames == b.frames && a.f == b.f;
        }

        void take(r_t next, std::uint32_t len) {
            if (phase == 0) {
                if (same(r[0], next)) return;
                if (len == 0) { r[0] = next; return; }
                r[1] = next; phase = 1;
            }
            else if (phase == 1) {
                if (same(r[1], next)) return;
                if (len == 0) { r[0] = next; phase = 0; return; }
                held = static_cast<long double>(k) / fade;
                r[2] = next; phase = 2;
            }
            else {
                return;
            }
            k = 0; fade = len;
        }

        void run(r_t design, std::uint32_t len, const float* in, std::size_t frames, std::vector<long double>& out) {
            cur     = design;
            cur_len = len;
            take(design, len);
            for (std::size_t f = 0; f < frames; ++f) {
                const std::size_t n = x.size() / k_ch;
                for (std::size_t c = 0; c < k_ch; ++c) x.push_back(in[f * k_ch + c]);
                long double g = 0;
                if (phase != 0) { k += 1; g = static_cast<long double>(k) / fade; }
                for (std::size_t c = 0; c < k_ch; ++c) {
                    const long double a = value(r[0], n, c);
                    long double y = a;
                    if (phase == 1) {
                        y = a + g * (value(r[1], n, c) - a);
                    }
                    else if (phase == 2) {
                        const long double blend = a + held * (value(r[1], n, c) - a);
                        y = blend + g * (value(r[2], n, c) - blend);
                    }
                    out.push_back(y);
                }
                if (phase != 0 && k == fade) { r[0] = r[phase]; phase = 0; take(cur, cur_len); } // M15 on its frame
            }
        }
    };

    struct step {
        std::size_t   at;  // the call before which the design is set
        std::uint32_t frames;
        float         fraction;
        std::uint32_t fade;
    };

    /// Runs the sketch and the model over 6000 frames in calls of 37, setting each step's design
    /// before its call, and returns the largest difference.
    template <delay_read Read>
    long double compare(const char* name, std::vector<step> steps, std::uint32_t longest, long double bound) {
        using stage_t  = sketch::delay_line<float, k_ch, Read>;
        using design_t = typename stage_t::design_type;
        auto design_of = [&](const step& s) {
            return design_t::from_spec({s.frames, s.fraction, longest, s.fade}).value();
        };
        stage_t stage(design_of(steps[0]));
        std::vector<float> backing(stage.backing_size() + 5, 99.0f);
        typename stage_t::state st{};
        catenae::no_workspace   ws{};
        stage.reset(st, catenae::span<float>(backing.data(), backing.size()));
        model m{Read};
        m.r[0] = {steps[0].frames, static_cast<long double>(steps[0].fraction)};
        std::vector<long double> want;
        long double worst = 0;
        std::size_t next  = 1;
        model::r_t  current = m.r[0];
        std::uint32_t fade = steps[0].fade;
        constexpr std::size_t k_call = 37;
        for (std::size_t call = 0; call * k_call < 6000; ++call) {
            if (next < steps.size() && steps[next].at == call) {
                stage.set_design(design_of(steps[next]));
                current = {steps[next].frames, static_cast<long double>(steps[next].fraction)};
                fade    = steps[next].fade;
                ++next;
            }
            std::vector<float> in(k_call * k_ch), out(k_call * k_ch);
            for (auto& v : in) v = noise();
            want.clear();
            m.run(current, fade, in.data(), k_call, want);
            stage.run(st, ws, catenae::span<const float>(in.data(), in.size()), catenae::span<float>(out.data(), out.size()));
            for (std::size_t i = 0; i < out.size(); ++i) {
                const long double d = static_cast<long double>(out[i]) - want[i];
                worst = std::max(worst, d < 0 ? -d : d);
            }
        }
        std::printf("%-44s largest difference %.3Le (bound %.1Le) %s\n", name, worst, bound, worst <= bound ? "ok" : "FAILED");
        return worst <= bound ? 0 : 1;
    }

    int truncated_is_delay() {
        constexpr std::size_t d = 100;
        using fixed = catenae::delay<float, k_ch, d>;
        fixed                   lib;
        static fixed::state     ls{};
        catenae::no_workspace   ws{};
        catenae::stage_traits<fixed>::reset(lib, ls);
        using stage_t = sketch::delay_line<float, k_ch, delay_read::truncated>;
        stage_t stage(stage_t::design_type::from_spec({d, 0.0f, 400, 64}).value());
        std::vector<float> backing(stage.backing_size());
        stage_t::state st{};
        stage.reset(st, catenae::span<float>(backing.data(), backing.size()));
        std::size_t differ = 0;
        for (int call = 0; call < 200; ++call) {
            std::vector<float> in(29 * k_ch), a(in.size()), b(in.size());
            for (auto& v : in) v = noise();
            lib.run(ls, ws, catenae::span<const float>(in.data(), in.size()), catenae::span<float>(a.data(), a.size()));
            stage.run(st, ws, catenae::span<const float>(in.data(), in.size()), catenae::span<float>(b.data(), b.size()));
            for (std::size_t i = 0; i < a.size(); ++i) differ += std::memcmp(&a[i], &b[i], sizeof(float)) != 0;
        }
        std::printf("%-44s %zu values differ from delay<float, 2, 100> %s\n", "truncated, 100 frames", differ, differ == 0 ? "ok" : "FAILED");
        return differ == 0 ? 0 : 1;
    }

    int hermite_at_zero_is_truncated() {
        using h_t = sketch::delay_line<float, k_ch, delay_read::hermite>;
        using t_t = sketch::delay_line<float, k_ch, delay_read::truncated>;
        h_t h(h_t::design_type::from_spec({100, 0.0f, 400, 64}).value());
        t_t t(t_t::design_type::from_spec({100, 0.0f, 400, 64}).value());
        std::vector<float> hb(h.backing_size()), tb(t.backing_size());
        h_t::state hs{};
        t_t::state ts{};
        catenae::no_workspace ws{};
        h.reset(hs, catenae::span<float>(hb.data(), hb.size()));
        t.reset(ts, catenae::span<float>(tb.data(), tb.size()));
        std::size_t differ = 0;
        for (int call = 0; call < 100; ++call) {
            std::vector<float> in(64 * k_ch), a(in.size()), b(in.size());
            for (auto& v : in) v = noise();
            h.run(hs, ws, catenae::span<const float>(in.data(), in.size()), catenae::span<float>(a.data(), a.size()));
            t.run(ts, ws, catenae::span<const float>(in.data(), in.size()), catenae::span<float>(b.data(), b.size()));
            for (std::size_t i = 0; i < a.size(); ++i) differ += std::memcmp(&a[i], &b[i], sizeof(float)) != 0;
        }
        std::printf("%-44s %zu values differ from the truncated read %s\n", "Hermite at 0, finite input other than -0", differ, differ == 0 ? "ok" : "FAILED");
        return differ == 0 ? 0 : 1;
    }

    /// The same input and the same designs at the same frames, the stage run in calls of 37 and
    /// in calls of random length (0 to 80 frames, cut also where a design is set): the bits must
    /// be the same, a fade spanning calls and M15's wait included.
    template <delay_read Read>
    int split_is_bit_exact(const char* name, std::vector<step> steps, std::uint32_t longest) {
        using stage_t  = sketch::delay_line<float, k_ch, Read>;
        using design_t = typename stage_t::design_type;
        constexpr std::size_t k_frames = 6000;
        std::vector<float>    in(k_frames * k_ch);
        for (auto& v : in) v = noise();
        auto once = [&](bool random) {
            stage_t stage(design_t::from_spec({steps[0].frames, steps[0].fraction, longest, steps[0].fade}).value());
            std::vector<float> backing(stage.backing_size());
            typename stage_t::state st{};
            catenae::no_workspace   ws{};
            stage.reset(st, catenae::span<float>(backing.data(), backing.size()));
            std::vector<float> out(in.size());
            std::uint32_t      cut  = 3u;
            std::size_t        at   = 0;
            std::size_t        next = 1;
            while (at < k_frames) {
                if (next < steps.size() && steps[next].at * 37 == at) {
                    const step& s = steps[next++];
                    stage.set_design(design_t::from_spec({s.frames, s.fraction, longest, s.fade}).value());
                }
                std::size_t n = 37;
                if (random) {
                    cut = cut * 1664525u + 1013904223u;
                    n   = (cut >> 8) % 81;
                }
                const std::size_t stop = next < steps.size() ? steps[next].at * 37 : k_frames;
                n                      = std::min(n, std::min(stop, k_frames) - at);
                stage.run(st, ws, catenae::span<const float>(in.data() + at * k_ch, n * k_ch),
                          catenae::span<float>(out.data() + at * k_ch, n * k_ch));
                at += n;
            }
            return out;
        };
        const auto  a      = once(false);
        const auto  b      = once(true);
        std::size_t differ = 0;
        for (std::size_t i = 0; i < a.size(); ++i) differ += std::memcmp(&a[i], &b[i], sizeof(float)) != 0;
        std::printf("%-44s %zu values differ between two splits %s\n", name, differ, differ == 0 ? "ok" : "FAILED");
        return differ == 0 ? 0 : 1;
    }

    /// A constant through truncated reads' fades and a third read is the constant, every frame
    /// once the line holds it (M24's form).
    int constant_passes_crossfade() {
        using stage_t  = sketch::delay_line<float, k_ch, delay_read::truncated>;
        using design_t = stage_t::design_type;
        stage_t stage(design_t::from_spec({100, 0.0f, 400, 0}).value());
        std::vector<float> backing(stage.backing_size());
        stage_t::state st{};
        catenae::no_workspace ws{};
        stage.reset(st, catenae::span<float>(backing.data(), backing.size()));
        const float        k = 0.3f;
        std::vector<float> in(64 * k_ch, k), out(in.size());
        std::size_t        differ = 0;
        const std::uint32_t times[] = {37, 399, 5, 250, 0, 123};
        for (int call = 0; call < 600; ++call) {
            if (call >= 8 && call % 7 == 0) {
                const std::uint32_t t = times[(call / 7) % 6];
                stage.set_design(design_t::from_spec({t, 0.0f, 400, 1001}).value());
            }
            stage.run(st, ws, catenae::span<const float>(in.data(), in.size()), catenae::span<float>(out.data(), out.size()));
            if (call >= 8) {
                for (const float v : out) differ += std::memcmp(&v, &k, sizeof(float)) != 0;
            }
        }
        std::printf("%-44s %zu values not the constant %s\n", "a constant through fades and third reads", differ,
                    differ == 0 ? "ok" : "FAILED");
        return differ == 0 ? 0 : 1;
    }

} // namespace

int main() {
    int failed = 0;
    failed += truncated_is_delay();
    failed += hermite_at_zero_is_truncated();
    const long double fb = 4.0e-7L; // a few float ulps of a sum of four terms near 0.5
    failed += compare<delay_read::linear>("linear at rest, 100.37 frames", {{0, 100, 0.37f, 256}}, 400, fb);
    failed += compare<delay_read::hermite>("Hermite at rest, 100.37 frames", {{0, 100, 0.37f, 256}}, 400, fb);
    failed += compare<delay_read::hermite>("Hermite, one crossfade 100.37 to 130.8", {{0, 100, 0.37f, 256}, {30, 130, 0.8f, 256}}, 400, fb);
    failed += compare<delay_read::hermite>("Hermite, a third read mid-fade (M10)",
                                           {{0, 100, 0.37f, 256}, {30, 130, 0.8f, 256}, {33, 7, 0.25f, 300}}, 400, fb);
    failed += compare<delay_read::hermite>("Hermite, a fourth waits for the third (M15)",
                                           {{0, 100, 0.37f, 256}, {30, 130, 0.8f, 512}, {33, 7, 0.25f, 512}, {36, 390, 0.5f, 100}},
                                           400, fb);
    failed += compare<delay_read::linear>("linear, a fade of 0 jumps", {{0, 100, 0.37f, 0}, {30, 130, 0.8f, 0}}, 400, fb);
    failed += compare<delay_read::truncated>("truncated, fades and a third read",
                                             {{0, 100, 0.0f, 256}, {30, 0, 0.0f, 256}, {33, 399, 0.0f, 64}}, 400, fb);
    failed += split_is_bit_exact<delay_read::hermite>("Hermite, any split, M15 included",
                                                      {{0, 100, 0.37f, 256}, {30, 130, 0.8f, 512}, {33, 7, 0.25f, 512}, {36, 390, 0.5f, 100}, {60, 12, 0.5f, 333}},
                                                      400);
    failed += split_is_bit_exact<delay_read::linear>("linear, any split, M15 included",
                                                     {{0, 100, 0.37f, 50}, {2, 130, 0.8f, 600}, {5, 7, 0.25f, 77}, {6, 390, 0.5f, 100}},
                                                     400);
    failed += constant_passes_crossfade();
    std::printf("HOST_CHECK %s\n", failed == 0 ? "ok" : "FAILED");
    return failed == 0 ? 0 : 1;
}
