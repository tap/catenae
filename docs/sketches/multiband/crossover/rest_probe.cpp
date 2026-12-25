// Copyright 2026 Timothy Place

/// @file rest_probe.cpp
/// @brief The two forms against one another under whatever flags this file is compiled with, at every
/// order: at rest, at every frame of a ramp but its last, at its last, and after it lands, outputs and
/// memory, counted in values that differ; and the static form against itself, its calls cut another
/// way. It returns 0 when the forms, their calls cut alike, are one everywhere but inside the ramp,
/// and, where the target has no fused multiply and add, when no cut changes a bit.
///
/// Throwaway (docs/sketches/multiband). The tests are compiled with contraction off, where a
/// multiply and an add are never fused. A consumer's flags may fuse them, and a compiler may fuse
/// them in one inlined copy of a loop and not in another: rest_loop.sh compiles this file with such
/// flags, and with the resting loop one function, out of line with clones allowed, and inlined into
/// each form (SKETCH_CROSSOVER_SHARED_REST), to see which of the form's promises hold there. One
/// function is one arithmetic for calls cut alike and no more: a loop's vectorised or unrolled body and
/// its remainder may fuse differently, so which a frame meets is its place in its call. The
/// shapes are orders 1 to 16 at 2, 3 and 4 bands, mono and stereo, in `float` and `double`, and six
/// of more bands.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "catenae/stage_traits.h"
#include "sketch/crossover.h"

#if defined(__SSE__)
#include <xmmintrin.h>
#endif

namespace {

    using sketch::crossover;
    using sketch::crossover_design;
    using sketch::ramped_crossover_design;
    using sketch::redesign;

    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    template <typename A>
    std::size_t differing(const A& a, const A& b) {
        const auto* const x   = reinterpret_cast<const unsigned char*>(&a);
        const auto* const y   = reinterpret_cast<const unsigned char*>(&b);
        std::size_t       out = 0;
        for (std::size_t i = 0; i < sizeof(A); i += sizeof(typename A::value_type::value_type)) {
            out += std::memcmp(x + i, y + i, sizeof(typename A::value_type::value_type)) != 0 ? std::size_t{1}
                                                                                              : std::size_t{0};
        }
        return out;
    }

    template <typename S>
    std::size_t differing(const std::vector<S>& a, const std::vector<S>& b) {
        std::size_t out = 0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            out += std::memcmp(&a[i], &b[i], sizeof(S)) != 0 ? std::size_t{1} : std::size_t{0};
        }
        return out;
    }

    /// The outcome of one shape: values that differ at rest, during a ramp against a static crossover
    /// of each frame's words, at the ramp's last frame, and after it.
    struct outcome {
        std::size_t rest;
        std::size_t ramp;
        std::size_t last;
        std::size_t landed;
        std::size_t split;    ///< values of the static form that a call's cut changes
        std::size_t of;       ///< of how many
        double      furthest; ///< the largest such difference, the input within 0.5
    };

    /// The static form's output over `in`, its calls `cut` frames each.
    template <typename Fixed, typename S>
    std::vector<S> cut_by(const Fixed& stage, const std::vector<S>& in, std::size_t cut) {
        constexpr std::size_t ch     = Fixed::input_port::channels;
        constexpr std::size_t wide   = Fixed::output_port::channels;
        const std::size_t     frames = in.size() / ch;
        typename Fixed::state st{};
        catenae::no_workspace ws{};
        std::vector<S>        out(frames * wide);
        for (std::size_t at = 0; at < frames; at += cut) {
            const std::size_t n = frames - at < cut ? frames - at : cut;
            static_cast<void>(stage.run(st, ws, catenae::span<const S>(in.data() + at * ch, n * ch),
                                        catenae::span<S>(out.data() + at * wide, n * wide)));
        }
        return out;
    }

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
    outcome probe() {
        using filter = crossover_design<S, Bands, Order>;
        using moving = crossover<S, Ch, Bands, Order, redesign::ramps>;
        using fixed  = crossover<S, Ch, Bands, Order, redesign::steps>;
        typename filter::gs_type ga{};
        typename filter::gs_type gb{};
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            ga[s] = sketch::g_fit(static_cast<S>(0.002 * static_cast<double>(1U << s)));
            gb[s] = sketch::g_fit(static_cast<S>(0.003 * static_cast<double>(1U << s)));
        }
        const catenae::svf_numbers numbers{8.0f, 8.0f, 1600, 210, 1.0e-33f};
        const filter               a      = filter::from_table(ga, numbers);
        const filter               b      = filter::from_table(gb, numbers);
        constexpr std::uint32_t    length = 300;
        constexpr std::size_t      rest   = 2000;

        moving                 mine(ramped_crossover_design<S, Bands, Order>{a, length});
        fixed                  reference(a);
        typename moving::state mst{};
        typename fixed::state  fst{};
        catenae::no_workspace  ws{};
        catenae::stage_traits<moving>::reset(mine, mst);

        std::vector<S> in((2 * rest + length) * Ch);
        std::uint32_t  seed = 1;
        for (S& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = static_cast<S>(static_cast<float>(seed / 256u) / 16777216.0f - 0.5f);
        }
        std::vector<S> x(rest * Ch * Bands);
        std::vector<S> y(rest * Ch * Bands);
        outcome        got{};

        // At rest, in buffers of 64 frames.
        for (std::size_t at = 0; at < rest; at += 64) {
            const std::size_t n = rest - at < 64 ? rest - at : 64;
            static_cast<void>(mine.run(mst, ws, catenae::span<const S>(in.data() + at * Ch, n * Ch),
                                       catenae::span<S>(x.data() + at * Ch * Bands, n * Ch * Bands)));
            static_cast<void>(reference.run(fst, ws, catenae::span<const S>(in.data() + at * Ch, n * Ch),
                                            catenae::span<S>(y.data() + at * Ch * Bands, n * Ch * Bands)));
        }
        got.rest = differing(x, y) + differing(mst.ic, fst.ic);

        // The ramp, a frame at a time, the static form given each frame's words and, at each frame,
        // the moving form's memory, so that what is compared is that frame's arithmetic alone.
        mine.set_design({b, length});
        typename filter::gs_type step{};
        typename filter::gs_type floor{};
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            step[s]  = (gb[s] - ga[s]) / static_cast<S>(length);
            floor[s] = ga[s] < gb[s] ? ga[s] : gb[s];
        }
        std::vector<S> fx(Ch * Bands);
        std::vector<S> fy(Ch * Bands);
        for (std::uint32_t i = 0; i < length; ++i) {
            typename filter::gs_type g{};
            for (std::size_t s = 0; s + 1 < Bands; ++s) {
                const S word = gb[s] - step[s] * static_cast<S>(length - 1 - i);
                g[s]         = word < floor[s] ? floor[s] : word;
            }
            const bool last = i + 1 == length;
            reference.set_design(last ? b : filter::from_table(g, numbers));
            fst.ic              = mst.ic;
            const S* const from = in.data() + (rest + i) * Ch;
            static_cast<void>(
                mine.run(mst, ws, catenae::span<const S>(from, Ch), catenae::span<S>(fx.data(), fx.size())));
            static_cast<void>(
                reference.run(fst, ws, catenae::span<const S>(from, Ch), catenae::span<S>(fy.data(), fy.size())));
            (last ? got.last : got.ramp) += differing(fx, fy) + differing(mst.ic, fst.ic);
        }

        // After it, from the same memory.
        fst.ic              = mst.ic;
        const S* const from = in.data() + (rest + length) * Ch;
        static_cast<void>(
            mine.run(mst, ws, catenae::span<const S>(from, rest * Ch), catenae::span<S>(x.data(), x.size())));
        static_cast<void>(
            reference.run(fst, ws, catenae::span<const S>(from, rest * Ch), catenae::span<S>(y.data(), y.size())));
        got.landed = differing(x, y) + differing(mst.ic, fst.ic);

        // The static form's calls cut another way: 1 frame, 37, and the whole, against 64.
        const fixed          still(a);
        const std::vector<S> buffers = cut_by(still, in, 64);
        for (const std::size_t cut : {std::size_t{1}, std::size_t{37}, in.size() / Ch}) {
            const std::vector<S> other = cut_by(still, in, cut);
            got.split += differing(buffers, other);
            got.of += buffers.size();
            for (std::size_t i = 0; i < buffers.size(); ++i) {
                const double off = std::fabs(static_cast<double>(buffers[i]) - static_cast<double>(other[i]));
                got.furthest     = off > got.furthest ? off : got.furthest;
            }
        }
        return got;
    }

    /// How many shapes were run, and in how many each part differed.
    struct tally {
        std::size_t shapes;
        std::size_t rest;
        std::size_t ramp;
        std::size_t last;
        std::size_t landed;
        std::size_t split;
    };

    /// One shape, its line printed where the two forms differ outside the ramp.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
    void one(tally& sums) {
        if constexpr (sizeof(ramped_crossover_design<S, Bands, Order>) <= catenae::max_configuration_bytes) {
            const outcome got = probe<S, Ch, Bands, Order>();
            ++sums.shapes;
            sums.rest += got.rest != 0 ? std::size_t{1} : std::size_t{0};
            sums.ramp += got.ramp != 0 ? std::size_t{1} : std::size_t{0};
            sums.last += got.last != 0 ? std::size_t{1} : std::size_t{0};
            sums.landed += got.landed != 0 ? std::size_t{1} : std::size_t{0};
            sums.split += got.split != 0 ? std::size_t{1} : std::size_t{0};
            if (got.split != 0) {
                std::printf(
                    "  %-7s %lu ch, %lu bands, order %2lu: %lu of the static form's %lu values change with the cut of its "
                    "calls, by %.2e at most\n",
                    sizeof(S) == 4 ? "float," : "double,", count(Ch), count(Bands), count(Order), count(got.split),
                    count(got.of), got.furthest);
            }
            if (got.rest + got.last + got.landed != 0) {
                std::printf(
                    "  %-6s %lu ch, %lu bands, order %2lu: values that differ at rest %6lu, in the ramp %6lu, at its last "
                    "frame %3lu, after it %6lu\n",
                    sizeof(S) == 4 ? "float," : "double,", count(Ch), count(Bands), count(Order), count(got.rest),
                    count(got.ramp), count(got.last), count(got.landed));
            }
        }
    }

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t... Orders>
    void every_order(tally& sums, std::index_sequence<Orders...>) {
        (one<S, Ch, Bands, Orders + 1>(sums), ...);
    }

    template <typename S>
    void every_shape(tally& sums) {
        using orders = std::make_index_sequence<16>;
        every_order<S, 1, 2>(sums, orders{});
        every_order<S, 1, 3>(sums, orders{});
        every_order<S, 1, 4>(sums, orders{});
        every_order<S, 2, 2>(sums, orders{});
        every_order<S, 2, 3>(sums, orders{});
        every_order<S, 2, 4>(sums, orders{});
        one<S, 1, 8, 4>(sums);
        one<S, 2, 8, 4>(sums);
        one<S, 2, 9, 4>(sums);
    }

} // namespace


int main() {
#if defined(__SSE__)
    // The build states that its threads flush subnormals to zero, and at the audit level the stage
    // checks it: this thread does, where the host is an x86 (the probe runs on no other).
    _mm_setcsr(_mm_getcsr() | 0x8040U);
#endif
    std::printf("the moving form against the static one, the resting loop %s:\n",
                SKETCH_CROSSOVER_SHARED_REST == 2
                    ? "one function"
                    : (SKETCH_CROSSOVER_SHARED_REST == 1 ? "out of line" : "inlined into each form"));
    tally sums{};
    every_shape<float>(sums);
    every_shape<double>(sums);
    std::printf(
        "  of %lu shapes the forms differ at rest in %lu, inside the ramp in %lu, at its last frame in %lu, after it in %lu\n",
        count(sums.shapes), count(sums.rest), count(sums.ramp), count(sums.last), count(sums.landed));
    std::printf(
        "  and the static form's own output changes with the cut of its calls, 1, 37 or all of its frames against 64, in %lu\n",
        count(sums.split));
#if defined(__FMA__) || defined(__ARM_FEATURE_FMA)
    const std::size_t cuts = 0; // the compiler may fuse here, and a cut's bits are not promised
#else
    const std::size_t cuts = sums.split;
#endif
    return sums.rest + sums.last + sums.landed + cuts == 0 ? 0 : 1;
}
