// Copyright 2026 Timothy Place
//
// Throwaway, the coverage checker's own: cases docs/design/partitioned_fir.md reasons about and no
// sketch measures, over the third sketch's stage (docs/sketches/partitioned_fir/third). Public
// surface alone. Prints lines; judges nothing but what it says.
//
//   1  the tail across a design taken up: the last output frame that is not zero, counted from the
//      input's last frame, against what the stage's tail_frames() says after the set
//   2  a design set after the reset and before the first call, in a stage that fades
//   3  settled() of a state never reset (all zero)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "catenae/chain.h"
#include "partitioned_fir_sketch3.h"

namespace {

    using sketch3::change;

    struct rng {
        std::uint32_t s;
        std::uint32_t next() noexcept {
            s ^= s << 13u;
            s ^= s >> 17u;
            s ^= s << 5u;
            return s;
        }
        float uniform() noexcept {
            return static_cast<float>(next() >> 8u) / 8388608.0f - 1.0f;
        }
    };

    std::vector<float> noise(std::size_t n, std::uint32_t seed) {
        rng                g{seed};
        std::vector<float> v(n);
        for (float& x : v) {
            x = g.uniform();
        }
        return v;
    }

    constexpr std::size_t   k_hop  = 64;
    constexpr std::uint32_t k_most = 9;

    template <std::size_t Spread, change C>
    using stage_t = sketch3::partitioned_fir<float, 1, 1, k_hop, Spread, C>;
    using design_t = sketch2::partitioned_fir_design<float, 1, 1, k_hop>;
    using bin_t    = catenae::complex<float>;

    /// A mono design of `partitions` whole partitions of noise (none: no path), bound for k_most.
    struct made {
        std::vector<float> taps;
        std::vector<bin_t> table;
        design_t           design;

        static design_t make(const std::vector<float>& taps, std::vector<bin_t>& table) {
            design_t::spec_type spec{};
            spec.responses[0]    = catenae::span<const float>(taps.data(), taps.size());
            spec.most_partitions = k_most;
            std::array<std::size_t, 1> sizes{taps.size()};
            table.assign(design_t::table_size_for(sizes), bin_t{});
            std::vector<catenae::complex<double>> work(design_t::double_workspace_size);
            const auto                            got = design_t::from_spec_double(
                spec, table,
                catenae::span<catenae::complex<double>, design_t::double_workspace_size>(work.data(), work.size()));
            if (!got) {
                std::printf("designer refused: %s\n", catenae::status_words(got.error()));
                std::exit(2);
            }
            return *got;
        }

        made(std::size_t partitions, std::uint32_t seed)
        : taps(noise(partitions * k_hop, seed))
        , design(make(taps, table)) {
        }
    };

    /// Runs `in` (then nothing) in calls of `call` frames; appends what is written.
    template <typename Stage>
    void feed(const Stage& stage, typename Stage::state& st, typename Stage::workspace& ws, const std::vector<float>& in,
              std::size_t call, std::vector<float>& out) {
        std::size_t at = 0;
        while (at < in.size()) {
            const std::size_t  n = std::min(call, in.size() - at);
            std::vector<float> piece(Stage::outputs_for(st, n));
            stage.run(st, ws, catenae::span<const float>(in.data() + at, n), catenae::span<float>(piece.data(), piece.size()));
            out.insert(out.end(), piece.begin(), piece.end());
            at += n;
        }
    }

    /// One row of section 1. The input is `frames` frames of noise; the design `after` is set once
    /// `set_at` frames are consumed; zeros follow. Prints the tail measured and the tail said.
    template <typename Stage>
    int tail_row(const char* kind, std::size_t before_p, std::size_t after_p, std::size_t frames, std::size_t set_at) {
        made                              a(before_p, 101);
        made                              b(after_p, 202);
        Stage                             stage(a.design);
        std::vector<bin_t>                ring(stage.backing_size());
        std::vector<typename Stage::state> st(1);
        std::vector<typename Stage::workspace> ws(1);
        stage.reset(st[0], ring);
        const std::vector<float> x = noise(frames, 7);
        std::vector<float>       y;
        feed(stage, st[0], ws[0], std::vector<float>(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(set_at)), 8, y);
        stage.set_design(b.design);
        feed(stage, st[0], ws[0], std::vector<float>(x.begin() + static_cast<std::ptrdiff_t>(set_at), x.end()), 8, y);
        const std::size_t said = stage.tail_frames(); // the configuration's, after the set
        feed(stage, st[0], ws[0], std::vector<float>(40 * k_hop, 0.0f), 8, y);
        std::size_t last = 0; // the last output frame that is not zero, 1-based; 0 if none
        for (std::size_t n = 0; n < y.size(); ++n) {
            if (y[n] != 0.0f) {
                last = n + 1;
            }
        }
        const std::size_t measured = last > frames ? last - frames : 0; // frames past the input's last
        // The zero frames fed before the last value that is not zero is written: its hop's end.
        const std::size_t fed = last > frames ? (last + k_hop - 1) / k_hop * k_hop - frames : 0;
        const std::size_t step_formula = (after_p + 1) * k_hop - 1;
        const std::size_t fade_formula = (std::max<std::size_t>(after_p, 1) + 1) * k_hop - 1;
        std::printf("  %-22s P %zu -> %zu, input %4zu frames (its last %2zu into its hop), set at %4zu (%2zu into its "
                    "hop): last value not zero %4zu frames past the input, written once %4zu frames of zeros are fed; "
                    "tail_frames() %4zu%s; (P+1)Hop-1 = %4zu, (max(P,1)+1)Hop-1 = %4zu%s\n",
                    kind, before_p, after_p, frames, (frames - 1) % k_hop, set_at, set_at % k_hop, measured, fed, said,
                    fed > said ? "  PAST IT" : "", step_formula, fade_formula, fed > fade_formula ? "  PAST THAT TOO" : "");
        return fed > said ? 1 : 0;
    }

    template <typename Stage>
    int tail_rows(const char* kind) {
        int past = 0;
        // (before, after) partitions; input lengths ending at a hop's first frame, mid-hop and at
        // its last; the set inside the hop that holds the input's last frame, with no frame of that
        // hop gathered, and a hop earlier.
        const std::size_t shapes[][2] = {{4, 1}, {4, 0}, {1, 4}, {0, 4}, {8, 0}, {4, 4}, {1, 0}};
        for (const auto& s : shapes) {
            for (const std::size_t frames : {6 * k_hop + 1, 6 * k_hop + 33, 7 * k_hop}) {
                const std::size_t hop_start = (frames - 1) / k_hop * k_hop;
                for (const std::size_t set_at : {hop_start - k_hop + 8, hop_start, std::min(hop_start + 8, frames),
                                                 frames}) {
                    past += tail_row<Stage>(kind, s[0], s[1], frames, set_at);
                }
            }
        }
        return past;
    }

    void section_1() {
        std::printf("1. The tail across a design taken up (mono, Hop %zu, calls of 8; the design's own tail_frames() is "
                    "(P + 1) Hop - 1)\n",
                    k_hop);
        const int a = tail_rows<stage_t<0, change::step>>("step, not spread");
        const int b = tail_rows<stage_t<48, change::step>>("step, spread 48");
        const int c = tail_rows<stage_t<0, change::fade>>("fade, not spread");
        const int d = tail_rows<stage_t<48, change::fade>>("fade, spread 48");
        std::printf("rows whose measured tail is past tail_frames(): step not spread %d, step spread %d, fade not "
                    "spread %d, fade spread %d\n\n",
                    a, b, c, d);
    }

    float faded(float was, float now, std::size_t n) {
        const float w = static_cast<float>(n + 1) / static_cast<float>(k_hop);
        const float d = now - was;
        const float m = d * w;
        return was + m;
    }

    template <typename Stage>
    std::vector<float> alone(const design_t& d, const std::vector<float>& x) {
        stage_t<0, change::step>                  stage(d);
        std::vector<bin_t>                        ring(stage.backing_size());
        std::vector<stage_t<0, change::step>::state>     st(1);
        std::vector<stage_t<0, change::step>::workspace> ws(1);
        stage.reset(st[0], ring);
        std::vector<float> y;
        feed(stage, st[0], ws[0], x, 50, y);
        return y;
    }

    template <typename Stage>
    void first_call_row(const char* kind) {
        made               a(3, 11);
        made               b(5, 22);
        Stage              stage(a.design);
        std::vector<bin_t> ring(stage.backing_size());
        std::vector<typename Stage::state>     st(1);
        std::vector<typename Stage::workspace> ws(1);
        stage.reset(st[0], ring);
        const bool at_rest = stage.settled(st[0]);
        stage.set_design(b.design); // after the reset, before the first call
        const bool after_set = stage.settled(st[0]);
        const std::vector<float> x = noise(4 * k_hop, 9);
        std::vector<float>       y;
        feed(stage, st[0], ws[0], x, 8, y);
        const std::vector<float> ya = alone<Stage>(a.design, x);
        const std::vector<float> yb = alone<Stage>(b.design, x);
        std::size_t is_b = 0, is_a = 0, is_fade = 0;
        for (std::size_t n = 0; n < k_hop; ++n) {
            is_b += std::memcmp(&y[n], &yb[n], 4) == 0 ? 1u : 0u;
            is_a += std::memcmp(&y[n], &ya[n], 4) == 0 ? 1u : 0u;
            const float f = faded(ya[n], yb[n], n);
            is_fade += std::memcmp(&y[n], &f, 4) == 0 ? 1u : 0u;
        }
        std::size_t later_b = 0;
        for (std::size_t n = k_hop; n < y.size(); ++n) {
            later_b += std::memcmp(&y[n], &yb[n], 4) == 0 ? 1u : 0u;
        }
        std::printf("  %-18s settled at rest %d, after the set %d; hop 0's %zu values: %zu the new design's, %zu the "
                    "reset's design's, %zu the fade from the reset's design to the new; later values the new "
                    "design's %zu of %zu\n",
                    kind, at_rest ? 1 : 0, after_set ? 1 : 0, k_hop, is_b, is_a, is_fade, later_b, y.size() - k_hop);
    }

    void section_2() {
        std::printf("2. A design set after the reset and before the first call\n");
        first_call_row<stage_t<0, change::step>>("step, not spread");
        first_call_row<stage_t<48, change::step>>("step, spread 48");
        first_call_row<stage_t<0, change::fade>>("fade, not spread");
        first_call_row<stage_t<48, change::fade>>("fade, spread 48");
        std::printf("\n");
    }

    template <typename Stage>
    void never_reset_row(const char* kind) {
        made  a(3, 11);
        Stage stage(a.design);
        std::vector<typename Stage::state> st(1); // all zero: never reset
        std::printf("  %-18s settled() of a state never reset: %d\n", kind, stage.settled(st[0]) ? 1 : 0);
    }

    void section_3() {
        std::printf("3. settled() of a state that is all zero\n");
        never_reset_row<stage_t<0, change::step>>("step, not spread");
        never_reset_row<stage_t<0, change::fade>>("fade, not spread");
        std::printf("\n");
    }

} // namespace

int main(int argc, char** argv) {
    const int which = argc > 1 ? std::atoi(argv[1]) : 0;
    if (which == 0 || which == 1) {
        section_1();
    }
    if (which == 0 || which == 2) {
        section_2();
    }
    if (which == 0 || which == 3) {
        section_3();
    }
    return 0;
}
